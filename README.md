# 🔢 keypad

[![CI](https://github.com/nimaltd/keypad/actions/workflows/ci.yml/badge.svg)](https://github.com/nimaltd/keypad/actions/workflows/ci.yml)
[![Stars](https://img.shields.io/github/stars/nimaltd/keypad?style=social)](https://github.com/nimaltd/keypad)
[![License](https://img.shields.io/badge/license-Apache--2.0-blue)](LICENSE.md)

A matrix keypad, 4x4, 3x4 or any other up to 8x8, written in C for the STM32 HAL.

Ask for a key and it scans, there and then: `keypad_read()` returns at once, or waits for a key as long as you say. It tells you when a key is pressed, let go, held long, and held longer still. `keypad_reads()` takes a whole PIN or number in one call, and a buzzer can beep for each key. No timer, no interrupt and nothing in the background. It works on any STM32 family, bare metal or with an RTOS, where a wait lets your other threads run.

---

## ✨ What you get

- Four events, each with the character of its key: `PRESS`, `CLICK`, `LONG` and `REPEAT`
- A time to wait on every read: 0 for one look, or as long as you like
- Four digits, or any number of them up to `#`, in one call
- A beep for each key, for as long as you set, with no timer
- Your pins, your key map and your times in one file, `keypad_config.h`. An update keeps them
- Several keys held together, and no key that nobody pressed: three keys can make a fourth read pressed, and that is seen
- Debounced by time
- Small: about 950 bytes of flash and 24 bytes of RAM
- No timer, no EXTI and no `HAL_Delay()`. It waits through [osal](https://github.com/nimaltd/osal), so an RTOS sleeps
- Unit tested on every commit

One project has one keypad, so there is no handle to declare.

---

## 📁 Layout

```
src/    keypad.h, keypad.c, keypad_config.h, keypad_version.h
test/   host unit tests, run on a PC
```

Installed into a project, the code keeps its `src/` folder, with your `keypad_config.h` beside `keypad.h`, and the README, changelog and licence files around it. There is no `test/`: the section below about the tests refers to this repository, not to an installed copy.

`keypad_version.h` is for code that needs to know the version: `#if KEYPAD_VERSION >= KEYPAD_VERSION_OF(2, 0, 0)`, or `KEYPAD_VERSION_STRING` to print it.

---

## ⚙️ Installing it

[libNIMA](https://github.com/nimaltd/libNIMA) copies the library into your project, `keypad_config.h` included, and adds it to your CMake, STM32CubeIDE, Keil, IAR or Makefile project for you. Your project file is backed up first.

Get it once per machine from [its releases page](https://github.com/nimaltd/libNIMA/releases/latest): the installer for Windows, macOS or Linux, which puts the `libnima` command on your PATH as well.

Then, from the root of your STM32 project:

```bash
libnima nimaltd/keypad
```

keypad waits through [osal](https://github.com/nimaltd/osal), so libNIMA puts that in first, and asks for its folder like any library. If it is in your project already, it is kept, and nothing is asked.

### From a downloaded zip

Downloaded this repository with **Code**, **Download ZIP**? Give libNIMA the zip in place of `nimaltd/keypad`, with no need to unpack it:

```bash
libnima D:/Downloads/keypad-main.zip
```

Only the files the library needs are copied into your project, and the zip is left alone. An unpacked folder works the same way. On a machine with no internet, give it osal's as well, so it does not try to fetch it: `libnima D:/Downloads/keypad-main.zip D:/Downloads/osal-main.zip`. [libNIMA's README](https://github.com/nimaltd/libNIMA#using-it) has every option, and how to install on a machine with no internet at all.

### Updating, and pinning a version

Run the same command again. Every file is replaced, and your settings in `keypad_config.h` are kept: whatever is between `USER CODE BEGIN KEYPAD_CONFIGURATION` and `USER CODE END KEYPAD_CONFIGURATION`. Anything you changed outside those lines is saved to a `.bak` file first. osal is updated only when keypad needs a newer one, and your setting in `osal_config.h` is kept.

By default you get the newest code on `main`. To hold a project on one version, add `--ref` with a commit from this repository's history to the same command.

### Or copy the files in by hand

1. Copy `src/keypad.h`, `src/keypad_config.h` and `src/keypad_version.h` into your project's `Core/Inc`
2. Copy `src/keypad.c` into your project's `Core/Src`
3. Copy every header in the `src` folder of [osal](https://github.com/nimaltd/osal) into `Core/Inc`

### Or add the whole repository to a CMake build

If you keep this repository as a submodule rather than installing it:

```cmake
add_subdirectory(osal)     # keypad needs it, and links it for you
add_subdirectory(keypad)
target_link_libraries(${CMAKE_PROJECT_NAME} nimaltd::keypad)
```

`target_link_libraries` has no `PRIVATE` on purpose. CubeMX links your application without one, and CMake refuses to mix the two forms on one target. The RTOS setting comes from `osal/src/osal_config.h`, beside `osal.h`.

The target is INTERFACE, the same kind `libnima` writes: the sources compile as part of your own target, so they find `main.h` and the HAL with your include paths and defines.

---

## 🔌 Wiring and CubeMX

A 4x4 keypad has eight wires: four rows and four columns. Each goes to a GPIO pin, any pin on any port, with no other parts.

| Wires | CubeMX | Pull | Output level | User Label |
|---|---|---|---|---|
| Rows | **GPIO_Input** | **Pull-up** | | `ROW1` to `ROW4` |
| Columns | **GPIO_Output**, mode **Output Open Drain** | No pull | **High** | `COL1` to `COL4` |

With these labels `keypad_config.h` finds the pins by itself. With others, change the names in it.

**Open drain matters.** Two keys held in one row join their two columns. With push pull outputs one of them drives high into the other's low, which is a short circuit through your keypad. With open drain the pin only ever pulls down.

Not sure which wires are the rows? On most 4x4 membrane keypads, seen from the front, the left four are the rows from the top, and the right four the columns from the left. A meter tells: 1 and 2 share a row, 1 and 4 share a column. If they are the wrong way round, every key still works, with the wrong character.

A cable of more than 20 cm or so may want external pull ups of 4.7k on the rows. The internal ones are about 40k.

---

## 🚀 Getting started

```c
#include "keypad.h"

int main(void)
{
    /* ... HAL init, MX_GPIO_Init() ... */

    keypad_init();

    while (1)
    {
        char key;

        if (keypad_read(&key, 0) == KEYPAD_EVENT_PRESS)
        {
            /* key is '5' when 5 is pressed. */
        }

        /* ... the rest of your loop ... */
    }
}
```

Each call takes one event.

### How long to wait

The second argument of `keypad_read()` is a time in ms:

| Time | What it does |
|---|---|
| `0` | Looks once and returns, some 50 us later at 48 MHz. For a loop that has more to do. Call it on every pass |
| `5000` | Waits up to 5 seconds for an event |
| `HAL_MAX_DELAY` | Waits for ever |

```c
if (keypad_read(&key, 5000) == KEYPAD_EVENT_NONE)
{
    /* Nobody touched it for 5 seconds. */
}
```

A press counts when the key has been down for `KEYPAD_DEBOUNCE_MS`, 20 ms. With time 0 that goes on from one call to the next, so nothing waits for it. A read that you make only now and then needs more time than that: 50 ms tells what is pressed at that moment.

**Nothing looks at the keys while you do not ask.** A key pressed and let go within 300 ms in which your program does other things, and does not call `keypad_read()`, is not seen. A finger is on a key for some 100 ms, so a loop that comes by every 30 ms gets them all.

### A PIN, or a number up to `#`

`keypad_reads()` takes as many keys as you say, and makes a string of them:

```c
char pin[5];    /* One more than the keys, for the '\0'. */

if (keypad_reads(pin, 4, NULL, 5000) == KEYPAD_ERR_NONE)
{
    /* pin is "1234" when 1, 2, 3 and 4 were pressed. */
}
else
{
    /* KEYPAD_ERR_TIMEOUT: no key for 5 seconds. pin has those that came before. */
}
```

The third argument is a key that ends it earlier, or `NULL` for none. It is a string, `"#"` and not `'#'`, and with `"#D"` either of the two ends it. So this takes a number of up to 8 digits:

```c
char text[9];

if (keypad_reads(text, 8, "#", 5000) == KEYPAD_ERR_NONE)
{
    /* 2, 5, 0 and # make text "250": atoi(text) is the number. */
}
```

The end key is not in the string. With 8 digits it is done as well, and a `#` pressed after them is for your next read, so give it a place or two more than the longest number you expect.

The time is for each key, not for all of them: whoever types slowly still gets to the end.

It returns `KEYPAD_ERR_NONE` when it worked, which is 0. So check for it by name: `if (keypad_reads(...))` would mean "if the time was over".

### A beep for each key

Set `KEYPAD_BEEP_MS` in `keypad_config.h` to how long it sounds, 50 for example, and write the function that turns your buzzer on and off:

```c
void keypad_beep_cb(bool on)
{
    HAL_GPIO_WritePin(BUZZER_GPIO_Port, BUZZER_Pin, on ? GPIO_PIN_SET : GPIO_PIN_RESET);
}
```

That is for a buzzer that sounds by itself when it has power. One that needs a tone gets `HAL_TIM_PWM_Start()` and `HAL_TIM_PWM_Stop()` there instead.

It is called from the read, on for each `PRESS`, and off when the time is over. No timer does that, so it matters how you read:

- **With a time to wait** the read ends the beep before it returns, so the key comes 50 ms later. Whatever you do next, the buzzer is off
- **With time 0** the read returns at once with the buzzer on, and one of your next reads turns it off. When your loop is busy for 300 ms after a key, it sounds for 300 ms

### The settings

They are in `keypad_config.h`:

| Setting | As it ships | What it is |
|---|---|---|
| `KEYPAD_ROWS`, `KEYPAD_COLS` | `ROW1` to `ROW4`, `COL1` to `COL4` | A port and a pin for each row and each column, 1 to 8 of both |
| `KEYPAD_KEYS` | `"123A" "456B" "789C" "*0#D"` | One character for each key, row after row, whatever is printed on it |
| `KEYPAD_LONG_MS` | 1000 | How long a key is held for a `LONG`. 0 for none |
| `KEYPAD_REPEAT_MS` | 200 | The time between two `REPEAT` after that. 0 for none |
| `KEYPAD_DEBOUNCE_MS` | 20 | How long a key has to stay pressed or let go before it counts. 2 or more |
| `KEYPAD_BEEP_MS` | 0 | How long a press beeps. 0 for none |

A 3x4 phone keypad has three columns, and three characters in each row:

```c
#define KEYPAD_COLS             { COL1_GPIO_Port, COL1_Pin }, \
                                { COL2_GPIO_Port, COL2_Pin }, \
                                { COL3_GPIO_Port, COL3_Pin }
#define KEYPAD_KEYS             "123" \
                                "456" \
                                "789" \
                                "*0#"
```

The compiler stops when the key map does not fit the rows and columns.

### The events

| Event | When |
|---|---|
| `KEYPAD_EVENT_PRESS` | The key is down. The one to take for typing |
| `KEYPAD_EVENT_CLICK` | It is let go, and it had no `LONG` |
| `KEYPAD_EVENT_LONG` | The key pressed last has been held for `KEYPAD_LONG_MS`. It comes once, while still held |
| `KEYPAD_EVENT_REPEAT` | Still held, `KEYPAD_REPEAT_MS` after the `LONG` or the last `REPEAT` |
| `KEYPAD_EVENT_NONE` | Nothing new in the time there was, and `key` is left alone |

For typing alone, take `PRESS` and nothing else. For a key that does one thing on a short press and another on a long one, take `CLICK` and `LONG`, and leave its `PRESS`.

Without `LONG`, with `KEYPAD_LONG_MS` 0, every key let go is a `CLICK`.

### Rules of your own

The events let you do more than `keypad_reads()` does. This is a number with `#` to enter it, and `*` held to clear it:

```c
char           text[9] = "";
uint32_t       length  = 0;
bool           entered = false;

while (!entered)
{
    char           key;
    keypad_event_t event = keypad_read(&key, HAL_MAX_DELAY);

    if ((event == KEYPAD_EVENT_PRESS) && (key >= '0') && (key <= '9') && (length < 8))
    {
        text[length++] = key;
        text[length]   = '\0';
    }
    else if ((event == KEYPAD_EVENT_PRESS) && (key == '#'))
    {
        entered = true;    /* atoi(text) is the number. */
    }
    else if ((event == KEYPAD_EVENT_LONG) && (key == '*'))
    {
        length  = 0;
        text[0] = '\0';
    }
}
```

### Several keys together

`keypad_is_pressed()` tells whether a key is down now, for `*` held while 1 is pressed:

```c
if ((keypad_read(&key, 0) == KEYPAD_EVENT_PRESS) && (key == '1') &&
    keypad_is_pressed('*'))
{
    /* * and 1. */
}
```

Any two keys work together. With three there is a trap in every keypad without diodes, which is every cheap one: hold 1, 3 and 7, and the wires make 9 read pressed as well. The library sees that this can be, and reports neither of the two new ones until you let go of something. So the third key may come late, and a key that nobody pressed never comes.

### With an RTOS

Set `OSAL_RTOS` in your `osal_config.h`:

| Value | For |
|---|---|
| `OSAL_RTOS_NONE` | Bare metal, no RTOS |
| `OSAL_RTOS_CMSIS_V1` | FreeRTOS through CMSIS-RTOS v1, `cmsis_os.h` |
| `OSAL_RTOS_CMSIS_V2` | FreeRTOS through CMSIS-RTOS v2, `cmsis_os2.h` |
| `OSAL_RTOS_THREADX` | ThreadX, `tx_api.h` |

A read that waits then looks at the keys once a tick and sleeps in between, and your other threads run. A thread of its own for the keypad needs no more than this:

```c
for (;;)
{
    char key;

    if (keypad_read(&key, HAL_MAX_DELAY) == KEYPAD_EVENT_PRESS)
    {
        /* Hand key to whoever wants it. */
    }
}
```

With time 0 it never sleeps, so a loop around that needs an `osDelay()` of yours.

Start the RTOS first. With one set, call `keypad_read()` and `keypad_reads()` from a thread, and never from `main()` before the kernel starts. Use the keypad from one thread only: an event goes to the one that asks first.

---

## 🧰 API

| Function | What it does |
|---|---|
| `void keypad_init(void)` | Start, with every key up |
| `keypad_event_t keypad_read(char *key, uint32_t timeout_ms)` | Scan until there is an event or the time is over. `KEYPAD_EVENT_NONE` for the second |
| `keypad_err_t keypad_reads(char *keys, uint32_t count, const char *end, uint32_t timeout_ms)` | Take `count` presses as a string, or fewer up to a key in `end`, with the time for each. `NULL` for no end key. `KEYPAD_ERR_NONE`, or `KEYPAD_ERR_TIMEOUT` when no key came in time. `keys` has room for `count + 1` |
| `bool keypad_is_pressed(char key)` | Whether a key is down, as the events have told so far |
| `void keypad_beep_cb(bool on)` | **Yours**, only with `KEYPAD_BEEP_MS`: turn the buzzer on or off |

None of them may be called from an interrupt.

Any other `NULL` pointer is a bug in the calling code: `assert_param()` stops at it, the way the HAL does. That needs **Enable Full Assert** in CubeMX (Project Manager, Code Generator), which defines `USE_FULL_ASSERT`. Turn it on while developing, and the bug lands in `assert_failed()` with the file and line. Without it, nothing checks.

---

## 🧪 Running the tests

The tests run on your PC, not on hardware. The HAL and osal are replaced by fakes, and the keypad is made up of switches and wires, where three keys make a fourth as in a real one, and a row takes its time to go down and up. The clock moves with every call: bouncing keys, every pair and every rectangle, fingers that come while a read waits, other threads in the middle of a scan, a slow cable, a shorted row, CPUs from 1 to 550 MHz, and the clock running over its top after 49 days. They run for a 4x4, an 8x8, a 1x3 and a 3x1 keypad, one of them with a beep. You need cmake and any C compiler, nothing else: [Unity](https://github.com/ThrowTheSwitch/Unity) is vendored into `test/unity/`, so there is nothing to install.

One command does everything:

```bash
python test/run_tests.py
```

It configures, builds and runs the suite, then tells you plainly whether it passed. The RTOS is osal's, with its own tests. Add `--clean` to start from an empty build folder.

If you prefer doing it by hand:

```bash
cmake -S test -B test/build
cmake --build test/build
ctest --test-dir test/build --output-on-failure
```

---

## ⬆️ Coming from version 1

Version 1 is kept as the release [v1.0.0](https://github.com/nimaltd/keypad/releases/tag/v1.0.0), for a project that stays on it.

| Was | Is now |
|---|---|
| `KeyPad.h`, `KeyPad.c`, `KeyPadConfig.h` at the top | `src/keypad.h`, `src/keypad.c`, `src/keypad_config.h` |
| The arrays of pins in `KeyPadConfig.h` | `KEYPAD_ROWS` and `KEYPAD_COLS` in `keypad_config.h`, or the User Labels alone |
| `KeyPad_Init()`, which made the pins | `keypad_init()`. CubeMX makes the pins: the columns are **open drain** now |
| `KeyPad_WaitForKeyGetChar(timeout)` and its fixed map | `keypad_read(&key, timeout)` and `KEYPAD_KEYS`. **A timeout of 0 waited for ever**, and is one look now: use `HAL_MAX_DELAY` |
| `KeyPad_WaitForKey(timeout)`, a row bit and a column bit | The same, with the key's character |
| Returning when the key was let go of | `KEYPAD_EVENT_PRESS` comes when it is pressed, `KEYPAD_EVENT_CLICK` when it is let go of |
| `_KEYPAD_DEBOUNCE_TIME_MS` | `KEYPAD_DEBOUNCE_MS` |
| `_KEYPAD_USE_FREERTOS` | `OSAL_RTOS` in `osal_config.h` |

The [changelog](CHANGELOG.md) lists what is fixed.

---

## 🛠️ Troubleshooting

**No event at all.** The columns have to be outputs and the rows inputs with a pull up. Measure a column while a read waits: it has to go low for a moment every ms.

**Some keys are missed.** The program does not ask often enough. See [How long to wait](#how-long-to-wait).

**A `PRESS` never comes, with a read of 10 ms now and then.** That is shorter than the debounce. Ask more often, or give it 50 ms.

**`undefined reference to keypad_beep_cb`.** `KEYPAD_BEEP_MS` is not 0, and the function that turns the buzzer on and off is missing. See [A beep for each key](#a-beep-for-each-key).

**`ROW1_GPIO_Port` undeclared.** The pin has no such User Label in CubeMX. Give it one, or write your own names in `keypad_config.h`.

**The wrong character.** Rows and columns are swapped, or a wire is in the wrong place. Swap `KEYPAD_ROWS` and `KEYPAD_COLS`, or change the key map.

**Keys come by themselves, or whole rows at once.** The rows have no pull up in CubeMX, or a wire is loose.

**The third key does not come.** It makes a rectangle with the two that are held. See [Several keys together](#several-keys-together).

---

## 🤝 Contributing

Bug reports and pull requests are welcome. See [CONTRIBUTING.md](CONTRIBUTING.md) for the style rules and how to run the tests. Nothing to sign, just open a pull request.

---

## 💖 Support

I write these libraries in my own time and give them away, because good tools should be easy to get. If this one saved you an afternoon, there are two things that genuinely help:

**⭐ Star the repo.** It costs you one click, it helps other engineers find the library, and it is the main reason I keep going.

**☕ [Buy me a coffee on Ko-fi](https://ko-fi.com/nimaltd).** Any amount is a real motivation to keep writing, documenting and maintaining this work.

[![GitHub](https://img.shields.io/badge/GitHub-Follow-black?style=for-the-badge&logo=github)](https://github.com/NimaLTD)
[![YouTube](https://img.shields.io/badge/YouTube-Subscribe-red?style=for-the-badge&logo=youtube)](https://youtube.com/@nimaltd)
[![Instagram](https://img.shields.io/badge/Instagram-Follow-purple?style=for-the-badge&logo=instagram)](https://instagram.com/github.nimaltd)
[![LinkedIn](https://img.shields.io/badge/LinkedIn-Connect-blue?style=for-the-badge&logo=linkedin)](https://linkedin.com/in/nimaltd)
[![Email](https://img.shields.io/badge/Email-Contact-red?style=for-the-badge&logo=gmail)](mailto:nima.askari@gmail.com)
[![Ko-fi](https://img.shields.io/badge/Ko--fi-Support-orange?style=for-the-badge&logo=ko-fi)](https://ko-fi.com/nimaltd)

---

## 📜 License

Apache License 2.0. See [LICENSE.md](LICENSE.md).

You are free to use this in commercial and closed source products. What the license asks in return is that you keep the copyright notice and pass along the [NOTICE](NOTICE) file, so the credit travels with the code.

The test folder vendors [Unity](https://github.com/ThrowTheSwitch/Unity) under its own MIT license, kept in [test/unity/LICENSE.txt](test/unity/LICENSE.txt). It is only used for testing and is not part of what you flash to a device.
