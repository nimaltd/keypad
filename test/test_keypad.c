/**
 * @file        test_keypad.c
 * @brief       Host unit tests for keypad, over a keypad and a clock the tests make up.
 *
 * @author      Nima Askari (NimaLTD)
 * @website     https://nimaltd.com
 * @email       nima.askari@gmail.com
 * @github      https://www.github.com/nimaltd
 *
 * @copyright   (c) 2026 Nima Askari (NimaLTD)
 *              SPDX-License-Identifier: Apache-2.0
 *              See LICENSE.md in the project root for the full license text.
 *
 * @note        The keypad is a real one: switches that join wires, so three keys
 *              at the corners of a rectangle make the fourth read pressed, and
 *              rows that take their time, down through a key and up through a pull
 *              up. Every call the library makes takes time as well, and fingers
 *              come and go at the moment a test chose, also in the middle of a
 *              keypad_read() that waits.
 */

/*
 * ****************************************************************************************************
 * Includes
 * ****************************************************************************************************
*/

#include <setjmp.h>
#include <stdbool.h>
#include <string.h>

#include "keypad.h"
#include "osal.h"
#include "unity.h"

/*
 * ****************************************************************************************************
 * Macros
 * ****************************************************************************************************
*/

#define ROWS                (sizeof(rows) / sizeof(rows[0]))
#define COLS                (sizeof(cols) / sizeof(cols[0]))

#define LONG_MS             KEYPAD_LONG_MS
#define REPEAT_MS           KEYPAD_REPEAT_MS
#define BEEP_MS             KEYPAD_BEEP_MS

/* The longest from a finger to its event, with a loop that asks every ms. */
#define SEEN_MS             (KEYPAD_DEBOUNCE_MS + 2U)

/* What a call of the HAL takes, in clocks. */
#define CALL_CLOCKS         10U

#define NEVER               UINT64_MAX

/*
 * ****************************************************************************************************
 * Types
 * ****************************************************************************************************
*/

typedef struct
{
    GPIO_TypeDef *port;
    uint16_t     pin;

} test_pin_t;

/* A finger that comes or goes later. */
typedef struct
{
    uint64_t at;
    char     key;
    bool     down;

} test_finger_t;

/* The wire of a row: what it is, what it is on its way to, and since when. */
typedef struct
{
    bool     low;
    bool     to_low;
    uint64_t since;

} test_wire_t;

/*
 * ****************************************************************************************************
 * Variables
 * ****************************************************************************************************
*/

GPIO_TypeDef            test_ports[5];
uint32_t                SystemCoreClock;

static const test_pin_t rows[] = { KEYPAD_ROWS };
static const test_pin_t cols[] = { KEYPAD_COLS };
static const char       keys[] = KEYPAD_KEYS;

static uint64_t         now;             /* In clocks of the CPU.                      */
static uint64_t         tick_from;       /* Ticks counted before the clock was changed. */
static SysTick_Type     systick;
static uint32_t         systick_divider; /* 1, 8, or 0 for one that stands still.      */
static uint32_t         look_clocks;     /* What a turn of a loop that looks at it is. */

static uint8_t          low;             /* A bit for each column that is low.         */
static uint8_t          closed[8];       /* For each column, a bit for each row.       */
static bool             diodes;          /* Current goes one way: no ghosts.           */
static test_wire_t      wires[8];        /* The rows.                                  */
static uint8_t          shorted;         /* A bit for each row that is always low.     */
static uint64_t         fall_ns;         /* How long a row takes down, and up again.   */
static uint64_t         rise_ns;

static test_finger_t    fingers[16];     /* Those still to come, the next one first.   */
static uint32_t         finger_count;

static bool             rtos;            /* A pause sleeps, or does nothing.           */
static uint32_t         pauses;
static uint32_t         jump_in;         /* So many pauses from now the tick jumps on  */
static uint32_t         jump_ticks;      /* by so many.                                */
static uint32_t         pulls;           /* Columns pulled low.                        */
static uint32_t         steal_one_in;    /* Another thread runs after one call in this */
static uint32_t         steal_ms;        /* many, for up to so long.                   */
static uint32_t         dice;

static bool             look_closed;     /* What the last look at key 0 read, in a row */
static uint64_t         look_first;      /* of the same from here                      */
static uint64_t         look_last;       /* to here.                                   */

static bool             beep_on;         /* The buzzer, how often it was turned on and */
static uint32_t         beeps;           /* off, and how long it was on the last time. */
static uint32_t         beep_ends;
static uint64_t         beep_from;
static uint32_t         beep_ms;

static char             seen[256];       /* The events taken, as "P5 C5 ".             */
static jmp_buf          assert_jump;
static bool             assert_armed;

/*
 * ****************************************************************************************************
 * The keypad
 * ****************************************************************************************************
*/

/* Where a wire is by a moment. */
static void wire_settles(test_wire_t *wire, uint64_t at)
{
    uint64_t ns = wire->to_low ? fall_ns : rise_ns;

    if ((wire->low != wire->to_low) && (ns != NEVER) &&
        (((at - wire->since) * 1000U) >= (ns * (SystemCoreClock / 1000000U))))
    {
        wire->low = wire->to_low;
    }
}

/* Where every row goes from now on. Low spreads from wire to wire through every
   closed switch. */
static void keypad_changes(uint64_t at)
{
    uint8_t  low_cols = low;
    uint8_t  low_rows = shorted;
    uint32_t pass;
    uint32_t i;

    for (pass = 0U; pass < 8U; pass++)
    {
        for (i = 0U; i < COLS; i++)
        {
            if (((low_cols >> i) & 1U) != 0U)
            {
                low_rows |= closed[i];
            }
            else if (!diodes && ((closed[i] & low_rows) != 0U))
            {
                low_cols |= (uint8_t)(1U << i);
            }
        }
    }

    for (i = 0U; i < ROWS; i++)
    {
        bool to_low = ((low_rows >> i) & 1U) != 0U;

        wire_settles(&wires[i], at);

        if (wires[i].to_low != to_low)
        {
            wires[i].to_low = to_low;
            wires[i].since  = at;
        }
    }
}

/* Close or open the switch of a key. */
static void finger_moves(char key, bool down, uint64_t at)
{
    uint32_t place = (uint32_t)(strchr(keys, key) - keys);
    uint8_t  bit   = (uint8_t)(1U << (place / COLS));

    if (down)
    {
        closed[place % COLS] |= bit;
    }
    else
    {
        closed[place % COLS] &= (uint8_t)~bit;
    }

    keypad_changes(at);
}

