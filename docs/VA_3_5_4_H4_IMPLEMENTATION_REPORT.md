# CYNEXIS — VA-3.5.4 H4 Assistant Screen Lazy-Loading Implementation Report

**Date:** 2026-12-01  
**Target Firmware:** `Firmware/Display` (`[env:esp32dev]`, `ESP32-D0WD-V3`, `LVGL 8.4.0`, `LV_MEM_CUSTOM=1`)  
**Status:** Implemented, Host-Tested, and Compile-Verified (`esp32dev` **not uploaded**)

---

## 1. Executive Summary

H4 migrates **`SCREEN_ASSISTANT`** from `POLICY_LEGACY_EAGER` to `POLICY_LAZY` under the screen lifecycle manager in [ui.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui.cpp). The Assistant screen is no longer created at boot; it is created on demand when opened from the App Drawer, deletes `wave_timer` and all UI handles when navigated away from, and reconstructs its full conversation history, microphone preference, and backend status from persistent state (`inmp441_test.cpp` and `assistant_conversation.cpp`) on return. Host-side mock regression tests (`8/8` tests covering all 20 scenarios, `0.001s`) and the `esp32dev` build (`21.91s`, `0` errors, `0` warnings, RAM `111,112 B`, Flash `1,435,049 B`) succeeded.

---

## 2. Preserved H3 Baseline and Hashes

