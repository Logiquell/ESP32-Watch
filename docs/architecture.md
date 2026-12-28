# Firmware architecture

ESP-IDF v5.4 application, single component (`main/`), about 5,500 lines of C. All watch faces are compiled in, and one is chosen on the watch.

## Source files

| File | Responsibility |
|---|---|
| `main.c` | Boot sequence; LVGL clock setup; `face_tick` and `battery_tick` timers; low-battery shutdown; diagnostics (reset reason, restart counter, drain tracking, PM stats, snapshot in RTC memory) |
| `screen.c/.h` | Screen sleep/wake state machine; brightness fade; AMOLED SLEEP IN/OUT; power-management configuration and lock; LVGL timer slow-down while dark; GPIO sleep exemptions |
| `battery.c/.h` | AXP2101 driver: init (enable gauge + ADC), `battery_read()`, `battery_is_critical()`, `battery_power_off()` |
| `rtc.c/.h` | PCF85063 driver: `ext_rtc_init/read/write`, UTC storage, oscillator-stop check |
| `wifi_time.c/.h` | Wi-Fi + SNTP sync task, sync policy (charge-only), statistics |
| `pages.c/.h` | Page navigation: the watch face plus extra full-screen pages, switched by left/right swipes; returns to the face on wake |
| `page_info.c/.h` | STATUS page: battery, power source, last sync, Wi-Fi state, uptime |
| `page_settings.c/.h` | SETTINGS page: brightness, screen timeout and watch face with −/+ buttons, raise-to-wake switch |
| `imu.c/.h` | QMI8658 driver: probe, reset, accelerometer on/off, read in mg |
| `raise.c/.h` | Raise-to-wake detection from the gravity vector |
| `settings.c/.h` | Loads settings from NVS at boot (menuconfig defaults otherwise); saves 3 s after the last change; also keeps the low-battery shutdown note |
| `face.c/.h` | Face interface (`face_ops_t`), and the current face that the `face_*` calls go to |
| `face_flip.c` | Split-flap face (default) |
| `face_segment.c` | Segment and Backlight faces: glowing segment digits, or dark ones on a coloured backlight |
| `segment.h` | Paints both; no ESP-IDF dependencies, so it can be tested on a PC |
| `face_decimal.c` | Analog decimal-time face |
| `face_24h.c` | Analog 24-hour face with daylight and moon phase |
| `moon.h` | Phase and picture of the moon, and when it's up |
| `face_nixie.c` | Nixie face |
| `neon.h` | Paints its glowing digits in any of eight colours; no ESP-IDF dependencies, so it can be tested on a PC |
| `face_lazy.c` | Lazy watch face |
| `lazy_text.c/.h` | Its time phrases and remarks; no ESP-IDF dependencies, so they can be tested on a PC |
| `face_pacman.c` | Pac-Man and Maze faces: Pac-Man eats the seconds |
| `pacman.h` | Paints both; no ESP-IDF dependencies, so it can be tested on a PC |
| `screen_shape.h` | Measured outline of the visible screen, and points along it; no ESP-IDF dependencies |
| `daylight.c/.h` | Solar noon and whether the sun is up, at the configured place |
| `dial.c/.h` | Drawing code and text fields shared by the analog faces |
| `sun.h` | Sun position and length of day; no ESP-IDF dependencies, so it can be tested on a PC |
| `lib_fixes.c` | Link-time workarounds: heap corruption by the BSP at start, and a crash in LVGL 9.5.0 |
| `assets/nixie.bin` | Shapes of the Nixie digits, made by `tools/nixie_gen.py` |
| `assets/segment.bin` | Shapes of the segment digits, letters and battery symbol, made by `tools/segment_gen.py` |
| `decimal_time.h` | Decimal-time hand angles: integer maths with no ESP-IDF dependencies, so it can be tested on a PC |
| `Kconfig.projbuild` | menuconfig "Watch" menu |
| `wifi_secrets.example.h` | Template for the git-ignored `wifi_secrets.h` |

Project-level configuration:
- `sdkconfig.defaults`: flash/PSRAM, CPU, power management, core dump, LVGL options.
- `partitions.csv`: nvs, phy_init, 8 MB app, 64 KB core dump, 7 MB storage (unused so far).
- `dependencies.lock`: pinned component versions.