/* Time goes by, and the fingers that are due come and go. */
static void clocks_pass(uint64_t clocks)
{
    now += clocks;

    while ((finger_count > 0U) && (fingers[0].at <= now))
    {
        test_finger_t next = fingers[0];

        finger_count--;
        memmove(&fingers[0], &fingers[1], finger_count * sizeof(fingers[0]));
        finger_moves(next.key, next.down, next.at);
    }
}

static uint64_t ms(uint32_t count)
{
    return (uint64_t)count * (SystemCoreClock / 1000U);
}

/* What a call takes, and now and then another thread before it goes on. */
static void call_takes(uint32_t clocks)
{
    clocks_pass(clocks);

    if (steal_one_in != 0U)
    {
        dice = (dice * 1103515245U) + 12345U;

        if (((dice >> 16) % steal_one_in) == 0U)
        {
            clocks_pass((ms(1U) * ((dice >> 8) % (steal_ms * 16U))) / 16U);
        }
    }
}

/*
 * ****************************************************************************************************
 * The HAL and the osal the library sees
 * ****************************************************************************************************
*/

void HAL_GPIO_WritePin(GPIO_TypeDef *port, uint16_t pin, GPIO_PinState state)
{
    uint32_t i;
    uint8_t  bit = 0U;

    call_takes(CALL_CLOCKS);

    for (i = 0U; i < COLS; i++)
    {
        if ((cols[i].port == port) && (cols[i].pin == pin))
        {
            bit = (uint8_t)(1U << i);
        }
    }

    TEST_ASSERT_TRUE_MESSAGE(bit != 0U, "a write to a pin that is no column");

    if (state == GPIO_PIN_RESET)
    {
        TEST_ASSERT_EQUAL_HEX8_MESSAGE(0U, low, "two columns are low");
        low |= bit;
        pulls++;
    }
    else
    {
        low &= (uint8_t)~bit;
    }

    keypad_changes(now);
}

GPIO_PinState HAL_GPIO_ReadPin(GPIO_TypeDef *port, uint16_t pin)
{
    uint32_t i;
    uint32_t row = ROWS;

    call_takes(CALL_CLOCKS);

    for (i = 0U; i < ROWS; i++)
    {
        if ((rows[i].port == port) && (rows[i].pin == pin))
        {
            row = i;
        }
    }

    TEST_ASSERT_TRUE_MESSAGE(row < ROWS, "a read of a pin that is no row");
    wire_settles(&wires[row], now);

    /* A look at key 0. */
    if ((row == 0U) && (low == 1U))
    {
        if (wires[row].low != look_closed)
        {
            look_closed = wires[row].low;
            look_first  = now;
        }

        look_last = now;
    }

    return wires[row].low ? GPIO_PIN_RESET : GPIO_PIN_SET;
}

SysTick_Type* stub_systick(void)
{
    uint32_t divider = (systick_divider == 0U) ? 1U : systick_divider;

    call_takes(look_clocks);
    systick.LOAD = (SystemCoreClock / 1000U / divider) - 1U;
    systick.VAL  = (systick_divider == 0U) ? 0U :
                   (systick.LOAD - (uint32_t)((now / divider) % (systick.LOAD + 1U)));

    return &systick;
}

uint32_t HAL_GetTick(void)
{
    uint32_t tick;

    clocks_pass(CALL_CLOCKS);
    tick = (uint32_t)(tick_from + (now / (SystemCoreClock / 1000U)));
    call_takes(CALL_CLOCKS);

    return tick;
}

void osal_pause(void)
{
    pauses++;
    TEST_ASSERT_EQUAL_HEX8_MESSAGE(0U, low, "a column is low while others run");

    if (pauses == jump_in)
    {
        tick_from += jump_ticks;
    }

    if (rtos)
    {
        clocks_pass(ms(1U) - (now % ms(1U)));
    }

    call_takes(CALL_CLOCKS);
}

void keypad_beep_cb(bool on)
{
    TEST_ASSERT_TRUE_MESSAGE(on || beep_on, "the end of a beep that is none");

    if (!beep_on)
    {
        beep_from = now;
    }

    if (on)
    {
        beeps++;
    }
    else
    {
        beep_ends++;
        beep_ms = (uint32_t)((now - beep_from) / (SystemCoreClock / 1000U));
    }

    beep_on = on;
}

void assert_failed(uint8_t *file, uint32_t line)
{
    (void)file;
    (void)line;

    if (!assert_armed)
    {
        TEST_FAIL_MESSAGE("assert_param stopped a call that is right");
    }

    longjmp(assert_jump, 1);
}

/*
 * ****************************************************************************************************
 * Helpers
 * ****************************************************************************************************
*/

static void finger(char key, bool down)
{
    finger_moves(key, down, now);
}

/* The same some ms from now, in the order they come. */
static void finger_in(uint32_t in_ms, char key, bool down)
{
    TEST_ASSERT_TRUE(finger_count < (sizeof(fingers) / sizeof(fingers[0])));
    fingers[finger_count].at   = now + ms(in_ms);
    fingers[finger_count].key  = key;
    fingers[finger_count].down = down;
    finger_count++;
}

/* keypad_read(), and what holds for every one of them. */
static keypad_event_t read(char *key, uint32_t timeout_ms)
{
    keypad_event_t event;

    *key  = '?';
    event = keypad_read(key, timeout_ms);
    TEST_ASSERT_EQUAL_HEX8_MESSAGE(0U, low, "a column is left low");
    TEST_ASSERT_TRUE_MESSAGE((event == KEYPAD_EVENT_NONE) == (*key == '?'), "a key with no event");

    return event;
}

static void expect_read(uint32_t timeout_ms, keypad_event_t expected, char expected_key)
{
    char           key;
    keypad_event_t event = read(&key, timeout_ms);

    TEST_ASSERT_EQUAL(expected, event);
    TEST_ASSERT_EQUAL_CHAR(expected_key, key);
}

/* Take every event there is, as a loop would. */
static void take(void)
{
    char           key;
    keypad_event_t event = read(&key, 0U);

    while (event != KEYPAD_EVENT_NONE)
    {
        char text[4] = { "?PCLR"[event], key, ' ', '\0' };

        TEST_ASSERT_TRUE((strlen(seen) + sizeof(text)) <= sizeof(seen));
        strcat(seen, text);
        event = read(&key, 0U);
    }
}

