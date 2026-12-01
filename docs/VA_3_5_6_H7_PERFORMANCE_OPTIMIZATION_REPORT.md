# CYNEXIS — VA-3.5.6 H6 Closure and H7 LVGL Performance Optimization Report

**Date:** 2026-12-01  
**Target Firmware:** `Firmware/Display` (`[env:esp32dev]`, `ESP32-D0WD-V3`, `LVGL 8.4.0`, `LV_MEM_CUSTOM=1`)  
**Status:** H6 Closed (Audited No-Op), H7 Implemented, Host-Tested, and Compile-Verified (`esp32dev` **not uploaded**)

---

## 1. Executive Summary

H6 was audited and closed as a confirmed no-op: all 10 placeholder `ScreenId`s (`SCREEN_CAMERA`..`SCREEN_CALIBRATION`) are log-only stubs in [ui.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui.cpp) with zero eager LVGL allocations. H7 implements change-only rendering across Home, Assistant, Rover, and Arm, incremental conversation bubble rendering with eviction/in-place updates, idle waveform/button style-skipping, and bounded LVGL/display-flush/I2S-servicing/event-loop timing instrumentation. Host-side mock tests (`4/4` grouped tests covering all 20 H7 scenarios, `0.000s`) and the integrated `esp32dev` build (`21.31s`, `0` errors, `0` warnings, RAM `111,616 B`, Flash `1,437,577 B`) succeeded.

---

## 2. H6 Closure Findings

`Select-String` across `Firmware/Display/src/` confirmed `lv_obj_create(NULL)` appears **only** in the 6 expected files (`ui_boot.cpp:214`, `ui_home.cpp:174`, `ui_apps.cpp:265`, `ui_assistant.cpp:472`, `ui_rover.cpp:435`, `ui_arm.cpp:356`). All 10 `CAMERA..CALIBRATION` entries in `ui_apps.cpp` / `ui.cpp` have zero hidden allocations or timers. **H6 is closed as an audited no-op.**

---

## 3. Preserved Baseline and Hashes