## Boot sequence (`app_main`)

1. **Reset diagnostics.**
   - Read the reset reason.
   - Update the restart counter (`RTC_NOINIT_ATTR`, survives resets but not a power-on).
   - Print the diagnostics snapshot saved before the last reset.
2. **Battery check before the display starts.** `battery_init()`, then `battery_read()`. If the battery is critical, request power-off every 2 s until it takes effect, or start normally if USB is connected. This prevents a brownout loop.
3. **Time and settings.**
   - Set `TZ`.
   - `seed_time()` reads the RTC. If the RTC is invalid, it falls back to the compile timestamp.
   - The result (`time_known`) is passed to the Wi-Fi module.
   - `settings_load()` initialises NVS and reads the saved brightness and timeout.
4. **Display.**
   - `bsp_display_start()` initialises QSPI, the panel, touch, I²C and the LVGL task.
   - `use_tickless_lvgl_clock()` replaces the port's 5 ms tick timer with an `esp_timer`-based clock.
5. **UI, under the display lock.**
   - `face_select()` creates the saved face on its own LVGL screen, which is then loaded
   - the first `battery_tick`/`face_tick`
   - LVGL timers: `face_tick` every 250 ms, `battery_tick` every 5 s
   - `screen_init()`
6. **`wifi_time_start(time_known)`**, which starts the sync task.

## Runtime structure

Execution contexts:
- **LVGL task** (from `esp_lvgl_port`): runs all LVGL timers. All drawing and all face, screen and battery logic happen here, so they are serialised by the display lock.
  - `face_tick` (250 ms):
    - Reads `gettimeofday`.
    - Calls `face_set_time`/`face_set_sync`/`face_set_battery` with a shared 1 Hz blink phase.
    - Skipped while the screen is dark.
  - `battery_tick` (5 s, also while dark):
    - Reads the PMU and caches the result for the face.
    - Tracks the unplugged run and saves the diagnostics snapshot.
    - Applies the critical-battery rule (two readings in a row). Power-off is then requested again every 5 s while the watch is still running, and cancelled if USB is connected. A note in NVS records the battery level and whether the first request failed.
    - Every 12th call (60 s) it logs diagnostics, including `esp_pm_dump_locks`.
  - `screen.c` `poll` (100 ms): edge-detects the BOOT button and checks `lv_display_get_inactive_time()` for timeout and touch-wake. While dark, it also calls `raise_check()`, which reads the accelerometer and returns true on a raise. Going dark clears the motion history (`raise_reset()`), so only a raise that starts after the screen went off counts.
  - `pages.c`:
    - Each page is its own LVGL screen with scrolling disabled, so a drag becomes a swipe.
    - Swipes are measured from the first touch point (`LV_EVENT_PRESSED`/`LV_EVENT_PRESSING`): 30 px sideways, and more sideways than vertical. LVGL's own gesture event isn't used; see [development.md](development.md).
    - A swipe loads the next or previous screen with a 160 ms slide. LVGL ignores touches during the slide.
    - Holding still on the face for 0.6 s (`LV_EVENT_LONG_PRESSED`, moved less than 15 px) switches to the next face and shows its name for 1.2 s on LVGL's top layer. `page_settings.c` owns the choice, so both ways of changing it save the same value.
    - A touch that starts while the screen is dark only wakes it.
    - A 1 s timer refreshes the visible page.
    - `on_screen_wake()` calls `pages_show_face()`, so the watch always wakes on the face.
    - After a swipe is recognised, `lv_indev_wait_release()` stops the same touch from also pressing a button.
    - The settings buttons ignore a tap unless the screen is awake and their page is showing, so the touch that wakes the screen never changes a setting.
- **`wifi_time` task** (priority 3): once a minute, decides whether a sync is due, then runs `sync_once()` (blocking, up to ~45 s).
- **Wi-Fi/LwIP/event tasks** (ESP-IDF).

Data flow:

