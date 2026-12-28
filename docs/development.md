# Development log, decisions and limitations

This summarises the Git history (17 Nov – 28 Dec 2026) and the tests recorded in it. Commit hashes are given so each claim can be checked against the code and the commit message.

## Timeline

| Date | Commit | Change | Hardware verification recorded |
|---|---|---|---|
| 17 Nov | 0a48b65 | ESP-IDF + LVGL project on the Waveshare BSP, first clock face | — |
| 17 Nov | 6db3385 | `env.bat` for cmd; PowerShell execution-policy workaround | boots and runs on COM5 |
| 17 Nov | 16f62c7 | Wi-Fi + SNTP sync task, radio off between syncs | time synced ~3 s after boot |
| 17 Nov | 032a143 | AXP2101 battery driver | USB charging, 4192 mV, 100 % |
| 17 Nov | 6fb8c41 | Screen sleep/wake; first attempt at the SPI flush errors | 5 sleep/wake cycles; fix later found ineffective |
| 17 Nov | 3bbb1da | PCF85063 RTC driver; second SPI fix attempt | RTC within 1 s of NTP after reboot and ~90 s power-off |
| 17 Nov | 5c8b10f | Revert buffer swap (stale pixels); 20-line BSP draw buffer | no leftover pixels, no SPI errors across 5 wakes |
| 17 Nov | 2790b84, 6cf145d, e30a7a6 | Seven-segment LCD face, colour and legibility revisions | revised after viewing on the watch (not recorded in commit messages) |
| 18 Nov | 836a832 | Light sleep while dark; low-battery shutdown | 6 sleep/wake cycles on USB; light sleep not yet tested on battery |
| 18 Nov | 83f89ae | Fix false wake in light sleep; restart counter; core dump | sleep/wake by timeout, tap, BOOT on battery; 0 restarts over ~2 h |
| 18 Nov | 4b1867d | Split-flap face (now default) | boots clean, animation checked |
| 19 Nov | 9a10a08 | Fix 2-minute Wi-Fi resync; remove LVGL 5 ms tick; battery diagnostics | light sleep 88 %, ~8 %/h |
| 19 Nov | 1f6996b | Panel SLEEP IN; DFS-only CPU while screen on; charge-only Wi-Fi | 100 → 87 % in 236 min, light sleep 97 % |
| 28 Nov | fbd2ca6 | Swipe navigation between pages; STATUS page | swipes, slide animation and wake-to-face checked on the watch |
| 28 Nov | c8a8426 | SETTINGS page: brightness and screen timeout, saved in NVS | changes apply at once and survive a restart |
| 28 Nov | 47324d6 | Raise-to-wake (QMI8658), on/off in SETTINGS | axis sign measured (z = −1026 mg face up); raises detected on the wrist, no false wakes |
| 26 Dec | 1c99635 | Low-battery shutdown retries, no hang at boot, note in flash | **not yet tested** (needs a full discharge) |
| 26 Dec | 3bda4e2 | Decimal-time face; watch face chosen in SETTINGS | face checked on the watch; angle maths tested on a PC over a full day |
| 26 Dec | 02a1fe1 | Own swipe detection instead of LVGL's gestures | swipes clearly more reliable by hand |
| 26 Dec | 00f7d72 | 24-hour daylight face; Nixie face | both checked on the watch; sun times compared with NOAA's formulas on a PC |
| 26 Dec | 8b822c4 | Workaround for a crash in LVGL's circle cache | call replaced (checked in the binary); crash seen once, can't be reproduced on demand |
| 26 Dec | fa1b7d2 | Wandering hours face | checked on the watch; change of hour seen only in a PC preview |
| 26 Dec | b4a5023 | Hold the watch face to change it | checked on the watch |
| 26 Dec | 661b5e2 | Lazy watch face | checked on the watch; phrases and remarks tested on a PC |
| 26 Dec | 1aa0810 | Block heap corruption by the BSP; face data in PSRAM; shared fonts | heap check ok at boot; faces changed by hand without trouble; memory use after changing faces **not measured** |
| 27 Dec | 0a5d861 | 24-hour face redesigned: moon phase, daylight ring, minute hand, day length | look checked on the watch; on a PC, 10 new and full moons within 15 min, and 21 moonrises and moonsets within 2 min of US Naval Observatory times |
| 27 Dec | af0c8f8 | Edge face; visible screen outline measured | outline measured by eye with a temporary test screen; look checked on the watch; track positions compared with a separate calculation on a PC |
| 27 Dec | a19c35e | Nixie face redesigned: no tubes, a new colour each minute, lines along the edge | look checked on the watch; painting measured at 30 ms; all eight colours drawn on a PC with the same code |
| 27 Dec | 1594e0f | LCD face replaced by the Segment and Backlight faces; allocations over 64 bytes to PSRAM | look checked on the watch; painting tested on a PC; heap ok and 142 KB internal RAM free (largest block 40 KB) after opening all nine faces |
| 28 Dec | 191b385 | Edge and Wander faces replaced by the Pac-Man and Maze faces | look checked on the watch; on a PC, dots counted and step-by-step painting identical to full painting for every step of a minute |