/* Let time pass while the loop is busy with other things. */
static void run_busy(uint32_t count)
{
    clocks_pass(ms(count));
}

/* The same with a loop that takes the events every ms. */
static void run(uint32_t count)
{
    while (count > 0U)
    {
        /* To the beginning of the next tick, whatever the scans took. */
        clocks_pass(ms(1U) - (now % ms(1U)));
        take();
        count--;
    }
}

static void expect(const char *events)
{
    TEST_ASSERT_EQUAL_STRING(events, seen);
    seen[0] = '\0';
}

static uint32_t ms_since(uint64_t from)
{
    return (uint32_t)((now - from) / ms(1U));
}

static void set_clock(uint32_t hz)
{
    SystemCoreClock = hz;
    now             = ms(1000U);
}

void setUp(void)
{
    set_clock(48000000U);
    tick_from       = 0U;
    systick_divider = 1U;
    look_clocks     = 4U;
    jump_in         = 0U;
    diodes          = false;
    shorted         = 0U;
    fall_ns         = 4800U;
    rise_ns         = 8000U;
    finger_count    = 0U;
    rtos            = true;
    steal_one_in    = 0U;
    steal_ms        = 0U;
    dice            = 1U;
    look_closed     = false;
    look_first      = 0U;
    look_last       = 0U;
    assert_armed    = false;
    seen[0]         = '\0';
    memset(closed, 0, sizeof(closed));
    memset(wires, 0, sizeof(wires));

    /* As CubeMX is told to leave them. The beep of the test before has its end. */
    low = 0U;
    keypad_init();
    run(100U);
    TEST_ASSERT_FALSE(beep_on);
    TEST_ASSERT_EQUAL_HEX8(0U, low);
    pauses    = 0U;
    pulls     = 0U;
    beeps     = 0U;
    beep_ends = 0U;
}

void tearDown(void)
{
}

/*
 * ****************************************************************************************************
 * Tests of every shape
 * ****************************************************************************************************
*/

static void test_every_key_has_its_character(void)
{
    uint32_t i;

    for (i = 0U; i < (ROWS * COLS); i++)
    {
        char events[8] = { 'P', keys[i], ' ', 'C', keys[i], ' ', '\0' };

        finger(keys[i], true);
        run(SEEN_MS);
        TEST_ASSERT_TRUE(keypad_is_pressed(keys[i]));
        finger(keys[i], false);
        run(SEEN_MS);
        TEST_ASSERT_FALSE(keypad_is_pressed(keys[i]));
        expect(events);
    }

    TEST_ASSERT_FALSE(keypad_is_pressed('?'));
}

static void test_long_and_repeat(void)
{
    char key     = keys[strlen(keys) - 1U];
    char text[4] = { 'P', key, ' ', '\0' };

    /* First seen in the first of these, and that is where the times begin. */
    finger(key, true);
    run(1U + KEYPAD_DEBOUNCE_MS);
    expect(text);

    if (LONG_MS == 0U)
    {
        /* Neither. */
        run(3000U);
        expect("");
    }
    else
    {
        run((LONG_MS - KEYPAD_DEBOUNCE_MS) - 1U);
        expect("");
        run(1U);
        text[0] = 'L';
        expect(text);

        if (REPEAT_MS == 0U)
        {
            run(3000U);
            expect("");
        }
        else
        {
            uint32_t i;

            for (i = 0U; i < 5U; i++)
            {
                run(REPEAT_MS - 1U);
                expect("");
                run(1U);
                text[0] = 'R';
                expect(text);
            }
        }
    }

    /* A press that had its LONG has no CLICK. */
    finger(key, false);
    run(SEEN_MS);
    text[0] = 'C';
    expect((LONG_MS == 0U) ? text : "");
    TEST_ASSERT_FALSE(keypad_is_pressed(key));

    /* The next press starts afresh. */
    finger(key, true);
    run(SEEN_MS);
    finger(key, false);
    run(SEEN_MS);
    TEST_ASSERT_EQUAL_UINT32(6U, strlen(seen));
    TEST_ASSERT_EQUAL_CHAR('P', seen[0]);
    TEST_ASSERT_EQUAL_CHAR('C', seen[3]);
}

static void test_a_read_waits_for_a_key(void)
{
    uint32_t round;

    /* With an RTOS, where a pause sleeps, and without one. */
    for (round = 0U; round < 2U; round++)
    {
        uint64_t from = now;

        rtos = (round == 0U);
        finger_in(300U, keys[0], true);
        finger_in(400U, keys[0], false);
        expect_read(5000U, KEYPAD_EVENT_PRESS, keys[0]);
        TEST_ASSERT_UINT32_WITHIN(1U, 300U + KEYPAD_DEBOUNCE_MS + BEEP_MS, ms_since(from));
        expect_read(5000U, KEYPAD_EVENT_CLICK, keys[0]);
        TEST_ASSERT_UINT32_WITHIN(1U, 400U + KEYPAD_DEBOUNCE_MS, ms_since(from));
    }
}

static void test_one_read_has_time_for_the_debounce(void)
{
    /* A program that asks now and then: whatever is held at that moment is told. */
    finger(keys[0], true);
    run_busy(3000U);
    expect_read(KEYPAD_DEBOUNCE_MS + 2U, KEYPAD_EVENT_PRESS, keys[0]);
    finger(keys[0], false);
    run_busy(3000U);
    expect_read(KEYPAD_DEBOUNCE_MS + 2U, KEYPAD_EVENT_CLICK, keys[0]);

    /* And what came and went in between is not. */
    finger(keys[strlen(keys) - 1U], true);
    run_busy(300U);
    finger(keys[strlen(keys) - 1U], false);
    run_busy(300U);
    expect_read(200U, KEYPAD_EVENT_NONE, '?');
}

static void test_a_read_with_no_time_scans_once(void)
{
    uint64_t from = now;

    /* Also where a turn of the loop is slow, and SysTick tells the time. */
    look_clocks = 12U;
    expect_read(0U, KEYPAD_EVENT_NONE, '?');
    TEST_ASSERT_EQUAL_UINT32(COLS, pulls);
    TEST_ASSERT_EQUAL_UINT32(0U, pauses);

    /* 7 us or so for each column. */
    TEST_ASSERT_TRUE((now - from) < (COLS * 10U * (SystemCoreClock / 1000000U)));
}

