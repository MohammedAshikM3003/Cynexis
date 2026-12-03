# CYNEXIS — DEM-1 Demo App Implementation Report

**Date:** 2026-12-03  
**Branch:** `dev/dem-1-demo` (branched from `origin/dev/gal-1-gallery` at `f96e6ab65ac20450f62a108cfe2f9d34caa5f552`)  
**Status:** **COMPILED & HOST-TESTED — PHYSICAL TFT VALIDATION PENDING (NOT UPLOADED TO COM5)**

---

## 1. Completed Stages & Files
- **DEM-1B / DEM-1C (`ui_demo.h`, `ui_demo.cpp`):** `320×240` LVGL Demo App inside `312×232` glass container:
  - Header (`y=2..24`): `< APPS` (`54×21`), `DEMO` title + `#2563EB` underline, `LV_SYMBOL_WIFI` + dot + `SIM`/`WIFI OK`/`OFFLINE`.
  - 3×2 Mode Grid (`98×29`, `x={4,107,210}`, `y={27,59}`): `FULL SYSTEM` (default, composed from `rover_icon` + `arm_icon` + `camera_icon` zoomed `115`), `ROVER`, `ARM`, `CAMERA`, `GLOVE`, `ASSISTANT`.
  - Description Panel (`y=92, h=30`), Progress Panel (`y=125, h=38`, `STEP X/Y`, operation text, `%`, `lv_bar`), Control Buttons (`y=166, h=28`: green `START`, blue `PAUSE`/`RESUME`, red `STOP`), and Rover-matched Bottom Nav (`y=199, h=26`: `CAMERA`, `ROVER`, `ARM`).
- **DEM-1D / DEM-1E (`demo_controller.h`, `demo_controller.cpp`):** Non-blocking state machine (`IDLE`, `INITIALIZING`, `RUNNING`, `PAUSED`, `STOPPING`, `STOPPED`, `COMPLETED`, `ERROR`) with wrap-safe timing, completed-step percentage calculation, mode locking, fault injection/recovery, and `DEMO_UI_SIMULATION=0` production default.
- **DEM-1F (`ui.cpp`):** Registered `SCREEN_DEMO` under `POLICY_LAZY`; `ui_demo_destroy()` stops active runs, deletes `demo_tick_timer`, and nulls all LVGL pointers; `lv_async_call` used for navigation.
- **DEM-1G (`Testing/test_demo_ui_host.py`, `platformio.ini`):** Added 7 executable/source host test methods covering all 20 DEM-1G scenarios, and `[env:esp32dev_dem_1h_sim]` (`-D DEMO_UI_SIMULATION=1`).

## 2. Asset Reuse
Reused `rover_icon`, `arm_icon`, `camera_icon`, `control_glove_icon`, `assistant_icon`, `play_icon`, `pause_icon`, `stop_icon`, `LV_SYMBOL_WIFI`, and `"< APPS"`. **0 new PNGs or descriptors created.**

## 3. Host Test Results
- `pytest Testing/test_ui_lifecycle_host.py Testing/test_gallery_ui_host.py Testing/test_demo_ui_host.py -v`: **20 passed** (`0.19 s`).
  - Executable behavior tests: `test_01_to_04`..`test_17_to_19` + `test_20` production disabled harness.
  - Source inspection: `test_20` also verifies `#define DEMO_UI_SIMULATION 0` in `demo_controller.h`.
- **Skipped:** `Testing/test_stt_tx_sm.cpp` (host `g++` unavailable; tracked as unresolved).

## 4. Firmware Compilation & Hash Comparison
| Environment | Status & Duration | Static RAM | Flash | `.bin` Size | SHA256 |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **`esp32dev_tcp_mitigation_heap`** | **SUCCESS** (`139.43 s`) | `25.6%` (`83,912` B) | `47.4%` (`1,489,833` B) | `1,496,416` B | `68FC38874578E037C5E7A5133A7C5C4048BF9771394979BEE1F98A241797F516` |
| **`esp32dev_gal_1h_sim`** | **SUCCESS** (`124.87 s`) | `25.6%` (`83,912` B) | `47.4%` (`1,491,241` B) | `1,497,824` B | `0DEE7EEDFE5DBCAD4F73727AB2872EC5B51A022DA6C766747006F24DB8CF30A8` |
| **`esp32dev_dem_1h_sim`** | **SUCCESS** (`122.79 s`) | `25.6%` (`83,912` B) | `47.4%` (`1,489,785` B) | `1,496,368` B | `A6C34429DBCB2BF35267771BF577C5E3984BE03EBD6E1F69E27BF299319CA539` |

- Baseline comparison (`GAL-1` clean checkout `1,489,552` B / `83,608` B RAM): `+304` B static RAM, `+6,864` B `.bin` size.
- Preserved artifacts: `Testing/Diagnostics/DEM-1/`.

## 5. Physical TFT Validation Checklist & Limitations
- **Checklist (Pending Upload Approval on `COM5`):** Header/Wi-Fi, 3×2 mode selection & locking, description updates, step/progress/percentage accuracy, Start/Pause/Resume/Stop/Error recovery, `CAMERA`/`ROVER`/`ARM`/`< APPS` async navigation, 20-cycle heap/DMA soak (`dma >= 32,768` B, `largest_dma >= 16,384` B), INMP441/AI assistant non-regression.
- **Limitations:** Simulation-only (`DEMO_UI_SIMULATION=0` disables execution in production); no real actuator/PC coordinator commands; `Testing/test_stt_tx_sm.cpp` skipped on host; runtime DMA thresholds not yet physically measured for Demo.