```
AXP2101 ──I²C──► battery_read() ──► s_battery (cache) ──► face_set_battery()
                         │                └─► low-battery rule ──► face_show_low_battery() / battery_power_off()
                         └─► usb_power ──► wifi_time sync policy
PCF85063 ──I²C──► seed_time() ──► system clock ◄── SNTP (Wi-Fi) ──► ext_rtc_write()
system clock ──► face_tick() ──► face_set_time()
touch / BOOT ──► LVGL inactivity time / GPIO0 ──► screen.c poll ──► sleep / wake
```

## Screen and power state machine (`screen.c`)

| State | PM lock | LVGL timers | Panel | CPU |
|---|---|---|---|---|
| **Awake** | `NO_LIGHT_SLEEP` held | refresh 15 ms, touch read 15 ms | on, brightness 80 % | DFS 40–240 MHz |
| **Fading out** (300 ms) | held | unchanged | brightness ramps to 0 | DFS |
| **Dark** | released | refresh 1 s, touch read 100 ms | DISPLAY OFF + SLEEP IN | 40 MHz + automatic light sleep |
| **Waking** | acquire lock | restore periods | SLEEP OUT, 120 ms, DISPLAY ON | — |

- **Entering dark:** timeout without touch, or a BOOT press.
- **Waking:** a touch (inactivity time < 200 ms) or a BOOT press. On wake:
  1. `on_screen_wake()` in `main.c` refreshes battery and time, with no flip animation.
  2. The screen is invalidated.
  3. Brightness fades in over 120 ms.
- **USB connected:** `CONFIG_USJ_NO_AUTO_LS_ON_CONNECTION` keeps the chip out of light sleep, so logging and flashing keep working.

### LVGL clock

`esp_lvgl_port` normally advances LVGL's tick from a periodic 5 ms `esp_timer`. That wakes the CPU 200 times a second and all but prevents light sleep. `main.c` instead:
1. Sets `lv_tick_set_cb()` to read `esp_timer_get_time()`, which stays correct across light sleep.
2. Calls `lvgl_port_stop()` to stop the tick timer.
3. Re-enables LVGL's timers with `lv_timer_enable(true)`, because `lvgl_port_stop()` also pauses them.

### Panel handle access

The BSP doesn't expose the `esp_lcd` panel handles. `screen.c` reads them from the start of the LVGL display's driver data, mirroring the leading fields of `lvgl_port_display_ctx_t` in esp_lvgl_port 2.x. It sanity-checks the fields and disables panel sleep if they look wrong. This depends on esp_lvgl_port internals; see Known limitations in [development.md](development.md).

## Wi-Fi time sync policy (`wifi_time.c`)

The task checks every 60 s:

| Power source | Sync when |
|---|---|
| USB | once after plug-in (failed attempts retried every 5 min), then every `CONFIG_WATCH_RESYNC_HOURS` (default 6) |
| Battery | only if the RTC had no valid time, every 30 min until it succeeds |

`sync_once()`:
1. Starts Wi-Fi and waits up to 30 s for an IP address.
2. Starts SNTP and waits up to 15 s.
3. Stops Wi-Fi.

On success, the time is written to the RTC. The module counts attempts, failures, radio-on time and the last disconnect reason. All long delays use a 64-bit ms-to-tick conversion; see [development.md](development.md).

## Diagnostics

| What | Where | Survives |
|---|---|---|
| Reset reason, restart counter | `RTC_NOINIT` variables, logged every 60 s | resets, not power-on |
| Battery run (start %, last %, minutes), Wi-Fi stats, `esp_pm_dump_locks()` text (1,200 B) | `RTC_NOINIT saved_diag_t`, updated every 5 s, PM text every 60 s, printed once at next boot | resets, not power-on |
| Crash dump (ELF) | `coredump` flash partition | everything; read with `idf.py coredump-info` |

USB-Serial-JTAG stops responding after light sleep. The workflow after a test on battery is therefore:
1. Plug in USB.
2. Reset the watch.
3. Read the boot log.

## Watch faces

Each face fills in a `face_ops_t` table. `face_select()` creates a face on its own LVGL screen the first time it's used and keeps it, so switching back is immediate. `face.c` remembers the latest time and battery values and hands them to a newly picked face, so it never appears empty. Every update compares against the previous value and only touches LVGL objects that changed, so a steady face triggers no redraws.