/* Four keys, one every 200 ms, each held for 60. */
static void type_four(char *typed)
{
    uint32_t i;

    for (i = 0U; i < 4U; i++)
    {
        typed[i] = keys[(i * 2U) % strlen(keys)];
        finger_in(100U + (i * 200U), typed[i], true);
        finger_in(160U + (i * 200U), typed[i], false);
    }

    typed[4] = '\0';
}

static void test_so_many_keys_are_taken(void)
{
    char     typed[5];
    char     text[6] = "#####";
    uint64_t from    = now;

    /* The time is for each key: all four take longer. */
    type_four(typed);
    TEST_ASSERT_EQUAL(KEYPAD_ERR_NONE, keypad_reads(text, 4U, NULL, 250U));
    TEST_ASSERT_EQUAL_STRING(typed, text);
    TEST_ASSERT_EQUAL_CHAR_MESSAGE('\0', text[5], "more than count + 1 was written");
    TEST_ASSERT_UINT32_WITHIN(1U, 700U + KEYPAD_DEBOUNCE_MS + BEEP_MS, ms_since(from));

    /* The end of the last press is still to come, and no more than that. */
    run(300U);
    TEST_ASSERT_EQUAL_UINT32(3U, strlen(seen));
    TEST_ASSERT_EQUAL_CHAR('C', seen[0]);

    /* Fewer than were typed: the others are for the next read. */
    type_four(typed);
    TEST_ASSERT_EQUAL(KEYPAD_ERR_NONE, keypad_reads(text, 2U, NULL, 250U));
    TEST_ASSERT_EQUAL(KEYPAD_ERR_NONE, keypad_reads(&text[2], 2U, NULL, HAL_MAX_DELAY));
    TEST_ASSERT_EQUAL_STRING(typed, text);
}

static void test_fewer_keys_when_nobody_types(void)
{
    char     typed[5];
    char     text[9];
    uint64_t from = now;

    /* None at all. */
    TEST_ASSERT_EQUAL(KEYPAD_ERR_TIMEOUT, keypad_reads(text, 8U, NULL, 500U));
    TEST_ASSERT_EQUAL_STRING("", text);
    TEST_ASSERT_UINT32_WITHIN(1U, 500U, ms_since(from));

    /* Four of eight, and then the time runs from the last of them. */
    from = now;
    type_four(typed);
    TEST_ASSERT_EQUAL(KEYPAD_ERR_TIMEOUT, keypad_reads(text, 8U, NULL, 500U));
    TEST_ASSERT_EQUAL_STRING(typed, text);
    TEST_ASSERT_UINT32_WITHIN(2U, 700U + KEYPAD_DEBOUNCE_MS + BEEP_MS + 500U, ms_since(from));

    /* A key that is held for ever is one key, and does not hold the program. */
    from = now;
    finger(keys[0], true);
    TEST_ASSERT_EQUAL(KEYPAD_ERR_TIMEOUT, keypad_reads(text, 8U, NULL, 3000U));
    TEST_ASSERT_EQUAL_CHAR(keys[0], text[0]);
    TEST_ASSERT_EQUAL_CHAR('\0', text[1]);
    TEST_ASSERT_UINT32_WITHIN(2U, KEYPAD_DEBOUNCE_MS + BEEP_MS + 3000U, ms_since(from));

    /* No key asked for, no wait. */
    from = now;
    TEST_ASSERT_EQUAL(KEYPAD_ERR_NONE, keypad_reads(text, 0U, NULL, HAL_MAX_DELAY));
    TEST_ASSERT_EQUAL_STRING("", text);
    TEST_ASSERT_EQUAL_UINT32(0U, ms_since(from));
}

static void test_an_end_key(void)
{
    char     last    = keys[strlen(keys) - 1U];
    char     end[]   = { last, '\0' };
    char     both[]  = { last, keys[1], '\0' };
    char     typed[] = { keys[0], keys[1], keys[0], '\0' };
    char     text[6];
    uint32_t i;
    uint64_t from    = now;

    /* Three keys and the end key, which is taken and not kept. */
    for (i = 0U; i < 4U; i++)
    {
        finger_in(100U + (i * 200U), (i < 3U) ? typed[i] : last, true);
        finger_in(160U + (i * 200U), (i < 3U) ? typed[i] : last, false);
    }

    memset(text, '#', sizeof(text));
    TEST_ASSERT_EQUAL(KEYPAD_ERR_NONE, keypad_reads(text, 5U, end, 250U));
    TEST_ASSERT_EQUAL_STRING(typed, text);
    TEST_ASSERT_EQUAL_CHAR_MESSAGE('#', text[4], "more than the keys was written");
    TEST_ASSERT_UINT32_WITHIN(1U, 700U + KEYPAD_DEBOUNCE_MS + BEEP_MS, ms_since(from));
    run(200U);
    seen[0] = '\0';

    /* The end key alone. */
    finger_in(100U, last, true);
    finger_in(160U, last, false);
    TEST_ASSERT_EQUAL(KEYPAD_ERR_NONE, keypad_reads(text, 5U, end, 250U));
    TEST_ASSERT_EQUAL_STRING("", text);

    /* Any of two. */
    finger_in(100U, keys[0], true);
    finger_in(160U, keys[0], false);
    finger_in(300U, keys[1], true);
    finger_in(360U, keys[1], false);
    TEST_ASSERT_EQUAL(KEYPAD_ERR_NONE, keypad_reads(text, 5U, both, 250U));
    TEST_ASSERT_EQUAL_UINT32(1U, strlen(text));
    TEST_ASSERT_EQUAL_CHAR(keys[0], text[0]);

    /* Without it, the time ends it, and that is told. The keys are there all the same. */
    finger_in(100U, keys[0], true);
    finger_in(160U, keys[0], false);
    TEST_ASSERT_EQUAL(KEYPAD_ERR_TIMEOUT, keypad_reads(text, 5U, end, 250U));
    TEST_ASSERT_EQUAL_UINT32(1U, strlen(text));
    TEST_ASSERT_EQUAL_CHAR(keys[0], text[0]);

    /* All of them are enough, with no end key. */
    finger_in(100U, keys[0], true);
    finger_in(160U, keys[0], false);
    TEST_ASSERT_EQUAL(KEYPAD_ERR_NONE, keypad_reads(text, 1U, end, 250U));
    TEST_ASSERT_EQUAL_CHAR(keys[0], text[0]);
}