Preserved outside `.pio` in `D:\Cynexis\Backups\VA-3.5.6\` (`SHA256SUMS.txt`):
- **H5 Baseline (`bin_h5/firmware.bin`):** `40F81CFF72FB7389AB59AB2840E6AFAA3CC6D60F24FF3984736987EC59554EB4` (`RAM 111,112 B`, `Flash 1,435,489 B`).

---

## 4. Performance Source Audit

Identified unnecessary UI work in the unmodified production loop:
1. `ui_home_update_clock()` updated all 4 clock labels + `lv_obj_invalidate()` every `1s` even when hour/minute/day/date were unchanged.
2. `ui_home_update_status()` updated all 3 status cards unconditionally.
3. `ui_assistant.cpp` `rebuild_chat_bubbles()` called `lv_obj_clean(chat_list)` and rebuilt all `4–5` objects per message on any `conv_version` change.
4. `wave_anim_cb()` ran every `120 ms` and unconditionally called `sync_voice_button_visuals()` (`lv_img_set_src` + `lv_obj_set_style_*`) + `reset_wave_bars_idle()` even when MIC was OFF.
5. `ui_rover.cpp` & `ui_arm.cpp` reapplied styles/labels even when mode/headlight/volume/servo angles had not changed.

---

## 5. Home Clock Optimization (H7.1)

[ui_home.h](file:///D:/Cynexis/Firmware/Display/src/ui/ui_home.h) / [ui_home.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui_home.cpp):
- Tracks `g_rendered_time`, `g_home_clock_rendered`, `g_rendered_status`, `g_home_status_rendered`, and bounded counters (`g_clock_req_count`, `g_clock_applied_count`, `g_clock_skipped_count`) exposed via `ui_home_get_clock_stats()`.
- Updates only changed `hour_str`, `min_str`, `day_str`, `date_str` labels; skips unchanged calls; preserves `g_cached_time` while Home is absent; forces full sync on `ui_home_create()` and resets render flags in `ui_home_destroy()`.

---

## 6. Conversation Rendering Optimization (H7.2)

[ui_assistant.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui_assistant.cpp):
- Maintains `RenderedBubbleEntry g_bubbles[ASSISTANT_CONV_MAX_MESSAGES]` (`session_id`, `request_id`, `role`, `status`, `text_len`, `bubble`, `lbl_role`, `lbl_body`) + `g_empty_lbl`.
- Appends new messages without rebuilding unchanged bubbles, updates existing bubbles in-place when `status` or `text_len` changes, deletes evicted oldest bubbles on rollover, and falls back to `lv_obj_clean()` on clear or unreconcilable model shift. All caches reset on `ui_assistant_create()` / `ui_assistant_destroy()`.

---

## 7. Waveform and Status Optimization (H7.3)

[ui_assistant.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui_assistant.cpp):
- `sync_voice_button_visuals()` skips redundant `lv_img_set_src` / `lv_obj_set_style_*` when `(user_enabled, capture_active)` is unchanged.
- `reset_wave_bars_idle()` skips once `g_wave_idle_rendered == true`; active waveform ticks set red bar color once (`g_wave_active_colored`) and update bar geometry only.

---

## 8. Rover and Arm Optimization (H7.4)

[ui_rover.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui_rover.cpp) & [ui_arm.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui_arm.cpp):
- Added change-only caches (`g_rover_hl_rendered`, `g_rover_mode_rendered`, `g_rover_vol_rendered`; `g_arm_mode_rendered`, `g_arm_angles_rendered`, `g_arm_rendered_angles[7]`) and absent-widget guards (`lv_obj_is_valid`). All caches reset in `ui_rover_destroy()` / `ui_arm_destroy()`. Zero commands dispatched.

---

## 9. LVGL Timing Instrumentation (H7.5)

- [display.h](file:///D:/Cynexis/Firmware/Display/src/display/display.h) / [display.cpp](file:///D:/Cynexis/Firmware/Display/src/display/display.cpp): `my_disp_flush()` tracks `g_flush_calls`, `g_flush_total_us`, `g_flush_max_us` (`display_get_flush_stats()`).
- [main.cpp](file:///D:/Cynexis/Firmware/Display/src/main.cpp): tracks `g_lvgl_calls`, `g_lvgl_total_ms`, `g_max_lvgl_ms`, `g_lvgl_max_scr`, latency histogram (`>20 ms`, `>50 ms`, `>200 ms`), `g_max_i2s_gap_ms`, `g_max_evt_ms`, and `ui_home_get_clock_stats()`, printed every `10s` in `[SYS MEM]` / `[SYS PERF]`.

---

## 10. Audio Servicing Analysis

`inmp441_test_loop()`, `assistant_conv_loop()`, `stt_tx_sm.cpp`, VAD thresholds, gain, `50`-frame ring buffer, and timeouts remain **unmodified**. `g_max_i2s_gap_ms` directly measures worst-case main-loop servicing interval during physical validation.

---

## 11. Integrated Lifecycle Verification (H1–H5 + H7)

All 5 implemented screens (`HOME`, `APPS`, `ASSISTANT`, `ROVER`, `ARM`) use `POLICY_LAZY`; `ui_boot.cpp` cleans `scr_boot` synchronously after `Home` loads; `ui.cpp` prevents duplicate creation, premature recreation (`pending_delete`), active-screen deletion, and stale `LV_EVENT_DELETE` callbacks.

---

## 12. Executed Regression Tests

- **Host-side Python mock tests ([test_ui_lifecycle_host.py](file:///D:/Cynexis/Testing/test_ui_lifecycle_host.py)):** **`4/4` grouped tests covering all 20 H7 scenarios passed (`0.000s`)**:
  - `test_01_to_04_home_clock_change_only_and_recreation` (Scenarios 1–4)
  - `test_05_to_12_incremental_conversation_eviction_clear_utf8` (Scenarios 5–12)
  - `test_13_14_waveform_idle_skip_and_absent_safe` (Scenarios 13–14)
  - `test_15_to_20_status_rover_timers_and_persistent_state` (Scenarios 15–20)
- *Limitation:* Host-side Python mock tests do not execute ESP32 C++ or physical hardware.

---

## 13. Independent Optimization Checkpoints

Implemented sequentially (`H7.1` Home → `H7.2/H7.3` Assistant → `H7.4` Rover/Arm → `H7.5` Timing instrumentation) with H5 backup preserved in `D:\Cynexis\Backups\VA-3.5.6\bin_h5\`.

---

## 14. Final Build Results (`esp32dev`, Not Uploaded)

- **Command:** `Set-Location D:\Cynexis\Firmware\Display; & "$env:USERPROFILE\.platformio\penv\Scripts\python.exe" -m platformio run -e esp32dev`
- **Result:** `SUCCESS` (`21.31s`), `0` errors, `0` warnings.
- **RAM:** `34.1%` (`111,616 B / 327,680 B`, `+504 B` vs H5 `111,112 B` for bubble/clock/perf caches).
- **Flash:** `45.7%` (`1,437,577 B / 3,145,728 B`, `+2,088 B` vs H5 `1,435,489 B`).
- **Modified Files:** [display.h](file:///D:/Cynexis/Firmware/Display/src/display/display.h), [display.cpp](file:///D:/Cynexis/Firmware/Display/src/display/display.cpp), [main.cpp](file:///D:/Cynexis/Firmware/Display/src/main.cpp), [ui_home.h](file:///D:/Cynexis/Firmware/Display/src/ui/ui_home.h), [ui_home.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui_home.cpp), [ui_assistant.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui_assistant.cpp), [ui_rover.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui_rover.cpp), [ui_arm.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui_arm.cpp).

---

## 15. Expected Improvements vs Measured Improvements

- **Expected (from source changes):** Elimination of `~60/min` redundant clock invalidations, elimination of `~8.3/s` redundant idle voice-button/waveform style writes, and O(1) incremental chat bubble appends instead of O(N) `lv_obj_clean` rebuilds.
- **Measured on hardware:** Pending **H8** physical validation on `COM5`.

---

## 16. Remaining Risks

Full-screen `lv_scr_load()` transitions (`320x240` SPI flush at `27 MHz`) may still exhibit `~200–300 ms` one-shot `lv_timer_handler()` peaks during screen switches; `[SYS PERF]` will measure `flush_us` vs `lv_max` during H8.

---

## 17. H8 Physical Validation Procedure (Awaiting Approval)

- **H8-A:** Verify `COM5` Display ESP32, `WhiteShadow` (`192.168.137.1:8765/:8766`), `MOCK` robot control, and Stage D2 rollback availability.
- **H8-B/C:** 10 cold boots, 6.0s boot animation, original `Home → Apps → Assistant/Rover/Arm`, 50 nav cycles (20 each), per-screen DMA heap & `[SYS PERF]` capture.
- **H8-D (`stt_tcp_drain_test.py`):** 60s idle, 5 short / 5 medium / 5 long / 20 consecutive utterances, 5 MIC OFF/ON cycles, nav during capture/processing, backend reconnect, 10-min soak.
- **H8-E (AI Backend):** Enable ONNX Whisper + Ollama only after H8-D passes; verify transcripts, responses, history, MIC OFF cancel, and auto-recovery.
- **H8-F Stop Conditions:** Halt on first crash/WDT, alloc failure, TCP stall timeout, audio overflow, unexpected Wi-Fi disconnect, UI corruption, or unintended robot command.

---

## 18. Rollback Procedure

Restore `D:\Cynexis\Backups\VA-3.5.6\src_h5\` / `bin_h5\firmware.bin` (`40F81CFF...`), or re-flash preserved `esp32dev_net_diag_stage_d2` (`79E40EDC...`) to `COM5`.