- **`face_flip.c`**:
  - Two split-flap cards (HH, MM). Each card has separate top and bottom halves.
  - On change, the old top flap collapses (`transform_scale_y`) and the new bottom flap swings down, 170 ms per half.
  - Numerals are rendered with Tiny TTF from the embedded Ubuntu Medium font, at 160 px.
  - The glow is 8 offset, low-opacity copies drawn in a draw-event callback. LVGL's blur would band across the 20-line draw strips.
  - Shows the date at the top and the battery percentage at the bottom. The battery figure blinks at ≤ 15 %.
  - Has no Wi-Fi status indicator.
- **`face_segment.c`** (two faces):
  - Works like the Nixie face: each character is stored as a map of distances to the edge of its segments (985 KB in all), combined into one picture and coloured through tables. The colours are the same as Nixie's.
  - Digits have 7 segments and letters 14. Unlit segments stay faintly visible.
  - Shows HH:MM, the date, a battery symbol with five bars, the percentage (blinking at ≤ 15 %) and a bolt while charging.
  - The Backlight face multiplies a stored brightness map by the darkness of the segments and of their shadow, 2 px right and 3 px down.
  - The picture is painted once a minute (about 50 ms glowing, 110 ms backlit, measured on the watch) and fades in over 300 ms. When only the battery changes, just that part is painted.
  - The two faces share their buffers in PSRAM, as only one is shown at a time.
  - Has no Wi-Fi status indicator.
- **`face_decimal.c`**:
  - A day has 10 decimal hours of 100 minutes of 100 seconds. 10 is at the top (midnight) and 5 at the bottom (noon).
  - The hour hand turns once a day, the minute hand every 2 h 24 min and the second hand every 86.4 s, moved four times a second.
  - One object draws all three hands. When a hand moves, only the area it left and the area it entered are redrawn, and tick marks outside the current 20-line strip are skipped.
  - Normal time is shown above the dial, and the date and battery percentage below it, clear of the hands.
  - Has no Wi-Fi status indicator.
- **`face_24h.c`**:
  - The hour hand goes round once a day, with midnight at the top and noon at the bottom. The minute hand goes round once an hour, and the exact time is shown in digits.
  - The ring shows day, civil, nautical and astronomical twilight, and night. The bands are worked out from the sun's declination and the equation of time when the date changes, for the latitude and longitude set in menuconfig.
  - Each band is centred on solar noon and drawn over the darker one, so days without night, or with sunset after midnight, need no special handling.
- **`face_nixie.c`**:
  - Each digit is stored as a map of 174 × 260 bytes: the distance from every pixel to the nearest lit line (498 KB for all digits and the colon).
  - `neon.h` lays the four digits and the colon over each other, keeping the smallest distance, so their glows join up. A table then turns distance into colour, with dithering so that the glow shows no bands. This takes 30 ms on the watch.
  - The colour is the minute of the day modulo 8. The new picture is painted into a second buffer in PSRAM and the old one fades out over it in 300 ms. The lines at the edge and the texts change colour in one step, because fading them would redraw the whole screen for every frame.
  - On the hour, all digits run through 0–9 once.
- **`face_lazy.c`**:
  - Shows the time to the nearest five minutes in words, and a remark. A new remark is picked when the screen wakes and when the words change.
  - Remarks are in a table with hours, weekdays and daylight conditions. A low battery, or a second look within a minute, takes over from the table. The same remark is never picked twice in a row.
- **`face_pacman.c`** (two faces):
  - A track is a closed loop of steps, walked once a minute. Every other step has a dot, where Pac-Man's mouth is closed; on the steps between them it's open. The dots return at the full minute.
  - Pac-Man: 60 steps and 30 dots, equally far apart along the visible edge of the screen (1 px in, corner radius 114 px).
  - Maze: 120 steps and 60 dots on a single winding path that never crosses itself. The walls are drawn at a fixed distance on both sides of it. Two ghosts follow 4 and 7 seconds behind, and turn blue for 5 seconds after each of the four big dots.
  - Each face keeps one picture in PSRAM (402 KB). At each step only the places that Pac-Man and the ghosts leave and enter are painted and sent to the screen. Filling in all the dots again took 25–73 ms on the watch.
  - Has no Wi-Fi status indicator.