#if (KEYPAD_BEEP_MS != 0U)
static void test_a_read_that_waits_ends_its_beep(void)
{
    uint32_t round;

    for (round = 0U; round < 4U; round++)
    {
        /* With an RTOS and without one, and once with the tick running over its top. */
        rtos      = ((round % 2U) == 0U);
        tick_from = (round < 2U) ? 0U : ((uint64_t)UINT32_MAX - (now / ms(1U)) - 15U);
        finger('U', true);
        expect_read(100U, KEYPAD_EVENT_PRESS, 'U');
        TEST_ASSERT_EQUAL_UINT32(round + 1U, beeps);
        TEST_ASSERT_EQUAL_UINT32(round + 1U, beep_ends);
        TEST_ASSERT_UINT32_WITHIN(1U, BEEP_MS, beep_ms);

        /* None for a key let go of. */
        finger('U', false);
        expect_read(100U, KEYPAD_EVENT_CLICK, 'U');
        TEST_ASSERT_EQUAL_UINT32(round + 1U, beeps);
    }
}

static void test_a_read_with_no_time_does_not_wait_for_the_beep(void)
{
    uint32_t i;

    finger('P', true);
    run(SEEN_MS);
    expect("PP ");
    TEST_ASSERT_TRUE(beep_on);
    TEST_ASSERT_EQUAL_UINT32(0U, pauses);

    /* The next calls end it, once. */
    for (i = 0U; beep_on; i++)
    {
        TEST_ASSERT_TRUE(i < BEEP_MS);
        run(1U);
    }

    TEST_ASSERT_UINT32_WITHIN(1U, BEEP_MS, beep_ms);

    /* None for a LONG and a REPEAT either. */
    run(LONG_MS + (5U * REPEAT_MS));
    TEST_ASSERT_EQUAL_UINT32(1U, beeps);
    TEST_ASSERT_EQUAL_UINT32(1U, beep_ends);

    /* A loop that comes back late ends it late. */
    finger('P', false);
    run(SEEN_MS);
    finger('P', true);
    run(SEEN_MS);
    run_busy(300U);
    TEST_ASSERT_TRUE(beep_on);
    take();
    TEST_ASSERT_FALSE(beep_on);
}

static void test_a_second_key_beeps_from_its_own_press(void)
{
    finger('U', true);
    run(SEEN_MS);
    run(BEEP_MS / 2U);
    finger('D', true);
    run(SEEN_MS);
    TEST_ASSERT_EQUAL_UINT32(2U, beeps);
    run(BEEP_MS - 3U);
    TEST_ASSERT_TRUE(beep_on);
    run(4U);
    TEST_ASSERT_FALSE(beep_on);
    TEST_ASSERT_EQUAL_UINT32(1U, beep_ends);
}

static void test_so_many_keys_are_so_many_beeps(void)
{
    char typed[5];
    char text[5];

    type_four(typed);
    TEST_ASSERT_EQUAL(KEYPAD_ERR_NONE, keypad_reads(text, 4U, NULL, 250U));
    TEST_ASSERT_EQUAL_UINT32(4U, beeps);
    TEST_ASSERT_EQUAL_UINT32(4U, beep_ends);
    TEST_ASSERT_FALSE(beep_on);
}
#endif

#ifndef TEST_SHAPE
/*
 * ****************************************************************************************************
 * Tests of the keypad as it ships, 4x4
 * ****************************************************************************************************
*/

static void test_a_read_ends_with_its_time(void)
{
    static const uint32_t times[] = { 1U, 2U, 19U, 20U, 500U, 60000U };
    uint32_t              i;

    for (i = 0U; i < (2U * (sizeof(times) / sizeof(times[0]))); i++)
    {
        uint32_t time = times[i / 2U];
        uint64_t from;

        /* Bare metal, a minute of scans is a long test. The tick runs over its top. */
        rtos      = ((i % 2U) == 0U) || (time > 1000U);
        tick_from = (uint64_t)UINT32_MAX - (now / ms(1U)) - (time / 2U);
        from = now;
        expect_read(time, KEYPAD_EVENT_NONE, '?');
        TEST_ASSERT_UINT32_WITHIN(1U, time, ms_since(from));
    }
}

static void test_a_read_may_wait_for_ever(void)
{
    uint64_t from = now;

    /* Two minutes, with the tick running over its top in the middle. */
    tick_from = UINT32_MAX - 61000U;
    finger_in(120000U, 'B', true);
    expect_read(HAL_MAX_DELAY, KEYPAD_EVENT_PRESS, 'B');
    TEST_ASSERT_UINT32_WITHIN(1U, 120000U + KEYPAD_DEBOUNCE_MS, ms_since(from));

    /* And past the 49 days the tick can count. */
    jump_in    = pauses + 5U;
    jump_ticks = UINT32_MAX - 10U;
    finger_in(100U, 'B', false);
    expect_read(HAL_MAX_DELAY, KEYPAD_EVENT_CLICK, 'B');
}

static void test_a_waiting_read_sleeps(void)
{
    /* Once a tick, so other threads have nearly all of the time. */
    expect_read(1000U, KEYPAD_EVENT_NONE, '?');
    TEST_ASSERT_UINT32_WITHIN(1U, 1000U, pauses);
    TEST_ASSERT_UINT32_WITHIN(COLS, 1001U * COLS, pulls);
}

static void test_a_press_goes_on_in_the_next_read(void)
{
    uint64_t from = now;
    uint32_t calls;
    char     key;

    /* Every read ends in the middle of the debounce. */
    finger('7', true);

    for (calls = 1U; read(&key, 3U) == KEYPAD_EVENT_NONE; calls++)
    {
        TEST_ASSERT_TRUE(calls < 20U);
    }

    TEST_ASSERT_EQUAL_CHAR('7', key);
    TEST_ASSERT_TRUE(calls > 4U);
    TEST_ASSERT_UINT32_WITHIN(1U, KEYPAD_DEBOUNCE_MS, ms_since(from));
}

