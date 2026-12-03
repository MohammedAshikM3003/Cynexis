# CYNEXIS — GLV-1A Control Glove App Architecture & Repository Audit

**Date:** 2026-12-03  
**Target Display:** ESP32 Display / Status Hand (`COM5`, MAC `28:05:A5:E2:85:B8`, 320×240 ILI9341 + XPT2046 + LVGL 8.4.0)  
**Stage:** `GLV-1A` — Architecture & Repository Audit Only (**Implementation/Compilation/Upload Pending Approval**)

---

## 1. Existing Implementation Status
- **Display UI Hook:** `ScreenId::SCREEN_CONTROL` is defined in [ui.h](file:///D:/Cynexis/Firmware/Display/src/ui/ui.h#L18) and [ui_apps.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui_apps.cpp#L39) maps `"Control"` (`&control_glove_icon`) to `SCREEN_CONTROL`. [ui.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui.cpp) has no `k_screen_table` entry yet and logs `"[UI NAV] Control App tapped (screen pending implementation)"`.
- **Control Glove Firmware (`Firmware/ControlGlove/control_glove/control_glove.ino`):** Implemented `50 Hz` flex + MPU6050 reader and ESP-NOW transmitter (`GloveToRobotPacket`).
- **Git Branches:** `main` (`f70191f`, PR #1 merged), `dev/dem-1-demo` (`3b93296`), `dev/gal-1-gallery` (`f96e6ab`), `dev/va-4a6-baseline` (`ccec96a`). Proposed branch for GLV-1B+: `dev/glv-1-control-glove` in an isolated short-path worktree (`C:\Temp\wt_glv1`).

## 2. Hardware & Sensor Inventory (Verified from `control_glove.ino`)
- **Flex Sensors (5× 12-bit ADC, `ADC_11db`):** Thumb `GPIO 34`, Index `GPIO 35`, Middle `GPIO 32`, Ring `GPIO 33`, Pinky `GPIO 39 (SVP)` (`4`-sample averaging filter).
- **IMU (MPU6050, `0x68`):** `SDA = GPIO 21`, `SCL = GPIO 22`, `400 kHz` I2C, `±2g` (`16384 LSB/g`), `±250 deg/s` (`131 LSB/(deg/s)`), DLPF `0x03`. `mpuOK` tracks `WHO_AM_I` (`0x68`/`0x69`) and `mpuReadRaw()` I2C success.
- **Disconnected Flex Detection:** **Not supported** in current firmware/hardware (no open-circuit pull-down fault check; raw ADC is simply constrained to `0..100%`).

## 3. Actual Gesture Mapping Table (`control_glove.ino` & `cynexis_protocol.h`)
| ID | Gesture Name | Flex / IMU Condition | Target | Command Mapping | Neutral / Invalid | Confidence | Icon |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| `0x00` | `GESTURE_NONE` | No rule matched | Both | No gesture change | Invalid/unrecognized pose | N/A in `0xC1` | `gesture_black_icon` |
| `0x01` | `GESTURE_FIST` | All 5 flex `> 90%` | Arm | `arm.gripper = 20` (Close) | Neutral = `OPEN_HAND` | N/A | `gesture_black_icon` |
| `0x02` | `GESTURE_OPEN_HAND` | All 5 flex `< 30%` | Arm | `arm.gripper = 180` (Open) | **Neutral pose** | N/A | `gesture_black_icon` |
| `0x03` | `GESTURE_POINT_UP` | `I<35`, `M,R,P>65` | Arm | `arm.elbow = 130` (Raise) | — | N/A | `arrow_forward_icon` |
| `0x04` | `GESTURE_POINT_DOWN` | `I,M,R,P>65` | Arm | `arm.elbow = 50` (Lower) | — | N/A | `arrow_backward_icon` |
| `0x05` | `GESTURE_THUMBS_UP` | `T<35`, `I,M,R,P>70` | Mode | Toggles `DRIVE <-> ARM` | Latched (`thumbToggleLock`) | N/A | `gesture_black_icon` |
| `0x06` | `GESTURE_PEACE` | Reserved (`0x06`) | — | **Not detected in `detectGesture()`** | — | N/A | — |
| `0xFF` | `GESTURE_EMERGENCY_STOP` | `\|roll\|>75° \|\| \|pitch\|>75°` | Both | `MOTOR_STOP`, Arm `{90,90,90,180}` | Overrides all | N/A | `emergency_icon` |
| Tilt | Drive Tilt (`DRIVE_MODE`) | `\|pitch\|>15°` or `\|roll\|>15°` | Rover | `FWD` / `REV` / `SPIN_R` / `SPIN_L` | `DEAD_ZONE = 15°` → `STOP` | N/A | `arrow_*_icon` |

*(Note: `Backend/serial_bridge/glove_receiver.py` implements a separate `HandGestureRecognizer` with `confidence`, `is_stable`, and `stable_count` for PC USB-serial bridge only.)*

## 4. Wireless Communication Architecture
- **Current Path:** Control Glove (`24`-byte `GloveToRobotPacket`, magic `0xC1`, XOR checksum, `50 Hz`, ESP-NOW Ch `1`) → **Rover ESP32** (`MAC_ROBOT`).
- **Display/Status Hand Gap:** Display ESP32 (`28:05:A5:E2:85:B8`) does **not** currently receive `0xC1` or `0xC2` packets. Future integration will deliver glove state via PC Coordinator (`UDP :8766` `DEVICE_STATUS`) or Rover `RobotToStatusPacket` (`0xC2`).
- **Wi-Fi vs. Glove Link:** Display Wi-Fi connection does **not** prove Control Glove transmitter connectivity; separate `glove_connected` / telemetry-age state is required.

## 5. Battery Telemetry Availability
- **Current Firmware (`control_glove.ino:759-760`):** `packet.glove_battery_pct = 100;` is **hardcoded**; no battery voltage ADC pin is implemented yet. Display must show `"--%"` / unavailable in production when no live telemetry exists.

## 6. Existing Calibration Algorithm
- **MPU6050 (`calibrateMPU()`):** Runs once in `setup()` (`1000 ms` settle + `100` samples at `10 ms` = `1.0 s`, keeping glove still), computes `rollZero` and `pitchZero` in RAM only (not persisted to NVS).
- **Flex Sensors (`flexCal[5]`):** Hardcoded in RAM (`Thumb/Index/Ring {500, 3000}`, `Middle {300, 3000}`, `Pinky {50, 3150}`). No interactive open-hand / closed-hand calibration routine or NVS persistence exists yet in `control_glove.ino`.
- **UI Calibration Flow (GLV-1):** Multi-step guided wizard (`1. Flat & Still -> MPU Zero`, `2. Open Hand -> Flex Straight`, `3. Closed Fist -> Flex Bent`, `4. Validate & Apply / Cancel`), simulated in `GLOVE_UI_SIMULATION=1` without writing sensor hardware.

## 7. Proposed Pixel-Level Layout (`320×240`, inside `312×232` Glass Card)
- **Header (`y=2..24`):** `< APPS` `(4,2,54,21)`, `CONTROL GLOVE` `(64,5)` `montserrat_10` + `#2563EB` underline `(64,19,92,2)`, Glove link dot + `"OFFLINE"`/`"SIM"` `(170,6)`, Battery symbol + `"--%"` `(256,6)` (compact `montserrat_10` prevents clipping of the long title and badges).
- **Left Panel (`x=4, y=28, w=150, h=166`):**
  - `CURRENT GESTURE` heading `(8, 4)` `montserrat_8`.
  - Gesture icon `(46, 22, 56×56)` (`gesture_black_icon` / directional / `emergency_icon`).
  - Gesture name `(8, 86, 134, 16)` `montserrat_12` centered.
  - Active Alert banner `(6, 110, 138, 48)` clickable to open `CONTROL GLOVE ALERTS` view (shows highest-priority alert + `"N alerts >"` badge when `count > 1`).
- **Right Panel (`x=158, y=28, w=150, h=166`):**
  - `CONTROL TARGET` heading `(8, 4)` `montserrat_8`.
  - `ROVER` `(6, 18, 66, 30)` & `ARM` `(78, 18, 66, 30)` toggle buttons.
  - `PAUSE` / `RESUME` `(6, 54, 138, 30)` (`#2563EB` / `#F59E0B`).
  - `EMERGENCY STOP` `(6, 90, 138, 34)` (`#DC2626` red, `emergency_icon` + `"E-STOP"` — software safe-stop request).
  - `CALIBRATE GLOVE` `(6, 130, 138, 30)` (`#EFF6FF`, `calibration_icon` + `"CALIBRATE"`).
- **Bottom Navigation (`y=199, h=26`):** `CAMERA` `(4,199,96,26)`, `ROVER` `(108,199,96,26)`, `ARM` `(212,199,96,26)` (exact Rover style).

## 8. Asset Audit & Missing PNGs
- **Reused Existing Descriptors:** `control_glove_icon`, `gesture_black_icon`, `arrow_{forward,backward,left,right}_icon`, `rover_icon`, `arm_icon`, `camera_icon`, `pause_icon`, `play_icon`, `stop_icon`, `emergency_icon`, `calibration_icon`, `alerts_icon`, `info_icon`, `LV_SYMBOL_WIFI`, `LV_SYMBOL_BATTERY_*`, `LV_SYMBOL_WARNING`, `LV_SYMBOL_RIGHT`, `"< APPS"`.
- **Genuinely Missing PNGs (optional if LVGL symbol fallbacks are not preferred):**
  1. `wireless_lost.png` (`16×16` transparent RGBA — Header/Alert disconnected icon; composable/fallback: `LV_SYMBOL_WARNING` + `LV_SYMBOL_WIFI`)
  2. `battery_low.png` (`16×16` transparent RGBA — Battery low alert; fallback: `LV_SYMBOL_BATTERY_1` recolored `#DC2626`)
  3. `invalid_gesture.png` (`24×24` transparent RGBA — Invalid gesture state; fallback: `gesture_black_icon` recolored `#F59E0B`)

## 9. Proposed Module Structure
- `Firmware/Display/src/system/glove_controller.h` & `.cpp` (safety state machine, alert manager, telemetry timeout, simulation fixture)
- `Firmware/Display/src/ui/ui_control_glove.h` & `.cpp` (main view, `CONTROL GLOVE ALERTS` sub-view, `CALIBRATE GLOVE` wizard sub-view under `SCREEN_CONTROL`)
- `Firmware/Display/src/ui/ui.cpp` (register `SCREEN_CONTROL` under `POLICY_LAZY`)
- `Testing/test_control_glove_host.py` (executable state-machine, alert-manager, and lifecycle host tests)

## 10. Centralized Alert Manager (`MAX_ALERTS = 8`)
Supports: `MPU6050_ERROR` (Critical), `WIRELESS_LOST` (Critical), `FLEX_FAULT` (Critical/Warning, finger index), `BATTERY_LOW` (Warning), `CALIBRATION_REQUIRED` (Warning), `INVALID_GESTURE` (Warning), `GLOVE_PAUSED` (Info).
- Deduplicates by `AlertType`, sorts by severity (`CRITICAL > WARNING > INFO`), prevents dismissing an active underlying hardware fault (dismiss only hides toast/acknowledges UI until fault clears), and opens `CONTROL GLOVE ALERTS` list when tapped.

## 11. Control & Safety State Machine
- **States:** `GLV_OFFLINE`, `GLV_READY`, `GLV_ACTIVE`, `GLV_PAUSED`, `GLV_CALIBRATING`, `GLV_STOP_LATCHED`, `GLV_FAULT`.
- **Safety Invariants:** Target switch (`ROVER <-> ARM`) inhibits commands until neutral pose (`OPEN_HAND` + tilt in `DEAD_ZONE`); `PAUSE` inhibits gesture commands; `STOP_LATCHED` inhibits all motion and requires explicit user reset (`CLEAR STOP`); connection loss, stale telemetry (`> 500 ms` matching `COMMS_WATCHDOG_MS`), or critical fault inhibits motion and never auto-resumes on reconnect; calibration inhibits gesture control until completed/cancelled. Software `E-STOP` is a UI safe-stop request, not a certified physical E-Stop.

## 12. Simulation & Future Hardware Integration
- `GLOVE_UI_SIMULATION=0` production default (offline/unavailable state, `"--%"` battery, controls guarded).
- `esp32dev_glv_1h_sim` (`-D GLOVE_UI_SIMULATION=1`): simulates all confirmed gestures, target switch, pause/resume, latched stop, calibration wizard, individual/multiple alerts, and link loss.
- Future integration: PC Coordinator / Rover `0xC2` forwards glove telemetry to Display; Display sends software `PAUSE`/`STOP`/`TARGET`/`CALIBRATE` requests to Coordinator (`SafetyValidator` + `ActionRegistry`).

## 13. Memory, Lifecycle & Checkpoint Plan (`GLV-1B` – `GLV-1J`)
- Preserve `dma >= 32,768 B`, `largest_dma >= 16,384 B`, `POLICY_LAZY`, `lv_async_call` navigation, timer/pointer cleanup, and INMP441/VAD/TCP audio untouched (track `Testing/test_stt_tx_sm.cpp` as unresolved on host).
- **Stages:** `GLV-1B` (`glove_controller` + alerts) → `GLV-1C` (`ui_control_glove` main view) → `GLV-1D` (Alerts & Calibration sub-views) → `GLV-1E` (`ui.cpp` lifecycle) → `GLV-1F/1G` (host tests + `esp32dev_tcp_mitigation_heap` & `esp32dev_glv_1h_sim` builds + `GIT-GLV-01` clean-checkout push on `dev/glv-1-control-glove`) → `GLV-1H/1I/1J` (physical TFT validation after upload approval + `GIT-GLV-02`).

