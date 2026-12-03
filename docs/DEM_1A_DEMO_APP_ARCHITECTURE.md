# CYNEXIS — DEM-1A Demo App Architecture & Repository Audit

**Date:** 2026-12-03  
**Target Hardware:** ESP32 Display / Status Hand Controller (`COM5`, MAC `28:05:A5:E2:85:B8`, 320×240 ILI9341 + XPT2046 + LVGL 8.4.0)  
**Stage:** `DEM-1A` — Architecture & Repository Audit Only (**Implementation/Compilation/Upload Pending Approval**)

---

## 1. Existing Demo App Implementation Status
- `ScreenId::SCREEN_DEMO` is defined in [ui.h](file:///D:/Cynexis/Firmware/Display/src/ui/ui.h#L16).
- [ui_apps.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui_apps.cpp#L36) maps the Page 1 `"Demo"` card (`&demo_icon`) to `SCREEN_DEMO`.
- [ui.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui.cpp#L234) has **no** `k_screen_table` entry for `SCREEN_DEMO` yet and logs `"[UI NAV] Demo App tapped (screen pending implementation)"`.
- No `ui_demo.*` or `demo_controller.*` files exist in the repository.

## 2. Repository & Branch Audit
- **Verified Baselines Preserved:**
  - `VA-4A.6` (`Testing/Diagnostics/VA-4A.5.6/bins/firmware.bin`, SHA256 `ECFB0C0B...`)
  - `CAM-1G` (`Testing/Diagnostics/CAM-1G/artifacts/firmware.bin`, SHA256 `778399B0...`)
  - `GAL-1` Prod (`Testing/Diagnostics/GAL-1/artifacts/firmware.bin`, SHA256 `C8764680...`)
  - `GAL-1H` Sim (`Testing/Diagnostics/GAL-1H/artifacts/firmware.bin`, SHA256 `E0465829...` / `1C2D6681...`; physical validation still pending, not locked)
- **Git Branches Verified:**
  - `main`: `d617e97bee6fa1645d48c8aa8d86b62cea66fc14` (untouched)
  - `origin/dev/va-4a6-baseline`: `ccec96a850ebc98f48871015642736dfc368eb2c`
  - `origin/dev/gal-1-gallery`: `f96e6ab65ac20450f62a108cfe2f9d34caa5f552` (verified)
  - Active `D:\Cynexis` working tree contains ongoing GAL-1I/CAM-1 refinements and must not be reset/stashed.

## 3. Recommended Branch Strategy
- Create `dev/dem-1-demo` from `origin/dev/gal-1-gallery` (`f96e6ab65ac20450f62a108cfe2f9d34caa5f552`) inside an **isolated short-path `git worktree`** (e.g., `C:\Temp\wt_dem1`) so `D:\Cynexis` remains untouched and LVGL relative include paths stay under Windows `MAX_PATH`.
- Never merge to `main` or tag until physical validation and host/C++ regression tests pass.

## 4. Reusable Components
- **Screen Lifecycle (`ui.cpp`):** `POLICY_LAZY`, `lv_obj_del_async()`, `LV_EVENT_DELETE` instance guards, `ESP.getFreeHeap()` / `MALLOC_CAP_DMA` telemetry.
- **Design Tokens (`ui_camera.cpp` / `ui_rover.cpp`):**
  - Root glass container `312×232` at `(4,4)`, `radius=12`, `#E2E8F0` border, `shadow_width=6`.
  - Header (`y=2..24`): `< APPS` (`54×21`), centered `DEMO` title + `#2563EB` underline, `LV_SYMBOL_WIFI` + status dot + `WiFi.status()` label.
  - Bottom Navigation (`y=199`): 3 equal `96×26` Rover-style buttons (`CAMERA`, `ROVER`, `ARM`) at `x={4, 108, 212}`, `0xFFFFFF` bg, `0xE2E8F0` pressed, `radius=6`, `shadow=3`, `lv_async_call` screen transitions.
  - LVGL `img_recolor` on `LV_IMG_CF_TRUE_COLOR_ALPHA` descriptors (`LV_PART_MAIN`, `LV_STATE_PRESSED`, `LV_STATE_DISABLED`).

## 5. Asset Audit & Missing PNGs
All 10 required icons **already exist** in `Firmware/Display/src/ui/assets/`:

| Required Icon | Existing LVGL Descriptor | Size | Notes |
| :--- | :--- | :--- | :--- |
| Rover | `rover_icon` | `28×28` | Reusable + recolorable |
| Arm | `arm_icon` | `28×28` | Reusable + recolorable |
| Camera | `camera_icon` | `28×28` | Reusable + recolorable |
| Glove | `control_glove_icon` | `28×28` | Reusable + recolorable |
| Assistant / Mic | `assistant_icon` / `voice_black_icon` | `28×28` / `20×20` | Reusable + recolorable |
| Play | `play_icon` | `20×20` | Reusable + recolorable |
| Pause | `pause_icon` | `20×20` | Reusable + recolorable |
| Stop | `stop_icon` | `20×20` | Reusable + recolorable |
| Wi-Fi / Back | `LV_SYMBOL_WIFI` / `"< APPS"` | Font | Built-in |
| **FULL SYSTEM** | Composite `rover_icon` + `arm_icon` + `camera_icon` | `14×14` zoomed (`128`) | Side-by-side inside card |

**Missing PNG Assets:** **None (0 missing).** No duplicate white/pressed PNGs needed.

## 6. Proposed Pixel-Level Layout (`320×240`, inside `312×232` Glass Card)
- **A. Header (`y=2..24`):** `< APPS` `(4,2,54,21)`, `DEMO` `(124,4)` + `#2563EB` bar `(124,20,44,2)`, Wi-Fi symbol + dot + status `(212..306, 6)`, separator `(4,24,304,1)`.
- **B. Demo Selection 3×2 Grid (`x=4..308, y=27..89`):**
  - 6 cards (`98×29` each, `x={4, 107, 210}`, `y={27, 59}`): `FULL SYSTEM`, `ROVER`, `ARM`, `CAMERA`, `GLOVE`, `ASSISTANT`.
  - Selected: `#2563EB` bg, white icon (`img_recolor=0xFFFFFF`), white `montserrat_8` label.
  - Unselected: `#FFFFFF` bg, `#CBD5E1` border, `#2563EB` icon, `#0F172A` label.
- **C. Description Panel (`x=4, y=92, w=304, h=30`):** `#F8FAFC` card (`radius=8`), selected mode icon `(8, 6)`, mode title `montserrat_10` `(32, 3)`, 1-line description `montserrat_8` `(32, 16)`.
- **D. Progress Panel (`x=4, y=125, w=304, h=38`):** `#FFFFFF` card (`radius=8`, `#E2E8F0` border), `"Step X/Y: <operation>"` `(8, 4)`, percentage label `(262, 4)` `montserrat_10`, `lv_bar` `(8, 22, 288, 10)` (`0..100%`, `#2563EB` indicator).
- **E. Control Buttons (`y=166..194`, `h=28`):**
  - `START DEMO` (`x=4, w=98`, `#16A34A` green bg, white `play_icon` + text)
  - `PAUSE` / `RESUME` (`x=107, w=98`, `#2563EB` blue bg, white `pause_icon`/`play_icon` + text)
  - `STOP DEMO` (`x=210, w=98`, `#DC2626` red bg, white `stop_icon` + text)
- **F. Bottom Navigation (`y=199, h=26`):** `CAMERA` `(4,199,96,26)`, `ROVER` `(108,199,96,26)`, `ARM` `(212,199,96,26)` (exact Rover style).

## 7. Proposed File Structure
- `Firmware/Display/src/ui/ui_demo.h` & `ui_demo.cpp` (LVGL presentation + `POLICY_LAZY` lifecycle)
- `Firmware/Display/src/system/demo_controller.h` & `demo_controller.cpp` (non-blocking state machine, step tables, `DEMO_UI_SIMULATION` guard, safe stop on exit)
- `Firmware/Display/src/ui/ui.cpp` (register `SCREEN_DEMO` under `POLICY_LAZY`)
- `Testing/test_demo_ui_host.py` (host state-machine & lifecycle tests)
- `Firmware/Display/platformio.ini` (add `[env:esp32dev_dem_1h_sim]` with `-D DEMO_UI_SIMULATION=1`; production default `DEMO_UI_SIMULATION=0`)

## 8. Demo State Machine
- **Enums:**
  - `DemoMode`: `DEMO_MODE_FULL_SYSTEM`, `DEMO_MODE_ROVER`, `DEMO_MODE_ARM`, `DEMO_MODE_CAMERA`, `DEMO_MODE_GLOVE`, `DEMO_MODE_ASSISTANT`
  - `DemoState`: `DEMO_STATE_IDLE`, `DEMO_STATE_INITIALIZING`, `DEMO_STATE_RUNNING`, `DEMO_STATE_PAUSED`, `DEMO_STATE_STOPPING`, `DEMO_STATE_STOPPED`, `DEMO_STATE_COMPLETED`, `DEMO_STATE_ERROR`
  - `DemoStep`: `{ const char *op_text; uint16_t duration_ms; bool inject_fail; }`
  - `DemoUiState`: `{ mode, state, current_step, total_steps, progress_pct, wifi_connected, sim_active, status_msg[48] }`
- **Exit Behavior:** Leaving `SCREEN_DEMO` while `RUNNING`/`PAUSED`/`INITIALIZING` immediately transitions controller to `DEMO_STATE_STOPPING` → `DEMO_STATE_STOPPED` (and in future hardware mode sends `STOP` to coordinator), deletes all LVGL timers in `ui_demo_destroy()`, and prevents background movement.

## 9. Simulation Architecture (`DEMO_UI_SIMULATION`)
- Production default: `DEMO_UI_SIMULATION=0` (displays `"Simulation disabled / Hardware coordinator offline"`, disables execution or clearly marks unavailability, zero fake hardware readiness).
- Diagnostic build (`DEMO_UI_SIMULATION=1`): non-blocking `lv_timer_t` (`100 ms` tick) advances bounded static step tables (`4–6` steps per mode), supports Start, Pause, Resume, Stop, Completion, simulated error state, mode switching, and repeated entry/exit reset.

## 10. Future Hardware Integration Architecture
- **Existing PC Interfaces:** `ActionRegistry` (`AI/Actions/registry.py`, 19 actions), `SafetyValidator` (`Backend/Robot/Safety/safety.py`), `Backend/api/routes_command.py` (`/command`), `scripts/stt_onnx_receiver.py` (`LocalAssistant`), Rover UDP/ESP-NOW, Control Glove `0xC1` ESP-NOW.
- **Recommended Role:** **ESP32 Display acts strictly as a thin Demo UI client**; the **PC Coordinator** executes the multi-subsystem sequence through `SafetyValidator` + `ActionRegistry` so all safety interlocks (battery, E-Stop, obstacle ultrasonic, arm/rover mutual exclusion) remain centralized.
- **Future Requirements:** `demo_session_id` + `step_ack`, pre-run subsystem readiness check, per-step timeout (`>= 3s`), immediate `E_STOP` / `STOP` propagation on navigation away or Wi-Fi disconnect, and single-owner control lock (blocking Glove/Voice conflicting motion during active Demo).

## 11. Memory & Lifecycle Risks
- Maintain `dma >= 32,768 B` and `largest_dma >= 16,384 B`.
- Zero new framebuffers or heap-allocated strings; bounded static `DemoStep` tables in `PROGMEM`/`.rodata`; single `lv_timer_t` deleted in `ui_demo_destroy()`.
- Preserve INMP441/VAD/TCP transport parameters untouched; track the previously skipped C++ `Testing/test_stt_tx_sm.cpp` (`g++` unavailable on host) as an open validation item.

## 12. DEM-1B – DEM-1J Execution Plan & Checkpoint Schedule
1. **DEM-1B:** `demo_controller.{h,cpp}` state machine + bounded step fixtures (`DEMO_UI_SIMULATION=0/1`).
2. **DEM-1C:** `ui_demo.{h,cpp}` layout (Header, 3×2 Grid, Description, Progress, Controls, Rover-matched Bottom Nav).
3. **DEM-1D:** `ui.cpp` `POLICY_LAZY` integration + `lv_async_call` safe navigation + exit-stop guard.
4. **DEM-1E:** Host tests (`Testing/test_demo_ui_host.py`) + `esp32dev_tcp_mitigation_heap` & `esp32dev_dem_1h_sim` builds.
5. **DEM-1F/1G:** Clean-checkout `git worktree` verification + secret scan → **GitHub Checkpoint (`dev/dem-1-demo`)**.
6. **DEM-1H/1I/1J:** Physical TFT validation on `COM5` (after explicit upload approval), visual/touch tuning, 20-cycle heap/DMA soak + AI non-regression → **Validated Checkpoint & Design Lock**.

