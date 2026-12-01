# CYNEXIS — VA-3.5.3 H3 Home and App Drawer Lazy-Loading Implementation Report

**Date:** 2026-12-01  
**Target Firmware:** `Firmware/Display` (`[env:esp32dev]`, `ESP32-D0WD-V3`, `LVGL 8.4.0`, `LV_MEM_CUSTOM=1`)  
**Status:** Implemented, Host-Tested, and Compile-Verified (`esp32dev` **not uploaded**)

---

## 1. Executive Summary

H3 migrates **Home (`SCREEN_HOME`)** and **App Drawer (`SCREEN_APPS`)** to on-demand creation and destruction under an explicit per-screen `ScreenPolicy` in [ui.h](file:///D:/Cynexis/Firmware/Display/src/ui/ui.h) and [ui.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui.cpp). Original production navigation (`Boot → Home → App Drawer → Selected Application` and `< HOME` back) is preserved, while `Rover`, `Arm`, and `Assistant` retain `POLICY_LEGACY_EAGER` until H4–H5. Host-side mock regression tests (`8/8` passed in `0.001s`) and the `esp32dev` build (`21.39s`, `0` errors, `0` warnings, RAM `111,112 B`, Flash `1,434,949 B`) succeeded.

---

## 2. Preserved Baseline and Backup Hashes

- **`D:\Cynexis\Backups\VA-3.5.2\`** verified:
  - `bin_pre_va35/firmware.bin`: `35C67CEA364C072776A22012FE52D479282DBFC8FB2BD22AD921A4BA75355258`
  - `bin_stage_d2/firmware.bin`: `79E40EDC00FB00B910FDBD83312F357050B558B8A452429FE6E93FBFCD5AD82A`
- **`D:\Cynexis\Backups\VA-3.5.3\`** created before H3 edits (post-audit H2 binary + bootloader + partitions + sources):
  - `bin_h2_post_audit/firmware.bin`: `343063E2C3CC08F04D282DB7AD91955C73EE209EBD384934AC6A22D39595368C`

---

## 3. Lifecycle Policy for Every Screen

| `ScreenId` | Policy (`ScreenPolicy`) | `create_fn` | `destroy_fn` | Behavior in H3 |
| :--- | :--- | :--- | :--- | :--- |
| `SCREEN_BOOT` | Boot-owned (`ui_boot.cpp`) | `ui_boot_start` | `boot_cleanup_resources` | Synchronous `lv_obj_del` after `Home` loads at `6.0s`. |
| `SCREEN_HOME` | `POLICY_LAZY` | `create_home_wrapper` | `ui_home_destroy` | Created for boot; destroyed when navigating away; recreated on return. |
| `SCREEN_APPS` | `POLICY_LAZY` | `ui_apps_create` | `ui_apps_destroy` | **Not** created at boot; created when opened; destroyed on exit. |
| `SCREEN_ROVER` | `POLICY_LEGACY_EAGER` | `ui_rover_create` | `NULL` | Created at boot; stays resident until H5. |
| `SCREEN_ARM` | `POLICY_LEGACY_EAGER` | `ui_arm_create` | `NULL` | Created at boot; stays resident until H5. |
| `SCREEN_ASSISTANT` | `POLICY_LEGACY_EAGER` | `ui_assistant_create` | `NULL` | Created at boot; stays resident until H4. |
| `CAMERA..CALIBRATION` | Unmigrated stubs | `NULL` | `NULL` | Log-only in `ui_switch_to()`; active screen preserved. |

---

## 4. Home Implementation Details

- Added `ui_home_destroy()` in [ui_home.h](file:///D:/Cynexis/Firmware/Display/src/ui/ui_home.h) / [ui_home.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui_home.cpp): clears `lbl_hour`, `lbl_minute`, `lbl_day`, `lbl_date`, `card_rover`, `card_control`, `card_status`, `widget_arm`, `widget_camera`, `widget_apps`.
- `ui_home_update_clock()` caches `g_cached_time` (`g_has_cached_time = true`) even when `Home` is absent, guards against `lbl_hour == NULL || !lv_obj_is_valid(lbl_hour)`, and `ui_home_create()` restores `g_cached_time` immediately on recreation.
- `ui_home_update_status()` guards `card_obj && lv_obj_is_valid(card_obj)` on each `StatusCardUI`.
- `ui_home_create()` checks root `lv_obj_create(NULL)` for `NULL` / invalidity.

---

## 5. App Drawer Implementation Details

- Added `ui_apps_destroy()` in [ui_apps.h](file:///D:/Cynexis/Firmware/Display/src/ui/ui_apps.h) / [ui_apps.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui_apps.cpp): clears `page1_container`, `page2_container`, `btn_page_nav`, `lbl_page_nav`, and resets `page_nav_touched_down = false`, `current_page = 1`.
- Preserves all 13 apps (`page1_apps[9]`, `page2_apps[4]`), icons, layout, `< HOME`, and `PAGE 2 >` / `PAGE 1 <` controls.
- `ui_apps_create()` checks root `lv_obj_create(NULL)` for `NULL` / invalidity.

---

## 6. Navigation Safety

`ui_switch_to()` enforces: (1) `g_transition_in_progress || any_delete_pending()` guard, (2) safe stub handling for unimplemented screens, (3) same-screen no-op guard, (4) `ensure_screen_created()` with `rt.pending_delete` and OOM guards (preserving current active screen on `NULL`), (5) `lv_scr_load(next_scr)`, (6) `destroy_inactive_screen()` only when `policy == POLICY_LAZY`.

---

## 7. Timer and Object Ownership

- Neither `Home` nor `App Drawer` creates any `lv_timer_t` or `lv_anim_t`.
- `ui.cpp` owns root `lv_obj_t *` creation and async deletion (`lv_obj_del_async`) tracked via `LV_EVENT_DELETE` (`on_screen_deleted_cb`). `ui_home_destroy()` / `ui_apps_destroy()` only null widget pointers.

---

## 8. Memory Instrumentation

`ui.cpp` logs bounded `[UI LC ...]` snapshots (`dur_ms`, `heap`, `int`, `largest_int`, `dma`, `largest_dma`) at `PRE_CREATE`, `POST_CREATE`, `PRE_TRANSITION`, `TRANSITION_PEAK`, `POST_TRANSITION`, `DESTROY_SCHED`, and `POST_DELETE` (inside `on_screen_deleted_cb` after actual LVGL object free).

---

## 9. Regression Test Results

- **Host-side Python mock tests ([test_ui_lifecycle_host.py](file:///D:/Cynexis/Testing/test_ui_lifecycle_host.py)):** **`8/8` passed (`0.001s`)** covering Boot-to-Home without eager Apps, `Home ↔ Apps`, `Apps ↔ Legacy (Assistant/Rover/Arm)`, clock preservation across Home delete/recreate, pending-delete & rapid-nav guards, Apps OOM retaining Home, pending app stubs, and mic/conversation preservation.
- *Limitation:* Host-side Python mocks do not execute ESP32 C++ or physical hardware.

---

## 10. Build Results (`esp32dev`, Not Uploaded)

- **Command:** `Set-Location D:\Cynexis\Firmware\Display; & "$env:USERPROFILE\.platformio\penv\Scripts\python.exe" -m platformio run -e esp32dev`
- **Result:** `SUCCESS` (`21.39s`), `0` errors, `0` warnings.
- **RAM:** `33.9%` (`111,112 B / 327,680 B`, `+64 B` static RAM vs VA-3.5.2 `111,048 B` for `g_cached_time`).
- **Flash:** `45.6%` (`1,434,949 B / 3,145,728 B`, `+472 B` vs VA-3.5.2 `1,434,477 B`).
- **Modified Files:** [ui.h](file:///D:/Cynexis/Firmware/Display/src/ui/ui.h), [ui.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui.cpp), [ui_home.h](file:///D:/Cynexis/Firmware/Display/src/ui/ui_home.h), [ui_home.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui_home.cpp), [ui_apps.h](file:///D:/Cynexis/Firmware/Display/src/ui/ui_apps.h), [ui_apps.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui_apps.cpp).

---

## 11. Remaining Risks

- Because `Assistant`, `Rover`, and `Arm` remain `POLICY_LEGACY_EAGER` in H3, H3 alone reclaims only `App Drawer` (`~15–20 KB` estimated) or `Home` (`9,360 B`) when inactive — **not** the full `60.25 KB` (`Rover + Arm + Apps`) — so DMA headroom may still be tight for voice TX until H4–H5 complete.

---

## 12. Proposed Physical Validation (`H3-T1`–`H3-T10`, Awaiting Approval)

- `H3-T1`..`H3-T7`: 5 cold boots, boot animation/cleanup, original `Home → Apps → Legacy` navigation, 20 `Home ↔ Apps` cycles, rapid taps, and `PRE/POST_CREATE` + `POST_DELETE` DMA logs.
- `H3-T8`..`H3-T10`: Voice TX with `stt_tcp_drain_test.py`, mic/conversation preservation, and 5-minute soak (acknowledging H3 DMA headroom limits before H4–H5).

---

## 13. H4 Implementation Plan (Assistant Migration — Not Implemented)

- Add `ui_assistant_destroy()` in `ui_assistant.cpp`: delete `wave_timer` (`lv_timer_del(wave_timer); wave_timer = NULL;`), null all 18+ static `lv_obj_t *` handles (`scr_assistant`, `dot_status`, `lbl_status`, `conv_card`, `chat_list`, `kb_overlay`, `ta_input`, `lv_kb`, `wave_bars[5]`, etc.), reset `g_rendered_conv_version = 0`, `g_rendered_ui_state = 255`.
- On `ui_assistant_create()`: initialize `assistant_state.voice_listening = inmp441_is_enabled()`, immediately sync conversation history from `assistant_conversation.cpp` (`g_conv_msgs`) and status header from `assistant_conv_get_effective_state()`.
- Keep `assistant_conv_loop()` (`:8766`) and `inmp441_test_loop()` (`:8765`) running continuously in `main.cpp` when Assistant UI is absent so active voice requests and backend events are never interrupted.
- Switch `SCREEN_ASSISTANT` in `k_screen_table[]` from `POLICY_LEGACY_EAGER` to `POLICY_LAZY`.

---

## 14. Rollback Procedure

Restore `D:\Cynexis\Backups\VA-3.5.3\src_h2_post_audit\` or `bin_h2_post_audit\firmware.bin`, or re-flash preserved `esp32dev_net_diag_stage_d2` (`79E40EDC...`) to `COM5`.

