/**
 * @file        keypad_version.h
 * @brief       The version of keypad, written by libNIMA from libnima.yml.
 *
 * Change version: in libnima.yml, not this file. libNIMA writes it again on every
 * install, and its editor whenever it saves libnima.yml.
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef KEYPAD_VERSION_H
#define KEYPAD_VERSION_H

#define KEYPAD_VERSION_MAJOR      2
#define KEYPAD_VERSION_MINOR      0
#define KEYPAD_VERSION_PATCH      0

/** The version as one number, for #if KEYPAD_VERSION >= KEYPAD_VERSION_OF(1, 2, 0). */
#define KEYPAD_VERSION_OF(major, minor, patch)  ((major) * 65536UL + (minor) * 256UL + (patch))
#define KEYPAD_VERSION            KEYPAD_VERSION_OF(KEYPAD_VERSION_MAJOR, KEYPAD_VERSION_MINOR, KEYPAD_VERSION_PATCH)

/** The version as text, such as "1.2.0", made from the three numbers. */
#define KEYPAD_VERSION_STRING     KEYPAD_VERSION_TEXT(KEYPAD_VERSION_MAJOR) "." \
                                  KEYPAD_VERSION_TEXT(KEYPAD_VERSION_MINOR) "." \
                                  KEYPAD_VERSION_TEXT(KEYPAD_VERSION_PATCH)
#define KEYPAD_VERSION_TEXT(x)    KEYPAD_VERSION_TEXT_(x)
#define KEYPAD_VERSION_TEXT_(x)   #x

#endif /* KEYPAD_VERSION_H */
