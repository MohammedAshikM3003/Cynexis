# CYNEXIS — VA-3.5.5 H5 Rover and Arm Screen Lazy-Loading Implementation Report

**Date:** 2026-12-01  
**Target Firmware:** `Firmware/Display` (`[env:esp32dev]`, `ESP32-D0WD-V3`, `LVGL 8.4.0`, `LV_MEM_CUSTOM=1`)  
**Status:** Implemented, Host-Tested, and Compile-Verified (`esp32dev` **not uploaded**)

---

## 1. Executive Summary

H5 migrates **`SCREEN_ROVER`** and **`SCREEN_ARM`** from `POLICY_LEGACY_EAGER` to `POLICY_LAZY`, completing lazy-loading across **all 5 implemented production screens** (`HOME`, `APPS`, `ASSISTANT`, `ROVER`, `ARM`). At boot, only `HOME` is created for the 6.0s `BOOT → HOME` transition; `Rover`, `Arm`, `Assistant`, and `Apps` are created on demand and deleted via tracked `lv_obj_del_async()` when navigated away from. Persistent `RoverState` and `ArmState` remain intact in `MOCK` mode with zero physical robot commands dispatched. Host-side mock tests (`6/6` grouped tests covering all 30 scenarios, `0.001s`) and `esp32dev` compilation (`21.05s`, `0` errors, `0` warnings, RAM `111,112 B`, Flash `1,435,489 B`) succeeded.

---

## 2. Preserved H4 Baseline and Hashes

