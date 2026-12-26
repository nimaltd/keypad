/**
 * @file        keypad.c
 * @brief       Matrix keypads on GPIO pins, on the STM32 HAL, with several keys held and long press.
 *
 * @author      Nima Askari (NimaLTD)
 * @website     https://nimaltd.com
 * @email       nima.askari@gmail.com
 * @github      https://www.github.com/nimaltd
 * @linkedin    https://www.linkedin.com/in/nimaltd
 * @youtube     https://www.youtube.com/@nimaltd
 * @instagram   https://instagram.com/github.nimaltd
 *
 * @copyright   (c) 2026 Nima Askari (NimaLTD)
 *              SPDX-License-Identifier: Apache-2.0
 *              See LICENSE.md in the project root for the full license text.
 */

/*
 * ****************************************************************************************************
 * Includes
 * ****************************************************************************************************
*/

#include "keypad.h"

#include <stddef.h>
#include <string.h>

#include "osal.h"

/*
 * ****************************************************************************************************
 * Macros
 * ****************************************************************************************************
*/

/* From a column that is pulled low until its rows are read. The pull goes through
   the key, and the contact of a membrane may have some k ohms. */
#define KEYPAD_FALL_US          5U

/* The longest a row may take to go up again, in ms. It takes some us, and only one
   with no pull up or a short never does. */
#define KEYPAD_RISE_MS          1U

/* A turn of keypad_wait_us() takes this many clocks at the least, on every core. */
#define KEYPAD_TURN_CLOCKS      4U

#define KEYPAD_ROW_COUNT        (sizeof(keypad_rows) / sizeof(keypad_rows[0]))
#define KEYPAD_COL_COUNT        (sizeof(keypad_cols) / sizeof(keypad_cols[0]))

/*
 * ****************************************************************************************************
 * Types
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief A pin of a row or a column.
 */
typedef struct
{
    GPIO_TypeDef *port; /**< Its port.                                                       */
    uint16_t     pin;   /**< Its pin, a GPIO_PIN_ value.                                     */

} keypad_pin_t;

/*
 * ****************************************************************************************************
 * Constants
 * ****************************************************************************************************
*/

static const keypad_pin_t keypad_rows[] = { KEYPAD_ROWS };
static const keypad_pin_t keypad_cols[] = { KEYPAD_COLS };
static const char         keypad_keys[] = KEYPAD_KEYS;

/* The rows of a column are the bits of a byte. The tests go up to 8 columns too. */
_Static_assert(KEYPAD_ROW_COUNT <= 8U, "KEYPAD_ROWS has more than 8 rows");
_Static_assert(KEYPAD_COL_COUNT <= 8U, "KEYPAD_COLS has more than 8 columns");
_Static_assert((sizeof(keypad_keys) - 1U) == (KEYPAD_ROW_COUNT * KEYPAD_COL_COUNT),
               "KEYPAD_KEYS needs one character for each key: rows x columns");

/*
 * ****************************************************************************************************
 * Global variables
 * ****************************************************************************************************
*/

/* What the last scan read, a bit for each row that was low, and when that last
   changed for any key. */
static uint8_t  keypad_level[KEYPAD_COL_COUNT];
static uint32_t keypad_changed_at;

/* The keys that are down, as the events told, and those that had their LONG. */
static uint8_t  keypad_down[KEYPAD_COL_COUNT];
static uint8_t  keypad_held[KEYPAD_COL_COUNT];

/* The key pressed last, and when its press began, or its last LONG or REPEAT. */
static uint8_t  keypad_last_col;
static uint8_t  keypad_last_row;
static uint32_t keypad_last_at;

#if (KEYPAD_BEEP_MS != 0U)
/* Whether the buzzer is on, and since when. */
static bool     keypad_beeping;
static uint32_t keypad_beep_at;
#endif

/*
 * ****************************************************************************************************
 * Private function prototypes
 * ****************************************************************************************************
*/

static keypad_event_t keypad_wait(char *key, uint32_t start, uint32_t timeout_ms);
static bool           keypad_scan(void);
static uint8_t        keypad_low_rows(void);
static keypad_event_t keypad_change(char *key);
static bool           keypad_is_ghost(uint8_t col);
static keypad_event_t keypad_toggle(uint8_t col, uint8_t row);
static keypad_event_t keypad_hold(uint32_t now, char *key);
#if (KEYPAD_BEEP_MS != 0U)
static void           keypad_beep(bool press);
#endif
static void           keypad_wait_us(uint32_t us);

