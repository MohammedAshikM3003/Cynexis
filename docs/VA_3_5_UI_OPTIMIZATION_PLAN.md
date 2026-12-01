# CYNEXIS — VA-3.5 UI Memory, Screen Lifecycle and Performance Optimization Plan

**Status:** Audit & Design Complete — Awaiting Explicit Approval Before Production Firmware Modifications  
**Date:** 2026-12-01  
**Target Firmware:** `Firmware/Display` (`[env:esp32dev]`, `ESP32-D0WD-V3`, no PSRAM, `320 KB` RAM)  
**Authorized Network:** `WhiteShadow` (`192.168.137.1`, TCP `:8765` audio, TCP `:8766` events)

---

## 1. Executive Summary

Subsystem bisection across VA-3.4.8 (`esp32dev_net_diag`), VA-3.4.9 (`stage_b`, `stage_c`, `stage_d`), and VA-3.4.10 (`stage_d2`) isolated the production `Audio TX stalled` / `[MIC] TCP connection reset (tx stall timeout)` failure to **UI-induced internal DMA-capable heap exhaustion and LVGL rendering stalls** when all production screens are eagerly allocated at boot:

- **Stage A/B/C (No LVGL/TFT):** Passed `12.16 MB` (`72/72` synthetic utterances) and `7/7` real-mic utterances with `0` `EAGAIN`s and `110,644 B`–`149,904 B` free DMA-capable RAM.
- **Stage D (Full Production UI):** Reproduced the exact TCP TX stall on Utterance #3 (`eagain=135`, `max_stall_ms=1099`, `ring_hwm=11/50`). `ESP.getFreeHeap()` showed `49,628 B`, but **`MALLOC_CAP_DMA` / `MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT` had only `4,052 B` free (`largest=1,716 B`)**, and `lv_timer_handler()` blocked Core 1 for up to **`340 ms`** (`max_loop_ms=427 ms`).
- **Stage D2 (Home + Assistant Only):** Skipping pre-creation of `Rover`, `Arm`, and `Apps` reclaimed **`~60.25 KB`** of internal DMA-capable RAM (`POST_WIFI dma=76,092 B`, `largest_dma=73,716 B`; active TX `dma=70,076–74,080 B`), and all `6` tested real-mic utterances + `20` Home↔Assistant navigation cycles (`diff=0 B`) passed with **`eagain=0`** and **`max_stall_ms=1 ms`**.

This plan defines a **lazy-loading screen lifecycle manager** and **bounded LVGL rendering optimizations** that preserve every CYNEXIS screen, visual asset, animation, and feature while maintaining steady-state DMA-capable heap well above `32 KiB` (`~60–75 KiB` target).

---

## 2. Stage D2 Final Results (Observed So Far)

**Build (`esp32dev_net_diag_stage_d2`):** `SUCCESS` (`94.75s`, `0` errors), RAM `33.8%` (`110,592 B / 327,680 B`), Flash `44.2%` (`1,389,477 B / 3,145,728 B`).

**Observed Physical Results on `COM5` + `stt_tcp_drain_test.py` (`WhiteShadow`):**
- **Boot & Per-Screen DMA Heap (`MALLOC_CAP_DMA`):**
  - `PRE_INIT`: `heap=234,728 B`, `int=189,152 B`, `dma=189,152 B`, `largest_dma=110,580 B`
  - `POST_I2S_EVT`: `heap=201,144 B`, `dma=155,568 B` (`-33,584 B`)
  - `POST_DISP`: `heap=196,496 B`, `dma=150,920 B` (`-4,648 B`)
  - `POST_HOME`: `heap=187,136 B`, `dma=141,560 B` (`delta_dma = -9,360 B`)
  - `POST_ASSISTANT`: `heap=175,768 B`, `dma=130,192 B` (`delta_dma = -11,368 B`)
  - `POST_UI` (includes boot anim): `heap=171,188 B`, `dma=125,612 B` (`~4,580 B` boot screen)
  - Post-boot cleanup (`6.0s`): `heap=125,684 B`, `dma=80,108 B` (`+4,468 B` reclaimed)
  - `POST_WIFI`: `heap=121,668 B`, `dma=76,092 B`, `largest_dma=73,716 B`