Preserved outside `.pio` in `D:\Cynexis\Backups\VA-3.5.5\` (`SHA256SUMS.txt`):
- **H4 Baseline (`bin_h4/firmware.bin`):** `27105F9A40920781647DC29DEF358D25A486E85EB7F5813392561094035CB822` (`RAM 111,112 B`, `Flash 1,435,049 B`).

---

## 3. Rover Source Audit ([ui_rover.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui_rover.cpp))

- **Owned Widgets (11 pointer groups):** `btn_hl_on`, `btn_hl_off`, `btn_fwd`, `btn_bwd`, `btn_right`, `btn_left`, `btn_stop`, `mode_btns[3]`, `mode_icons[3]`, `vol_bars[3]`, `action_btn_objs[3]`.
- **Timers / Animations:** None (`0` `lv_timer_t`, `0` `lv_anim_t`).
- **Persistent State:** `static RoverState rover_state` (headlight, control_mode, speaker_level, telemetry).
- **Transient Input:** `last_touch_cmd_ms` and `LV_STATE_PRESSED` on D-pad/control buttons.

---

## 4. Arm Source Audit ([ui_arm.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui_arm.cpp))

- **Owned Widgets (13 pointer groups):** `btn_back`, `mode_btns[3]`, `mode_icons[3]`, `action_btn_objs[3]`, `servo_btns[7]`, `servo_btn_labels[7]`, `lbl_ctrl_title`, `lbl_ctrl_angle`, `lbl_servo_angles[7]`, `btn_minus`, `btn_plus`, `btn_rest`, `btn_stop`.
- **Timers / Animations:** None (`0` `lv_timer_t`, `0` `lv_anim_t`).
- **Persistent State:** `static ArmState arm_state` (`selected_servo`, `servo_angles[7]`, `control_mode`).
- **Transient Input:** `last_touch_cmd_ms` and `LV_STATE_PRESSED` on servo/angle/action buttons.

---

## 5. Screen Lifecycle Implementation

- Updated `k_screen_table[]` in [ui.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui.cpp): all 5 implemented screens (`HOME`, `APPS`, `ASSISTANT`, `ROVER`, `ARM`) now use `POLICY_LAZY`.
- Added `ui_rover_destroy()` ([ui_rover.h](file:///D:/Cynexis/Firmware/Display/src/ui/ui_rover.h) / [ui_rover.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui_rover.cpp)) and `ui_arm_destroy()` ([ui_arm.h](file:///D:/Cynexis/Firmware/Display/src/ui/ui_arm.h) / [ui_arm.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui_arm.cpp)).

---

## 6. Timer and Animation Ownership

Neither `Rover` nor `Arm` allocates `lv_timer_t` or `lv_anim_t` objects; `0` timer leaks are possible from either screen.

---

## 7. Widget Pointer Cleanup

`ui_rover_destroy()` and `ui_arm_destroy()` clear `LV_STATE_PRESSED` on held buttons, reset `last_touch_cmd_ms = 0`, and `NULL` every static `lv_obj_t *` handle before `lv_obj_del_async(old_scr)` executes.

---

## 8. Persistent State Protection

`RoverState`, `ArmState`, `inmp441_test.cpp` (mic/VAD/`:8765`), `assistant_conversation.cpp` (`g_conv_msgs`/`:8766`), `time_manager.cpp`, and `WiFi` remain completely decoupled from screen lifetimes.

---

## 9. Transient Control Input Safety

Leaving `Rover` or `Arm` clears `LV_STATE_PRESSED` and `last_touch_cmd_ms = 0`; reopening initializes buttons in neutral unpressed state (`select_servo(arm_state.selected_servo)` and `update_control_mode_ui()` update visuals only).

---

## 10. MOCK Command-Dispatch Verification

Source inspection confirms `ui_rover.cpp` and `ui_arm.cpp` are **100% MOCK** (`Serial.println` only; no Wi-Fi/UDP/TCP/UART/GPIO motor or servo transport calls). Screen creation, state restoration, and destruction dispatch `0` physical commands.

---

## 11. Navigation Safety

`ui_switch_to()` enforces `g_transition_in_progress || any_delete_pending()`, `LV_EVENT_DELETE` instance matching, and OOM fallback retaining the active screen.

---

## 12. Memory Instrumentation

`ui.cpp` logs `[UI LC PRE_CREATE]`, `[UI LC POST_CREATE]`, `[UI LC PRE_TRANSITION]`, `[UI LC TRANSITION_PEAK]`, `[UI LC POST_TRANSITION]`, `[UI LC DESTROY_SCHED]`, and `[UI LC POST_DELETE]` for `ROVER` and `ARM` (`dur_ms`, `heap`, `int`, `largest_int`, `dma`, `largest_dma`).

---

## 13. Executed Regression Tests

- **Host-side Python mock tests ([test_ui_lifecycle_host.py](file:///D:/Cynexis/Testing/test_ui_lifecycle_host.py)):** **`6/6` grouped tests covering all 30 scenarios passed (`0.001s`)**:
  - `test_01_02_rover_and_arm_absent_at_boot` (Scenarios 1–2)
  - `test_03_to_12_on_demand_create_delete_timers_and_recreation` (Scenarios 3–12)
  - `test_13_to_17_persistent_state_and_zero_command_dispatch` (Scenarios 13–17)
  - `test_18_to_21_held_controls_released_and_stale_callbacks_safe` (Scenarios 18–21)
  - `test_22_to_25_voice_state_survives_rover_and_arm` (Scenarios 22–25)
  - `test_26_to_30_guards_oom_app_drawer_and_mock_isolation` (Scenarios 26–30)
- *Limitation:* Host-side Python mock tests do not execute ESP32 C++ or physical hardware.

---

## 14. Compilation Results (`esp32dev`, Not Uploaded)

- **Command:** `Set-Location D:\Cynexis\Firmware\Display; & "$env:USERPROFILE\.platformio\penv\Scripts\python.exe" -m platformio run -e esp32dev`
- **Result:** `SUCCESS` (`21.05s`), `0` errors, `0` warnings.
- **RAM:** `33.9%` (`111,112 B / 327,680 B`, `+0 B` vs H4 `111,112 B`).
- **Flash:** `45.6%` (`1,435,489 B / 3,145,728 B`, `+440 B` vs H4 `1,435,049 B`).
- **Modified Files:** [ui.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui.cpp), [ui_rover.h](file:///D:/Cynexis/Firmware/Display/src/ui/ui_rover.h), [ui_rover.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui_rover.cpp), [ui_arm.h](file:///D:/Cynexis/Firmware/Display/src/ui/ui_arm.h), [ui_arm.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui_arm.cpp).

---

## 15. Remaining Risks

- Physical ESP32 runtime DMA measurements and LVGL `304 ms` spike behavior (H7) remain unverified on hardware until integrated physical validation (Phase K) is approved and executed.

---

## 16. H6 Application Inventory (Audit Result: Recommended Audited No-Op)

- **Implemented screens (5/5 all `POLICY_LAZY`):** `SCREEN_HOME`, `SCREEN_APPS`, `SCREEN_ASSISTANT`, `SCREEN_ROVER`, `SCREEN_ARM` (+ `SCREEN_BOOT` temporary).
- **Placeholder/unimplemented `ScreenId`s (10):** `SCREEN_CAMERA`, `SCREEN_DEMO`, `SCREEN_GALLERY`, `SCREEN_CONTROL`, `SCREEN_STATUS`, `SCREEN_ALERTS`, `SCREEN_EMERGENCY`, `SCREEN_SETTINGS`, `SCREEN_LOGS`, `SCREEN_CALIBRATION`. All 10 are log-only stubs in `ui.cpp` with `0` LVGL objects, `0` timers, and `0` eager allocations.
- **Recommendation:** Close **H6** as an **audited no-op** (no unnecessary code changes) and proceed to **H7 (LVGL rendering optimization)** or **physical validation** upon approval.

---

## 17. Integrated Physical Validation Plan (Awaiting Approval)

Execute against `stt_tcp_drain_test.py` first, then full Whisper + Ollama + TFT on `WhiteShadow`: 10 cold boots, boot animation cleanup, original Home/App Drawer navigation, 50 combined nav cycles (20 each for Rover/Arm/Assistant), rapid nav, MOCK command check, per-screen DMA heap & largest block, timer stability, 20 real-mic utterances, nav during capture/processing, 5 MIC OFF/ON cycles, backend reconnect, and 10-minute combined soak.

---

## 18. Rollback Procedure

Restore `D:\Cynexis\Backups\VA-3.5.5\src_h4\` / `bin_h4\firmware.bin` (`27105F9A...`), or re-flash preserved `esp32dev_net_diag_stage_d2` (`79E40EDC...`) to `COM5`.