/*
 * ****************************************************************************************************
 * Public function implementations
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief Start with the pins and keys of keypad_config.h.
 *
 * CubeMX makes each row an input with a pull up, and each column an open drain
 * output, output level High.
 */
void keypad_init(void)
{
    uint8_t col;

    for (col = 0U; col < KEYPAD_COL_COUNT; col++)
    {
        HAL_GPIO_WritePin(keypad_cols[col].port, keypad_cols[col].pin, GPIO_PIN_SET);

        keypad_level[col] = 0U;
        keypad_down[col]  = 0U;
    }
}

/*****************************************************************************************************/
/**
 * @brief Scan the keypad for up to timeout_ms, and return the first event. Not from an interrupt.
 *
 * @param[out] key         The key, from KEYPAD_KEYS. Left alone when there is no event.
 * @param[in]  timeout_ms  How long to wait. 0 scans once, and HAL_MAX_DELAY waits for ever.
 * @return The event, or KEYPAD_EVENT_NONE when the time was over first.
 */
keypad_event_t keypad_read(char *key, uint32_t timeout_ms)
{
    assert_param(key != NULL);

    return keypad_wait(key, HAL_GetTick(), timeout_ms);
}

/*****************************************************************************************************/
/**
 * @brief Take count key presses as a string, or fewer up to an end key. Not from an interrupt.
 *
 * @param[out] keys        The keys in their order, and a '\0' after the last. Room for count + 1.
 * @param[in]  count       How many keys to take.
 * @param[in]  end         The key that ends it before that, "#" for example, and is not kept.
 *                         Any of them when there are more, and NULL for none.
 * @param[in]  timeout_ms  How long to wait for each key. HAL_MAX_DELAY waits for ever.
 * @return KEYPAD_ERR_NONE with count keys or an end key, or KEYPAD_ERR_TIMEOUT. The keys that
 *         came before that are there all the same.
 */
keypad_err_t keypad_reads(char *keys, uint32_t count, const char *end, uint32_t timeout_ms)
{
    uint32_t       taken = 0U;
    uint32_t       start = HAL_GetTick();
    keypad_err_t   err   = (count == 0U) ? KEYPAD_ERR_NONE : KEYPAD_ERR_TIMEOUT;
    keypad_event_t event = KEYPAD_EVENT_PRESS;

    assert_param(keys != NULL);

    while ((err != KEYPAD_ERR_NONE) && (event != KEYPAD_EVENT_NONE))
    {
        event = keypad_wait(&keys[taken], start, timeout_ms);

        /* Only a press starts the time again. A key that is held for ever repeats for
           ever, and this has to end all the same. */
        if (event == KEYPAD_EVENT_PRESS)
        {
            start = HAL_GetTick();

            if ((end != NULL) && (strchr(end, keys[taken]) != NULL))
            {
                err = KEYPAD_ERR_NONE;
            }
            else
            {
                taken++;
                err = (taken == count) ? KEYPAD_ERR_NONE : KEYPAD_ERR_TIMEOUT;
            }
        }
    }

    keys[taken] = '\0';

    return err;
}

/*****************************************************************************************************/
/**
 * @brief Whether a key is down, as the events have told so far.
 *
 * For keys held together, ask for each. It changes only in keypad_read(), with the
 * event that tells of it.
 *
 * @param[in] key  The key, from KEYPAD_KEYS.
 * @return true while it is pressed.
 */
bool keypad_is_pressed(char key)
{
    bool     pressed = false;
    uint32_t i;

    for (i = 0U; i < (sizeof(keypad_keys) - 1U); i++)
    {
        uint32_t col = i % KEYPAD_COL_COUNT;
        uint32_t row = i / KEYPAD_COL_COUNT;

        if ((keypad_keys[i] == key) && (((keypad_down[col] >> row) & 1U) != 0U))
        {
            pressed = true;
        }
    }

    return pressed;
}

/*
 * ****************************************************************************************************
 * Private function implementations
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief Scan until there is an event, or the time is over.
 *
 * @param[out] key         The key, when there is an event.
 * @param[in]  start       The tick the time counts from.
 * @param[in]  timeout_ms  How long. It scans once in any case.
 * @return The event, or KEYPAD_EVENT_NONE.
 */