static void test_a_press_comes_right_after_the_debounce(void)
{
    uint32_t i;

    for (i = 0U; i < 3U; i++)
    {
        run(5U + i);
        finger('5', true);
        run(KEYPAD_DEBOUNCE_MS);
        expect("");
        run(1U);
        expect("P5 ");
        finger('5', false);
        run(KEYPAD_DEBOUNCE_MS);
        expect("");
        run(1U);
        expect("C5 ");
    }
}

static void test_bounce_and_short_noise_are_left_out(void)
{
    uint32_t i;

    /* Bounces for longer than the debounce: nothing while it goes on. */
    for (i = 0U; i < 20U; i++)
    {
        finger('8', true);
        run(3U);
        finger('8', false);
        run(3U);
    }

    expect("");

    /* Short of the debounce by one ms. */
    finger('8', true);
    run(KEYPAD_DEBOUNCE_MS);
    finger('8', false);
    run(200U);
    expect("");
}

static void test_other_threads_do_not_shorten_the_debounce(void)
{
    uint32_t events = 0U;
    uint32_t i;

    /* Another thread may run after any call the library makes, for up to 30 ms. A
       PRESS or a CLICK needs two looks at the key a debounce apart, and none in
       between that read it otherwise. */
    steal_one_in = 60U;
    steal_ms     = 30U;
    rtos         = true;

    for (i = 0U; i < 4000U; i++)
    {
        char           key;
        keypad_event_t event;

        dice = (dice * 1103515245U) + 12345U;
        finger('1', ((dice >> 16) & 1U) != 0U);
        event = read(&key, (dice >> 20) % 40U);

        if ((event == KEYPAD_EVENT_PRESS) || (event == KEYPAD_EVENT_CLICK))
        {
            events++;
            TEST_ASSERT_EQUAL(event == KEYPAD_EVENT_PRESS, look_closed);
            TEST_ASSERT_TRUE((look_last - look_first) >= ms(KEYPAD_DEBOUNCE_MS - 1U));
        }
    }

    TEST_ASSERT_TRUE(events > 100U);
}

static void test_a_slow_cable(void)
{
    static const char order[] = "159D2A#";
    uint32_t          i;
    char              key;

    /* The rows need most of a ms to go up. Still low, they would read as keys of the
       next column. */
    rise_ns = 900000U;

    for (i = 0U; i < (sizeof(order) - 1U); i++)
    {
        char events[7] = { 'P', order[i], ' ', 'C', order[i], ' ', '\0' };

        finger(order[i], true);
        run(2U * SEEN_MS);
        finger(order[i], false);
        run(2U * SEEN_MS);
        expect(events);
    }

    /* A scan that begins right before a tick has no less time. */
    finger('1', true);

    for (i = 0U; i < 60U; i++)
    {
        clocks_pass((2U * ms(1U)) - (now % ms(1U)) - (i * 1000U));

        if (read(&key, 0U) != KEYPAD_EVENT_NONE)
        {
            TEST_ASSERT_EQUAL_CHAR('1', key);
        }

        TEST_ASSERT_FALSE(keypad_is_pressed('2'));
    }

    TEST_ASSERT_TRUE(keypad_is_pressed('1'));
}

static void test_a_shorted_row_does_not_stop_the_program(void)
{
    uint64_t from = now;

    shorted = 2U;
    keypad_changes(now);
    expect_read(0U, KEYPAD_EVENT_NONE, '?');
    TEST_ASSERT_TRUE(ms_since(from) <= (2U * COLS));

    /* It reads as all of its keys, and the time for a read holds as well. */
    from = now;
    expect_read(500U, KEYPAD_EVENT_PRESS, '4');
    TEST_ASSERT_TRUE(ms_since(from) <= (KEYPAD_DEBOUNCE_MS + (4U * COLS)));
}

static void test_every_clock(void)
{
    static const uint32_t clocks[]   = { 1000000U, 8000000U, 72000000U, 170000000U, 550000000U };
    static const uint32_t dividers[] = { 1U, 8U, 0U };
    uint32_t              i;

    /* The rows have their time to go down with each, also where SysTick counts slower
       or not at all. */
    for (i = 0U; i < 15U; i++)
    {
        uint64_t from;

        set_clock(clocks[i / 3U]);
        systick_divider = dividers[i % 3U];
        memset(wires, 0, sizeof(wires));
        keypad_init();
        finger('6', true);
        run(2U * SEEN_MS);
        finger('6', false);
        run(2U * SEEN_MS);
        expect("P6 C6 ");

        /* And a scan is short with each, up to a fifth of a ms at 1 MHz. */
        from = now;
        expect_read(0U, KEYPAD_EVENT_NONE, '?');
        TEST_ASSERT_TRUE((now - from) < ((ms(1U) / 20U) + 700U));
    }
}

static void test_no_long_while_the_key_goes_up(void)
{
    finger('1', true);
    run(SEEN_MS);
    expect("P1 ");

    /* Let go shortly before the LONG is due, which then falls in the debounce. */
    run((LONG_MS - SEEN_MS) - 5U);
    finger('1', false);
    run(SEEN_MS + 5U);
    expect("C1 ");
}

static void test_a_busy_loop_gets_one_repeat(void)
{
    finger('6', true);
    run(LONG_MS + SEEN_MS);
    expect("P6 L6 ");
    run_busy(10U * REPEAT_MS);
    take();
    expect("R6 ");

    /* And the next one after the whole time again. */
    run(REPEAT_MS - 1U);
    expect("");
    run(1U);
    expect("R6 ");
}

static void test_long_is_for_a_key_that_is_held(void)
{
    /* Let go before a loop that was busy came back: a CLICK, however long it was. */
    finger('3', true);
    run(SEEN_MS);
    run_busy(2U * LONG_MS);
    finger('3', false);
    run_busy(100U);
    run(SEEN_MS);
    expect("P3 C3 ");

    /* Still held: a LONG, at once. */
    finger('3', true);
    run(SEEN_MS);
    run_busy(2U * LONG_MS);
    run(1U);
    expect("P3 L3 ");
}