All artifacts preserved outside `.pio` in `D:\Cynexis\Backups\VA-3.5.4\` (`SHA256SUMS.txt`):
- **H3 Baseline (`bin_h3/firmware.bin`):** `B8E8065DFC57B41686D782EE7CF692271AED82BE834E6663D7CEC77C9E31C340` (`RAM 111,112 B`, `Flash 1,434,949 B`).
- **Pre-VA-3.5 (`VA-3.5.2/bin_pre_va35/firmware.bin`):** `35C67CEA364C072776A22012FE52D479282DBFC8FB2BD22AD921A4BA75355258`.
- **Stage D2 (`VA-3.5.2/bin_stage_d2/firmware.bin`):** `79E40EDC00FB00B910FDBD83312F357050B558B8A452429FE6E93FBFCD5AD82A`.

---

## 3. Assistant Source Audit ([ui_assistant.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui_assistant.cpp))

- **UI Objects Owned by Screen:** `scr_assistant`, `dot_status`, `lbl_status`, `conv_card`, `chat_list`, `btn_bin`, `btn_voice_stop`, `img_voice_stop`, `btn_keyboard`, `btn_speaker`, `nav_btns[3]`, `btn_apps_back`, `box_waveform`, `wave_bars[5]`, `kb_overlay`, `ta_input`, `lv_kb`, `btn_kb_close`.
- **Timers:** `wave_timer` (`120 ms` `lv_timer_create(wave_anim_cb, 120, NULL)`) — no separate conversation refresh timer exists (updates are driven via `LV_EVENT_SCREEN_LOADED` and `assistant_conv_loop()` / `conv_version` polling).
- **Persistent System State (external to UI):** `inmp441_test.cpp` (`g_user_mic_enabled`, `g_capture_active`, `g_stt_awaiting_reply`, I2S DMA, VAD, `:8765`), `assistant_conversation.cpp` (`g_conv_msgs`, `g_conv_version`, `:8766`, `g_active_req_id`, `g_cancelled_req_id`).

---

## 4. Screen Lifecycle Implementation

- Updated `k_screen_table[]` in [ui.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui.cpp): `SCREEN_HOME`, `SCREEN_APPS`, and `SCREEN_ASSISTANT` use `POLICY_LAZY`; `SCREEN_ROVER` and `SCREEN_ARM` remain `POLICY_LEGACY_EAGER` until H5.
- `ui_assistant_create()` checks root `lv_obj_create(NULL)` for `NULL` / validity, initializes `assistant_state.voice_listening = inmp441_is_enabled()`, resets UI-only `g_rendered_conv_version = 0` and `g_rendered_ui_state = 255`, rebuilds chat bubbles, and immediately calls `sync_voice_button_visuals()` + `sync_status_header()`.

---

## 5. Timer and Animation Ownership

- `ui_assistant_destroy()` in [ui_assistant.h](file:///D:/Cynexis/Firmware/Display/src/ui/ui_assistant.h) / [ui_assistant.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui_assistant.cpp) immediately deletes `wave_timer` (`lv_timer_del(wave_timer); wave_timer = NULL;`) when `destroy_inactive_screen()` schedules `lv_obj_del_async(old_scr)`, preventing `wave_anim_cb` from firing during async deletion or accumulating across recreations.
- `assistant_screen_delete_cb` (`LV_EVENT_DELETE`) delegates idempotently to `ui_assistant_destroy()`.

---

## 6. Widget Pointer Cleanup

`ui_assistant_destroy()` clears `scr_assistant`, `dot_status`, `lbl_status`, `conv_card`, `chat_list`, `btn_apps_back`, `btn_speaker`, `btn_bin`, `btn_voice_stop`, `img_voice_stop`, `btn_keyboard`, `box_waveform`, `wave_bars[0..4]`, `nav_btns[0..2]`, `kb_overlay`, `ta_input`, `lv_kb`, `btn_kb_close`, and resets `g_rendered_conv_version = 0` and `g_rendered_ui_state = (AssistantUiState)255`. Shared fonts and flash icons are untouched.

---

## 7. Persistent Application State Protection

- `inmp441_test.cpp` and `assistant_conversation.cpp` were **not modified**.
- Mic ON/OFF preference, I2S DMA, VAD, `:8765` audio TX, `:8766` events, `g_conv_msgs`, and active request IDs survive Assistant screen destruction and navigation.

---

## 8. Backend Event Handling While Assistant Is Absent

`assistant_conv_loop()` runs continuously in `main.cpp` regardless of `g_active_screen`, processing `BACKEND_CONNECTED`, `BACKEND_DISCONNECTED`, `MIC_STATE`, `STATE`, `USER_TRANSCRIPT`, `ASSISTANT_RESPONSE`, `REQUEST_CANCELLED`, `NO_SPEECH`, and `ERROR` into `g_conv_msgs` without touching absent LVGL widgets.

---

## 9. Conversation Reconstruction

On `ui_assistant_create()`, `rebuild_chat_bubbles()` reconstructs all stored messages (`USER`, `ASSISTANT`, `SYSTEM`, `CANCELLED` status, UTF-8 text, wrapping, scroll-to-bottom) from `assistant_conversation.cpp` without duplicating records or clearing PC-side history. Incremental bubble optimization remains deferred to H7.

---

## 10. Navigation Safety

`Home → Apps → Assistant → Apps → Home` and `Assistant → Rover/Arm` transitions are protected by `g_transition_in_progress || any_delete_pending()` and `LV_EVENT_DELETE` tracking in `ui.cpp`.

---

## 11. Memory Instrumentation

`ui.cpp` logs `[UI LC PRE_CREATE]`, `[UI LC POST_CREATE]`, `[UI LC PRE_TRANSITION]`, `[UI LC TRANSITION_PEAK]`, `[UI LC POST_TRANSITION]`, `[UI LC DESTROY_SCHED]`, and `[UI LC POST_DELETE]` (`dur_ms`, `heap`, `int`, `largest_int`, `dma`, `largest_dma`) for `ASSISTANT` as well as `HOME` and `APPS`. Stage D2 measured `~11,368 B` baseline DMA heap for empty Assistant creation (plus chat bubbles at runtime).

---

## 12. Executed Regression Tests

- **Host-side Python mock tests ([test_ui_lifecycle_host.py](file:///D:/Cynexis/Testing/test_ui_lifecycle_host.py)):** **`8/8` passed (`0.001s`)**, covering all 20 H4 scenarios (Assistant absent at boot, on-demand create, no duplicate, deletion, `wave_timer` cleanup & no accumulation, mic OFF/ON persistence, active capture/TX/events while absent, conversation reconstruction, cancelled request suppression, stale callbacks, backend disconnect, OOM fallback).
- *Limitation:* Host-side Python mock tests do not execute ESP32 C++ or physical hardware.

---

## 13. Compilation Results (`esp32dev`, Not Uploaded)

- **Command:** `Set-Location D:\Cynexis\Firmware\Display; & "$env:USERPROFILE\.platformio\penv\Scripts\python.exe" -m platformio run -e esp32dev`
- **Result:** `SUCCESS` (`21.91s`), `0` errors, `0` warnings.
- **RAM:** `33.9%` (`111,112 B / 327,680 B`, `+0 B` vs H3 `111,112 B`).
- **Flash:** `45.6%` (`1,435,049 B / 3,145,728 B`, `+100 B` vs H3 `1,434,949 B`).
- **Modified Files:** [ui.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui.cpp), [ui_assistant.h](file:///D:/Cynexis/Firmware/Display/src/ui/ui_assistant.h), [ui_assistant.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui_assistant.cpp).

---

## 14. Remaining Risks

- `Rover` and `Arm` remain `POLICY_LEGACY_EAGER` in H4, so boot/steady-state DMA headroom is still reduced by those two screens until **H5**. Do not claim permanent TCP stability until H5 + physical validation complete.

---

## 15. Proposed Physical Validation (`H4-T1`–`H4-T14`, Awaiting Approval)

`H4-T1`..`H4-T14`: Assistant absent at boot, open via App Drawer, 20 entry/exit cycles, mic preference persistence, navigation during capture/processing/after response, conversation reconstruction, MIC OFF cancel, pre/post DMA heap & timer count stability, backend disconnect/reconnect, and combined voice/nav soak.

---

## 16. H5 Implementation Plan (Rover & Arm Migration — Not Implemented)

- **Inspection of [ui_rover.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui_rover.cpp) & [ui_arm.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui_arm.cpp):**
  - Neither `ui_rover.cpp` nor `ui_arm.cpp` creates any `lv_timer` or `lv_anim`.
  - Both already persist state in file-scope structs (`static RoverState rover_state` and `static ArmState arm_state`) and reconstruct UI widgets from those structs on `ui_rover_create()` / `ui_arm_create()`.
  - `ui_rover_destroy()` will null 11 static pointer groups (`btn_hl_on/off`, `btn_fwd/bwd/right/left/stop`, `mode_btns[3]`, `mode_icons[3]`, `vol_bars[3]`, `action_btn_objs[3]`).
  - `ui_arm_destroy()` will null 13 static pointer groups (`btn_back`, `mode_btns[3]`, `mode_icons[3]`, `action_btn_objs[3]`, `servo_btns[7]`, `servo_btn_labels[7]`, `lbl_ctrl_title/angle`, `lbl_servo_angles[7]`, `btn_minus/plus/rest/stop`).
  - **Safety:** Creating, deleting, or recreating `Rover` / `Arm` only reads/writes `RoverState` / `ArmState` in MOCK mode and cannot trigger physical movement.
  - Switch `SCREEN_ROVER` and `SCREEN_ARM` in `k_screen_table[]` to `POLICY_LAZY` to complete full lazy-loading across all 5 screens.

---

## 17. Rollback Procedure

Restore `D:\Cynexis\Backups\VA-3.5.4\src_h3\` / `bin_h3\firmware.bin` (`B8E8065D...`), or re-flash preserved `esp32dev_net_diag_stage_d2` (`79E40EDC...`) to `COM5`.