static keypad_event_t keypad_wait(char *key, uint32_t start, uint32_t timeout_ms)
{
    keypad_event_t event = KEYPAD_EVENT_NONE;
    bool           more  = true;

    while (more)
    {
        /* Taken before the scan, and changed_at after it. So the debounce is the time
           between two looks at the keys, also when another thread ran in between. */
        uint32_t now = HAL_GetTick();

        if (keypad_scan())
        {
            keypad_changed_at = HAL_GetTick();
        }
        else if ((now - keypad_changed_at) >= KEYPAD_DEBOUNCE_MS)
        {
            event = keypad_change(key);
        }
        else
        {
            /* Not long enough yet. */
        }

        if (event == KEYPAD_EVENT_NONE)
        {
            event = keypad_hold(now, key);
        }

#if (KEYPAD_BEEP_MS != 0U)
        keypad_beep(event == KEYPAD_EVENT_PRESS);
#endif

        more = (event == KEYPAD_EVENT_NONE) &&
               ((timeout_ms == HAL_MAX_DELAY) || ((now - start) < timeout_ms));

        if (more)
        {
            osal_pause();
        }
    }

#if (KEYPAD_BEEP_MS != 0U)
    /* The caller may be busy for long with the key it gets, and nothing else would end
       the beep. One that cannot wait, with no time, ends it with its next calls. */
    while (keypad_beeping && (timeout_ms != 0U))
    {
        osal_pause();
        keypad_beep(false);
    }
#endif

    return event;
}

/*****************************************************************************************************/
/**
 * @brief Read every key.
 *
 * @return true when one is not as the last scan read it.
 */
static bool keypad_scan(void)
{
    bool    changed = false;
    uint8_t col;

    for (col = 0U; col < KEYPAD_COL_COUNT; col++)
    {
        uint8_t  level;
        uint32_t start;

        HAL_GPIO_WritePin(keypad_cols[col].port, keypad_cols[col].pin, GPIO_PIN_RESET);
        keypad_wait_us(KEYPAD_FALL_US);
        level = keypad_low_rows();
        HAL_GPIO_WritePin(keypad_cols[col].port, keypad_cols[col].pin, GPIO_PIN_SET);

        if (level != keypad_level[col])
        {
            keypad_level[col] = level;
            changed           = true;
        }

        /* Only the pull ups bring the rows up again, and a long cable is slow. One still
           low would read as a key of the next column. */
        start = HAL_GetTick();

        while ((keypad_low_rows() != 0U) && ((HAL_GetTick() - start) <= KEYPAD_RISE_MS))
        {
            /* Some us, too short for another thread. */
        }
    }

    return changed;
}

/*****************************************************************************************************/
/**
 * @brief Look at the rows.
 *
 * @return A bit for each row that is low.
 */
static uint8_t keypad_low_rows(void)
{
    uint8_t low = 0U;
    uint8_t row;

    for (row = 0U; row < KEYPAD_ROW_COUNT; row++)
    {
        if (HAL_GPIO_ReadPin(keypad_rows[row].port, keypad_rows[row].pin) == GPIO_PIN_RESET)
        {
            low |= (uint8_t)(1U << row);
        }
    }

    return low;
}

/*****************************************************************************************************/
/**
 * @brief Press a key or let it go, when it differs from what the events told.
 *
 * One key for each call. Another one still differs, and is found by the next.
 *
 * @param[out] key  The key, when there is an event.
 * @return PRESS, CLICK or NONE.
 */
static keypad_event_t keypad_change(char *key)
{
    keypad_event_t event = KEYPAD_EVENT_NONE;
    uint8_t        col;
    uint8_t        row;

    for (col = 0U; col < KEYPAD_COL_COUNT; col++)
    {
        uint8_t changed = keypad_level[col] ^ keypad_down[col];

        if (keypad_is_ghost(col))
        {
            /* One of the new keys may be a ghost, and nothing says which. A press
               waits until that is clear, and a key let go of is real either way. */
            changed &= keypad_down[col];
        }

        for (row = 0U; (row < KEYPAD_ROW_COUNT) && (event == KEYPAD_EVENT_NONE); row++)
        {
            if (((changed >> row) & 1U) != 0U)
            {
                event = keypad_toggle(col, row);

                /* None for a key let go of after its LONG, and then the next is looked at. */
                if (event != KEYPAD_EVENT_NONE)
                {
                    *key = keypad_keys[(row * KEYPAD_COL_COUNT) + col];
                }
            }
        }
    }

    return event;
}

/*****************************************************************************************************/
/**
 * @brief Whether a key of a column may be one nobody pressed.
 *
 * Three keys at the corners of a rectangle join its two rows and two columns, so
 * the fourth corner reads pressed as well. Then two columns have two rows in
 * common, and only then.
 *
 * @param[in] col  The column.
 * @return true when a ghost is possible.
 */