- **Voice & Navigation Checks Observed (Final Phase A Sign-off):**
  - `19` completed utterances acknowledged (`16` consecutive successful utterances `rid 5–20`, `867,840 B` completed PCM audio).
  - `rid 21` was intentionally cancelled via MIC OFF (`14,080 B` discarded — expected user cancellation, not a network failure).
  - Counters: **`EAGAIN = 0`**, **`TX failures = 0`**, **`Ring-buffer overflows = 0`**, **`Ring HWM = 6/50`**, **`Max TX stall = 1 ms`**.
  - Memory during full soak: **`Lowest DMA heap = 53,644 B`**, **`Smallest DMA block = 51,188 B`**.
  - Timing: **`Max LVGL = 304 ms`**, **`Max loop = 384 ms`**.
  - `D2-6` (`NAV20` — 20 Home ↔ Assistant cycles): `start_dma=63,492 B`, `end_dma=63,492 B`, **`diff=0 B`** (`0` leak).
  - Wi-Fi disconnect counter: `disc=6` during initial WPA connect before IP acquisition (documented baseline behavior), `0` post-IP disconnects observed in pasted logs. *(Note: raw 5-min soak / WinError 10054 / 5 MIC OFF/ON log lines were summarized by user sign-off rather than pasted verbatim.)*

---

## 3. Root-Cause Evidence and Remaining Uncertainties

1. **Confirmed Memory Delta:** Stage D (`dma=4,052 B`, `largest=1,716 B`) vs Stage D2 (`dma=70,076–74,080 B`, `largest=65,524 B`). On ESP32 without PSRAM, `ESP.getFreeHeap()` includes `45,576 B` of non-DMA/non-internal-8bit memory, masking severe DMA-capable heap starvation.
2. **Confirmed LVGL Blocking:** `lv_timer_handler()` took `256–340 ms` during full-screen transitions/boot switch in both Stage D and Stage D2.
3. **Remaining Uncertainties:**
   - Exact per-screen runtime RAM breakdown of `Rover`, `Arm`, and `Apps` individually (summed `~60.25 KB` combined in Stage D vs D2; individual deltas to be logged during Phase H).
   - Whether `256–340 ms` `lv_timer_handler()` spikes can still cause occasional `EAGAIN` under `WhiteShadow` RF contention during a `5`–`10` min soak even with `70 KB` DMA headroom, and how much of that `256–340 ms` is SPI pixel flush (`TFT_eSPI::pushColors`) vs LVGL object layout/draw.
   - A specific low-level Wi-Fi/lwIP internal allocation failure is **not** claimed as directly proven; rather, severe DMA-capable heap exhaustion (`4,052 B` free, `1,716 B` largest) + `340 ms` loop stalls strongly implicate UI memory pressure and scheduling latency.

---

## 4. Existing Screen Architecture (Read-Only Audit)

