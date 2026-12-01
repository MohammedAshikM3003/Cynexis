# CYNEXIS — VA-3.5.2 Lifecycle Safety Audit and H3 Preparation

**Date:** 2026-12-01  
**Target Firmware:** `Firmware/Display` (`[env:esp32dev]`, `ESP32-D0WD-V3`, `LVGL 8.4.0`, `LV_MEM_CUSTOM=1`)  
**Status:** H1–H2 Audited, Corrected, and Compile-Verified (`esp32dev` **not uploaded**; `g_lazy_mode = false`)

---

## 1. Executive Summary

An independent source audit of the H1 (`ui_boot.cpp`) and H2 (`ui.h`, `ui.cpp`, `main.cpp`) foundation against the installed LVGL 8.4.0 implementation (`lv_obj_tree.c`, `lv_mem.c`) identified **six** lifecycle safety defects (premature `POST_CLEANUP` heap measurement before async deletion, `boot_cleanup_done` locking on invalid replacement screen, duplicate `ui_boot_start()` leak risk while `scr_boot` is active, untracked `lv_obj_del_async()` allowing premature recreation on rapid `A -> B -> A` navigation, active-screen state mismatch during the 0–6s boot window, and transition guard not covering pending async deletions). All six defects were fixed surgically while keeping eager screen creation enabled (`g_lazy_mode = false`). A 15-test host-side mock suite (covering all 16 lifecycle scenarios) passed (`0.001s`), and `esp32dev` compiled cleanly (`21.79s`, `0` errors, `0` warnings, RAM `111,048 B`, Flash `1,434,477 B`).

---

## 2. Files Inspected