static void test_two_keys_held_together(void)
{
    /* In one row, in one column, and in neither. */
    static const char pairs[3][3] = { "46", "28", "19" };
    uint32_t          i;

    for (i = 0U; i < 3U; i++)
    {
        char first      = pairs[i][0];
        char second     = pairs[i][1];
        char events[13] = { 'P', first, ' ', 'P', second, ' ',
                            'C', first, ' ', 'C', second, ' ', '\0' };

        finger(first, true);
        run(SEEN_MS);
        finger(second, true);
        run(SEEN_MS);
        TEST_ASSERT_TRUE(keypad_is_pressed(first));
        TEST_ASSERT_TRUE(keypad_is_pressed(second));
        finger(first, false);
        run(SEEN_MS);
        TEST_ASSERT_FALSE(keypad_is_pressed(first));
        TEST_ASSERT_TRUE(keypad_is_pressed(second));
        finger(second, false);
        run(SEEN_MS);
        expect(events);
    }
}

static void test_two_keys_at_once(void)
{
    /* In one column, and in two. One event for each call, and none is lost. */
    finger('1', true);
    finger('7', true);
    run(SEEN_MS);
    expect("P1 P7 ");
    finger('1', false);
    finger('7', false);
    run(SEEN_MS);
    expect("C1 C7 ");
    finger('4', true);
    finger('6', true);
    run_busy(300U);
    run(SEEN_MS);
    expect("P4 P6 ");
}

static void test_two_keys_one_after_the_other(void)
{
    /* The debounce is one for the whole keypad, so 1 waits until 6 is still too. */
    finger('1', true);
    run(5U);
    finger('6', true);
    run(KEYPAD_DEBOUNCE_MS);
    expect("");
    run(1U);
    expect("P1 P6 ");
}

static void test_long_is_for_the_key_pressed_last(void)
{
    finger('1', true);
    run(100U);
    finger('9', true);
    run(LONG_MS + 60U);
    expect("P1 P9 L9 ");

    /* 9 goes, and 1 stays held: no LONG for it, and its CLICK at the end. */
    finger('9', false);
    run(2U * LONG_MS);
    expect("");
    finger('1', false);
    run(SEEN_MS);
    expect("C1 ");
}

static void test_a_long_is_remembered_while_another_key_is_pressed(void)
{
    finger('1', true);
    run(LONG_MS + SEEN_MS);
    expect("P1 L1 ");
    finger('9', true);
    run(SEEN_MS);
    finger('1', false);
    run(SEEN_MS);
    finger('9', false);
    run(SEEN_MS);
    expect("P9 C9 ");

    /* The same with the other key in its column, and with a LONG for each. */
    finger('1', true);
    run(LONG_MS + SEEN_MS);
    finger('7', true);
    run(LONG_MS + SEEN_MS);
    expect("P1 L1 P7 L7 ");
    finger('1', false);
    run(SEEN_MS);
    finger('7', false);
    run(SEEN_MS);
    expect("");

    /* Both let go at once, one after its LONG and one before. */
    finger('1', true);
    run(LONG_MS + SEEN_MS);
    finger('7', true);
    run(SEEN_MS);
    expect("P1 L1 P7 ");
    finger('1', false);
    finger('7', false);
    run(SEEN_MS);
    expect("C7 ");
}

static void test_a_ghost_is_never_a_key(void)
{
    /* 1, 3 and 7 make 9 read pressed, in every order and from every corner. So do
       others, with the columns at the edges. */
    static const char rectangles[2][5] = { "1397", "2AD0" };
    uint32_t          round;

    for (round = 0U; round < (8U * 3U * 2U); round++)
    {
        const char *corners = rectangles[(round / 4U) % 2U];
        uint32_t   ghost    = round % 4U;
        uint32_t   order    = (round / 8U) % 3U;
        bool       busy     = (round >= 24U);
        char       real[3];
        char       click[4] = { 'C', 0, ' ', '\0' };
        char       press[4] = { 'P', 0, ' ', '\0' };
        uint32_t   i;

        for (i = 0U; i < 3U; i++)
        {
            real[i] = corners[(ghost + 1U + ((order + i) % 3U)) % 4U];
        }

        click[1] = real[0];
        press[1] = real[2];

        finger(real[0], true);
        finger(real[1], true);
        run(SEEN_MS);
        seen[0] = '\0';
        finger(real[2], true);

        if (busy)
        {
            /* The loop comes by only now and then. */
            run_busy(200U);
            take();
            run_busy(200U);
            take();
        }
        else
        {
            run(3U * SEEN_MS);
        }

        /* Which of the two new ones is real cannot be known: neither comes. */
        expect("");
        TEST_ASSERT_FALSE(keypad_is_pressed(corners[ghost]));

        /* One finger up, and the third key comes at last. The ghost never does. */
        finger(real[0], false);
        run(2U * SEEN_MS);
        TEST_ASSERT_TRUE(keypad_is_pressed(real[1]));
        TEST_ASSERT_TRUE(keypad_is_pressed(real[2]));
        TEST_ASSERT_FALSE(keypad_is_pressed(real[0]));
        TEST_ASSERT_FALSE(keypad_is_pressed(corners[ghost]));

        /* Both in one scan, so either may be first. */
        TEST_ASSERT_EQUAL_UINT32(6U, strlen(seen));
        TEST_ASSERT_NOT_NULL(strstr(seen, click));
        TEST_ASSERT_NOT_NULL(strstr(seen, press));

        finger(real[1], false);
        finger(real[2], false);
        run(SEEN_MS);
        seen[0] = '\0';
    }
}

static void test_a_ghost_that_flickers_is_never_a_key(void)
{
    uint32_t i;

    /* 1, 3 and 7 held, and then 1 is let go of and bounces, at every point of a
       scan. 9 reads pressed as long as 1 does, and is no key at any time. */
    for (i = 0U; i < 400U; i++)
    {
        uint32_t bounce;

        finger('1', true);
        finger('3', true);
        finger('7', true);
        run(2U * SEEN_MS);

        for (bounce = 0U; bounce < 9U; bounce++)
        {
            clocks_pass(((uint64_t)i * 77U) + (bounce * 1013U));
            finger('1', (bounce % 2U) != 0U);
            take();
        }

        run(2U * SEEN_MS);
        TEST_ASSERT_FALSE(keypad_is_pressed('9'));
        TEST_ASSERT_NULL(strchr(seen, '9'));
        finger('3', false);
        finger('7', false);
        run(2U * SEEN_MS);
        TEST_ASSERT_NULL(strchr(seen, '9'));
        seen[0] = '\0';
    }
}

static void test_a_key_let_go_of_beside_a_ghost_counts(void)
{
    finger('1', true);
    finger('4', true);
    finger('7', true);
    run(SEEN_MS);
    expect("P1 P4 P7 ");
    finger('3', true);
    run(SEEN_MS);
    expect("");

    /* 1, 7 and 3 still make 9 a ghost, and 4 is up all the same. */
    finger('4', false);
    run(SEEN_MS);
    expect("C4 ");
}

