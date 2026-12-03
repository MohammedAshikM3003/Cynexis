# CYNEXIS — GLV-1 Control Glove App Implementation Report

**Date:** 2026-12-03  
**Branch:** `dev/glv-1-control-glove` (branched from verified `origin/dev/dem-1-demo` @ `3b93296`)  
**Worktree:** `C:\Temp\wt_glv1`  
**Hardware Status:** Compiled cleanly for ESP32 (`COM5` **NOT** flashed; physical TFT validation pending)

---

## 1. Architecture & Implementation Summary

- **Controller (`Firmware/Display/src/system/glove_controller.h`, `glove_controller.cpp`):**
  - Production default `#define GLOVE_UI_SIMULATION 0`; simulation flag `-D GLOVE_UI_SIMULATION=1` isolated in `[env:esp32dev_glv_1h_sim]`.
  - States: `GLV_OFFLINE`, `GLV_READY`, `GLV_ACTIVE`, `GLV_PAUSED`, `GLV_CALIBRATING`, `GLV_STOP_LATCHED`, `GLV_FAULT`.
  - Safety rules:
    - Neutral enforcement prior to activation/resume/recovery (`GLV_GEST_OPEN_HAND` is **not** neutral in `GLV_TARGET_ARM` mode; `GLV_GEST_FIST` is required).
    - Latched software stop (`stop_latched`) persists across `glove_controller_on_ui_exit()` and requires explicit `glove_controller_recover_stop()` under neutral gesture.
    - Target switching (`ROVER` vs `ARM`) is locked during `GLV_CALIBRATING`, `GLV_STOP_LATCHED`, and `GLV_FAULT`.
    - Priority-sorted, deduplicated bounded alert queue (`GLV_MAX_ALERTS = 8`, `GLV_SEV_CRITICAL > GLV_SEV_WARNING > GLV_SEV_INFO`).
    - Simulated multi-stage calibration wizard (`INTRO -> MPU_STILL -> FLEX_OPEN -> FLEX_CLOSED -> DONE`) with failure and cancel paths.
    - Unavailable battery reported as `-1` (`"--%"` in UI) when `GLOVE_UI_SIMULATION=0`.
- **UI (`Firmware/Display/src/ui/ui_control_glove.h`, `ui_control_glove.cpp`):**
  - `320×240` LVGL layout matching CYNEXIS glass-card design system, reusing existing icon headers (`0` new PNG assets).
  - Header (`< APPS` back button, `CONTROL GLOVE` + `#2563EB` underline, connectivity dot/label, battery symbol + percentage).
  - State badge, `ROVER MODE` / `ARM MODE` selector, Gesture & Telemetry card, Action buttons (`ACTIVATE`/`PAUSE`/`RESUME`, `SW STOP`/`RECOVER`, `CALIBRATE`, `ALERTS (N)`), and Rover-matched `96×26` bottom navigation (`CAMERA`, `ROVER`, `ARM`).
  - Two integrated modal overlays: `CONTROL GLOVE ALERTS` (scrollable, severity-colored, `ACK` buttons) and `CALIBRATE GLOVE` (stage label, progress bar, `CANCEL`/`NEXT`/`DONE`).
  - Non-blocking `250 ms` `lv_timer_t`, `lv_async_call` navigation, full timer deletion and widget-pointer nulling in `ui_control_glove_destroy()`.
- **Lifecycle Registration (`Firmware/Display/src/ui/ui.cpp`):**
  - Registered `{ SCREEN_CONTROL, "CONTROL", POLICY_LAZY, &screen_control, ui_control_glove_create, ui_control_glove_destroy }` in `k_screen_table[]`.

---

## 2. Verification Results

### Host Tests (`python -m unittest discover -s Testing -p "test_*_host.py" -v`)
- `test_control_glove_host.py`: **30/30 passed** (24 executable state-machine/safety tests + 6 source-inspection checks)
- `test_demo_ui_host.py`: **7/7 passed**
- `test_gallery_ui_host.py`: **9/9 passed**
- `test_ui_lifecycle_host.py`: **4/4 passed**
- **Total Python Host Suite:** **50/50 passed** (`0.032s`)
- `Testing/test_stt_tx_sm.cpp`: **Skipped** (no `g++`/`clang++`/`gcc` compiler on host)

### PlatformIO Firmware Builds (Isolated Worktree `C:\Temp\wt_glv1`)

| Environment | Status | RAM | Flash | Binary Size | SHA256 |
| --- | --- | --- | --- | --- | --- |
| `esp32dev_tcp_mitigation_heap` | SUCCESS | 25.9% (`84888` / `327680` B) | 47.7% (`1500717` / `3145728` B) | `1507296` B | `E56813012AD50D74D096276D176425DEE10B1B900B479BDB1BC4F63EE8C18726` |
| `esp32dev_gal_1h_sim` | SUCCESS | 25.9% (`84888` / `327680` B) | 47.8% (`1502125` / `3145728` B) | `1508704` B | `D19A9735B8C2F430C23248653C4BD3E4AC38F0FBDE0C586778D8DD287E01B30A` |
| `esp32dev_dem_1h_sim` | SUCCESS | 25.9% (`84888` / `327680` B) | 47.7% (`1500669` / `3145728` B) | `1507248` B | `52E4A63BB7056789166056526B2D105CAB349CF29DBE104E502829900E292805` |
| `esp32dev_glv_1h_sim` | SUCCESS | 25.9% (`84888` / `327680` B) | 47.7% (`1500941` / `3145728` B) | `1507520` B | `CE64F2A4B53A008206C43B7439AB6DC1AC17F578FFA381EF2A5B637B95469BB9` |

Artifacts, `.map` files, build logs, source snapshots, and host tests are archived in `D:\Cynexis\Testing\Diagnostics\GLV-1\`.
