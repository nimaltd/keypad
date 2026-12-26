# Changelog

The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project follows [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [2.0.0] - 2026-12-26

Written anew. The [README](README.md) lists every old call with its new one, under
"Coming from version 1".

### Changed

- **One call, `keypad_read()`, and it need not wait.** It takes a time: 0 looks once and
  returns, and `HAL_MAX_DELAY` waits for ever, which was 0 in version 1. A press is told
  when it comes, where version 1 stood still until the key was let go of.
- **It waits through [osal](https://github.com/nimaltd/osal)**, so with an RTOS your other
  threads run.
- **All settings are in `keypad_config.h`**: the pins, the key map, and the times.
- **The columns are open drain outputs, made by CubeMX.** Version 1 made them push
  pull, so two keys held in one row shorted two outputs.
- The licence is Apache 2.0. It was GPL.

### Added

- `keypad_reads()`, which takes a PIN, or a number up to an end key such as `#`, in one
  call.
- A beep for each key, with `KEYPAD_BEEP_MS` and your `keypad_beep_cb()`.
- `KEYPAD_EVENT_LONG` and `KEYPAD_EVENT_REPEAT`, for a key that is held.
- Several keys held together, with `keypad_is_pressed()`, and a check for the key
  that three others make read pressed.
- Keypads of up to 8 rows and 8 columns.
- Unit tests, with CI on every commit.
- `libnima.yml`, so [libNIMA](https://github.com/nimaltd/libNIMA) can install it.

### Removed

- `KeyPad_WaitForKey()`, `KeyPad_WaitForKeyGetChar()` and the settings of
  `KeyPadConfig.h`, the pins and the RTOS switch.

## [1.0.0] - 2020-02-29

Blocking calls that wait for a key of one 4x4 keypad.