- **Entry & Main Loop ([main.cpp](file:///D:/Cynexis/Firmware/Display/src/main.cpp)):**
  - `setup()` calls `inmp441_test_setup()`, `assistant_conv_setup()`, `touch_hardware_init()`, `display_init()`, `touch_lvgl_init()`, `ui_init(sys_status)`, `time_manager_init()`.
  - `loop()` calls `inmp441_test_loop()`, `assistant_conv_loop()`, `lv_tick_inc()`, `lv_timer_handler()`, `time_manager_update()` -> `ui_home_update_clock()`, `delay(5)`.
- **Screen Manager ([ui.h](file:///D:/Cynexis/Firmware/Display/src/ui/ui.h), [ui.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui.cpp)):**
  - `ui_init()` eagerly creates `screen_home`, `screen_rover`, `screen_arm`, `screen_apps`, `screen_assistant`, then calls `ui_boot_start(screen_home)`.
  - `ui_switch_to(ScreenId)` calls `lv_scr_load(...)` on pre-allocated screens; `SCREEN_CAMERA`..`SCREEN_CALIBRATION` log pending implementation.
- **Display & LVGL Config ([display.cpp](file:///D:/Cynexis/Firmware/Display/src/display/display.cpp), [platformio.ini](file:///D:/Cynexis/Firmware/Display/platformio.ini)):**
  - `TFT_eSPI` (`320x240`, `SPI_FREQUENCY=27000000`, `SPI_READ_FREQUENCY=20000000`, `SPI_TOUCH_FREQUENCY=2500000`).
  - Single draw buffer `static lv_color_t buf[SCREEN_WIDTH * 10]` (`6,400 B` static BSS).
  - `LV_MEM_CUSTOM=1` (LVGL allocates directly from ESP32 heap via `malloc`/`free`).

---

## 5. Per-Screen Memory Allocation Breakdown

| Component / Screen | Runtime DMA Heap Impact | Assets & Static Buffers | Timers / Persistent Globals |
| :--- | :---: | :--- | :--- |
| **Flash Assets (`src/ui/assets/*.c`, `cynexis_wallpaper.c`)** | `0 B` runtime heap | `.rodata` in Flash (XIP, `const lv_img_dsc_t`) | No runtime image decode cache |
| **Display Draw Buffer (`display.cpp`)** | `0 B` heap | `6,400 B` static BSS (`buf[320*10]`) | `disp_drv`, `draw_buf` static |
| **I2S + Event + STT (`inmp441_test`, `assistant_conversation`)** | `33,584 B` | `50`-frame ring + I2S `8x512` DMA | `g_stt_sock`, `g_evt_client`, `g_conv_msgs` |
| **Boot Screen (`ui_boot.cpp`)** | `~4,580 B` (temporary) | Flash fonts only | `boot_timer` (`20 ms`, deleted at `6.0s`), `scr_boot` (`lv_obj_del_async`) |
| **Home (`ui_home.cpp`)** | **`9,360 B`** (measured) | `cynexis_wallpaper`, icons in Flash | `lbl_hour/min/day/date`, `card_rover/control/status`, `widget_*` |
| **Assistant (`ui_assistant.cpp`)** | **`11,368 B`** (measured, + bubbles) | Icons in Flash | `wave_timer` (`120 ms`, **persistent**), `kb_overlay`, `lv_kb`, `chat_list` (`~4-5` objs/msg) |
| **Rover + Arm + Apps (`ui_rover.cpp`, `ui_arm.cpp`, `ui_apps.cpp`)** | **`~60,248 B` combined** (hidden!) | Icons + `cynexis_wallpaper` in Flash | `ui_rover.cpp` (901 lines), `ui_arm.cpp` (697 lines), `ui_apps.cpp` (13 app cards + wallpaper) |
| **Wi-Fi Stack (`time_manager_init`)** | `49,520 B` | lwIP/PHY/WPA2 buffers | `WiFi`, SNTP |

---

## 6. Boot Animation Resource Lifecycle (Phase C Audit)

Inspection of [ui_boot.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui_boot.cpp#L115-L133) shows:
1. `ui_boot_start(next_screen)` creates `scr_boot`, loads it, and starts `boot_timer` (`20 ms`).
2. At `elapsed >= 6000 ms`, `boot_timer_cb` deletes `boot_timer` (`lv_timer_del`), calls `lv_scr_load(target_next_screen)`, and calls `lv_obj_del_async(scr_boot); scr_boot = NULL;`.
3. Stage D2 confirmed `+4,468 B` is reclaimed after the `6.0s` boot transition.

**Required Phase C hardening:**
- Explicitly null all child object globals in `ui_boot.cpp` (`bg_panel`, `logo_container`, `logo_icon`, `lbl_title`, `lbl_subtitle`, `init_container`, `lbl_init_status`, `bar_init`, `check_container`, `lbl_checks[5]`, `branding_container`, `lbl_ready_badge`, `target_next_screen = NULL`) when `scr_boot` is deleted.
- Log `PRE_BOOT`, `DURING_BOOT`, and `POST_BOOT_CLEANUP` DMA heap to confirm 100% reclamation.

---

## 7. Proposed Lazy-Loading Screen Architecture

Replace eager creation in `ui.cpp` with an explicit **Screen Lifecycle Manager**:
- **Registry Table:** Each `ScreenId` maps to `{ create_fn, destroy_fn, sync_fn }`.
- **Single Active Screen Policy:** Only **one** screen is resident in RAM during steady state (with temporary coexistence of outgoing + incoming screen only across `lv_scr_load()`):
  1. Validate target `ScreenId` has a valid `create_fn` (pending screens log and return without deleting current screen).
  2. If `target == active_screen`, no-op.
  3. Create `next_scr = entry.create_fn()` and verify non-null.
  4. Call `lv_scr_load(next_scr)`.
  5. Call `old_entry.destroy_fn()` (stops screen-owned timers/animations, nulls all static widget pointers) and `lv_obj_del(old_scr)` (or `lv_obj_del_async` if called from an LVGL event callback on `old_scr`).
  6. Update `active_screen_id = target`, `active_scr_obj = next_scr`.
- **Boot Sequence:** `ui_boot_start` creates `SCREEN_HOME` via the lifecycle manager at `6.0s` (or receives a callback to transition to `SCREEN_HOME`), then deletes `scr_boot`.

---

## 8. Persistent Application State Design

Screen destruction must never drop application state. Most state is already decoupled; remaining coupling will be cleanly separated:
- **Microphone & Audio TX ([inmp441_test.cpp](file:///D:/Cynexis/Firmware/Display/src/system/inmp441_test.cpp)):** Already owns `g_user_mic_enabled`, `g_capture_active`, `g_stt_awaiting_reply`, and `:8765` TCP TX. `ui_assistant_create()` will initialize `assistant_state.voice_listening = inmp441_is_enabled()` on creation.
- **Conversation & Events ([assistant_conversation.cpp](file:///D:/Cynexis/Firmware/Display/src/system/assistant_conversation.cpp)):** Already owns `g_conv_msgs` (up to 10 messages), `g_conv_version`, `:8766` socket, and state machine continuously in `loop()`, even when `screen_assistant == NULL`. On `ui_assistant_create()`, reset `g_rendered_conv_version = 0` and `g_rendered_ui_state = 255` so the chat history and status header reconstruct immediately.
- **Clock & Status ([main.cpp](file:///D:/Cynexis/Firmware/Display/src/main.cpp), [time_manager.cpp](file:///D:/Cynexis/Firmware/Display/src/system/time_manager.cpp)):** `g_time_data` and `sys_status` live in `main.cpp`. `ui_home_update_clock()` only updates LVGL labels when `ui_home_is_active()` / `lbl_hour != NULL`; `ui_home_create()` applies `g_time_data` immediately on creation.
- **Rover & Arm ([ui_rover.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui_rover.cpp), [ui_arm.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui_arm.cpp)):** `static RoverState rover_state` and `static ArmState arm_state` already persist in file scope; `ui_rover_create()` / `ui_arm_create()` reconstruct all widgets from those structs. Add `ui_rover_destroy()` / `ui_arm_destroy()` to null all static `lv_obj_t *` pointers.

---

## 9. LVGL Performance Findings & Optimization Plan

- **Observed:** `max_lvgl_ms = 256–304 ms` (`max_loop_ms = 332–384 ms`) in Stage D2 (`340 ms` in Stage D) during full-screen draws even with `53.6–76.1 KB` DMA headroom, confirming LVGL rendering latency is independent of heap pressure. `inmp441_test_loop()` runs before `lv_timer_handler()` in `main.cpp`.
- **Additional Optimization Findings (for Phase F / H7, untouched during H1–H2):**
  1. **Repeated clock updates when unchanged:** `ui_home_update_clock()` calls `lv_label_set_text` + `lv_obj_invalidate` on all 4 clock labels every `1s` even when hour/minute/day/date are unchanged.
  2. **High LVGL duration (`304 ms`) despite DMA headroom:** Full-screen flushes (`320x240` via `TFT_eSPI` at `27 MHz` SPI) still block Core 1 for `~256–304 ms`.
  3. **Conversation rendering memory growth:** `ui_assistant.cpp` creates `4–5` LVGL objects per message (`~45` objects at 10 messages) and calls `lv_obj_clean(chat_list)` + full rebuild on every `conv_version` change.
  4. **Invalid touch samples:** `[TOUCH] Invalid raw sample rejected (p.x:0, p.y:0, p.z:4095)` and high-`z` spikes (`p.z:5088..7910`) are already rejected by `touch.cpp` without crashing LVGL.
  5. **Potential I2S servicing delays during long LVGL operations:** `304–384 ms` `lv_timer_handler()` stalls reduce `inmp441_test_loop()` polling cadence (observed `zero_buf=15`, `short=17` in Stage D2 during `NAV20`), though `8x512` DMA + `MAX_READS_PER_LOOP=8` absorbed it without `ovf`.
- **Phase F Instrumentation (before optimizing):** Time `lv_timer_handler()`, `create_fn()`, `lv_obj_del()`, `my_disp_flush()` (`tft.pushColors`), `ui_home_update_clock()`, and `sync_conversation_list()`.
- **Targeted Optimizations (preserving visual quality):**
  1. **Stop background timers:** Delete `wave_timer` when leaving `SCREEN_ASSISTANT` (instead of running every `120 ms` across all screens).
  2. **Avoid redundant clock redraws:** `ui_home_update_clock()` currently calls `lv_label_set_text` + `lv_obj_invalidate` on all 4 labels every `1s` even when hour/minute/date haven't changed; update only changed fields.
  3. **Incremental Assistant chat updates:** Append only new messages when `msg_count` grows, using `lv_obj_clean` only on clear/rollover.
  4. **DMA SPI flush evaluation:** Measure `my_disp_flush()` duration (`320 * 10` lines at `27 MHz` SPI); evaluate `tft.initDMA()` / async flush only if `my_disp_flush()` dominates `max_lvgl_ms`.

---

## 10. Exact Production Files Requiring Modification

- [Firmware/Display/src/ui/ui.h](file:///D:/Cynexis/Firmware/Display/src/ui/ui.h) & [ui.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui.cpp) — Screen lifecycle manager (`ui_switch_to`, `ui_get_active_screen`, lazy create/destroy).
- [Firmware/Display/src/ui/ui_boot.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui_boot.cpp) & [ui_boot.h](file:///D:/Cynexis/Firmware/Display/src/ui/ui_boot.h) — Null child pointers on cleanup; transition via `ui_switch_to(SCREEN_HOME)`.
- [Firmware/Display/src/ui/ui_home.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui_home.cpp) & [ui_home.h](file:///D:/Cynexis/Firmware/Display/src/ui/ui_home.h) — Add `ui_home_destroy()`, change-only clock updates.
- [Firmware/Display/src/ui/ui_apps.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui_apps.cpp) & [ui_apps.h](file:///D:/Cynexis/Firmware/Display/src/ui/ui_apps.h) — Add `ui_apps_destroy()`.
- [Firmware/Display/src/ui/ui_assistant.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui_assistant.cpp) & [ui_assistant.h](file:///D:/Cynexis/Firmware/Display/src/ui/ui_assistant.h) — Add `ui_assistant_destroy()`, delete `wave_timer`, sync from `inmp441_is_enabled()` & `assistant_conversation`, incremental bubble updates.
- [Firmware/Display/src/ui/ui_rover.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui_rover.cpp) & [ui_rover.h](file:///D:/Cynexis/Firmware/Display/src/ui/ui_rover.h) — Add `ui_rover_destroy()`.
- [Firmware/Display/src/ui/ui_arm.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui_arm.cpp) & [ui_arm.h](file:///D:/Cynexis/Firmware/Display/src/ui/ui_arm.h) — Add `ui_arm_destroy()`.
- [Firmware/Display/src/main.cpp](file:///D:/Cynexis/Firmware/Display/src/main.cpp) — Bounded memory/LVGL telemetry hooks (Phase G) & Home clock state pass-through.

---

## 11. Implementation Stages (Phase H)

- **H1 (COMPLETE — Compile-Verified):** Boot resource cleanup (`ui_boot.cpp` pointer hygiene, replacement-screen verification, idempotent cleanup, `[BOOT MEM]` DMA logs). Build `esp32dev`: `SUCCESS` (`25.84s`, `0` errors/warnings, RAM `33.8%` `110,896 B`, Flash `45.5%` `1,432,369 B`).
- **H2 (COMPLETE — Audited & Compile-Verified):** Screen lifecycle manager (`ui.cpp` / `ui.h` with `ScreenLifecycleEntry` registry, `ScreenRuntimeState` + `LV_EVENT_DELETE` async tracking, duplicate/re-entrancy/OOM guards, `ui_set_lazy_mode(false)` eager mode preserved, `ui_notify_boot_complete()`, plus `10s` `[SYS MEM]` instrumentation in `main.cpp`). Post-audit `esp32dev` build: `SUCCESS` (`21.79s`, `0` errors/warnings, RAM `33.9%` `111,048 B`, Flash `45.6%` `1,434,477 B`). Pre-VA-3.5 baseline & H2 backups preserved in `D:\Cynexis\Backups\VA-3.5.2\`. See [VA_3_5_2_LIFECYCLE_SAFETY_AUDIT.md](file:///D:/Cynexis/docs/VA_3_5_2_LIFECYCLE_SAFETY_AUDIT.md).
- **H3 (COMPLETE — Compile-Verified):** Home & App Drawer lazy-loading migration (`ScreenPolicy::POLICY_LAZY` for `HOME`/`APPS`, `POLICY_LEGACY_EAGER` for `ROVER`/`ARM`/`ASSISTANT`; added `ui_home_destroy()` with clock caching and `ui_apps_destroy()`; restored original `Home → Apps → Application` navigation). Build `esp32dev`: `SUCCESS` (`21.39s`, `0` errors/warnings, RAM `33.9%` `111,112 B`, Flash `45.6%` `1,434,949 B`). See [VA_3_5_3_H3_IMPLEMENTATION_REPORT.md](file:///D:/Cynexis/docs/VA_3_5_3_H3_IMPLEMENTATION_REPORT.md).
- **H4 (COMPLETE — Compile-Verified):** Assistant lazy-loading migration (`ScreenPolicy::POLICY_LAZY` for `SCREEN_ASSISTANT`, `ui_assistant_destroy()` deleting `wave_timer` + nulling all widget handles + resetting `g_rendered_conv_version`/`g_rendered_ui_state`, reconstructing from `inmp441_is_enabled()` + `assistant_conversation`). Build `esp32dev`: `SUCCESS` (`21.91s`, `0` errors/warnings, RAM `33.9%` `111,112 B`, Flash `45.6%` `1,435,049 B`). See [VA_3_5_4_H4_IMPLEMENTATION_REPORT.md](file:///D:/Cynexis/docs/VA_3_5_4_H4_IMPLEMENTATION_REPORT.md).
- **H5 (COMPLETE — Compile-Verified):** Rover & Arm lazy-loading migration (`ScreenPolicy::POLICY_LAZY` across all 5 implemented screens: `HOME`, `APPS`, `ASSISTANT`, `ROVER`, `ARM`; added `ui_rover_destroy()` & `ui_arm_destroy()` releasing transient held-button state while preserving `RoverState`/`ArmState` in 100% MOCK mode). Build `esp32dev`: `SUCCESS` (`21.05s`, `0` errors/warnings, RAM `33.9%` `111,112 B`, Flash `45.6%` `1,435,489 B`). See [VA_3_5_5_H5_IMPLEMENTATION_REPORT.md](file:///D:/Cynexis/docs/VA_3_5_5_H5_IMPLEMENTATION_REPORT.md).
- **H6 (CLOSED — Audited No-Op):** Verified `lv_obj_create(NULL)` appears only in `ui_boot`, `ui_home`, `ui_apps`, `ui_assistant`, `ui_rover`, `ui_arm`; remaining 10 `ScreenId`s (`CAMERA..CALIBRATION`) are log-only stubs with zero eager allocations.
- **H7 (COMPLETE — Compile-Verified):** LVGL performance optimization (`H7.1` change-only Home clock/status + stats, `H7.2` incremental Assistant chat bubbles with eviction/in-place updates, `H7.3` idle waveform/button style-skipping, `H7.4` Rover/Arm change-only updates, `H7.5` `[SYS PERF]` LVGL/flush/I2S-gap instrumentation). Build `esp32dev`: `SUCCESS` (`21.31s`, `0` errors/warnings, RAM `34.1%` `111,616 B`, Flash `45.7%` `1,437,577 B`). See [VA_3_5_6_H7_PERFORMANCE_OPTIMIZATION_REPORT.md](file:///D:/Cynexis/docs/VA_3_5_6_H7_PERFORMANCE_OPTIMIZATION_REPORT.md).
- **H8 (READY FOR APPROVAL):** Full physical regression validation on `COM5` (`stt_tcp_drain_test.py` first, then Whisper + Ollama + TFT).

---

## 12. Risks and Mitigations

| Risk | Mitigation |
| :--- | :--- |
| Deleting active screen inside its own LVGL touch/event callback (use-after-free) | Defer screen switch/destruction or use `lv_obj_del_async(old_scr)` after `lv_scr_load(new_scr)` and null globals immediately in `destroy_fn()`. |
| Stale `lv_timer` firing after screen deletion | Every `destroy_fn()` explicitly calls `lv_timer_del()` and nulls timer handles before `lv_obj_del_async()`. |
| Peak memory spike while both outgoing and incoming screens coexist | Steady-state DMA heap is `~75–85 KB`; largest single screen (`Rover`/`Arm`/`Apps`) is `~20–25 KB`, leaving `~50+ KB` DMA headroom even during transition. |
| Clock/event updates writing to destroyed widgets | All update functions guard `if (!obj || !lv_obj_is_valid(obj)) return;` and `destroy_fn()` nulls all static pointers. |

---

## 13. Memory and Timing Acceptance Criteria

- **Free DMA-capable RAM (`MALLOC_CAP_DMA`) during active operation:** `>= 32 KiB` provisional minimum (`50–70 KiB` steady-state target).
- **Largest DMA-capable free block:** `>= 16 KiB` provisional minimum.
- **Unexpected TCP failures / audio overflows / discarded utterances / Wi-Fi disconnects / UI crashes / progressive memory loss:** `0`.
- **LVGL timing:** Measure `lv_timer_handler()` before/after Phase F and verify `inmp441_test_loop()` drains the 50-frame (`1000 ms`) ring buffer without `EAGAIN` timeouts.

---

## 14. Regression Test Plan

1. **Drain Receiver (`stt_tcp_drain_test.py`, `WhiteShadow`):** `10` cold boots + boot animation cleanup; original Home → Apps → all screens navigation; `50` repeated screen navigation cycles; `5` MIC OFF/ON cycles; `20` consecutive voice requests; voice capture while navigating; Assistant responses while screen is absent + history check on return; backend disconnect/reconnect; `WhiteShadow` interruption/recovery; Rover & Arm UI in `MOCK` mode; `10`-minute combined voice + UI soak.
2. **Full Pipeline:** Complete Whisper + Ollama + TFT conversation validation on `WhiteShadow` (`192.168.137.1:8765` / `:8766`).

---

## 15. Rollback Procedure

1. All diagnostic environments (`esp32dev_net_diag`, `stage_b`, `stage_c`, `stage_d`, `stage_d2`) remain untouched in `Firmware/Display/src_diag/` and `platformio.ini`.
2. Production changes will be staged per H1–H8 and committed/reversible via `git checkout -- Firmware/Display/src/` if any regression appears.
3. Re-flash preserved `esp32dev_net_diag_stage_d2` or original `esp32dev` at any time via `platformio run -e <env> -t upload --upload-port COM5`.

