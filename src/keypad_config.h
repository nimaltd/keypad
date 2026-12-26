/**
 * @file        keypad_config.h
 * @brief       Settings of keypad.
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
 *
 * @note        Your settings go between the USER CODE markers. The installer
 *              replaces the rest of this file on every update and keeps what
 *              is between them, so a setting you changed is never lost.
 */

#ifndef KEYPAD_CONFIG_H
#define KEYPAD_CONFIG_H

/*
 * ****************************************************************************************************
 * Configuration
 * ****************************************************************************************************
*/

/* USER CODE BEGIN KEYPAD_CONFIGURATION */

/* The rows from the top and the columns from the left, a port and a pin for each,
   1 to 8 of both. These are the names CubeMX makes from the User Labels ROW1 to
   ROW4 and COL1 to COL4. */
#define KEYPAD_ROWS             { ROW1_GPIO_Port, ROW1_Pin }, \
                                { ROW2_GPIO_Port, ROW2_Pin }, \
                                { ROW3_GPIO_Port, ROW3_Pin }, \
                                { ROW4_GPIO_Port, ROW4_Pin }
#define KEYPAD_COLS             { COL1_GPIO_Port, COL1_Pin }, \
                                { COL2_GPIO_Port, COL2_Pin }, \
                                { COL3_GPIO_Port, COL3_Pin }, \
                                { COL4_GPIO_Port, COL4_Pin }

/* What each key is called, one character each, a line for each row. */
#define KEYPAD_KEYS             "123A" \
                                "456B" \
                                "789C" \
                                "*0#D"

/* How long a key is held for a KEYPAD_EVENT_LONG, in ms. 0 for none. */
#define KEYPAD_LONG_MS          1000U

/* The time between two KEYPAD_EVENT_REPEAT after that, in ms. 0 for none. */
#define KEYPAD_REPEAT_MS        200U

/* How long a key has to stay pressed or let go before it counts, in ms, so
   bounce and noise are left out. Raise it for keys that bounce longer. 2 or
   more. */
#define KEYPAD_DEBOUNCE_MS      20U

/* How long the buzzer sounds for a key that is pressed, in ms, 50 for example. 0
   for none. With any other value your code needs a keypad_beep_cb(), which turns
   the buzzer on and off. */
#define KEYPAD_BEEP_MS          0U

/* USER CODE END KEYPAD_CONFIGURATION */

#endif /* KEYPAD_CONFIG_H */