static void test_all_three_corners_at_once(void)
{
    /* Nothing is held before, so nothing at all is certain. */
    finger('1', true);
    finger('2', true);
    finger('4', true);
    run(4U * SEEN_MS);
    expect("");
    finger('2', false);
    run(SEEN_MS);
    expect("P1 P4 ");
}

static void test_with_diodes_three_corners_are_three_keys(void)
{
    diodes = true;
    finger('1', true);
    finger('3', true);
    finger('7', true);
    run(SEEN_MS);
    TEST_ASSERT_TRUE(keypad_is_pressed('1'));
    TEST_ASSERT_TRUE(keypad_is_pressed('3'));
    TEST_ASSERT_TRUE(keypad_is_pressed('7'));
    TEST_ASSERT_FALSE(keypad_is_pressed('9'));
}

static void test_the_tick_may_wrap(void)
{
    uint32_t before;

    /* At every point of a press. */
    for (before = 0U; before < (LONG_MS + REPEAT_MS + SEEN_MS); before += 7U)
    {
        now       = ms(1000U);
        tick_from = (uint64_t)(UINT32_MAX - before) - 1000U;
        memset(wires, 0, sizeof(wires));
        keypad_init();
        finger('2', true);
        run(KEYPAD_DEBOUNCE_MS);
        expect("");
        run(1U);
        expect("P2 ");
        run((LONG_MS - KEYPAD_DEBOUNCE_MS) - 1U);
        expect("");
        run(1U);
        expect("L2 ");
        run(REPEAT_MS);
        expect("R2 ");
        finger('2', false);
        run(SEEN_MS);
        expect("");
    }
}

static void test_a_key_held_at_init_is_a_press(void)
{
    finger('*', true);
    keypad_init();
    run(LONG_MS + SEEN_MS);
    expect("P* L* ");

    /* And an init forgets the keys from before. */
    keypad_init();
    TEST_ASSERT_FALSE(keypad_is_pressed('*'));
    run(KEYPAD_DEBOUNCE_MS);
    expect("");
    run(1U);
    expect("P* ");
}

static void test_every_column_is_let_go_of_at_init(void)
{
    uint32_t i;

    /* A column that CubeMX left low would hold its keys' rows down in every scan. */
    for (i = 0U; i < COLS; i++)
    {
        low = (uint8_t)(1U << i);
        keypad_init();
        TEST_ASSERT_EQUAL_HEX8(0U, low);
    }

    TEST_ASSERT_EQUAL_UINT32(0U, pulls);
}
#endif

static void test_nothing_is_pressed_before_an_init(void)
{
    /* The first test, before setUp() has ever set the keypad up. */
    TEST_ASSERT_FALSE(keypad_is_pressed(keys[0]));
}

static void test_a_null_pointer_stops_at_assert_param(void)
{
    assert_armed = true;

    if (setjmp(assert_jump) == 0)
    {
        (void)keypad_read(NULL, 0U);
        TEST_FAIL_MESSAGE("assert_param let a NULL through");
    }

    if (setjmp(assert_jump) == 0)
    {
        (void)keypad_reads(NULL, 1U, NULL, 0U);
        TEST_FAIL_MESSAGE("assert_param let a NULL through");
    }

    assert_armed = false;
    TEST_ASSERT_EQUAL_UINT32(0U, pulls);
}

int main(void)
{
    UNITY_BEGIN();

    test_nothing_is_pressed_before_an_init();

    RUN_TEST(test_every_key_has_its_character);
    RUN_TEST(test_long_and_repeat);
    RUN_TEST(test_a_read_waits_for_a_key);
    RUN_TEST(test_one_read_has_time_for_the_debounce);
    RUN_TEST(test_a_read_with_no_time_scans_once);
    RUN_TEST(test_so_many_keys_are_taken);
    RUN_TEST(test_fewer_keys_when_nobody_types);
    RUN_TEST(test_an_end_key);
#if (KEYPAD_BEEP_MS != 0U)
    RUN_TEST(test_a_read_that_waits_ends_its_beep);
    RUN_TEST(test_a_read_with_no_time_does_not_wait_for_the_beep);
    RUN_TEST(test_a_second_key_beeps_from_its_own_press);
    RUN_TEST(test_so_many_keys_are_so_many_beeps);
#endif
#ifndef TEST_SHAPE
    RUN_TEST(test_a_read_ends_with_its_time);
    RUN_TEST(test_a_read_may_wait_for_ever);
    RUN_TEST(test_a_waiting_read_sleeps);
    RUN_TEST(test_a_press_goes_on_in_the_next_read);
    RUN_TEST(test_a_press_comes_right_after_the_debounce);
    RUN_TEST(test_bounce_and_short_noise_are_left_out);
    RUN_TEST(test_other_threads_do_not_shorten_the_debounce);
    RUN_TEST(test_a_slow_cable);
    RUN_TEST(test_a_shorted_row_does_not_stop_the_program);
    RUN_TEST(test_every_clock);
    RUN_TEST(test_no_long_while_the_key_goes_up);
    RUN_TEST(test_a_busy_loop_gets_one_repeat);
    RUN_TEST(test_long_is_for_a_key_that_is_held);
    RUN_TEST(test_two_keys_held_together);
    RUN_TEST(test_two_keys_at_once);
    RUN_TEST(test_two_keys_one_after_the_other);
    RUN_TEST(test_long_is_for_the_key_pressed_last);
    RUN_TEST(test_a_long_is_remembered_while_another_key_is_pressed);
    RUN_TEST(test_a_ghost_is_never_a_key);
    RUN_TEST(test_a_ghost_that_flickers_is_never_a_key);
    RUN_TEST(test_a_key_let_go_of_beside_a_ghost_counts);
    RUN_TEST(test_all_three_corners_at_once);
    RUN_TEST(test_with_diodes_three_corners_are_three_keys);
    RUN_TEST(test_the_tick_may_wrap);
    RUN_TEST(test_a_key_held_at_init_is_a_press);
    RUN_TEST(test_every_column_is_let_go_of_at_init);
#endif
    RUN_TEST(test_a_null_pointer_stops_at_assert_param);

    return UNITY_END();
}