## Troubleshooting case studies

### 1. Intermittent SPI flush failures (three attempts)

- **Symptom:** after waking, or when the battery label changed, parts of the screen weren't redrawn. The log showed `spi transmit (queue) color failed`.
- **Attempt 1 (6fb8c41):** move the LVGL draw buffer to internal DMA RAM using `bsp_display_start_with_config()` buffer flags. It seemed to work at first. It was later found to have no effect, because the BSP ignores those flags.
- **Analysis (3bbb1da):** the BSP allocates a 410×100 draw buffer (82 KB) in PSRAM. The SPI driver can't DMA from PSRAM, so each flush allocates an internal bounce buffer of the same size. The largest free internal DMA block measured 81,920 bytes, just under what a full-height flush needs.
- **Attempt 2 (3bbb1da):** replace the buffer after start with a 40-line internal buffer via `lv_display_set_buffers()`. That stopped the errors, but left stale pixels on screen. The root cause of the stale pixels was not found, so the change was reverted.
- **Fix (5c8b10f):** set the BSP's own `CONFIG_BSP_DISPLAY_LVGL_BUF_HEIGHT=20`. That makes 16 KB per flush, which always fits. Verified: no errors and no artefacts; largest free DMA block 100 KB.
- **Trade-off:** more, smaller flushes per frame, at the cost of a little throughput. The flip animation remained smooth on the watch.

### 2. Battery ran flat overnight, then a reset loop

- **Symptom (836a832):** left overnight, the watch was found flat. Each BOOT press then flashed the screen and reset.
- **Cause:** the CPU stayed at 240 MHz with the screen dark. Near empty, lighting the panel pulled the supply below the brown-out threshold.
- **Fix:**
  - ESP-IDF power management with tickless idle and automatic light sleep while dark.
  - A critical-battery rule: on battery, ≤ 3 % or < 3.35 V on two readings 5 s apart. It shows "LO" and then requests an AXP2101 soft power-off.
  - The same rule is checked at boot, before the display starts.

### 3. False wake in light sleep (ESP32-S3 errata workaround)

- **Symptom (83f89ae):** on battery, the screen faded out and woke again immediately.
- **Cause:** on the ESP32-S3, tickless idle forces `PM_SLP_DISABLE_GPIO`, which isolates all GPIOs during light sleep. Isolating the touch INT line (GPIO38) and the shared I²C bus (GPIO14/15) produced an edge that looked like a touch.
- **Fix:** exempt those pins, and the LCD/touch control lines, with `gpio_sleep_sel_dis()`. Verified: 0 restarts over ~2 h.

### 4. Battery drain 10–12 %/h, diagnosed with on-device instrumentation

- **Problem:** USB-Serial-JTAG stops working after light sleep, so nothing can be logged live during a battery test.
- **Instrumentation added (9a10a08):**
  - PM profiling: time per power mode, lock hold times, sleep counts.
  - Battery start/end % and duration per unplugged run.
  - Wi-Fi attempts, failures and radio-on time.
  - A snapshot of all this in `RTC_NOINIT` memory, printed after a USB-triggered reset.
- **Findings:**
  - `pdMS_TO_TICKS(6 h)` computes `21,600,000 × 1000` in 32 bits. The value wraps, giving a delay of ~125 s, so Wi-Fi synced every 2 minutes instead of every 6 hours. **Fix:** a 64-bit conversion (`ms_to_ticks`).
  - `esp_lvgl_port`'s 5 ms periodic tick timer woke the CPU 200 times a second. **Fix:** LVGL reads its clock from `esp_timer` through `lv_tick_set_cb()`, and the port's timer is stopped.
- **Result:** light sleep 88 % of the time, 1 Wi-Fi sync, but drain still ~8 %/h.

### 5. Remaining drain: panel, CPU lock and Wi-Fi policy

