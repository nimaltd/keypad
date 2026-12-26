# Contributing

Thanks for wanting to help. Bug reports, fixes and new features are all welcome.
There is no contributor agreement to sign: under section 5 of the Apache Licence
2.0, anything you submit for inclusion is covered by the project's own licence.

## Reporting a bug

Open an issue and include the STM32 you are using, the keypad you have, how CubeMX
has its pins, your `keypad_config.h`, what you expected and what came,
and the smallest piece of code that shows the problem. A failing test is even
better, see below.

## Making a change

1. Add or update a test in `test/test_keypad.c` that fails before your change and
   passes after it. The tests close the switches of a keypad, and every call that
   the library makes moves their clock. If a change cannot be covered by a test,
   say why in the pull request.
2. Run the tests:

   ```bash
   python test/run_tests.py
   ```

   There are four builds: a 4x4 keypad with `keypad_config.h` as it ships, and an
   8x8, a 1x3 and a 3x1 one with other times, from `test/stub/main.h`. The 3x1 one
   beeps.

3. Match the existing code style. The short version: 4 spaces and no tabs, Allman
   braces, `snake_case`, every file scope name prefixed with `keypad_`, a Doxygen
   block on every public function, section banners at 103 columns, and comments
   in plain 7-bit ASCII with no em dashes. A `.clang-format` in the project root
   handles the mechanical parts:

   ```bash
   clang-format -i src/keypad.c src/keypad.h
   ```

4. No timer and no interrupt: everything happens in the call that asks. A column
   is never left low when a call returns or pauses, and nothing RTOS specific
   belongs here, it goes through osal.

## What CI checks

Every pull request runs two jobs, and both must be green:

- the full test suite on Ubuntu, with `-Wall -Wextra -Wpedantic -Werror -Wundef`
- a cross compile of `src/keypad.c` for Cortex-M0, M0+, M4, M7 and M33, with every
  RTOS that osal has and with none, and the same warning settings

Warnings are errors, so a build that warns will not merge.

## Questions

Open an issue, or reach me at nima.askari@gmail.com.
