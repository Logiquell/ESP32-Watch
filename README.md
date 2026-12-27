# ESP32-Watch

Custom firmware for the Waveshare ESP32-S3-Touch-AMOLED-2.06 watch board, written in C with ESP-IDF v5.4 and LVGL 9.5. The firmware is a working watch: it shows the time and battery state and keeps time with a battery-backed RTC and NTP. Most of the work went into power management: the standby drain was measured, diagnosed and reduced from about 10–12 %/h to about 3.3 %/h.

<p align="center">
  <img src="docs/images/face-24h.jpg" width="360" alt="The watch showing the 24-hour face at 00:39 on 27 December, with a waning moon in the middle and a ring of daylight, twilight and night around it">
  <br>
  <em>The 24-hour face: moon phase in the middle, and today's daylight, sunrise, sunset, moonrise and moonset on the ring.</em>
</p>

More detail is in [docs/](docs/):
- [hardware.md](docs/hardware.md): parts, buses and pin assignments
- [architecture.md](docs/architecture.md): firmware modules and data flow
- [development.md](docs/development.md): development log, decisions and limitations

## 1. Project Overview

The board has an ESP32-S3, a 410×502 AMOLED panel, capacitive touch, an AXP2101 power-management IC, a PCF85063 real-time clock, an IMU and an audio codec. Waveshare's board support package (BSP) brings up the display, touch and I²C bus. Everything else is in this repository:
- a register-level AXP2101 battery monitor and power-off
- a PCF85063 RTC driver
- Wi-Fi/NTP time synchronisation
- screen sleep/wake with panel sleep
- light-sleep power management
- on-device diagnostics
- nine watch faces, including decimal time, a 24-hour dial with daylight and moon phase, and wandering hours