- **Analysis:** the statistics showed significant time with the screen on, during which a `CPU_FREQ_MAX` lock held 240 MHz. Brightness 0 also leaves the AMOLED controller running.
- **Changes (1f6996b):**
  - **Panel sleep:** DISPLAY OFF + SLEEP IN while dark. This needed the panel handles, which the BSP doesn't expose; see Known limitations.
  - **CPU:** the `CPU_FREQ_MAX` lock was removed, so DFS raises the frequency only while there is work.
  - **Wi-Fi only while charging:** the watch is charged daily and the RTC holds time between charges.
- **Result:** 100 % → 87 % over 236 min, untouched. That is ≈ 3.3 %/h, with light sleep 97 % of the time, 208,254 light-sleep entries and 0 rejected.
- **Follow-up (user observation, 22 Nov):** with normal wear, the watch was at 10 % at 11:00, about 2 days after being unplugged. That is ≈ 1.5–1.9 %/h, assuming it started at 100 %. So the 4-hour figure overstated the long-run drain, probably because the gauge drops faster near full charge. The exact start %, end % and duration are recorded on the device but have not been read out yet.

### 6. Watch stuck after running flat (partly explained)

- **Symptom:** the battery ran out. With USB connected again, the screen showed only green and white. The chip was visible on USB but sent nothing, not even boot messages after a reset over USB. A full power-off with PWR fixed it.
- **First theory, from code review:** the low-battery shutdown was at fault. Two real faults were found there: power-off was requested once and never retried, and at boot a failed request would hang the watch before the display was set up. Both were fixed (1c99635), but nothing showed that they had caused this.
- **Evidence found later:** the log mentioned a core dump in flash. It contained a time sync from 10:42 that morning, shortly before the fault was reported, and its addresses matched a rebuild of the firmware in use then (47324d6).
- **What crashed:** a LoadProhibited exception in LVGL's `get_next_line()` (`lv_draw_sw_mask.c`), called from a rounded rectangle fill in a drawing thread. The registers show that the circle-cache entry had been zeroed. The only code found that zeroes it is `lv_draw_sw_mask_cleanup()`, which runs after every refresh without checking for entries in use.
- **Workaround (8b822c4):** the linker replaces that cleanup with an empty function. The cache has four small entries that are reused, so it doesn't need clearing.
- **Still unknown:** why the refresh ended while a thread was still drawing, and why the watch stayed stuck instead of restarting normally after the crash.

### 7. Swipes often ignored

- **Symptom:** left/right swipes between pages often did nothing.
- **Cause, found in LVGL's source (`indev_gesture()`):**
  - The movement sum is reset whenever a single reading moves less than 3 px on both axes, so a slow or uneven swipe never reaches the 50 px limit.
  - The direction is decided once, when the limit is reached. A swipe that starts slightly up or down is reported as vertical, and the rest is ignored.
- **Fix (02a1fe1):** `pages.c` measures the distance from the first touch point and accepts 30 px sideways if that is more than the vertical distance, at any speed.
- **Remaining limit:** LVGL ignores touches while a page slides. The slide was shortened from 220 to 160 ms, but a second swipe started during it can still be missed.

### 8. Screen stopped updating after changing faces, then a restart loop

- **Symptom:** the screen failed while changing watch faces. The firmware was still running, but every strip of a full redraw logged `spi transmit (queue) color failed`.
- **Probable cause:** each flush needs a 16 KB internal DMA block. Each visited face stays in memory with its own fonts and glyph caches, and `malloc()` put blocks up to 16 KB in internal RAM. The glyphs of all faces come to an estimated 210 KB, against about 250 KB free at boot, before Wi-Fi. Free memory at the time of the failure was not recorded.
- **Fix, first attempt:** `heap_caps_malloc_extmem_enable(256)` at start sends larger blocks to PSRAM, and `dial_font()` shares fonts of the same size. The watch then crashed at every boot, while walking the heap for a log line.
- **Cause of the boot crash:** the core dump had a code address, `lvgl_port_flush_rgb_vsync_ready_callback`, where a heap block size should be. The BSP adds this SPI display with `lvgl_port_add_disp_rgb()`. That casts the driver's 76-byte `sh8601_panel_t` to a 320-byte `esp_rgb_panel_t` and writes 20 bytes at offset 272, outside the allocation. The same call was made at every earlier start, with no visible effect at boot.
- **Fix:** the linker replaces `esp_lcd_rgb_panel_register_event_callbacks()` with a function that does nothing (`lib_fixes.c`). There is no RGB panel, so the callbacks were never used.
- **Checked:** the replacement is in the binary, the watch boots, and the heap check passes at boot with the first face. The faces were then changed by hand without trouble.
- **Checked later (1594e0f):** the first recording of all faces was empty, because USB serial had stopped after light sleep. A second one, after lowering the limit from 256 to 64 bytes, covered all nine faces: heap ok at every change, and internal DMA RAM went from 257 KB free (largest block 144 KB) at start to 197 KB after a Wi-Fi sync and 142 KB (largest block 40 KB) at the end. A screen transfer needs 16 KB.
- **Possible link:** this corruption may have played a part in the crash in case 6. That is not proven.

