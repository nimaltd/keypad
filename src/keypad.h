/**
 * @file        keypad.h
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

#ifndef KEYPAD_H
#define KEYPAD_H

/*
 * ****************************************************************************************************
 * Includes
 * ****************************************************************************************************
*/

#include <stdbool.h>
#include <stdint.h>

#include "keypad_config.h"
#include "keypad_version.h"
#include "main.h"

#ifdef __cplusplus
extern "C"
{
#endif

/*
 * ****************************************************************************************************
 * Configuration checks
 * ****************************************************************************************************
*/

/* Checked here and never in keypad_config.h. The part of that file between its
   USER CODE markers is the user's and survives every update, so a check in it
   could be edited away, and one added later would never reach it. */

#if !defined(KEYPAD_ROWS) || !defined(KEYPAD_COLS) || !defined(KEYPAD_KEYS)
#error "KEYPAD_ROWS, KEYPAD_COLS or KEYPAD_KEYS is not defined. Add it to keypad_config.h"
#endif

#if !defined(KEYPAD_LONG_MS) || !defined(KEYPAD_REPEAT_MS)
#error "KEYPAD_LONG_MS or KEYPAD_REPEAT_MS is not defined. Add it to keypad_config.h"
#endif

/* The tick may move on right after the first look, so 1 ms could be no time at all. */
#ifndef KEYPAD_DEBOUNCE_MS
#error "KEYPAD_DEBOUNCE_MS is not defined. Add it to keypad_config.h"
#elif KEYPAD_DEBOUNCE_MS < 2U
#error "KEYPAD_DEBOUNCE_MS must be at least 2"
#endif

#ifndef KEYPAD_BEEP_MS
#error "KEYPAD_BEEP_MS is not defined. Add it to keypad_config.h"
#endif

/*
 * ****************************************************************************************************
 * Types
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief Error values returned by keypad_reads().
 */
typedef enum
{
    KEYPAD_ERR_NONE    = 0, /**< Done.                                                       */
    KEYPAD_ERR_TIMEOUT = 1, /**< No key in the time there was for it.                        */

} keypad_err_t;

/*****************************************************************************************************/
/**
 * @brief What keypad_read() reports about a key.
 */
typedef enum
{
    KEYPAD_EVENT_NONE   = 0, /**< Nothing new in the time there was.                         */
    KEYPAD_EVENT_PRESS  = 1, /**< Pressed.                                                   */
    KEYPAD_EVENT_CLICK  = 2, /**< Let go, and it had no LONG.                                */
    KEYPAD_EVENT_LONG   = 3, /**< The key pressed last is held for KEYPAD_LONG_MS.           */
    KEYPAD_EVENT_REPEAT = 4, /**< Still held, KEYPAD_REPEAT_MS after the last of these two.  */

} keypad_event_t;

/*
 * ****************************************************************************************************
 * Public function prototypes
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief Start with the pins and keys of keypad_config.h.
 */
void keypad_init(void);

/*****************************************************************************************************/
/**
 * @brief Scan the keypad for up to timeout_ms, and return the first event. Not from an interrupt.
 */
keypad_event_t keypad_read(char *key, uint32_t timeout_ms);

/*****************************************************************************************************/
/**
 * @brief Take count key presses as a string, or fewer up to an end key. Not from an interrupt.
 */
keypad_err_t keypad_reads(char *keys, uint32_t count, const char *end, uint32_t timeout_ms);

/*****************************************************************************************************/
/**
 * @brief Whether a key is down, as the events have told so far.
 */
bool keypad_is_pressed(char key);

/*****************************************************************************************************/
/**
 * @brief Turn the buzzer on or off. You write this one, when KEYPAD_BEEP_MS is not 0.
 */
void keypad_beep_cb(bool on);

#ifdef __cplusplus
}
#endif

#endif /* KEYPAD_H */