- Production UI & entry: [ui_boot.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui_boot.cpp), [ui.h](file:///D:/Cynexis/Firmware/Display/src/ui/ui.h), [ui.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui.cpp), [main.cpp](file:///D:/Cynexis/Firmware/Display/src/main.cpp), [ui_home.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui_home.cpp), [ui_apps.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui_apps.cpp), [ui_assistant.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui_assistant.cpp), [ui_rover.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui_rover.cpp), [ui_arm.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui_arm.cpp), [display.cpp](file:///D:/Cynexis/Firmware/Display/src/display/display.cpp)
- Production system: [inmp441_test.cpp](file:///D:/Cynexis/Firmware/Display/src/system/inmp441_test.cpp), [assistant_conversation.cpp](file:///D:/Cynexis/Firmware/Display/src/system/assistant_conversation.cpp)
- LVGL 8.4.0 internals: `.pio/libdeps/esp32dev/lvgl/src/core/lv_obj_tree.c` (`lv_obj_del_async`, `obj_del_core`), `.pio/libdeps/esp32dev/lvgl/src/misc/lv_mem.c` (`lv_mem_alloc` with `LV_MEM_CUSTOM=1`)
- Docs: [VA_3_5_UI_OPTIMIZATION_PLAN.md](file:///D:/Cynexis/docs/VA_3_5_UI_OPTIMIZATION_PLAN.md), [CURRENT_SYSTEM_STATUS.md](file:///D:/Cynexis/docs/CURRENT_SYSTEM_STATUS.md)

---

## 3. Baseline Backup Locations and Hashes

All pre-audit baselines (binaries, bootloaders, partitions, `platformio.ini`, and source snapshots) are preserved outside `.pio` in `D:\Cynexis\Backups\VA-3.5.2\` with full manifest at `D:\Cynexis\Backups\VA-3.5.2\SHA256SUMS.txt`:
- **Pre-VA-3.5 Production (`bin_pre_va35/firmware.bin`):** `35C67CEA364C072776A22012FE52D479282DBFC8FB2BD22AD921A4BA75355258`
- **Stage D2 Diagnostic (`bin_stage_d2/firmware.bin`):** `79E40EDC00FB00B910FDBD83312F357050B558B8A452429FE6E93FBFCD5AD82A`
- **Pre-fix H2 (`bin_h2/firmware.bin`):** `C1EE635BEC2B3456F4BA4427642B6BC8F56144CE8D89D68D7EDE0895BF7934BE`
- **Bootloader (`bootloader.bin`) & Partitions (`partitions.bin`):** `3D234A7471F67B013686DABD4DEE7C1FA915C9928463616A94BC9297ACF1ABF8` / `AAAE2888C5A6A348004B5B436F47ABB25AE32E72D9003902955A998EDA723EDD`
- *(Note: H1 binary was superseded in `.pio/build/esp32dev/` by H2 before this backup step; H1 build metrics `110,896 B` RAM / `1,432,369 B` Flash are recorded in Section 14.)*

---

## 4. H1 Boot Lifecycle Findings

- **Preserved:** 6.0s CYNEXIS boot animation, phases 1–8, visual styling, and `boot_timer` deletion (`lv_timer_del`).
- **LVGL Inspection (`lv_obj_tree.c` L121-L125, L344-L356):** `lv_obj_del_async(obj)` defers deletion via `lv_async_call(lv_obj_del_async_cb, obj)` until the next `lv_timer_handler()` tick; calling `lv_obj_del(scr_boot)` from `boot_timer_cb` (after `lv_scr_load(target_next_screen)`) is safe because `boot_timer_cb` is outside `scr_boot`'s event dispatch and `lv_scr_act() != scr_boot`.

---

## 5. H2 Lifecycle Manager Findings

- `ScreenLifecycleEntry` table cleanly separates screen identification (`ScreenId`), creation (`create_fn`), and future destruction (`destroy_fn`).
- With `LV_MEM_CUSTOM=1` (`lv_mem.c` L136-L140), `lv_mem_alloc()` delegates to `malloc()` and returns `NULL` on OOM; individual `ui_*_create()` functions assume non-null `lv_obj_create()` results, so checking `largest_dma` headroom before creation + keeping the active valid screen on `NULL` return is essential.

---

## 6. Verified Defects with File and Line References

1. **`ui_boot.cpp` (pre-fix `boot_cleanup_resources()`):** Logged `[BOOT MEM] POST_CLEANUP` immediately after `lv_obj_del_async(scr_boot)` before LVGL actually freed `scr_boot`.
2. **`ui_boot.cpp` (pre-fix `boot_cleanup_resources()`):** Set `boot_cleanup_done = true` and deleted `boot_timer` *before* verifying `target_next_screen && lv_obj_is_valid(target_next_screen)`.
3. **`ui_boot.cpp` (pre-fix `ui_boot_start()`):** Allowed duplicate `ui_boot_start()` while `scr_boot` was active (`lv_scr_act() == scr_boot`), which could leak `scr_boot`.
4. **`ui.cpp` (pre-fix `destroy_inactive_screen()`):** Cleared `*entry->slot = NULL` and logged `DESTROY` immediately upon calling `lv_obj_del_async(old_scr)` without tracking `pending_delete`, allowing `A -> B -> A` before the next LVGL tick to allocate a duplicate `A`.
5. **`ui.cpp` (pre-fix `ui_init()`):** Set `g_active_screen = SCREEN_HOME` before the 6.0s boot animation finished (`scr_boot` was active).
6. **`ui.cpp` (pre-fix `ui_switch_to()` / `ui_is_transition_in_progress()`):** Did not block overlapping navigation while an async screen deletion was still pending.

---

## 7. Exact Corrections Implemented

- **[ui_boot.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui_boot.cpp):**
  - Validate `target_next_screen && lv_obj_is_valid(target_next_screen)` *before* setting `boot_cleanup_done = true` or stopping `boot_timer`.
  - Delete `scr_boot` synchronously (`lv_obj_del(scr_boot)`) after `lv_scr_load(target_next_screen)` so `[BOOT MEM] POST_CLEANUP` measures true post-free DMA heap.
  - Reject duplicate `ui_boot_start()` if `scr_boot` is already active; call `ui_notify_boot_complete()` after cleanup.
- **[ui.h](file:///D:/Cynexis/Firmware/Display/src/ui/ui.h) & [ui.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui.cpp):**
  - Added `ScreenRuntimeState` (`pending_delete`, `pending_delete_obj`, `instance_id`, `delete_req_ms`) and `on_screen_deleted_cb` (`LV_EVENT_DELETE`) verifying `rt.pending_delete_obj == deleted_obj` before clearing `pending_delete` and logging `DESTROY_CONFIRMED` with actual post-free DMA heap.
  - `ensure_screen_created()` refuses creation if `rt.pending_delete` is true; `destroy_inactive_screen()` ignores duplicate async deletes on the same `old_scr`.
  - `ui_is_transition_in_progress()` and `ui_switch_to()` guard against `g_transition_in_progress || any_delete_pending()`.
  - Added `ui_notify_boot_complete()` so `g_active_screen` remains `SCREEN_BOOT` until boot cleanup finishes.

---

## 8. Screen Ownership Rules

1. **Single Owner:** `ui.cpp` owns screen root allocation (`*entry->slot`) and deletion (`lv_obj_del_async`).
2. **Screen Cleanup Hook (`destroy_fn`):** Each screen's `*_destroy()` (to be added in H3–H5) must **only** stop its own `lv_timer_t` / `lv_anim_t` objects and `NULL` its file-static widget pointers — never call `lv_obj_del()` on the root screen or shared assets/fonts.
3. **Shared Resources:** Flash assets (`src/ui/assets/*.c`, `cynexis_wallpaper.c`), fonts, `display.cpp` draw buffer, and system singletons (`inmp441_test`, `assistant_conversation`, `time_manager`) are never freed by screen destruction.

---

## 9. Asynchronous Deletion Safety

`destroy_inactive_screen()` nulls `*entry->slot`, records `pending_delete = true` and `pending_delete_obj = old_scr`, and schedules `lv_obj_del_async(old_scr)`. `on_screen_deleted_cb` (`LV_EVENT_DELETE`) checks `rt.pending_delete_obj == deleted_obj`, preventing stale deletion callbacks from touching a newer instance, and only then clears `pending_delete` and logs `DESTROY_CONFIRMED`.

---

## 10. Navigation Transition Safety

`ui_switch_to()` rejects re-entrant calls while `g_transition_in_progress || any_delete_pending()`. Destination creation failure (`ensure_screen_created()` returning `NULL`) clears `g_transition_in_progress` and returns **without** modifying or deleting the active screen.

---

## 11. Application State Protection

- `inmp441_test.cpp` (`g_user_mic_enabled`, `g_capture_active`, `g_stt_awaiting_reply`, `:8765`), `assistant_conversation.cpp` (`g_conv_msgs`, `g_conv_version`, `:8766`), `time_manager.cpp` (`g_time_data`), `RoverState`, and `ArmState` remain independent of LVGL object lifetime and were not modified.

---

## 12. Memory and Timing Instrumentation

- **Boot (`ui_boot.cpp`):** `[BOOT MEM] PRE_BOOT`, `DURING_BOOT`, `POST_CLEANUP` (`dma`, `largest_dma`).
- **Lifecycle (`ui.cpp`):** `[UI LC CREATE]` (`dur_ms`, `heap`, `int`, `dma`, `largest_dma`), `[UI LC DESTROY_SCHED]`, `[UI LC DESTROY_CONFIRMED]` (post-free `dur_ms`, `dma`, `largest_dma`).
- **Main Loop (`main.cpp`):** `[SYS MEM]` every `10s` (`scr`, `heap`, `min_heap`, `int`, `largest_int`, `dma`, `largest_dma`, `stack_hwm`, `max_lvgl_ms`, `max_loop_ms`).

---

## 13. Executed Regression Tests

- **Host-side mock regression suite ([test_ui_lifecycle_host.py](file:///D:/Cynexis/Testing/test_ui_lifecycle_host.py)):** **Executed** via `D:\Cynexis\.venv\Scripts\python.exe` — **`15/15` tests passed (`0.001s`)**, covering all 16 lifecycle scenarios (non-existent screen, duplicate create, valid nav, invalid destination, active-screen delete protection, repeated delete, nav while delete pending, rapid repeated nav, recreation after delete, alloc failure, partial screen alloc, stale timer/anim cleanup, conversation updates while absent, mic state preservation, boot cleanup idempotency).
  - *Scope note:* Host-side mock tests validate the state-machine logic; physical ESP32 hardware behavior requires on-device validation after H3+.

---

## 14. Compilation Results (`esp32dev`, Not Uploaded)

| Build | Status | Duration | RAM | Flash | Errors / Warnings |
| :--- | :---: | :---: | :---: | :---: | :---: |
| **Baseline (Pre-VA-3.5)** | `SUCCESS` | `80.56s` | `33.8%` (`110,896 B`) | `45.5%` (`1,431,893 B`) | `0` / `0` |
| **H1 (`ui_boot.cpp`)** | `SUCCESS` | `25.84s` | `33.8%` (`110,896 B`) | `45.5%` (`1,432,369 B`) | `0` / `0` |
| **H2 (Pre-fix)** | `SUCCESS` | `21.69s` | `33.9%` (`110,968 B`) | `45.6%` (`1,433,721 B`) | `0` / `0` |
| **H2 (Post-audit fixes)** | `SUCCESS` | `21.79s` | `33.9%` (`111,048 B`) | `45.6%` (`1,434,477 B`) | `0` / `0` |

---

## 15. Remaining Risks and Missing Evidence

1. **H1–H2 are foundational (`g_lazy_mode = false`):** Production DMA headroom will not improve until H3–H5 enable lazy screen creation/destruction.
2. **Stage D2 missing raw logs:** While Stage D2 summary metrics (`19` utterances, `16` consecutive `rid 5–20`, `EAGAIN=0`, `lowest DMA=53,644 B`) were confirmed by user sign-off, the raw 5-minute soak, 5 MIC OFF/ON cycle, and `WinError 10054` log lines were not available in the pasted transcripts and remain unverified at the raw-log level.
3. **LVGL `304 ms` spike:** Remains unaddressed until Phase F / H7.

---

## 16. Proposed H3 Implementation (Home & App Drawer Migration)

- **Scope:** Add `ui_home_destroy()` ([ui_home.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui_home.cpp)) and `ui_apps_destroy()` ([ui_apps.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui_apps.cpp)) to null all static widget pointers (`lbl_hour/min/day/date`, `card_*`, `widget_*`, `page1/2_grid`, `btn_*`), register them in `k_screen_table[]`, and enable lazy mode for `HOME` and `APPS` only (`Rover`, `Arm`, `Assistant` remain untouched until H4–H5).
- **Navigation:** Restore original `Home → Apps → Assistant/Rover/Arm` and `Apps → Home` back-button behavior. Pending app screens (`CAMERA..CALIBRATION`) remain safe log-only stubs.
- **Clock & State Safety:** Guard `ui_home_update_clock()` when `lbl_hour == NULL` (Home absent) and apply `g_time_data` immediately inside `ui_home_create()` / post-creation sync.
- **Estimated Memory Gain (H3 alone):** Reclaims `Home` (`9,360 B`) when `Apps` is open, or `Apps` (`~15–20 KB` estimated from Stage D2's `60.25 KB` combined `Rover+Arm+Apps`) when `Home` is active — **not** the full `60.25 KB` until H4 (`Assistant` `11,368 B`) and H5 (`Rover` + `Arm`) are also migrated. Temporary overlap during `Home ↔ Apps` transition is `~25–30 KB`.

---

## 17. Rollback Procedure

- Restore pre-audit H2 or pre-VA-3.5 baseline from `D:\Cynexis\Backups\VA-3.5.2\bin_pre_va35\` / `src_h2\`, or flash preserved `esp32dev_net_diag_stage_d2` (`79E40EDC...`) to `COM5`.