## Design decisions and trade-offs

| Decision | Reason | Cost / limitation |
|---|---|---|
| Light sleep, not deep sleep | wake in milliseconds, RAM and display state kept | higher sleep current than deep sleep; deep sleep would mean a full reboot (~0.5–1 s) on every wake |
| Wi-Fi sync only while charging | radio is the largest single consumer; the device is charged daily | RTC drift between charges is not corrected; drift not yet measured |
| RTC stores UTC | DST and timezone changes never need an RTC write | — |
| Own minimal AXP2101/PCF85063 drivers instead of a library | only a few registers needed; behaviour fully visible | covers only the features used |
| 20-line draw buffer | always fits the internal DMA bounce buffer | more flush overhead per frame |
| All faces compiled in, created on first use | switch on the watch without reflashing | more flash; each face used stays in memory until restart, mostly in PSRAM |
| Raise-to-wake by polling at 10 Hz, not by IMU interrupt | the BSP defines no IMU interrupt pin; the chip already wakes at 10 Hz for touch, so polling adds little | an unconfirmed small cost per wake-up; using the QMI8658's own motion interrupt would need the INT wiring |
| Face, brightness, timeout and raise-to-wake on the watch, other settings in menuconfig | the most-changed settings first; NVS writes debounced (3 s) to limit flash wear | timezone, NTP server and resync interval still need a reflash |
| Flash configured as 16 MB of 32 MB | matches Waveshare's demo configuration | half the flash unused |

## Testing method

- All testing was done on the physical watch: functional checks (boot, sync, sleep/wake by timeout, touch and BOOT, visual checks of the faces), plus battery runs.
- A battery run went like this:
  1. Charge to 100 %.
  2. Unplug, and note the time and %.
  3. Leave the watch untouched, or use it normally.
  4. Plug in, reset over USB, and read the saved diagnostics from the boot log.
- The decimal-time, sun and moon maths, the lazy face's words (`decimal_time.h`, `sun.h`, `moon.h`, `lazy_text.c`), the track along the edge of the glass (`screen_shape.h`), the Pac-Man faces (`pacman.h`), the Nixie digits (`neon.h`) and the segment faces (`segment.h`) were checked with small PC programs that aren't in the repository. There are no automated tests in the project.

## Known limitations

- **Battery figures use the AXP2101 fuel gauge:** 1 % resolution, possibly non-linear near full charge, and every run so far started at 100 %. They are single runs, not averages. No direct current measurement has been made. Battery life (about 2.5 days with normal use) is estimated from one 2-day observation, not from a full discharge.
- **USB serial stops responding after light sleep** until the chip is reset. It occasionally needs a PWR power-cycle, which clears the saved diagnostics.
- **Panel handle access is fragile:** `screen.c` reads the panel handles by mirroring the start of esp_lvgl_port 2.x's internal `lvgl_port_display_ctx_t`. A component update could change that layout. There is a sanity check that disables panel sleep if the handles look wrong.
- **The low-battery power-off is unproven:** it has not been seen to work, and the retry logic has not been through a full discharge.
- **The LVGL crash is worked around, not explained** (see 6 above).
- **Some hardware is unused:** audio and microSD aren't used, and only the IMU's accelerometer is used (not the gyroscope or pedometer).
- **Raise-to-wake is tuned from one person's test:** the thresholds (300/600 mg, 1.5 s, 200 ms) were tested briefly on one wrist. Its battery cost hasn't been measured.
- **No face shows the Wi-Fi status.** The STATUS page does.
- **The remaining standby drain is not broken down:** after the fixes, the ESP32-S3 itself sleeps 97 % of the time. The rest of the board (panel rail, touch, PSRAM, IMU, audio) hasn't been measured or switched off.
- **Comment inconsistency in `main.c`:** the comment above the restart diagnostics says they are printed every 30 s; the code logs them every 60 s.