The project is a learning and portfolio project. Every feature listed as implemented below has been run on the hardware. The [Current Development Status](#7-current-development-status) section separates what was tested from what wasn't.

## 2. Key Features

Implemented and run on hardware:

- **Timekeeping:**
  - At boot, time comes from the PCF85063 RTC. If the RTC lost power, the build timestamp is used until the next sync.
  - NTP sync over Wi-Fi writes the result back to the RTC.
  - The RTC stores UTC. The local timezone is a POSIX TZ string set in menuconfig.
- **Wi-Fi time sync only while charging:**
  - The radio is switched on only for a sync and off afterwards.
  - It syncs once after USB is plugged in, then every 6 h (configurable) while plugged in.
  - On battery the radio stays off, unless the RTC had no valid time at boot.
- **Battery monitoring (AXP2101 over I²C):**
  - percentage from the PMU fuel gauge, battery voltage, USB present, charging, full
  - read every 5 s
- **Low-battery shutdown:**
  - Triggers at ≤ 3 % or < 3.35 V on two consecutive readings, on battery only.
  - Shows "LO", then switches the watch off through the AXP2101.
  - Also checked at boot, before the display starts.
- **Screen sleep/wake:**
  - Fades out after 30 s without touch (changeable on the watch).
  - Wakes on touch, the BOOT button, or a wrist raise.
  - While dark, the AMOLED controller is put into SLEEP IN, not just set to brightness 0.
- **CPU power management:**
  - Dynamic frequency scaling between 40 and 240 MHz.
  - Automatic light sleep with tickless FreeRTOS idle while the screen is off.
- **Diagnostics:**
  - Logged every 60 s: reset reason, restart counter, PM lock and sleep-mode statistics, battery drain per unplugged run, and Wi-Fi attempts and radio-on time.
  - A copy of these statistics is kept in RTC memory and printed after the next restart.
  - Crash dumps are saved to a flash partition.
- **Raise-to-wake (QMI8658 accelerometer):**
  - While the screen is dark, the accelerometer is read at 10 Hz in its low-power mode. The IMU interrupt line isn't available, so it is polled.
  - The watch wakes when the screen turns from facing away to facing you (gravity along the screen axis rises from below 300 mg to above 600 mg within 1.5 s, held for 200 ms). Requiring that transition keeps it from waking on a table.
  - It can be switched on or off on the SETTINGS page. When off, the accelerometer is switched off too.
- **Swipe navigation:**
  - Swipe left from the face to a STATUS page, then a SETTINGS page, and right to go back.
  - The STATUS page shows battery % and voltage, the power source, the last sync time, the Wi-Fi state and the uptime, refreshed every second.
  - The SETTINGS page sets brightness (10–100 %), screen-off time (10 s–5 min) and the watch face with −/+ buttons, and has an on/off switch for raise-to-wake. Changes apply immediately and are saved to NVS flash 3 s after the last tap, so they survive restarts and reflashing.
  - The screen always wakes on the watch face.
- **Nine watch faces** (hold a finger on the face for the next one, or choose on the SETTINGS page):
  - A split-flap clock with an animated flip and glowing numerals.
  - Two faces with slanted segment digits like those of old desk clocks, with the date, a battery symbol and a charging bolt in the same style: glowing on black, or dark on a coloured backlight. They take a new colour each minute, like the Nixie face.
  - An analog decimal-time face: a 10-hour dial (French Revolutionary time) on which the hour hand turns once a day, with normal time in digits above it.
  - An analog 24-hour face: an hour hand that goes round once a day and a normal minute hand. The ring shows today's daylight, twilight and night for a configured place (default Reykjavík), with markers for sunrise, sunset, moonrise and moonset, and a green glow while it's dark enough for northern lights (not a forecast). The middle shows the moon in its current phase. The corners show the date, the battery, the day length and its change since yesterday.
  - A Nixie face: glowing digits inside thin lines that follow the edge of the glass. Everything takes a new colour each minute, eight in all, starting from the orange of a real tube.
  - A wandering hours face, after 17th-century night clocks: the hour itself travels along a minute scale.
  - A lazy watch: the time to the nearest five minutes in words, with a teasing remark that suits the moment.
  - An Edge face: the seconds run along the edge of the glass, following its rounded corners, around a large digital time.

## 3. Hardware Components

| Function | Part | Used by this firmware |
|---|---|---|
| MCU | ESP32-S3 (dual-core Xtensa LX7, 240 MHz), 8 MB octal PSRAM, 32 MB flash | yes; flash configured as 16 MB |
| Display | 2.06" AMOLED, 410×502, CO5300 controller, QSPI | yes (via BSP; panel sleep commands sent directly) |
| Touch | FT3168 capacitive touch, I²C + interrupt | yes, for wake/activity and left/right swipes |
| PMU | X-Powers AXP2101, I²C 0x34 | yes, own register-level driver |
| RTC | NXP PCF85063, I²C 0x51 | yes, own driver |
| IMU | QMI8658 6-axis | yes, accelerometer only (raise-to-wake), own driver |
| Audio | ES8311 codec, ES7210 microphone ADC, two microphones | not used |
| Button | BOOT (GPIO0) | yes, sleep/wake toggle |

Pin assignments and bus details are in [docs/hardware.md](docs/hardware.md).

## 4. Software and Development Tools

- **Framework:** ESP-IDF v5.4 (FreeRTOS, esp_pm, esp_wifi, esp_netif SNTP, I²C master driver, esp_lcd).
- **Graphics:** LVGL 9.5.0 through `esp_lvgl_port` 2.9.0. TrueType rendering uses LVGL's Tiny TTF with the Ubuntu Medium font that ships in the LVGL package.
- **Board support:** `waveshare/esp32_s3_touch_amoled_2_06` 2.0.0, from the Espressif component registry. Exact versions are pinned in `dependencies.lock`.
- **Language:** C (C11/gnu17 as set by ESP-IDF).
- **Host:** Windows 11 with `idf.py` (CMake/Ninja). The helper scripts `env.bat` and `env.ps1` load the ESP-IDF environment.
- **Debugging:** serial log over USB-Serial-JTAG, PM profiling (`CONFIG_PM_PROFILING`), core dump to flash (`idf.py coredump-info`).
- **Development assistant:** Claude Code. See the [AI-assisted development](#ai-assisted-development) note below.

## 5. System Architecture

```
            ┌──────────── ESP32-S3 ─────────────────────────────────────┐
            │                                                           │
 BOOT ─GPIO0┤ screen.c ── sleep/wake, fade, PM locks, panel SLEEP IN/OUT │
 Touch INT ─┤    │                                                      │
            │    ▼                                                      │
            │ LVGL task (esp_lvgl_port) ── face.c + face_*.c ──────QSPI┼─► CO5300 AMOLED
            │    ▲   face_tick 250 ms        battery_tick 5 s            │
            │    │                              │                       │
            │ main.c ── boot sequence, diagnostics, low-battery logic    │
            │                                   │                       │
            │ battery.c ───────────── I²C ──────┼───────────────────────┼─► AXP2101 (0x34)
            │ rtc.c ───────────────── I²C ──────┼───────────────────────┼─► PCF85063 (0x51)
            │ wifi_time.c (own task, 60 s check) ── Wi-Fi/SNTP           │
            └───────────────────────────────────────────────────────────┘
```

- `main.c` runs the boot sequence:
  1. reset reason
  2. battery check
  3. time from the RTC
  4. display start
  5. watch face and timers
  6. screen module
  7. Wi-Fi sync task
- All drawing happens in the LVGL task, from two LVGL timers:
  - `face_tick` (250 ms) updates the face from the system clock.
  - `battery_tick` (5 s) reads the PMU, tracks drain, saves diagnostics and handles low battery.
- `screen.c` polls the BOOT button and LVGL's inactivity time every 100 ms. It holds a "no light sleep" lock only while the screen is on.
- `wifi_time.c` runs in its own FreeRTOS task. It decides once a minute whether a sync is due.

Full module descriptions are in [docs/architecture.md](docs/architecture.md).

## 6. Technical Challenges and Solutions

Each item is documented in the commit history (hash in brackets). Details are in [docs/development.md](docs/development.md).

| Problem observed | Cause found | Solution |
|---|---|---|
| Parts of the screen intermittently not drawn; log showed `spi transmit (queue) color failed` | The BSP's 410×100 draw buffer sits in PSRAM. Each flush needs a contiguous 82 KB internal DMA bounce buffer, and the largest free block was 81,920 bytes. | Two earlier attempts failed. One had no effect because the BSP ignored the flags. The other left stale pixels. Final fix: BSP draw buffer reduced to 20 lines, 16 KB per flush. [6fb8c41, 3bbb1da, 5c8b10f] |
| Watch ran flat overnight, then reset every time the screen tried to wake | The CPU stayed at 240 MHz with the screen dark. At low charge the voltage dropped under load and the chip browned out. | Light sleep while the screen is off. Controlled power-off at ≤ 3 % / < 3.35 V, also checked at boot. [836a832] |
| On battery, the screen went dark and immediately woke again | On the ESP32-S3, tickless idle isolates all GPIOs during light sleep (chip errata workaround). Isolating the touch interrupt and I²C lines produced a false touch. | Keep the LCD control, touch INT and I²C pins connected in sleep (`gpio_sleep_sel_dis`). Verified with 0 restarts over ~2 h. [83f89ae] |
| ~10–12 %/h battery drain | `pdMS_TO_TICKS(6 h)` overflowed 32 bits to ~125 s, so Wi-Fi synced every 2 min. Separately, the LVGL port's 5 ms tick timer woke the CPU 200 times a second. | 64-bit tick conversion. LVGL's clock now reads `esp_timer` instead of a periodic tick. [9a10a08] |
| Drain stayed ~8 %/h after that | The panel controller kept running at brightness 0. The CPU was held at 240 MHz whenever the screen was on. Wi-Fi synced on battery. | Panel DISPLAY OFF + SLEEP IN while dark. Frequency left to DFS. Wi-Fi sync only while charging. [1f6996b] |
| No serial log after light sleep, so tests on battery couldn't be observed | USB-Serial-JTAG stops responding after light sleep until the chip is reset | Diagnostics are kept in `RTC_NOINIT` memory and printed after a USB-triggered reset. [83f89ae, 9a10a08] |
| Linker error: multiple definition of `rtc_init` | ESP-IDF already defines `rtc_init()` | The RTC driver API is prefixed `ext_rtc_*`. [3bbb1da] |
| Swipes between pages were often ignored | LVGL's gesture detection restarts whenever one touch reading moves less than 3 px, and fixes the direction as soon as 50 px are covered. Slow, uneven or slanted swipes were lost. | Swipe measured from the first touch point: 30 px sideways, and more sideways than vertical, at any speed. [02a1fe1] |
| After running flat, the watch showed a green and white screen and sent nothing over USB until a full power-off | Partly known. A core dump from that morning shows a crash in LVGL: a drawing thread read a rounded-corner cache entry that had been zeroed. Why the watch then stayed stuck is not known. | LVGL's cache cleanup, which doesn't check for entries in use, is replaced at link time [8b822c4]. A review also found two faults in the low-battery shutdown, now fixed but **not yet tested** [1c99635]. |
| After changing watch faces, the screen stopped updating while the firmware kept running | Every screen transfer failed. Most likely the glyph caches of all visited faces had filled internal RAM, leaving no 16 KB block for the transfer; free memory wasn't measured at the time. | Allocations over 64 bytes go to PSRAM, and faces share fonts. After opening all nine faces, the largest free block is 40 KB. [1aa0810, 1594e0f] |
| That fix made the watch restart in a loop | The BSP registers RGB-panel callbacks on this SPI panel, which writes 20 bytes past the end of the driver's 76-byte structure at every start. The new memory layout put heap data there. | The call is replaced at link time. Heap check passes at boot. [1aa0810] |

## 7. Current Development Status

Measured on hardware (single runs, AXP2101 fuel gauge with 1 % resolution):

| Firmware | Condition | Result | Source |
|---|---|---|---|
| Before 9a10a08 | on battery | ~10–12 %/h | commit 9a10a08 |
| 9a10a08 | on battery | ~8 %/h, light sleep 88 % of the time, 1 Wi-Fi sync | commit 9a10a08 |
| 1f6996b | on battery, not touched | 100 % → 87 % in 236 min (≈ 3.3 %/h), light sleep 97 %, 208,254 light-sleep entries, 0 rejected, 0 Wi-Fi syncs on battery | boot-log diagnostics, commit 1f6996b |
| 1f6996b | on battery, normal wear, ~2 days | 10 % remaining at 11:00 on 22 Nov after being unplugged about 2 days earlier (≈ 1.5–1.9 %/h if it started at 100 %) | user observation; the device-recorded figures have not been read out yet |

The 2-day run suggests about 2.5 days per charge with normal use. The 4-hour test probably overstated the drain, because the fuel gauge tends to drop faster in the first hours off a full charge. A full discharge to the low-battery shutdown has not been measured. The battery current has not been measured directly. All figures come from the PMU's fuel gauge.

Verified on hardware (recorded in commit messages):
- NTP sync about 3 s after boot.
- RTC within 1 s of NTP after a reboot, and after a ~90 s power-off.
- No SPI errors and no leftover pixels across repeated wakes.
- Sleep/wake by timeout, touch and BOOT on battery.
- The flip animation.
- Swiping between the pages, and waking back onto the face. The new swipe detection was checked by hand and is clearly more reliable; no success rate was measured.
- The decimal, 24-hour, Nixie, wandering hours (not yet at a change of hour), lazy, Edge, Segment and Backlight faces, and changing face on the watch, by holding a finger on it or in SETTINGS. The decimal hand angles were also tested on a PC over a full day, the moon's phase and rising times against published ones, and the sun times against NOAA's formulas for every day of 2026 (within about 4 minutes).
- Changing brightness and screen-off time on the watch, and keeping them after a restart.
- Raise-to-wake: the sensor's Z axis was measured at −1026 mg lying face up, which set the axis sign. On the wrist, raises were detected and woke the screen about 0.1 s later, with no false wakes during the test. The battery cost hasn't been measured yet.

Not yet verified:
- **The low-battery power-off path.** It has not been seen to work, and the retry logic has not been through a full discharge.
- **The LVGL crash workaround.** The crash was seen once and can't be reproduced on demand, so only time will show whether it's gone.
- **RTC drift over a full day without a sync.**

## 8. Planned Improvements

Not implemented yet:

- Step counting using the QMI8658's built-in pedometer.
- Battery run with raise-to-wake on, to measure its cost.
- More on-watch settings. Timezone, NTP server and resync interval are still compile-time options in menuconfig.
- Further standby reduction: identify which board peripherals draw current while the ESP32-S3 sleeps, and switch off unused rails through the AXP2101.
- Direct current measurement (USB power meter or shunt) to back up the fuel-gauge figures, and a full-discharge battery-life test.
- Further features such as a stopwatch, an alarm and weather.

## 9. Building and Flashing

Requirements: ESP-IDF v5.4 installed in `%USERPROFILE%\esp\v5.4\esp-idf` (the default location of the Windows installer), and the board connected over USB-C.

1. Configure Wi-Fi (optional). Copy `main/wifi_secrets.example.h` to `main/wifi_secrets.h` and enter a 2.4 GHz network. The file is git-ignored. Without it, the watch builds and runs with Wi-Fi sync disabled.
2. Open a **cmd** shell in the project folder and build:

   ```bat
   env.bat                        & rem load ESP-IDF v5.4
   idf.py build
   idf.py -p COM5 flash monitor   & rem use your board's COM port; Ctrl+] exits the monitor
   ```

   From PowerShell, `. .\env.ps1` does the same, if script execution is allowed. Windows blocks scripts by default, so use `cmd` and `env.bat`.
3. Configure the defaults with `idf.py menuconfig` → **Watch**. Watch face, brightness, screen timeout and raise-to-wake can also be changed on the watch, and a value saved there overrides the menuconfig default:
   - watch face
   - screen timeout
   - brightness
   - timezone (POSIX TZ string)
   - latitude and longitude for the 24-hour face
   - NTP server
   - resync interval while charging
4. If the board doesn't appear as a COM port, or flashing fails, hold **BOOT**, tap **RESET**, then release **BOOT**. After the watch has been in light sleep on battery, USB serial may not respond until the watch is reset or power-cycled with **PWR**.

Reading saved diagnostics after a test on battery: plug in USB and reset the watch. The boot log then prints the statistics saved before the reset. A full power-on (PWR) clears them.

## 10. Project Images

The photo at the top was taken on 27 December 2026; its colours are bluer than on the watch itself, where the moon is grey. Planned: photos of the other faces and an annotated log of the power-profiling output.

## AI-assisted development

This project was developed with Claude Code (an AI coding assistant) as a development assistant. Commits it contributed to carry a `Co-Authored-By: Claude` trailer. Most of the source code was written by the assistant under my direction.

My part:
- I set the requirements and chose between the options it proposed. One example: syncing Wi-Fi only while charging was my idea.
- I approved every flash.
- I ran the hardware tests: battery runs, sleep/wake checks and visual checks.
- I observed and reported the faults the fixes are based on.
- I review the changes and work to understand the implementation.

All measurements in this repository come from tests on the physical watch.