static bool keypad_is_ghost(uint8_t col)
{
    bool    ghost = false;
    uint8_t other;

    for (other = 0U; other < KEYPAD_COL_COUNT; other++)
    {
        uint32_t common = (uint32_t)keypad_level[col] & keypad_level[other];

        /* Taking its lowest bit away leaves something when there are two or more. */
        if ((other != col) && ((common & (common - 1U)) != 0U))
        {
            ghost = true;
        }
    }

    return ghost;
}

/*****************************************************************************************************/
/**
 * @brief Press a key that is up, or let one go that is down.
 *
 * @param[in] col  The key's column.
 * @param[in] row  Its row.
 * @return PRESS, CLICK, or NONE for the end of a press that had its LONG.
 */
static keypad_event_t keypad_toggle(uint8_t col, uint8_t row)
{
    keypad_event_t event = KEYPAD_EVENT_NONE;
    uint8_t        bit   = (uint8_t)(1U << row);

    keypad_down[col] ^= bit;

    if ((keypad_down[col] & bit) != 0U)
    {
        event             = KEYPAD_EVENT_PRESS;
        keypad_held[col] &= (uint8_t)~bit;

        /* LONG and REPEAT are for the key pressed last, as on a PC. */
        keypad_last_col = col;
        keypad_last_row = row;
        keypad_last_at  = keypad_changed_at;
    }
    else if ((keypad_held[col] & bit) == 0U)
    {
        event = KEYPAD_EVENT_CLICK;
    }
    else
    {
        /* Let go after a LONG: that press has had what it means. */
    }

    return event;
}

/*****************************************************************************************************/
/**
 * @brief The LONG and the REPEATs of the key pressed last, while it is held.
 *
 * @param[in]  now  The time to look at.
 * @param[out] key  The key, when there is an event.
 * @return LONG, REPEAT or NONE.
 */
static keypad_event_t keypad_hold(uint32_t now, char *key)
{
    keypad_event_t event = KEYPAD_EVENT_NONE;
    uint8_t        col   = keypad_last_col;
    uint8_t        bit   = (uint8_t)(1U << keypad_last_row);
    bool           held  = (keypad_held[col] & bit) != 0U;
    uint32_t       wait  = held ? KEYPAD_REPEAT_MS : KEYPAD_LONG_MS;

    /* level as well as down: a key on its way up gets no LONG. */
    if ((wait != 0U) && ((keypad_down[col] & keypad_level[col] & bit) != 0U) &&
        ((now - keypad_last_at) >= wait))
    {
        event             = held ? KEYPAD_EVENT_REPEAT : KEYPAD_EVENT_LONG;
        keypad_held[col] |= bit;
        *key              = keypad_keys[(keypad_last_row * KEYPAD_COL_COUNT) + col];

        /* Counted from now, so a loop that was busy gets one REPEAT and not all it missed. */
        keypad_last_at = now;
    }

    return event;
}

#if (KEYPAD_BEEP_MS != 0U)
/*****************************************************************************************************/
/**
 * @brief Begin a beep, or end the one that has had its time.
 *
 * @param[in] press  Whether a key was pressed just now.
 */
static void keypad_beep(bool press)
{
    if (press)
    {
        keypad_beep_at = HAL_GetTick();
        keypad_beeping = true;
        keypad_beep_cb(true);
    }
    else if (keypad_beeping && ((HAL_GetTick() - keypad_beep_at) >= KEYPAD_BEEP_MS))
    {
        keypad_beeping = false;
        keypad_beep_cb(false);
    }
    else
    {
        /* No beep, or not long enough yet. */
    }
}
#endif

/*****************************************************************************************************/
/**
 * @brief Wait some microseconds, or longer when interrupts or other threads come between.
 *
 * SysTick counts down with the CPU clock in every HAL project and under every RTOS,
 * and is only looked at here.
 *
 * @param[in] us  Microseconds, far less than a tick.
 */
static void keypad_wait_us(uint32_t us)
{
    uint32_t clocks = us * ((SystemCoreClock / 1000000U) + 1U);
    uint32_t last   = SysTick->VAL;
    uint32_t gone   = 0U;

    while (gone < clocks)
    {
        uint32_t now  = SysTick->VAL;
        uint32_t step = (now <= last) ? (last - now) : ((last + SysTick->LOAD + 1U) - now);

        /* SysTick stands still where the HAL has another timer and no RTOS runs
           yet, or counts slower. A turn takes some clocks even so, which ends the
           wait late, and never too soon. */
        gone += (step > KEYPAD_TURN_CLOCKS) ? step : KEYPAD_TURN_CLOCKS;
        last  = now;
    }
}
