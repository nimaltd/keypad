/**
 * @file        main.h
 * @brief       Host stub standing in for the CubeMX generated main.h and the HAL.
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
 * @note        This file exists only so the library can be compiled and tested
 *              on a PC. It is not part of the shipped library, and it is never
 *              on the include path of a real STM32 build.
 */

#ifndef MAIN_H
#define MAIN_H

/*
 * ****************************************************************************************************
 * Includes
 * ****************************************************************************************************
*/

#include <stdint.h>

/*
 * ****************************************************************************************************
 * Macros
 * ****************************************************************************************************
*/

/* As the HAL defines it with USE_FULL_ASSERT set, so the tests see a NULL
   argument stopped. The tests define assert_failed(). */
#define assert_param(expr)      ((expr) ? (void)0U : assert_failed((uint8_t *)__FILE__, __LINE__))

#define __IO                    volatile

#define HAL_MAX_DELAY           0xFFFFFFFFU

/* Every look at it goes through the tests, which move it on. */
#define SysTick                 (stub_systick())

/* What CubeMX writes here for pins with a User Label. The rows are on two ports. Of
   the columns, two neighbours share a port and the others do not. */
#define ROW1_GPIO_Port          (&test_ports[0])
#define ROW1_Pin                0x0001U
#define ROW2_GPIO_Port          (&test_ports[1])
#define ROW2_Pin                0x0001U
#define ROW3_GPIO_Port          (&test_ports[0])
#define ROW3_Pin                0x8000U
#define ROW4_GPIO_Port          (&test_ports[1])
#define ROW4_Pin                0x0400U
#define COL1_GPIO_Port          (&test_ports[2])
#define COL1_Pin                0x0002U
#define COL2_GPIO_Port          (&test_ports[3])
#define COL2_Pin                0x0001U
#define COL3_GPIO_Port          (&test_ports[3])
#define COL3_Pin                0x8000U
#define COL4_GPIO_Port          (&test_ports[4])
#define COL4_Pin                0x0002U

/* The settings of the other builds, which leave keypad_config.h out. */
#if defined(TEST_SHAPE) && (TEST_SHAPE == 88)
#define KEYPAD_ROWS             { &test_ports[0], 0x01U }, { &test_ports[0], 0x02U }, \
                                { &test_ports[0], 0x04U }, { &test_ports[0], 0x08U }, \
                                { &test_ports[0], 0x10U }, { &test_ports[0], 0x20U }, \
                                { &test_ports[0], 0x40U }, { &test_ports[0], 0x80U }
#define KEYPAD_COLS             { &test_ports[2], 0x01U }, { &test_ports[3], 0x02U }, \
                                { &test_ports[2], 0x04U }, { &test_ports[3], 0x08U }, \
                                { &test_ports[2], 0x10U }, { &test_ports[3], 0x20U }, \
                                { &test_ports[2], 0x40U }, { &test_ports[3], 0x80U }
#define KEYPAD_KEYS             "0123456789abcdefghijklmnopqrstuv" \
                                "wxyzABCDEFGHIJKLMNOPQRSTUVWXYZ+-"
#define KEYPAD_LONG_MS          300U
#define KEYPAD_REPEAT_MS        0U
#define KEYPAD_DEBOUNCE_MS      10U
#define KEYPAD_BEEP_MS          0U
#elif defined(TEST_SHAPE) && (TEST_SHAPE == 13)
#define KEYPAD_ROWS             { ROW1_GPIO_Port, ROW1_Pin }
#define KEYPAD_COLS             { COL1_GPIO_Port, COL1_Pin }, { COL2_GPIO_Port, COL2_Pin }, \
                                { COL3_GPIO_Port, COL3_Pin }
#define KEYPAD_KEYS             "UPD"
#define KEYPAD_LONG_MS          0U
#define KEYPAD_REPEAT_MS        50U
#define KEYPAD_DEBOUNCE_MS      10U
#define KEYPAD_BEEP_MS          0U
#elif defined(TEST_SHAPE) && (TEST_SHAPE == 31)
#define KEYPAD_ROWS             { ROW1_GPIO_Port, ROW1_Pin }, { ROW2_GPIO_Port, ROW2_Pin }, \
                                { ROW3_GPIO_Port, ROW3_Pin }
#define KEYPAD_COLS             { COL1_GPIO_Port, COL1_Pin }
#define KEYPAD_KEYS             "UPD"
#define KEYPAD_LONG_MS          300U
#define KEYPAD_REPEAT_MS        50U
#define KEYPAD_DEBOUNCE_MS      2U
#define KEYPAD_BEEP_MS          30U
#endif

/*
 * ****************************************************************************************************
 * Types
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief A GPIO port. The tests know it by its address, and its pins are in their model.
 */
typedef struct
{
    uint32_t unused; /**< C wants a member. */

} GPIO_TypeDef;

/*****************************************************************************************************/
/**
 * @brief The level of a pin.
 */
typedef enum
{
    GPIO_PIN_RESET = 0, /**< Low.  */
    GPIO_PIN_SET   = 1, /**< High. */

} GPIO_PinState;

/*****************************************************************************************************/
/**
 * @brief The core's tick timer.
 */
typedef struct
{
    __IO uint32_t CTRL; /**< The library leaves it alone.                 */
    __IO uint32_t LOAD; /**< It counts from here down to 0, then again.   */
    __IO uint32_t VAL;  /**< Where it is.                                 */

} SysTick_Type;

/*
 * ****************************************************************************************************
 * Public variables
 * ****************************************************************************************************
*/

/* The clock of the CPU, in Hz. The tests set it. */
extern uint32_t SystemCoreClock;

/* The ports of the model: two for the rows, and three for the columns. */
extern GPIO_TypeDef test_ports[5];

/*
 * ****************************************************************************************************
 * Public function prototypes
 * ****************************************************************************************************
*/

/*****************************************************************************************************/
/**
 * @brief Where a failed assert_param lands. The tests define it.
 */
void assert_failed(uint8_t *file, uint32_t line);

/*****************************************************************************************************/
/**
 * @brief Read a pin of the model.
 */
GPIO_PinState HAL_GPIO_ReadPin(GPIO_TypeDef *port, uint16_t pin);

/*****************************************************************************************************/
/**
 * @brief Drive a pin of the model.
 */
void HAL_GPIO_WritePin(GPIO_TypeDef *port, uint16_t pin, GPIO_PinState state);

/*****************************************************************************************************/
/**
 * @brief SysTick of the model, moved on by the time one look at it takes.
 */
SysTick_Type* stub_systick(void);

/*****************************************************************************************************/
/**
 * @brief The time in ms, of the same model.
 */
uint32_t HAL_GetTick(void);

/*****************************************************************************************************/
/**
 * @brief For the real osal only, when CI compiles keypad against it. The tests never call it.
 */
void HAL_Delay(uint32_t Delay);

/*****************************************************************************************************/
/**
 * @brief For the real osal only, when CI compiles keypad against it. The tests never call it.
 */
uint32_t __get_IPSR(void);

/*****************************************************************************************************/
/**
 * @brief For the real osal only, when CI compiles keypad against it. The tests never call it.
 */
uint32_t __get_PRIMASK(void);

/*****************************************************************************************************/
/**
 * @brief For the real osal only, when CI compiles keypad against it. The tests never call it.
 */
void __set_PRIMASK(uint32_t priMask);

/*****************************************************************************************************/
/**
 * @brief For the real osal only, when CI compiles keypad against it. The tests never call it.
 */
void __disable_irq(void);

#endif /* MAIN_H */
