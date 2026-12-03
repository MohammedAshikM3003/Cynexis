# CYNEXIS — APP-INT-1 Physical TFT Validation Checklist

**Firmware Target:** `esp32dev_apps_validation_sim` (`CAM_UI_SIMULATION=1`, `GALLERY_UI_SIMULATION=1`, `DEMO_UI_SIMULATION=1`, `GLOVE_UI_SIMULATION=1`)  
**Target Hardware:** Display ESP32 (`COM5`, MAC `28:05:A5:E2:85:B8`, 320×240 ILI9341 + XPT2046 + LVGL 8.4.0)  
**Runtime Acceptance Thresholds:**
- Free DMA >= `32,768` bytes (`32 KB`) across all transitions
- Largest contiguous DMA block >= `16,384` bytes (`16 KB`) across all transitions
- Zero `Guru Meditation Error`, zero `LoadProhibited` / `StoreProhibited`, zero watchdog resets

---

## 1. Camera App (`SCREEN_CAMERA`) — Physical TFT Checks
- [ ] Main layout renders cleanly (`320×240`, `[SIMULATION]` / `UI Test Pattern`, `< APPS`, Wi-Fi status)
- [ ] Pan Left / Pan Right / Tilt Up / Tilt Down directional buttons respond with `#1D4ED8` pressed state & white icon recolor
- [ ] Center `RESET` button resets simulated pan/tilt angles to `0° / 0°`
- [ ] Pressed states clear cleanly on release / press-lost / defocus
- [ ] `CAPTURE`, `RECORD` (start/stop toggle), and `LIGHT` toggle update UI state and log `[CAMERA SIM]`
- [ ] Toast/notifications appear and auto-dismiss without overlap
- [ ] `< APPS`, `GALLERY`, `ROVER`, `ARM` navigation buttons transition cleanly without reboot
- [ ] **20 consecutive entry/exit cycles** (`APPS -> CAMERA -> APPS`): Free DMA >= `32,768` B, Largest DMA >= `16,384` B

## 2. Gallery App (`SCREEN_GALLERY`) — Physical TFT Checks
- [ ] Main grid screen renders 12 simulated media cards (`8` photos, `4` videos)
- [ ] Filter buttons (`ALL`, `PHOTOS`, `VIDEOS`) filter cards in-place cleanly
- [ ] Media preview modal opens on card tap with Prev/Next navigation
- [ ] Fullscreen photo viewer (`GAL_VIEW_FULLSCREEN_PHOTO`) opens, navigates Prev/Next, and closes cleanly
- [ ] Fullscreen video viewer (`GAL_VIEW_FULLSCREEN_VIDEO`) opens, `PLAY/PAUSE` advances timer, seek slider & mute/volume respond
- [ ] `DELETE` confirmation, `DOWNLOAD` simulated progress, `INFO` metadata popup, and `SYNC` simulation work cleanly
- [ ] Leaving screen during video playback/sync/download stops all timers cleanly
- [ ] **20 consecutive entry/exit cycles** (`APPS -> GALLERY -> APPS`): Free DMA >= `32,768` B, Largest DMA >= `16,384` B

## 3. Demo App (`SCREEN_DEMO`) — Physical TFT Checks
- [ ] All 6 modes selectable (`FULL SYSTEM`, `ROVER`, `ARM`, `CAMERA`, `GLOVE`, `ASSISTANT`)
- [ ] `START DEMO` transitions through initialization and steps with live progress bar & percentage
- [ ] `PAUSE` freezes step & percentage; `RESUME` continues from exact paused progress
- [ ] `STOP DEMO` resets cleanly to `IDLE`
- [ ] Mode reaches `100%` completion and allows restart
- [ ] Navigating away (`< APPS`, `CAMERA`, `ROVER`, `ARM`) during active execution stops demo & timer safely
- [ ] **20 consecutive entry/exit cycles** (`APPS -> DEMO -> APPS`): Free DMA >= `32,768` B, Largest DMA >= `16,384` B

## 4. Control Glove App (`SCREEN_CONTROL`) — Physical TFT Checks
- [ ] Main screen renders `< APPS`, `CONTROL GLOVE`, `SIM LINK`, battery %, state badge, `ROVER MODE`/`ARM MODE`, action buttons, bottom nav
- [ ] Gesture visualization updates during active simulation (`NEUTRAL`, `TILT FORWARD/REVERSE/LEFT/RIGHT`, `POINT UP/DOWN`, `FIST (CLOSE)`)
- [ ] `ROVER MODE` and `ARM MODE` switching works when unlocked; locked during `STOP LATCHED` / `CALIBRATING` / `FAULT`
- [ ] `ACTIVATE` -> `PAUSE` -> `RESUME` cycle works; `ARM` mode requires `GLV_GEST_NONE` (`0x00`) neutral (neither `FIST` nor `OPEN_HAND` unlocks)
- [ ] `SW STOP` latches `STOP LATCHED`; navigating away (`< APPS` -> re-enter `CONTROL`) **preserves** `STOP LATCHED`
- [ ] `RECOVER` clears stop latch back to `READY` (does **not** auto-activate)
- [ ] Connection loss simulation pauses/offlines cleanly; reconnection returns to `READY` without auto-activating
- [ ] Battery simulation updates header percentage & low-battery alert thresholds
- [ ] `CALIBRATE` wizard steps through all stages (`INTRO -> MPU_STILL -> FLEX_OPEN -> FLEX_CLOSED -> DONE`) and `CANCEL` exits cleanly
- [ ] `ALERTS (N)` opens `CONTROL GLOVE ALERTS` scrollable modal; individual & multiple alerts sort by severity (`CRITICAL > WARNING > INFO`) and `ACK` updates state
- [ ] **20 consecutive entry/exit cycles** (`APPS -> CONTROL -> APPS`): Free DMA >= `32,768` B, Largest DMA >= `16,384` B

## 5. Cross-Application Stress & VA-4A.6 Regression
- [ ] **Cross-app navigation stress loop (20 full cycles):** `HOME -> APPS -> CAMERA -> GALLERY -> APPS -> DEMO -> ROVER -> ARM -> APPS -> CONTROL -> ASSISTANT -> HOME`
- [ ] **INMP441 / STT / AI Assistant regression (VA-4A.6 baseline):**
  - [ ] Mic button toggles INMP441 capture cleanly
  - [ ] Voice query streams to `:8765` ONNX Whisper `tiny.en`, receives transcript & `LocalAssistant` response on TFT
  - [ ] No regression in `STT_TX` stability or Free DMA (`>= 32,768` B)

