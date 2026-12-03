# CYNEXIS — Complete System Status & Development Progress Audit

**Audit Date:** 2026-12-02 (Updated post SH-2.1 Status Hand Hardware Identity & Protocol Design)  
**Project Root:** `D:\Cynexis`  
**Audit Type:** Architecture, Code, Dependency & Hardware Validation Status

> [!NOTE]
> **APP-INT-1 Integrated 4-App Diagnostic Firmware Prepared (2026-12-03):** Corrected GLV-1 neutral-condition safety (`GLV_GEST_NONE` `0x00` required for `ARM` mode; invalid gestures inhibit control; updated `ui_control_glove.cpp` hint), added `esp32dev_apps_validation_sim` (`CAM_UI_SIMULATION=1`, `GALLERY_UI_SIMULATION=1`, `DEMO_UI_SIMULATION=1`, `GLOVE_UI_SIMULATION=1` over `esp32dev_tcp_mitigation_heap`), passed `50/50` Python host tests (`test_controllers_cpp.cpp` & `test_stt_tx_sm.cpp` skipped — no host C++ compiler), and compiled `esp32dev_tcp_mitigation_heap` (`1,507,312` B, SHA256 `7DD53078...`) and `esp32dev_apps_validation_sim` (`1,508,832` B, SHA256 `A74BF0D7...`, RAM `25.9%` / `84,888` B, Flash `47.8%` / `1,502,249` B) on `dev/app-int-1-validation`. **COM5 NOT flashed; awaiting explicit approval.** See [APP_INT_1_INTEGRATED_FIRMWARE.md](file:///D:/Cynexis/docs/APP_INT_1_INTEGRATED_FIRMWARE.md).
>
> **GLV-1 Control Glove App Implemented & Compiled (2026-12-03):** Implemented `glove_controller.{h,cpp}` and `ui_control_glove.{h,cpp}` (`GLOVE_UI_SIMULATION=0` production default, `POLICY_LAZY` `SCREEN_CONTROL`, neutral-enforced safety state machine, latched software stop, priority-sorted alerts modal, simulated calibration wizard) on `dev/glv-1-control-glove`. Host tests (`50/50` passed across `test_control_glove_host.py`, `test_demo_ui_host.py`, `test_gallery_ui_host.py`, `test_ui_lifecycle_host.py`; `test_stt_tx_sm.cpp` skipped — no `g++`) and all 4 PlatformIO builds (`esp32dev_tcp_mitigation_heap` `1,507,296` B `E5681301...`, `esp32dev_gal_1h_sim` `1,508,704` B `D19A9735...`, `esp32dev_dem_1h_sim` `1,507,248` B `52E4A63B...`, `esp32dev_glv_1h_sim` `1,507,520` B `CE64F2A4...`; RAM `25.9%` / `84,888` B) succeeded in isolated clean worktree `C:\Temp\wt_glv1`. **Not yet uploaded or physically validated on TFT.** See [GLV_1_CONTROL_GLOVE_APP_IMPLEMENTATION.md](file:///D:/Cynexis/docs/GLV_1_CONTROL_GLOVE_APP_IMPLEMENTATION.md).
>
> **DEM-1 Demo App Implemented & Compiled (2026-12-03):** Implemented `demo_controller.{h,cpp}` and `ui_demo.{h,cpp}` (`DEMO_UI_SIMULATION=0` production default, `POLICY_LAZY` `SCREEN_DEMO`, 6 modes, non-blocking state machine) on `dev/dem-1-demo`. Host tests (`20/20` passed; `test_stt_tx_sm.cpp` skipped — no `g++`) and all 3 PlatformIO builds (`esp32dev_tcp_mitigation_heap` `1,496,416` B `68FC3887...`, `esp32dev_gal_1h_sim` `1,497,824` B `0DEE7EED...`, `esp32dev_dem_1h_sim` `1,496,368` B `A6C34429...`; RAM `25.6%` / `83,912` B) succeeded in isolated clean worktree `C:\Temp\wt_dem1`. **Not yet uploaded or physically validated on TFT.** See [DEM_1_DEMO_APP_IMPLEMENTATION.md](file:///D:/Cynexis/docs/DEM_1_DEMO_APP_IMPLEMENTATION.md).
>
> **GIT-CP-03 Clean-Checkout Reproducibility Verified (2026-12-02):** Recovered `dev/va-4a6-baseline` (`ccec96a`, `esp32dev_tcp_mitigation_heap` `1,451,312` B exact size match, RAM `24.8%` / `81,312` B) and merged into `dev/gal-1-gallery`. In an isolated clean `git worktree`, host tests (`13/13`) and both firmware environments passed with zero DRAM overflow: `esp32dev_tcp_mitigation_heap` (RAM `25.5%` / `83,608` B, Flash `47.1%` / `1,482,973` B, `.bin` `1,489,552` B, SHA256 `227C62DB...`) and `esp32dev_gal_1h_sim` (RAM `25.5%` / `83,608` B, Flash `47.2%` / `1,484,381` B, `.bin` `1,490,960` B, SHA256 `A88519AF...`).
>
> **GAL-1 Gallery App UI Implemented & Compiled (2026-12-02):** Implemented [ui_gallery.h](file:///D:/Cynexis/Firmware/Display/src/ui/ui_gallery.h) and [ui_gallery.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui_gallery.cpp) (`GALLERY_UI_SIMULATION=0` production default, 4 internal views under `POLICY_LAZY` `SCREEN_GALLERY`, 11 converted `LV_IMG_CF_TRUE_COLOR_ALPHA` icons, bounded 12-card reusable grid). Host tests (`test_ui_lifecycle_host.py` + `test_gallery_ui_host.py`: `13/13` passed) and `esp32dev_tcp_mitigation_heap` build (`71.01 s`, RAM `25.5%` / `83,608` B, Flash `47.1%` / `1,483,017` B, `.bin` `1,489,600` B, SHA256 `C8764680...`) succeeded; artifacts preserved in `Testing/Diagnostics/GAL-1/`. **Not yet uploaded or physically validated on TFT.** See [GAL_1_GALLERY_APP_IMPLEMENTATION.md](file:///D:/Cynexis/docs/GAL_1_GALLERY_APP_IMPLEMENTATION.md).
>
> **CAM-1G Camera Control Refinement Compiled (2026-12-02):** Integrated 4 supplied native arrow PNGs (`camera_up_icon` 12×7, `camera_down_icon` 12×7, `camera_left_icon` 7×12, `camera_right_icon` 7×12; `1,008` B flash), refined `Firmware/Display/src/ui/ui_camera.cpp` with `78×78` concentric pale-blue D-pad, `22×22` Rover-style shadowed circular buttons with `#1D4ED8` + white-recolor pressed states, `28×28` central `RESET` (`LV_SYMBOL_REFRESH` + `RESET`), and `LV_EVENT_PRESS_LOST`/`DEFOCUSED` cleanup. Compiled `esp32dev_tcp_mitigation_heap` (`0` errors, `122.51 s`, RAM `24.9%` / `81,688` B, Flash `46.3%` / `1,456,373` B, `.bin` `1,462,944` B, SHA256 `5789AF15...`), `test_ui_lifecycle_host.py` `4/4` passed, artifacts preserved in `Testing/Diagnostics/CAM-1G/artifacts/`. Awaiting explicit approval before upload to `COM5`. See [CAM_1G_CAMERA_CONTROL_REFINEMENT.md](file:///D:/Cynexis/docs/CAM_1G_CAMERA_CONTROL_REFINEMENT.md).
>
> **Frozen Voice Baseline (`ECFB0C0B...`) & SH-2.1 Complete (2026-12-02):** Display baseline (`ECFB0C0B...` on `COM5`, MAC `28:05:A5:E2:85:B8`) untouched. **SH-2.1** checked serial ports (`COM5` only; Status Hand ESP32 not currently plugged in via USB), backed up `status_glove.ino` + `cynexis_protocol.h` to `Testing/Diagnostics/SH-2.1/backup/`, verified `PORT_8767_AVAILABLE=YES`, audited all `cynexis_mac.h` conflicts (`MAC_GLOVE_STATUS=28:05:A5:E2:85:B8`), and designed the `1 Hz` UDP `:8767` heartbeat + `:8766` `DEVICE_STATUS` + `POLICY_LAZY` `SCREEN_STATUS` architecture. Ready to probe Status Hand once plugged in and await SH-2.2 approval. See [SH_2_1_STATUS_HAND_HARDWARE_IDENTITY.md](file:///D:/Cynexis/docs/SH_2_1_STATUS_HAND_HARDWARE_IDENTITY.md) and [SH_2_COMMUNICATION_PROTOCOL_DESIGN.md](file:///D:/Cynexis/docs/SH_2_COMMUNICATION_PROTOCOL_DESIGN.md).

---

## 1. Executive Summary

CYNEXIS has a **verified voice-input-to-intelligent-assistant backbone** (`INMP441 → Display ESP32 → Wi-Fi TCP :8765 → ONNX Whisper tiny.en → LocalAssistant → IntentEngine / OllamaLLMProvider (llama3.2:3b)`), with **VA-2.2 physical hardware validation** confirmed for core mic/cancellation/reconnect flows, **VA-2.3 reliability corrections** verified in Python, **VA-3 (Live TFT Conversation Integration)** implemented & Python/TCP-verified, and **VA-3.3.1 non-blocking incremental audio transmission** (`stt_tx_sm.h/.cpp` + `inmp441_test.cpp`: 1 send/loop, pre-send deadline enforcement, unconditional socket invalidation, cumulative failure counters, bounded 128B/loop RX, portable C++ harness `Testing/test_stt_tx_sm.cpp`) **compiled (`esp32dev`, 46.68s, RAM 33.8%, Flash 45.5%)**, awaiting firmware upload and physical hardware verification. **Kokoro TTS output (VA-4/VA-5) and live L298N Rover actuation** remain pending.

- **Overall Estimated Implementation Progress:** **71.5%** (weighted across 10 subsystems)
- **Overall Verified Progress (Hardware + Python/TCP):** **50.0%** (VA-3 Python/TCP verified & firmware compiled; physical VA-3 TFT test & Rover pending)
- **Primary Blockers:**
  1. Windows Application Control blocks `torch`, `av`, `ctranslate2` (via `torch`), and `pio.exe` (workaround: PlatformIO `penv\Scripts\python.exe -m platformio`), crashing `main.py --mock` at `AI/Vision/__init__.py`.
  2. Display VA-2.2 physical validation is confirmed for core mic/cancellation/reconnect flows, while extended stability testing is **partially verified** and `ui_assistant.cpp` still shows a hardcoded `CONNECTED` indicator and static chat bubbles (pending VA-3; earlier intermittent waveform visibility recorded for monitoring).
  3. Environmental/long-utterance VAD segmentation (no max utterance duration in firmware VAD; `20.6s` / `960,000`-byte cancellations observed under ambient noise/music) remains under investigation without threshold/gain changes yet.
  4. `KokoroTTSProvider` (ONNX + `sounddevice`) is unblocked and ready, but not yet wired to `LocalAssistant` (VA-4) or end-to-end TTS playback mute (VA-5; firmware mute hook added in VA-2).
  5. `LocalAssistant._process_lock` serializes `STOP` behind Ollama (`1032.81 ms` contended vs `1.51 ms` uncontended; physical E-Stop not yet verified), and `Firmware/robot_esp32/robot_esp32.ino` is in `AUDIO_HARDWARE_TEST = 1` with BTS7960 vs L298N mismatch.

---

## 2. Current Development Stage

- **Completed & Verified:**
  - Phase 1 (INMP441 I²S diagnostics)
  - Phase 2 (AC-coupled RMS/Peak/Noise-floor + ~92 Hz high-pass filter)
  - Phase 3 (20 ms frame VAD with 60 ms onset & 250 ms hangover)
  - Phase 4 (16 kHz 16-bit mono PCM 50-frame ring buffer + 60 ms pre-roll)
  - Phase 5 (Wi-Fi TCP streaming `:8765` + PC ONNX Whisper `tiny.en`)
  - Phase 6 (`LocalAssistant` → `IntentEngine` → `SafetyValidator` → `ActionRegistry` with `MockRoverController`)
- **Current Stage:** Seamless Voice Assistant Integration — **VA-1, VA-2.2, VA-2.3 Verified**; **VA-3.3.1 (Non-Blocking Incremental Audio TX + Audit Corrections)** compiled (`esp32dev`, RAM `33.8%`, Flash `45.5%`, 0 errors/warnings) with portable C++ harness (`Testing/test_stt_tx_sm.cpp`) and Python backend regression verified — awaiting upload & physical hardware validation.
- **Pending:** VA-3 firmware upload & physical TFT test, VA-4 (Kokoro TTS), VA-5 (Half-Duplex Echo Guard), VA-6 (Rover Speaker), Phase 7 (Live L298N Rover Integration).

---

## 3. Complete Component Inventory

Status legend: `VERIFIED` | `IMPLEMENTED` | `PARTIAL` | `MOCK` | `BLOCKED` | `PLANNED` | `NOT STARTED` | `UNKNOWN`

| Component                                                             | Location                                                               | Status          | Notes                                                                                                                                                    |
| --------------------------------------------------------------------- | ---------------------------------------------------------------------- | --------------- | -------------------------------------------------------------------------------------------------------------------------------------------------------- |
| INMP441 I²S + ~92 Hz HPF + VAD + PCM Ring Buffer                      | `Firmware/Display/src/system/inmp441_test.cpp`                         | **VERIFIED**    | Live serial logs confirm `err=0`, `ovf=0`, `drop=0`, `5016` frames streamed                                                                              |
| Display TFT + XPT2046 Touch + LVGL 8.4.0 Boot/Nav                     | `Firmware/Display/src/display/`, `src/touch/`, `src/ui/`               | **VERIFIED**    | Boot animation (`6.0s`), Home clock, touch debounce (`100ms`), screen switching                                                                          |
| Wi-Fi & NTP Clock Sync                                                | `Firmware/Display/src/system/time_manager.cpp`                         | **VERIFIED**    | Live log: `192.168.137.202`, NTP synced `Asia/Kolkata`                                                                                                   |
| ONNX Whisper `tiny.en` Receiver (`:8765`)                             | `scripts/stt_onnx_receiver.py`, `AI Models/Whisper-ONNX/tiny.en/`      | **VERIFIED**    | `0.23–0.41s` inference, `onnxruntime 1.28.0`, CYNEXIS cleanup                                                                                            |
| `IntentEngine` + `SafetyValidator` + `ActionRegistry`                 | `AI/Intent/engine.py`, `Backend/Robot/Safety/safety.py`, `AI/Actions/` | **VERIFIED**    | Executed `FORWARD`, `LEFT`, `RIGHT`, `STOP`, `GET_STATUS` via voice                                                                                      |
| `LocalAssistant` (in-process)                                         | `scripts/stt_onnx_receiver.py`                                         | **VERIFIED**    | VA-1: Commands via `IntentEngine`; conversational Q&A via `OllamaLLMProvider` (`llama3.2:3b`, 5-turn memory, `0.27–0.77s` warm)                          |
| `OllamaLLMProvider` (`llama3.2:3b`)                                   | `AI/LLM/ollama_provider.py`                                            | **VERIFIED**    | Pre-warmed (`keep_alive=-1`), wired to `LocalAssistant`, tested across 8 VA-1 queries + TCP WAV                                                          |
| `KokoroTTSProvider` (ONNX) + `LocalAudioOutput`                       | `AI/TTS/kokoro.py`, `AI/TTS/audio_output.py`                           | **IMPLEMENTED** | `kokoro-v1.0.onnx` + `voices-v1.0.bin` + `kokoro_onnx` + `sounddevice 0.5.5` OK; not wired to `LocalAssistant`                                           |
| Assistant UI (`ui_assistant.cpp`)                                     | `Firmware/Display/src/ui/ui_assistant.cpp`                             | **PARTIAL**     | VA-2: Mic button wired to `inmp441_set_enabled()` & screen-reload state sync (firmware build & hardware test pending); chat bubbles/waveform still local |
| Rover UI & Arm UI (`ui_rover.cpp`, `ui_arm.cpp`)                      | `Firmware/Display/src/ui/ui_rover.cpp`, `ui_arm.cpp`                   | **MOCK**        | Static initial values; touch logs to Serial only                                                                                                         |
| Camera UI (`ui_camera.cpp`)                                           | `Firmware/Display/src/ui/ui_camera.cpp`                                | **IMPLEMENTED** | CAM-1 `320×240` LVGL UI, isolated `CameraUiState`, `POLICY_LAZY`, fullscreen overlay; compiled (`esp32dev_tcp_mitigation_heap`), upload/CAM-2 pending |
| Gallery UI (`ui_gallery.cpp`)                                         | `Firmware/Display/src/ui/ui_gallery.cpp`                               | **IMPLEMENTED** | GAL-1 `320×240` LVGL UI (`GALLERY_UI_SIMULATION=0`, 4 views, `POLICY_LAZY`); compiled (`esp32dev_tcp_mitigation_heap`), physical validation pending |
| Demo UI (`ui_demo.cpp`, `demo_controller.cpp`)                        | `Firmware/Display/src/ui/ui_demo.cpp`, `src/system/demo_controller.cpp`| **IMPLEMENTED** | DEM-1 `320×240` LVGL UI (`DEMO_UI_SIMULATION=0`, 6 modes, `POLICY_LAZY`); compiled (`esp32dev_dem_1h_sim`), physical validation pending |
| Control Glove UI (`ui_control_glove.cpp`, `glove_controller.cpp`)     | `Firmware/Display/src/ui/ui_control_glove.cpp`, `src/system/glove_controller.cpp` | **IMPLEMENTED** | GLV-1 `320×240` LVGL UI (`GLOVE_UI_SIMULATION=0`, safety state machine, alerts & calibration modals, `POLICY_LAZY`); compiled (`esp32dev_glv_1h_sim`), physical validation pending |
| App Drawer Sub-Screens (`ALERTS`, `EMERGENCY`, etc.)                  | `Firmware/Display/src/ui/ui.cpp`                                       | **PLANNED**     | `ui_switch_to()` logs `"screen pending implementation"`                                                                                                  |
| `main.py` FastAPI Server                                              | `main.py`, `Backend/api/server.py`                                     | **BLOCKED**     | Crashes in `lifespan` on `AI/Vision/__init__.py` → `torch` DLL block                                                                                     |
| `WhisperSTTProvider` (`faster_whisper`)                               | `AI/STT/whisper.py`                                                    | **BLOCKED**     | Blocked by Windows App Control (`av._core`)                                                                                                              |
| `LocalVLMProvider`                                                    | `AI/Vision/vlm.py`                                                     | **BLOCKED**     | Blocked by Windows App Control (`torch._C` / `shm.dll`)                                                                                                  |
| `MockRoverController` / `MockArmController` / `MockGripperController` | `Backend/Robot/rover.py`, `arm.py`, `gripper.py`                       | **MOCK**        | Memory-only state updates                                                                                                                                |
| `ESP32RoverController` + `SerialBridge`                               | `Backend/Robot/rover.py`, `Backend/serial_bridge/`                     | **IMPLEMENTED** | Built for USB Gateway; untested with physical Rover                                                                                                      |
| Rover ESP32 Firmware                                                  | `Firmware/robot_esp32/robot_esp32.ino`                                 | **PARTIAL**     | `AUDIO_HARDWARE_TEST=1`, **BTS7960** pins (`26,27,14,12,13,15`), no Wi-Fi cmd server                                                                     |
| Gateway ESP32 Firmware                                                | `Firmware/ESP32/gateway/gateway.ino`                                   | **PARTIAL**     | Placeholder `MAC_ROBOT`, `DEFAULT_MOTORS_ENABLED=false`                                                                                                  |
| Control Glove & Status Glove Firmware                                 | `Firmware/ControlGlove/`, `Firmware/StatusGlove/`                      | **IMPLEMENTED** | ESP-NOW packets implemented; end-to-end Rover actuation not verified                                                                                     |
| `MockCamera` / OpenCV Camera                                          | `Backend/Vision/camera.py`                                             | **MOCK**        | `cv2 5.0.0` OK; synthetic 640×480 frames, no physical rover camera                                                                                       |

---

## 4. Verified Working Features

1. **INMP441 I²S Capture & Signal Processing** (`16,000 Hz`, 32-bit `RIGHT_LEFT`, Left channel, ~92 Hz HPF, `dc` diagnostic): `err=0`, `unaligned=0`, `clips=0`, `zero_buf=0`.
2. **Frame-Based VAD**: 20 ms (`320`-sample) frames, `60 ms` onset (`3` frames), `250 ms` hangover, `VAD_MIN_START_RMS = 10000.0f`, `VAD_MIN_EXIT_RMS = 7500.0f`.
3. **Zero-Overflow TCP Audio Streaming**: `50`-frame (`1.0 s`) static ring buffer + `60 ms` pre-roll streamed to `192.168.137.1:8765` with `ovf=0`, `udf=0`, `drop=0` over `5,016` frames.
4. **ONNX Whisper `tiny.en` STT**: Quantized encoder/decoder running via `onnxruntime 1.28.0` in `0.23–0.41 s` with repetition-loop protection (`MAX_DECODE_TOKENS = 64`), low-energy skip (`< 30.0` int16 RMS), and CYNEXIS phonetic normalization.
5. **Command Intent + Safety + Mock Execution**: Voice commands `"Move forward"`, `"What is the rover status?"`, `"Turn left"`, `"Stop"`, `"Right"` classified and executed via `ActionRegistry`.
6. **Display Boot, Clock & Touch**: ILI9341 + XPT2046 + LVGL 8.4.0 boot sequence, NTP clock updates, and 100 ms debounced screen navigation.

---

## 5. Implemented but Untested Features

- **VA-2 Microphone Button Control** (`Firmware/Display/src/system/inmp441_test.h`, `inmp441_test.cpp`, `Firmware/Display/src/ui/ui_assistant.cpp`): Non-blocking mic ON/OFF lifecycle, `i2s_zero_dma_buffer` + filter/VAD/ring-buffer reset, `STT_PKT_CANCEL` + session ID stale-reply rejection, and LVGL screen-reload state sync (**firmware build & physical hardware verification pending**; `PKT_CANCEL` verified in Python/TCP).
- `KokoroTTSProvider` ONNX backend (`AI/TTS/kokoro.py` + `AI Models/Kokoro/kokoro-v1.0.onnx` + `voices-v1.0.bin`) + `LocalAudioOutput` (`sounddevice`).
- `SerialBridge` + `Firmware/ESP32/gateway/gateway.ino` JSON↔ESP-NOW pipeline.
- `Firmware/robot_esp32/robot_esp32.ino` Wi-Fi static IP (`192.168.137.200`), ESP-NOW `OnDataRecv`, HC-SR04 obstacle stop, and UDP `:50006` audio stream receiver (disabled behind `AUDIO_HARDWARE_TEST = 1`).
- `Firmware/ControlGlove` & `Firmware/StatusGlove` ESP-NOW communication.

---

## 6. Partially Completed Features

- **Display `ui_assistant.cpp`**: Mic toggle (`assistant_state.voice_listening`) is now wired to `inmp441_set_enabled()` with screen-reload state sync (VA-2 implemented; firmware build & hardware test pending), while waveform animation remains local and chat UI does not yet render live STT transcripts or AI responses (VA-3).
- **`robot_esp32.ino`**: Has sensors/E-Stop/ESP-NOW structure, but lacks a Wi-Fi command/telemetry server, `cmd_id` dedup, bounded voice motion duration, and L298N driver logic.

---

## 7. Mock and Placeholder Features

- `MockRoverController`, `MockArmController`, `MockGripperController` (`Backend/Robot/`).
- `MockCamera`, `MockVisionProvider`.
- Display `ui_rover.cpp` (hardcoded `battery_pct=78`, `ultrasonic_cm`, etc.) and `ui_arm.cpp` (local `servo_angles` array only).
- Display `ui.cpp` sub-screens (`SCREEN_CAMERA`, `SCREEN_DEMO`, `SCREEN_GALLERY`, `SCREEN_CONTROL`, `SCREEN_STATUS`, `SCREEN_ALERTS`, `SCREEN_EMERGENCY`, `SCREEN_SETTINGS`, `SCREEN_LOGS`, `SCREEN_CALIBRATION`).

---

## 8. Missing Features

1. **Kokoro ONNX TTS wiring** in `LocalAssistant` (VA-4) + **end-to-end playback mute signaling** during speaker playback (VA-5; Display firmware mute hook `inmp441_set_playback_mute()` added in VA-2).
2. **Display↔PC Bidirectional UI Protocol (VA-3)**: Pushing `LISTENING / TRANSCRIBING / PROCESSING / SPEAKING`, transcript text, AI response text, and Rover telemetry to LVGL screens, plus sending touch commands from LVGL to PC.
3. **PC↔Rover Direct Wi-Fi Command & Telemetry Protocol** (`192.168.137.1 ↔ 192.168.137.200`) with `cmd_id`, ACK/NAK, timeout, and live `GET_STATUS`.
4. **L298N Motor Driver** (`ENA, IN1, IN2, ENB, IN3, IN4`) in `robot_esp32.ino` and **Wi-Fi + ESP-NOW Command Arbiter**.

---

## 9. Hardware and Firmware Mismatches

1. **Motor Driver Mismatch (Critical)**: Physical Rover uses **L298N**, whereas `robot_esp32.ino`, `rover.txt`, and `CYNEXIS_MASTER_SPECIFICATION.md` implement/document **BTS7960** (`L_RPWM=26, L_LPWM=27, L_EN=14, R_RPWM=12, R_LPWM=13, R_EN=15` at `20 kHz` PWM).
   - **Occupied Rover GPIOs (Do Not Reuse):** `2, 4, 5, 18, 19, 21, 22, 25, 33, 36`.
   - **Boot-Strapping Risk:** `GPIO 12` (MTDI) and `GPIO 15` (MTDO).
   - **L298N PWM Requirement:** 2 LEDC PWM channels (`ENA`, `ENB`) at `1–5 kHz` + 4 digital direction pins (`IN1..IN4`).
2. **Rover Mode Flag**: `robot_esp32.ino` has `#define AUDIO_HARDWARE_TEST 1` ([L63](file:///D:/Cynexis/Firmware/robot_esp32/robot_esp32.ino#L63)), disabling Wi-Fi, ESP-NOW, and motor control.
3. **Gateway Config**: `Firmware/ESP32/gateway/config.h` has placeholder `MAC_ROBOT` (`AA:BB:CC:DD:EE:FF`) and `DEFAULT_MOTORS_ENABLED = false`.

---

## 10. Dependency Blockers

- **Windows Application Control** blocks:
  - `D:\Cynexis\.venv\Lib\site-packages\torch\lib\shm.dll` and `torch._C` (blocks `main.py --mock`, `AI/Vision/vlm.py`, `ctranslate2`)
  - `D:\Cynexis\.venv\Lib\site-packages\av\_core*.pyd` (blocks `AI/STT/whisper.py` / `faster_whisper`)
  - `pio.exe` (workaround: `"$env:USERPROFILE\.platformio\penv\Scripts\python.exe" -m platformio`)
- **Verified Unblocked in `D:\Cynexis\.venv`:** `onnxruntime 1.28.0`, `kokoro_onnx`, `sounddevice 0.5.5`, `soundfile`, `numpy`, `tokenizers 0.22.2`, `cv2 5.0.0`, `ollama`, `fastapi`, `uvicorn`.
- **Ollama Service:** Verified running on `http://127.0.0.1:11434` with `llama3.2:3b`.

---

## 11. Current Communication Architecture

- **Display ESP32 (`192.168.137.202`) → PC (`192.168.137.1:8765`)**: Active TCP stream (`0x01` AUDIO `640B`, `0x02` END → single-line UTF-8 reply).
- **PC (`stt_onnx_receiver.py`) → `LocalAssistant`**: In-process Python call (`IntentEngine` → `SafetyValidator` → `ActionRegistry`).
- **Control Glove → Rover ESP32**: ESP-NOW Ch 1 `GloveToRobotPacket` (`0xC1`) — implemented in firmware, unverified with Rover (`AUDIO_HARDWARE_TEST=1`).
- **PC ↔ Rover ESP32 (`192.168.137.200`)**: Audio UDP `:50006` defined; **no command/telemetry link yet**.

---

## 12. Voice Assistant Pipeline Status

| Step                     | Source → Destination                         | Interface / Function                                 | Impl                         | Test Evidence                                                 | Missing / Blocker                                                                        |
| ------------------------ | -------------------------------------------- | ---------------------------------------------------- | ---------------------------- | ------------------------------------------------------------- | ---------------------------------------------------------------------------------------- |
| 1. Mic Capture           | `INMP441` → `inmp441_test.cpp`               | `i2s_read()` + 92 Hz HPF + `inmp441_set_enabled()`   | **IMPLEMENTED / PARTIAL HW** | `err=0, clips=0` (pre-VA-2)                                   | VA-2 UI mic gating implemented (default OFF); **firmware build & hardware test pending** |
| 2. Audio Buffer          | `inmp441_test.cpp` → Ring Buffer             | `capture_push_frame()` (50×320 `int16`)              | **VERIFIED**                 | `ovf=0, udf=0`                                                | VA-2 `reset_vad_and_capture()` added (build/HW test pending)                             |
| 3. VAD                   | `inmp441_test.cpp`                           | `process_vad_frame()` (60ms/250ms)                   | **VERIFIED**                 | Clean `SPEECH_START`/`END`                                    | None                                                                                     |
| 4. Wi-Fi Stream          | `inmp441_test.cpp` → `:8765`                 | `stt_drain_and_stream()` (`0x01`/`0x02`/`0x03`)      | **VERIFIED**                 | `tx=5016, drop=0`                                             | `0x03` (`STT_PKT_CANCEL`) + session ID rejection added in VA-2 (build/HW test pending)   |
| 5. PC Receiver           | `stt_onnx_receiver.py`                       | `handle_client()` TCP framing (`0x01`/`0x02`/`0x03`) | **VERIFIED**                 | Multi-utterance + VA-2 `PKT_CANCEL`/abrupt-close tests passed | None                                                                                     |
| 6. Whisper STT           | `stt_onnx_receiver.py`                       | `OnnxWhisperTinyEn.transcribe_pcm16()`               | **VERIFIED**                 | `0.23–0.66s` infer                                            | None                                                                                     |
| 7. Assistant             | `stt_onnx_receiver.py`                       | `LocalAssistant.process()` (`_process_lock`)         | **VERIFIED**                 | 8 VA-1 queries + TCP WAV + VA-2 thread-safe lock tested       | None (VA-1 complete)                                                                     |
| 8. Ollama LLM            | `LocalAssistant` → `OllamaLLMProvider`       | `generate()` (`llama3.2:3b`)                         | **VERIFIED**                 | `0.27–0.80s` warm, 5-turn memory                              | Cold load takes ~22–151s; pre-warmed at startup                                          |
| 9. AI Response → Display | PC → `inmp441_test.cpp` → `ui_assistant.cpp` | TCP reply → LVGL labels                              | **PARTIAL**                  | Prints on **Serial only**                                     | VA-3 pending: not pushed to LVGL TFT chat UI                                             |
| 10. TTS                  | `LocalAssistant` → `KokoroTTSProvider`       | `KokoroTTSProvider.synthesize()` (ONNX)              | **IMPLEMENTED**              | `kokoro_onnx` OK                                              | VA-4 pending: not wired into `LocalAssistant`                                            |
| 11. Speaker Playback     | `KokoroTTSProvider` → PC / Rover `:50006`    | `LocalAudioOutput` / `RoverAudioOutput`              | **IMPLEMENTED**              | `sounddevice 0.5.5` OK                                        | VA-4/VA-6 pending; Rover audio test-only                                                 |
| 12. Resume Listening     | Speaker end → `inmp441_test.cpp`             | `inmp441_set_playback_mute()` / TTS mute signal      | **PARTIAL**                  | Firmware mute hook added in VA-2                              | VA-5 pending: PC-to-Display playback mute signaling                                      |

**Exact Drop-Off Point:** Speech reaches **PC Terminal**, **ESP32 Serial**, **`LocalAssistant`**, **`IntentEngine`**, and **`OllamaLLMProvider`** (generating intelligent responses), and **VA-2 (TFT Mic Button Control + `PKT_CANCEL`)** is implemented in source and Python/TCP-verified (awaiting firmware build & physical test), while **VA-3 (TFT Chat UI)** and **VA-4/VA-5 (Kokoro TTS + Echo Guard)** remain pending.

---

## 13. Development Progress Matrix

**Weighting Method:** Each subsystem is weighted by system criticality (total = 100%). Feature scores: `VERIFIED=1.0`, `IMPLEMENTED=0.75`, `PARTIAL=0.45`, `MOCK=0.20`, `BLOCKED=0.25`, `PLANNED/NOT STARTED=0.0`. Verified score counts **only** `VERIFIED` features.

| Subsystem                                  | Weight   | Est. Impl % | Verified % | Key Evidence / Remaining Work                                                                                                                                                           | Priority |
| ------------------------------------------ | -------- | ----------- | ---------- | --------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- | -------- |
| **Voice Input (INMP441 + VAD + Stream)**   | 15%      | 95%         | 90%        | Physical VA-2.2 verified (default OFF, mic ON, buffered/Whisper cancel, auto-reconnect, `err=0, ovf=0, drop=0`); long-utterance (`20.6s`) VAD hangover under investigation              | **P1**   |
| **Speech-to-Text (ONNX Whisper)**          | 12%      | 95%         | 95%        | `0.35–0.68s` live transcription; VA-2.3 unified non-speech filtering (`[BLANK_AUDIO]`, `[INAUDIBLE]`, `(bright music)`, `[music]`, `[noise]`, foreign-language markers)                 | **P2**   |
| **Conversational AI (Assistant + Ollama)** | 15%      | 95%         | 90%        | VA-2.3 verified: conservative `IntentEngine` (14/14 pass), strict Ollama grounding, timezone-aware date/time + safe AST math, `llama3.2:3b` (`0.64–2.03s` live)                         | **P1**   |
| **Text-to-Speech (Kokoro ONNX)**           | 8%       | 65%         | 0%         | `kokoro_onnx` + models OK. Remaining: wire to `LocalAssistant` (VA-4) & test                                                                                                            | **P1**   |
| **Speaker Integration & Echo Guard**       | 7%       | 50%         | 0%         | `sounddevice` OK; `inmp441_set_playback_mute()` hook added in VA-2. Remaining: VA-4/VA-5 playback + mute signaling                                                                      | **P1**   |
| **Display Firmware (LVGL + Assistant UI)** | 13%      | 80%         | 45%        | Physical VA-2.2 verified; VA-3 live chat bubbles, `assistant_conversation` model, `:8766` event client, live state header, & clear button compiled (`esp32dev`, upload/HW test pending) | **P1**   |
| **Backend & Coordination**                 | 10%      | 40%         | 20%        | `main.py` blocked by `torch`; `stt_onnx_receiver.py` works. Remaining: lazy Vision import                                                                                               | **P2**   |
| **Rover Control (L298N + Wi-Fi + Safety)** | 10%      | 30%         | 0%         | `AUDIO_HARDWARE_TEST=1`, BTS7960 mismatch. Remaining: L298N pins + Wi-Fi cmd + arbiter                                                                                                  | **P2**   |
| **Gesture Control (Control/Status Glove)** | 5%       | 55%         | 0%         | ESP-NOW firmware written; end-to-end unverified                                                                                                                                         | **P3**   |
| **Vision & Camera**                        | 5%       | 20%         | 0%         | `cv2` OK; `MockCamera` only; `LocalVLMProvider` blocked by `torch`                                                                                                                      | **P4**   |
| **OVERALL SYSTEM**                         | **100%** | **67.5%**   | **48.5%**  | Weighted sum across all 10 subsystems (updated after VA-2.2 hardware observations & VA-2.3 verification)                                                                                | —        |

---

## 14. Exact Files Requiring Future Modifications

1. **Next Priority — Seamless Voice Assistant (VA-3 to VA-5):**
   - `scripts/stt_onnx_receiver.py`: Wire `KokoroTTSProvider` (ONNX) + `LocalAudioOutput`, and structured Display event messages (`STATE`, `USER`, `AI`, playback mute).
   - `Firmware/Display/src/system/inmp441_test.h` & `.cpp`: Parse structured Display UI updates and TTS playback mute signaling.
   - `Firmware/Display/src/ui/ui_assistant.cpp`: Render live STT transcript + AI response + state indicator.
   - `AI/Vision/__init__.py` (optional for `main.py`): Lazy-import `LocalVLMProvider` so `main.py` starts without `torch`.
2. **Subsequent — Rover & L298N (After Pin Verification):**
   - `Backend/Robot/wifi_rover.py` (new) and `Firmware/robot_esp32/robot_esp32.ino` (L298N driver, Wi-Fi command/telemetry server, command arbiter).

---

## 15. Recommended Next Implementation Task

**Seamless Voice Assistant Integration (VA-2 Hardware Test → VA-3 Live TFT Conversation):**

1. Build and flash Display firmware (`Firmware/Display`): **Build passed (`esp32dev`, 51.83s)**; upload and verify VA-2 mic ON/OFF button control, single-request turn-based capture, screen navigation persistence, and `PKT_CANCEL` on physical hardware (`COM5`).
2. Connect structured Display UI updates (`STATE`, `USER`, `AI`) from `scripts/stt_onnx_receiver.py` to `ui_assistant.cpp` (VA-3).
3. Connect `KokoroTTSProvider` (ONNX) + `LocalAudioOutput` (VA-4) and half-duplex echo guard signaling via `inmp441_set_playback_mute()` (VA-5).

---

## 16. Remaining Hardware Verification Requirements

1. **Rover L298N Wiring**: Confirm exact ESP32 GPIOs for `ENA, IN1, IN2, ENB, IN3, IN4` (avoiding `2, 4, 5, 18, 19, 21, 22, 25, 33, 36`).
2. **Rover MAX98357A Speaker**: Verify 440 Hz / voice sample playback when `AUDIO_HARDWARE_TEST = 1`, then switch to `0` only when ready for Rover integration.
3. **ESP-NOW Channel Alignment**: Confirm `WhiteShadow` hotspot Wi-Fi channel matches `ESPNOW_WIFI_CHANNEL` for Control Glove coexistence.
4. **Physical Rover Camera**: Confirm whether a physical camera module exists or if PC/mock camera is used.

---

## 17. Proposed Test Sequence

1. **Voice Assistant (PC + Display)**: Mic button ON/OFF → Speak command (`"Move forward"`) → Verify TFT transcript + action → Speak question (`"What is the time?"` / `"Who are you?"`) → Verify Ollama response on TFT + Kokoro speech on PC speaker → Verify mic pauses during TTS and resumes cleanly without self-triggering.
2. **Rover L298N (Wheels Lifted)**: Verify `STOP`, `FORWARD`, `BACKWARD`, `LEFT`, `RIGHT`, `GET_STATUS`, GPIO 4 E-Stop, and 500 ms watchdog.
3. **Multi-Modal Arbitration**: Gesture + Voice + Touch conflict & E-Stop override test.

---

## 18. Evidence Supporting All Major Conclusions

- **INMP441 / VAD / ONNX STT / `LocalAssistant` Logs**: User-provided serial & terminal logs (`captured=5016 tx=5016 drop=0 ovf=0 udf=0`, `0.23–0.41s` inference, `FORWARD`/`GET_STATUS`/`LEFT`/`RIGHT`/`STOP` executed).
- **Windows App Control Blocks**: Direct `D:\Cynexis\.venv\Scripts\python.exe` import tests (`av._core`, `torch\lib\shm.dll`, `torch._C` blocked; `onnxruntime 1.28.0`, `kokoro_onnx`, `sounddevice 0.5.5`, `cv2 5.0.0`, `ollama` all `OK`).
- **Ollama Live Check**: `http://127.0.0.1:11434/api/tags` returned `llama3.2:3b`.
- **Git History**: `git log -n 10` (`850cc4a speech test`, `c4a892a assistant app`, etc.) and `git status -s` confirming only `inmp441_test.cpp`, `stt_onnx_receiver.py`, and `docs/` have recent uncommitted work.

---

## 19. VA-3.4.1 Minimal TCP Drain Receiver Isolation Test (Stage 4 — 2026-12-01)

- **Firmware Tested:** VA-3.3.2 Display firmware (`COM5`, `192.168.137.46`, MAC `28:05:a5:e2:85:b8`, `WhiteShadow` Windows Mobile Hotspot `192.168.137.1`), unchanged.
- **Test Receiver:** `Testing/stt_tcp_drain_test.py` (Python stdlib only; `:8765` audio drain + `:8766` VA-3 v1 event compatibility; zero Whisper/Ollama/Intent/TTS; `ack_ms=0.00`).
- **Observed Results:**
  - `rid=1`: `34` pkts, `66` frames (`42240` B), `max_gap_ms=422.00`, `max_recv_ms=2141.00`, `ack_ms=0.00`
  - `rid=2`: `15` pkts, `25` frames (`16000` B), `max_gap_ms=125.00`, `max_recv_ms=4438.00`, `ack_ms=0.00`
  - `rid=3`: `20` pkts, `37` frames (`23680` B), `max_gap_ms=94.00`, `max_recv_ms=2125.00`, `ack_ms=0.00`; ESP32 `[NET DIAG]`: `max_send_ms=4`, `eagain=0`, `partial=0`, `tx_fail=0`, `[INMP441 STT] "OK"`
  - `rid=4`: `14` pkts, `29` frames (`18560` B), `max_gap_ms=110.00`, `max_recv_ms=2125.00`, `ack_ms=0.00`; ESP32 `[NET DIAG]`: `max_send_ms=5`, `eagain=0`, `partial=0`, `tx_fail=0`, `[INMP441 STT] "OK"`
  - `rid=5` (`192.168.137.46:64441`): `18` pkts, `36` frames (`23040` B), `max_gap_ms=94.00`, `max_recv_ms=2140.00`, `ack_ms=0.00`, followed immediately during the next utterance by `[DRAIN] Unexpected EOF (192.168.137.46:64441): discarded_utt=14080B, rx_rem=0B, max_recv_ms=8391.00`, `[DRAIN] Client disconnected ... (total_rx=37275B, max_recv_ms=8391.00, err=None)`, and **`Audio TX stalled` on the Display**.
- **Isolation Conclusion:** Because `Audio TX stalled` and mid-utterance TCP EOF (`14080` B discarded, `max_recv_ms=8391.00`) reproduced with `stt_tcp_drain_test.py` (`ack_ms=0.00`, no AI/Whisper/Ollama), **PC inference/receiver processing is ruled out as the root cause**. The fault lies in the **ESP32/Wi-Fi/Windows Mobile Hotspot transport path** (`WhiteShadow` / shared `Intel(R) Wi-Fi 6E AX211` radio / hotspot link).
- **Next Gate:** Awaiting explicit approval for **Stage 5 (External Router Isolation Test)**.

---

## 20. VA-3.4.3 WhiteShadow Controlled Isolation (P3-A1 & P3-A2 — 2026-12-01)

- **Baseline:** PC on AC power (`BatteryStatus=2`), `WhiteShadow` `2.4 GHz` (`192.168.137.1`), VA-3.3.2 Display firmware (`COM5`) unchanged, `stt_tcp_drain_test.py` (`:8765`/`:8766`).
- **P3-A1 (Close Range 0.5–1 m, Normal PC Traffic): FAILED**
  - Utterance 1 (`rid=1`): `152` frames (`97280` B, `pkts=82`, `eagain=0`, `partial=0`, `ring_hwm=5`, `max_send_ms=6`, `ack_ms=0.00`) — **PASS**.
  - Utterance 2 (`192.168.137.46:61209`): `25` frames (`16000` B) received, then stalled (`eagain=5->61->115`, `pending_b=3205`, `ring_hwm=21->47->50`, `age_ms=424->924`, `max_stall_ms=916`) -> `[MIC] TCP connection reset (ring buffer full)` (**`Audio Buffer Full`** on Display; `ovf_cancel=1`, `cum_ovf=1`, `disc_f=50`, `drop=55`), `[DRAIN] Unexpected EOF (discarded_utt=16000B, rx_rem=0B, max_recv_ms=10437.00)`. Reconnect `10 ms` (`reconn=2`), then `eagain` climbed (`115->142->201`, `partial=1`, `pending_b=10`) until `MIC OFF`. `min_heap=47364`.
  - System-wide TCP IPv4 delta: `Segments Sent +2,333`, `Segments Received +2,495`, `Segments Retransmitted +8` (`796->804`), `Reset Connections +6` (`428->434`). Zero WLAN disconnect events during stall.
- **P3-A2 (Close Range 0.5–1 m, Minimal PC Traffic): FAILED**
  - Utterance 1 (`rid=1`): `37` frames (`23680` B, `pkts=19`, `max_gap_ms=109.00`, `max_recv_ms=2125.00`, `eagain=0`, `ring_hwm=5`, `max_send_ms=6`, `ack_ms=0.00`) — **PASS**.
  - Utterance 2 (`rid=2`): `77` frames (`49280` B, `pkts=40`, `max_gap_ms=157.00`, `max_recv_ms=3453.00`, `eagain=0`, `ring_hwm=5`, `max_send_ms=5`, `ack_ms=0.00`) — **PASS**.
  - Utterance 3: `14` frames (`8960` B) sent (`tx=114->128`), then stalled on frame 15 (`pending_b=645`, `eagain=50->111`, `ring_hwm=16->42->50`, `age_ms=329->829`, `max_stall_ms=848`) -> `[MIC] TCP connection reset (ring buffer full)` (**`Audio Buffer Full`** on Display), followed by `[MIC] Waiting for backend` for `12+` s while `192.168.137.1:8765 <-> esp32-E285B8:60925` and `:8766 <-> :60924` remained `ESTABLISHED` in `netstat` (no FIN/RST reached Windows). `min_heap=46428`.
  - System-wide TCP IPv4 delta: `Segments Sent +4,856`, `Segments Received +5,109`, `Segments Retransmitted +15` (`804->819`), `Reset Connections +6` (`434->440`). Zero WLAN disconnect events during stall.
- **Interpretation & Next Gate:** Both `P3-A1` and `P3-A2` failed, ruling out RF distance and user-level competing PC traffic as sole causes. Proposed next step (awaiting approval): **P3-B upstream Wi-Fi isolation** + **connection-specific TCP packet capture** (`192.168.137.46:8765`) inspecting sequence numbers, ACK progression, retransmissions, receive window, zero-window events, and SYN/SYN-ACK during failed reconnects.

---

## 21. VA-3.4.4 Connection-Specific TCP Packet Capture (`pktmon` — 2026-12-01)

- **Capture Scope:** Built-in Windows `pktmon` (`--pkt-size 128`, narrow filters `192.168.137.46 <-> 192.168.137.1` TCP `:8765` & `:8766`), `1296` total events / `108` deduplicated TCP packets on Component 1 (`vwifimp.sys` `Microsoft Wi-Fi Direct Virtual Adapter #2`: `64` Rx `55527` B, `44` Tx `3509` B), `3` `pktmon` drops reported (`0` TCP packets in `va344_drops.pcapng`). Filters cleaned up (`Packet Filters: None`).
- **TCP Findings:**
  - **Window / ACKs:** `WS=None`, ESP32 `MSS=1436` (`win=5760`), PC `MSS=1460` (`win=64240..65535`). **Zero** PC zero-window advertisements, **zero** zero-window probes, **zero** duplicate ACKs on audio data. PC ACKed every received audio segment in `0.1–47.8 ms` and `SYN` in `0.3–0.4 ms`.
  - **Utterance 1 (`ESP:62337`, `14:54:06.464–07.070`):** `13,505` B (`seq=1..13506`) ACKed cleanly + `"OK\n"` (`len=3`) + `:8766` events (`len=110, 119`).
  - **Utterance 2 Stall (`ESP:62337`, `14:54:07.727–10.043`):** `seq=13506..34066` ACKed by PC (`14:54:08.343`, `win=64890`), then **`1,084.6 ms` gap** (`14:54:08.343 -> 09.428`) while ESP32 hit `eagain=37->92` and `ring buffer full`. At `14:54:10.041`, ESP32 retransmitted `seq=31491` (`len=645`) after `FIN`, proving PC ACKs `33421/34066` were not received by ESP32.
  - **Failed Reconnect (`ESP:62338`, `14:54:09.431–10.451`):** ESP32 `SYN` -> PC `SYN-ACK` in `0.3 ms` (`14:54:09.432`), never received by ESP32 -> PC retransmitted `SYN-ACK` `+1001.5 ms` later (`14:54:10.433`) -> ESP32 `RST+ACK` (`14:54:10.451`).
  - **Utterance 3 Blackout (`ESP:62339`, `14:54:10.900–18.919`):** `seq=1..14781` (`14,780` B) ACKed by PC (`14:54:18.919`, `win=64250`), followed by **74 seconds of zero packets** reaching Windows (`14:54:18.919` until `pktmon stop` at `14:55:33.060`) despite ESP32 resetting and attempting reconnects.
- **Conclusion:** PC TCP receive window and ACK/SYN-ACK generation are healthy. The root cause is **bidirectional Wi-Fi frame delivery loss/blackout on the `WhiteShadow` (`Microsoft Wi-Fi Direct Virtual Adapter #2` / `Intel AX211`) link** while Wi-Fi association remains up.

---

## 22. Permanent Network Policy — WhiteShadow Exclusive (2026-12-01)

- **Authorized Network Only:** `WhiteShadow` (`2.4 GHz` Windows Mobile Hotspot, `192.168.137.1`, audio `:8765`, event `:8766`) is the **only** authorized CYNEXIS network.
- **No External Router Dependency:** Personal upstream Wi-Fi (e.g., `Mubarak Ali Jio Fiber`) is temporary and must **not** be incorporated into CYNEXIS architecture, firmware configuration, or permanent network requirements. CYNEXIS must operate locally on `WhiteShadow` without depending on an external router or internet access.

---

## 23. VA-3.4.6 P3-C1 Packet Coalescing Experiment (2026-12-01)

- **Change Tested:** `*PacketCoalescing` set from `Enabled ({1})` to `Disabled ({0})` on `Wi-Fi` (`Intel(R) Wi-Fi 6E AX211 160MHz`); `WhiteShadow` (`2.4 GHz`, `192.168.137.1`), ESP32 (`192.168.137.158`), AC power (`BatteryStatus=2`), and `<1 m` distance preserved.
- **Results (`stt_tcp_drain_test.py` + `COM5`):**
  - **C1 (`60s` idle, `MIC OFF`):** **PASS** (zero disconnects).
  - **C2 (short utterances):** **FAIL** — Utterance 1 (`rid=1`) passed (`61` frames, `39040` B, `pkts=31`, `max_gap_ms=110.00`, `ack_ms=0.00`, `eagain=0`). Utterance 2 (`55787`) sent `16` frames (`10240` B), then stalled (`eagain=27->81->138`, `pending_b=645`, `ring_hwm=9`, `age_ms=189->694->1198`, `max_stall_ms=1502`) -> `[MIC] TCP connection reset (tx stall timeout)` (**`Audio TX stalled`** on Display; `tx_fail=1`, `disc_f=9`, `drop=10`, `[DRAIN] Unexpected EOF discarded_utt=10240B, max_recv_ms=3078.00`). Reconnect `9 ms` (`reconn=2`), Utterance 3 (`55791`) sent `8` frames (`tx=77->85`) and stalled again (`eagain=172->233->295`, `pending_b=1925`, `age_ms=29->533->1033`) -> `tx stall timeout`. `min_heap=46364`.
- **Conclusion & Rollback:** Disabling `Packet Coalescing` did not eliminate the `WhiteShadow` TCP stall (stopped at `C2` on failure; `C3–C6` not executed). Rollback to `*PacketCoalescing = 1` (`Enabled`) verified. Awaiting approval before testing another adapter property (e.g., `MIMOPowerSaveMode`).

---

## 24. VA-3.4.7 P3-C2 No SMPS Experiment (2026-12-01)

- **Change Tested:** `MIMOPowerSaveMode` set from `Auto SMPS ({0})` to `No SMPS ({3})` on `Wi-Fi` (`Intel(R) Wi-Fi 6E AX211 160MHz`); `WhiteShadow` (`2.4 GHz`, `192.168.137.1`), ESP32 (`192.168.137.14`), AC power (`BatteryStatus=2`, `87%`), and `<1 m` distance preserved.
- **Results (`stt_tcp_drain_test.py` + `COM5`):**
  - **S1 (idle, `MIC OFF`):** **PASS** (zero disconnects).
  - **S2 (short utterances):** **FAIL** on Utterance 1 (`192.168.137.14:61690`): sent `12` frames (`7680` B) + `615` B partial (`total_rx=8325B`), then stalled (`eagain=28->86->146`, `partial=1`, `pending_b=670`, `ring_hwm=6`, `age_ms=188->689->1192`, `max_stall_ms=231->732->1235->1502`) -> `[MIC] TCP connection reset (tx stall timeout)` (**`Audio TX stalled`** on Display; `tx_fail=1`, `disc_f=6`, `drop=8`, `[DRAIN] Unexpected EOF discarded_utt=7680B, rx_rem=615B, max_recv_ms=2094.00`). Reconnected in `10 ms` (`reconn=2`, `:61693`) and passed Utterance 2 (`rid=1`, `42` frames, `26880` B, `ack_ms=0.00`). `min_heap=48036`. (`S3–S6` not executed.)
- **Conclusion & Rollback:** Setting `No SMPS` did not eliminate the `WhiteShadow` TCP stall. Rollback to `MIMOPowerSaveMode = 0` (`Auto SMPS`) issued. Awaiting approval for next step.

---

## 25. VA-3.4.8 ESP32 Network Subsystem Isolation (Compile-Only — 2026-12-01)

- **Stage 1 Baseline Restored:** `*PacketCoalescing = Enabled ({1})`, `MIMOPowerSaveMode = Auto SMPS ({0})`, `ChannelWidth24 = Auto ({1})`, `ThroughputBoosterEnabled = Disabled ({0})`. (`WhiteShadow` is `TetheringState=Off` after the adapter restart and must be re-enabled before upload/testing.)
- **Stage 2 Source Audit Verified Facts (`framework-arduinoespressif32 3.20017.241212`):**
  - `sdkconfig.h`: `CONFIG_LWIP_TCP_SND_BUF_DEFAULT = 5760` B, `CONFIG_LWIP_TCP_WND_DEFAULT = 5760` B, `CONFIG_LWIP_TCP_MSS = 1436` B, `CONFIG_LWIP_TCP_MAXRTX = 12`, `CONFIG_LWIP_TCP_SYNMAXRTX = 6`, `CONFIG_LWIP_TCP_RTO_TIME = 3000` ms, `CONFIG_ESP32_WIFI_AMPDU_TX_ENABLED = 1` (`TX_BA_WIN = 6`), `CONFIG_ESP32_WIFI_SW_COEXIST_ENABLE = 1`.
  - `STT_TX_MAX_PAYLOAD_BYTES = 5120` B (`5125` B with 5B header) consumes `89.0%` of `5760` B lwIP TCP send buffer per max batch.
  - `WiFiClient::connect(ip, port, 200)` clears `O_NONBLOCK` after connect; `inmp441_test.cpp` uses `lwip_send(fd, ..., MSG_DONTWAIT)` directly.
  - `time_manager.cpp` polls `WiFi.status()` every `1000` ms and does not register `WiFi.onEvent(...)` for transient disconnect reason codes.
- **Stage 3–6 Diagnostic Build (`esp32dev_net_diag`):**
  - Created [diag_main.cpp](file:///D:/Cynexis/Firmware/Display/src_diag/diag_main.cpp) and added `[env:esp32dev_net_diag]` to [platformio.ini](file:///D:/Cynexis/Firmware/Display/platformio.ini#L47-L60) without modifying any production source files.
  - Deterministic `16 kHz / 16-bit mono / 640 B / 20 ms` (`32,000 B/s`) synthetic generator reusing `stt_tx_sm.h/.cpp` (`50`-frame ring buffer, `5`-byte header), `WiFi.onEvent` reason codes, RSSI, heap/`ESP.getMaxAllocHeap()`, and interactive `D1–D7` commands.
  - **Build (`esp32dev_net_diag`):** `SUCCESS` (`36.36s`), `0` errors, `0` warnings (`-Wall -Wextra`), RAM `26.6%` (`87,280` B / `327,680` B), Flash `23.8%` (`749,661` B / `3,145,728` B).
- **Physical Test Results (`D1–D7` on `WhiteShadow` `192.168.137.1` with `stt_tcp_drain_test.py`):** **ALL 7 PASSED (`72/72` utterances, `12,160,000` B / `12.16 MB`, `0` stalls, `0` overflows, `0` discarded bytes, `0` Wi-Fi disconnects):**
  - `D1` (`60s` idle): **PASS** (`0` disconnects, `rssi=-49..-51`).
  - `D2` (`5 × 2s`, `320,000` B): **PASS** (`5/5` `"OK"`, `eagain=0`, `partial=0`).
  - `D3` (`5 × 5s`, `800,000` B): **PASS** (`5/5` `"OK"`, `eagain=0`, `partial=0`).
  - `D4` (`5 × 10s`, `1,600,000` B): **PASS** (`5/5` `"OK"`, `eagain=14`, `partial=2`, `max_stall_ms=22`).
  - `D5` (`60s` continuous `6 × 10s`, `1,920,000` B): **PASS** (`6/6` `"OK"`, `eagain=39`, `partial=3`, `max_stall_ms=76`, `ring_hwm=4`).
  - `D6` (`5 min` repeated `46 × 5s`, `7,360,000` B): **PASS** (`46/46` `"OK"`, `0` new `EAGAIN`s).
  - `D7` (`5` controlled disconnect/reconnects, `160,000` B): **PASS** (`5/5` `"OK"`, reconnect `8–86 ms`).
  - Final counters: `gen_B=12160000`, `tx_lwip_B=12160000`, `disc_B=0`, `ack_ok=72`, `ack_err=0`, `tx_stall=0`, `tx_fatal=0`, `ovf=0`, `min_heap=197204`, `max_alloc=110580`.
- **Major Root-Cause Pivot:** `WhiteShadow` + `Intel AX211` (`Packet Coalescing=Enabled`, `Auto SMPS`) + `stt_tx_sm` + `50`-frame ring buffer are **proven stable** across `12.16 MB` / `72` utterances when I2S, LVGL, TFT/SPI, and Touch are absent. The production `Audio TX stalled` / `min_heap ~46 KB` failure originates inside the **production ESP32 firmware subsystem interactions** (I2S / LVGL / TFT SPI / heap pressure). Awaiting approval to bisect production subsystems.

---

## 26. VA-3.4.9 Controlled ESP32 Subsystem Bisection — Stage B (Cleared — 2026-12-01)

- **Preserved VA-3.4.8 Baseline:**
  - `diag_main.cpp` SHA256: `585EF12A9493F9B037E1A93556F6BA0D99CE9B0978905F45222B54B378C8B9A1`
  - `esp32dev_net_diag/firmware.bin` SHA256: `317524BA64AE9ACE956A87B71AB4500A191BD1F03D54B43266D33F80DFAE157A`
- **Stage B (Event Channel Isolation — `esp32dev_net_diag_stage_b`):**
  - Created [diag_stage_b_main.cpp](file:///D:/Cynexis/Firmware/Display/src_diag/diag_stage_b_main.cpp) and added `[env:esp32dev_net_diag_stage_b]` to [platformio.ini](file:///D:/Cynexis/Firmware/Display/platformio.ini#L62-L76). Production `src/**` and baseline `esp32dev_net_diag` remain unmodified.
  - Compiles **actual production** [assistant_conversation.cpp](file:///D:/Cynexis/Firmware/Display/src/system/assistant_conversation.cpp) (`:8766` VA-3 v1 event client, message model, state machine) alongside [stt_tx_sm.cpp](file:///D:/Cynexis/Firmware/Display/src/system/stt_tx_sm.cpp) (`:8765`), with minimal `inmp441_*` state stubs and `esp_heap_caps` / FreeRTOS stack/core/priority instrumentation.
  - **Build (`esp32dev_net_diag_stage_b`):** `SUCCESS` (`39.80s`), `0` errors, `0` warnings (`-Wall -Wextra`), RAM `29.0%` (`94,972` B / `327,680` B), Flash `24.4%` (`767,305` B / `3,145,728` B).
- **Stage B Physical Validation Run 1 (`COM5`):** **FAILED at D3 (`ring buffer full`)**:
  - `D1` (`60s` idle): **PASS** (`audio=1`, `evt=1`, `evt_ver=3`, `min_heap=198816`, `largest=110580`).
  - `D2` (`5 × 2s`, `320,000` B): **PASS** (`ack_ok=5`, `evt_cnt=10`, `eagain=120`, `partial=2`, `max_stall_ms=244`, `ring_hwm=12`, `min_heap=184764`).
  - `D3` (`5 × 5s`): Utt 1 (`160,000` B) `"OK"`, Utt 2 **FAILED (`TEST_FAIL_OVF`, `ring buffer full`)** at `gen_B=533120`, `tx_lwip_B=499840`, `disc_B=32640`, `eagain=624`, `partial=3`, `max_stall_ms=1015`, `ring_hwm=50`, `ovf=1`, `heap=195220`, `min_heap=184764`, `largest=110580`, `dma=145224`.
- **Stage A Repeatability Check (`esp32dev_net_diag` on `COM5`):** **PASS**:
  - `D3` (`5 × 5s`, `800,000` B) + `D5` (`6 × 10s`, `1,920,000` B): `2,720,000` B total, `11/11` `"OK"`, `eagain=0`, `partial=0`, `max_send_ms=6`, `max_stall_ms=0`, `max_loop_ms=28`, `ring_hwm=2`, `min_heap=199520`.
- **Stage B Physical Validation Run 2 (Full `D1–D7` Repeatability on `COM5`):** **ALL 7 PASSED (`72/72` utterances, `12,160,000` B)**:
  - `D3` (`5 × 5s`, `800,000` B): **PASS** (`5/5` `"OK"`, `eagain=0`, `max_stall_ms=1`, `ring_hwm=2`). (Also passed an earlier isolated `D3` run with `eagain=0`.)
  - `D5` (`6 × 10s`, `1,920,000` B): **PASS** (`6/6` `"OK"`, `eagain=0`, `max_stall_ms=1`).
  - `D6` (`46 × 5s`, `7,360,000` B): **PASS** (`46/46` `"OK"`, `eagain=1`, `partial=1`, `max_stall_ms=4`, `max_loop_ms=59`, `ring_hwm=2`).
  - `D7` (`5 × reconnect`, `160,000` B): **PASS** (`5/5` `"OK"`, `reconn=2..5`, `max_ms=75`, `0` new `EAGAIN`s).
  - `D1` (`60s` idle) -> `D2` (`5 × 2s`, `320,000` B) -> `D4` (`5 × 10s`, `1,600,000` B): **ALL PASS** (`10/10` `"OK"`, `0` new `EAGAIN`s).
  - Final counters: `gen_B=12160000`, `tx_lwip_B=12160000`, `disc_B=0`, `ack_ok=72`, `ack_err=0`, `eagain=1`, `partial=1`, `max_send_ms=6`, `max_stall_ms=4`, `max_loop_ms=76`, `ring_hwm=2`, `tx_stall=0`, `tx_fatal=0`, `ovf=0`, `min_heap=183072`, `largest=110580`, `dma=149904`.
- **Stage B Conclusion:** `assistant_conversation.cpp` (`:8766`) is **cleared** (`12.16 MB` / `72/72` passed cleanly, including `D1 -> D2 -> D4`). The single Run 1 `D2`/`D3` `EAGAIN` burst did not reproduce across three subsequent `D3` runs and a full `12.16 MB` soak. Proceed to **Stage C (I2S capture isolation)**.

---

## 27. VA-3.4.9 Controlled ESP32 Subsystem Bisection — Stage C (Cleared — 2026-12-01)

- **Stage C (I2S Capture Isolation — `esp32dev_net_diag_stage_c`):**
  - Created [diag_stage_c_main.cpp](file:///D:/Cynexis/Firmware/Display/src_diag/diag_stage_c_main.cpp) and added `[env:esp32dev_net_diag_stage_c]` to [platformio.ini](file:///D:/Cynexis/Firmware/Display/platformio.ini#L83-L99). Production `src/**` remains unmodified.
  - Compiles **unmodified production** [inmp441_test.cpp](file:///D:/Cynexis/Firmware/Display/src/system/inmp441_test.cpp) (real I2S DMA + HPF + VAD + `50`-frame ring buffer + `:8765`), [assistant_conversation.cpp](file:///D:/Cynexis/Firmware/Display/src/system/assistant_conversation.cpp) (`:8766`), and [stt_tx_sm.cpp](file:///D:/Cynexis/Firmware/Display/src/system/stt_tx_sm.cpp), with no LVGL, TFT, or Touch.
  - **Build (`esp32dev_net_diag_stage_c`):** `SUCCESS` (`28.46s`), `0` errors, RAM `30.6%` (`100,128` B / `327,680` B), Flash `25.1%` (`788,249` B / `3,145,728` B).
- **Stage C Physical Validation (`COM5` + `stt_tcp_drain_test.py` on `WhiteShadow`):** **ALL 7 REAL-MIC UTTERANCES PASSED**:
  - `7/7` spoken utterances (`21..255` frames per utterance, up to `5.05s` / `163,200` B single utterance; `904` frames / `578,560` B total) returned `[INMP441 STT] "OK"` and `[VA3 UI] User/Assistant` events.
  - Counters: `eagain=0`, `partial=0`, `max_send_ms=6`, `max_stall_ms=1`, `ring_hwm=4`, `drop=0`, `ovf=0`, `tx_fail=0`, `cum_disc=0`, `reconn=1`, `max_loop_ms=59`.
  - Memory footprint with I2S DMA active: `heap=159728`, `min_heap=143552`, `int=110644`, `largest=98292`, `dma=110644`, `stack_hwm=5964`.
- **Stage C Conclusion:** Real I2S DMA + `inmp441_test.cpp` + `assistant_conversation.cpp` + `stt_tx_sm.cpp` are **cleared** (`0` stalls, `0` `EAGAIN`s). Proceed to **Stage D (LVGL + TFT + Touch + TimeManager)** to isolate the remaining production delta (`min_heap ~46 KB` and UI/SPI/LVGL/TimeManager interaction).

---

## 28. VA-3.4.9 Controlled ESP32 Subsystem Bisection — Stage D (ROOT CAUSE REPRODUCED — 2026-12-01)

- **Stage D (`esp32dev_net_diag_stage_d`):**
  - Created [diag_stage_d_main.cpp](file:///D:/Cynexis/Firmware/Display/src_diag/diag_stage_d_main.cpp) and added `[env:esp32dev_net_diag_stage_d]` to [platformio.ini](file:///D:/Cynexis/Firmware/Display/platformio.ini). Mirrors [main.cpp](file:///D:/Cynexis/Firmware/Display/src/main.cpp) 1-to-1 with `esp_heap_caps`, `uxTaskGetStackHighWaterMark`, `max_lvgl_ms`, `max_loop_ms`, and `WiFi.onEvent` telemetry.
  - **Build (`esp32dev_net_diag_stage_d`):** `SUCCESS` (`139.11s`), RAM `33.9%` (`110,920` B), Flash `45.6%` (`1,434,589` B).
- **Stage D Physical Validation (`COM5` + `stt_tcp_drain_test.py` on `WhiteShadow`):** **REPRODUCED `[MIC] TCP connection reset (tx stall timeout)` at Utterance #3:**
  - Utterance #1 (`31` frames, `19,840` B): `"OK"`.
  - Utterance #2 (`25` frames, `16,000` B): `"OK"` (`min_heap` dropped to `47,632` B, `int=8,640` B, `dma=8,640` B, `largest=7,412` B).
  - Utterance #3 (`23` frames captured): **`eagain=13 -> 72 -> 135`, `max_stall_ms=1099`, `ring_hwm=11/50`, `[MIC] TCP connection reset (tx stall timeout)`** (`stt_tcp_drain_test.py`: `Unexpected EOF, discarded_utt=7040B`).
- **Exact Memory & Timing Breakdown Captured at Boot & Failure:**
  - `PRE_INIT`: `heap=234544`, `int=188968`, `dma=188968`, `largest=110580` (`45,576` B non-DMA/internal-8bit overhead).
  - `POST_I2S_EVT`: `heap=200960`, `int=155384`, `dma=155384` (`~33.6 KB` for I2S DMA + event/STT setup).
  - `POST_DISP`: `heap=196312`, `int=150736`, `dma=150736` (`~4.6 KB`).
  - `POST_UI` (`ui_init(sys_status)`): `heap=110940`, `int=65364`, `dma=65364`, `largest=63476` (**UI/LVGL pre-allocates `~85.4 KB` of internal DMA-capable RAM at boot**).
  - `POST_WIFI` (`time_manager_init()`): `heap=61420`, `int=15844`, `dma=15844`, `largest=14836` (**Wi-Fi stack consumes `~49.5 KB`, leaving only `15.8 KB` internal/DMA RAM**).
  - **At Utterance #3 Stall (`[STAGE-D TICK]`):** `heap=49628`, `min_heap=47632` (`46848` later), **`int=4052` B, `dma=4052` B, `largest=1716` B**, `max_lvgl_ms=340 ms`, `max_loop_ms=427 ms`.
- **Root Cause Identified:**
  1. **Internal / DMA RAM Exhaustion (`int=4,052` B, `dma=4,052` B, `largest=1,716` B):** Although `ESP.getFreeHeap()` reports `~49 KB`, `45,576` B of that is non-DMA/non-internal-8bit memory. Only **`4,052` B** of internal DMA-capable RAM remained when the Assistant screen + chat UI + mic were active, starving Wi-Fi/lwIP TX `pbuf`s and DMA descriptors and triggering `EAGAIN` -> `1099 ms` TX stall timeout.
  2. **LVGL Loop Blocking (`max_lvgl_ms=340 ms`, `max_loop_ms=427 ms`):** `lv_timer_handler()` stalls the Core 1 main loop for up to `340 ms` during UI transitions/renders, starving `inmp441_test_loop()` / `stt_tx_sm` draining.

---

## 29. VA-3.4.10 Stage D2 UI Memory Isolation (Build Verified — 2026-12-01)

- **Preserved Stage D Baseline:**
  - [diag_stage_d_main.cpp](file:///D:/Cynexis/Firmware/Display/src_diag/diag_stage_d_main.cpp) SHA256: `1220639BF38AC0FA278DFE1967BCD004CB3288A01C4D49B01424A54EE2CA9B58`
  - `.pio/build/esp32dev_net_diag_stage_d/firmware.bin` SHA256: `6F36FAF6E341C433BEFE1212EE3BB588692958C43A34A9377E9BB6AA519E08EE`
  - Baseline Stage D metrics: `POST_UI dma=65,364 B`, `POST_WIFI dma=15,844 B`, failure `dma=4,052 B`, `largest=1,716 B`, `max_lvgl_ms=340 ms`, `max_loop_ms=427 ms`, TCP stall on utterance #3.
- **UI Allocation Audit (`src/ui/` & `src/display/`):**
  - Flash-resident assets (`src/ui/assets/*.c`, including `cynexis_wallpaper` & icons): `const lv_img_dsc_t` in `.rodata` (rendered from flash/XIP, no runtime image decode cache).
  - LVGL draw buffer (`display.cpp`): static `lv_color_t buf[320 * 10]` (`6,400 B` BSS, single-buffered).
  - LVGL allocator: `LV_MEM_CUSTOM=1` (`malloc`/`free` directly on ESP32 internal heap).
  - Boot-time persistent screens (`ui.cpp`): `screen_home`, `screen_rover`, `screen_arm`, `screen_apps`, `screen_assistant` (`~85.4 KB` total DMA-capable internal heap at boot), plus temporary `boot_timer` (20 ms, self-deleting at 6.0s) and persistent `wave_timer` (120 ms in `ui_assistant.cpp`).
- **Stage D2 Implementation (`esp32dev_net_diag_stage_d2`):**
  - Added [diag_stage_d2_ui.cpp](file:///D:/Cynexis/Firmware/Display/src_diag/diag_stage_d2_ui.cpp) and [diag_stage_d2_main.cpp](file:///D:/Cynexis/Firmware/Display/src_diag/diag_stage_d2_main.cpp); added `[env:esp32dev_net_diag_stage_d2]` to [platformio.ini](file:///D:/Cynexis/Firmware/Display/platformio.ini). Production `src/**` remains untouched.
  - Initializes **only** `screen_home` (`POST_HOME`) and `screen_assistant` (`POST_ASSISTANT`); skips `screen_rover`, `screen_arm`, and `screen_apps`, routing Home <-> Assistant safely via `SCREEN_APPS` and serial commands (`h`, `a`, `m`, `n` for 20 nav cycles, `s`, `r`).
  - **Build (`esp32dev_net_diag_stage_d2`):** `SUCCESS` (`94.75s`), `0` errors, RAM `33.8%` (`110,592` B / `327,680` B), Flash `44.2%` (`1,389,477` B / `3,145,728` B).
- **Stage D2 Physical Results Observed So Far (`COM5` + `stt_tcp_drain_test.py` on `WhiteShadow`):**
  - Boot DMA breakdown: `PRE_INIT dma=189,152 B` -> `POST_I2S_EVT dma=155,568 B` -> `POST_DISP dma=150,920 B` -> `POST_HOME dma=141,560 B` (`-9,360 B`) -> `POST_ASSISTANT dma=130,192 B` (`-11,368 B`) -> `POST_UI dma=125,612 B` -> post-boot cleanup `dma=80,108 B` (`+4,468 B` reclaimed) -> `POST_WIFI dma=76,092 B` (`largest_dma=73,716 B`).
  - Skipped `Rover` + `Arm` + `Apps` reclaimed **`~60.25 KB`** of internal DMA-capable RAM (`POST_UI` `125,612 B` vs Stage D `65,364 B`).
  - Voice & navigation: `6/6` real-mic utterances (`rid=1..6`, `18..105` frames) `"OK"` with `eagain=0`, `partial=0`, `max_stall_ms=1 ms`, `tx_fail=0`, `ovf=0`, active TX `dma=70,076–74,080 B`; `NAV20_DONE` (`20` Home ↔ Assistant cycles) `start_dma=63,492 B`, `end_dma=63,492 B`, `diff=0 B`. `max_lvgl_ms=256–292 ms` (`max_loop_ms=332–350 ms`).
  - Remaining Phase A Stage D2 checks (`10` consecutive utterances, `5` MIC OFF/ON cycles, `5`-min soak) pending before production H1.
- **VA-3.5 Production UI Optimization Plan:**
  - Read-only production audit and staged lazy-loading / LVGL optimization plan created at [VA_3_5_UI_OPTIMIZATION_PLAN.md](file:///D:/Cynexis/docs/VA_3_5_UI_OPTIMIZATION_PLAN.md).

---

## 30. VA-3.5.1 Phase A Sign-off & Production H1–H2 Foundation (Compile-Only — 2026-12-01)

- **Stage D2 Phase A Final Results:**
  - `19` completed utterances acknowledged (`16` consecutive `rid 5–20`, `867,840` B PCM audio), `rid 21` intentionally cancelled via MIC OFF (`14,080` B discarded).
  - `EAGAIN = 0`, `TX failures = 0`, `Ring overflows = 0`, `Ring HWM = 6/50`, `Max TX stall = 1 ms`, `Lowest DMA heap = 53,644 B`, `Smallest DMA block = 51,188 B`, `Max LVGL = 304 ms`, `Max loop = 384 ms`.
- **Preserved Pre-VA-3.5 Production Baseline:**
  - `esp32dev/firmware_pre_va35_baseline.bin` SHA256: `35C67CEA364C072776A22012FE52D479282DBFC8FB2BD22AD921A4BA75355258` (`RAM 33.8%` `110,896 B`, `Flash 45.5%` `1,431,893 B`).
- **H1 (Boot Resource Lifecycle Hardening — [ui_boot.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui_boot.cpp)):**
  - Added `boot_cleanup_done` idempotency guard, `clear_boot_handles()` nulling all boot child pointers, `boot_timer_cb` validity guard, replacement-screen active check before `lv_obj_del_async(scr_boot)`, and `[BOOT MEM]` (`PRE_BOOT`, `DURING_BOOT`, `POST_CLEANUP`) DMA logs.
  - **H1 Build (`esp32dev`):** `SUCCESS` (`25.84s`), `0` errors, `0` warnings, RAM `33.8%` (`110,896 B`), Flash `45.5%` (`1,432,369 B`).
- **H2 (Screen Lifecycle Manager & Bounded Instrumentation — [ui.h](file:///D:/Cynexis/Firmware/Display/src/ui/ui.h), [ui.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui.cpp), [main.cpp](file:///D:/Cynexis/Firmware/Display/src/main.cpp)):**
  - Added `ScreenLifecycleEntry` registry, `ensure_screen_created()`, `destroy_inactive_screen()`, `g_transition_in_progress` re-entrancy guard, allocation-failure protection, `ui_get_active_screen()`, `ui_is_transition_in_progress()`, and `ui_set_lazy_mode(false)` (preserving eager creation during H2).
  - Added `10s` bounded `[SYS MEM]` telemetry in `main.cpp` (`heap`, `min_heap`, `int`, `largest_int`, `dma`, `largest_dma`, `stack_hwm`, `max_lvgl_ms`, `max_loop_ms`).
  - **H2 Build (`esp32dev`):** `SUCCESS` (`21.69s`), `0` errors, `0` warnings, RAM `33.9%` (`110,968 B`), Flash `45.6%` (`1,433,721 B`).
- **VA-3.5.2 Lifecycle Safety Audit & H1–H2 Corrections:**
  - Full audit recorded in [VA_3_5_2_LIFECYCLE_SAFETY_AUDIT.md](file:///D:/Cynexis/docs/VA_3_5_2_LIFECYCLE_SAFETY_AUDIT.md); baselines preserved outside `.pio` in `D:\Cynexis\Backups\VA-3.5.2\` (`SHA256SUMS.txt`).
  - Fixed 6 H1–H2 lifecycle defects (`ui_boot.cpp` sync post-switch delete + invalid-target guard + duplicate-start guard; `ui.cpp`/`ui.h` `LV_EVENT_DELETE` async tracking + `any_delete_pending()` guard + `ui_notify_boot_complete()`).
  - Host-side regression suite ([test_ui_lifecycle_host.py](file:///D:/Cynexis/Testing/test_ui_lifecycle_host.py)): `15/15` passed (`0.001s`).
  - **Post-audit `esp32dev` Build:** `SUCCESS` (`21.79s`), `0` errors, `0` warnings, RAM `33.9%` (`111,048 B`), Flash `45.6%` (`1,434,477 B`).

---

## 31. VA-3.5.3 H3 Home & App Drawer Lazy-Loading (Compile-Only — 2026-12-01)

- **Preserved H2 Post-Audit Backup:** `D:\Cynexis\Backups\VA-3.5.3\` (`bin_h2_post_audit/firmware.bin` SHA256 `343063E2C3CC08F04D282DB7AD91955C73EE209EBD384934AC6A22D39595368C`).
- **H3 Implementation:**
  - Replaced global `g_lazy_mode` with per-screen `ScreenPolicy` in [ui.h](file:///D:/Cynexis/Firmware/Display/src/ui/ui.h) / [ui.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui.cpp): `SCREEN_HOME` and `SCREEN_APPS` use `POLICY_LAZY`; `SCREEN_ROVER`, `SCREEN_ARM`, and `SCREEN_ASSISTANT` remain `POLICY_LEGACY_EAGER` until H4–H5.
  - Added `ui_home_destroy()` + `g_cached_time` clock preservation in [ui_home.h](file:///D:/Cynexis/Firmware/Display/src/ui/ui_home.h) / [ui_home.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui_home.cpp); added `ui_apps_destroy()` in [ui_apps.h](file:///D:/Cynexis/Firmware/Display/src/ui/ui_apps.h) / [ui_apps.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui_apps.cpp).
  - Restored original `Boot → Home → App Drawer → Application` navigation (`SCREEN_APPS` not created eagerly at startup).
- **Host Regression Tests ([test_ui_lifecycle_host.py](file:///D:/Cynexis/Testing/test_ui_lifecycle_host.py)):** `8/8` passed (`0.001s`).
- **H3 `esp32dev` Build:** `SUCCESS` (`21.39s`), `0` errors, `0` warnings, RAM `33.9%` (`111,112 B`), Flash `45.6%` (`1,434,949 B`).
- **Report:** [VA_3_5_3_H3_IMPLEMENTATION_REPORT.md](file:///D:/Cynexis/docs/VA_3_5_3_H3_IMPLEMENTATION_REPORT.md).
- **Status:** Compiled only (`esp32dev` **not uploaded**).

---

## 32. VA-3.5.4 H4 Assistant Lazy-Loading (Compile-Only — 2026-12-01)

- **Preserved H3 & H4 Backups:** `D:\Cynexis\Backups\VA-3.5.4\` (`bin_h3/firmware.bin` SHA256 `B8E8065DFC57B41686D782EE7CF692271AED82BE834E6663D7CEC77C9E31C340`).
- **H4 Implementation:**
  - Switched `SCREEN_ASSISTANT` to `POLICY_LAZY` in [ui.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui.cpp).
  - Added `ui_assistant_destroy()` in [ui_assistant.h](file:///D:/Cynexis/Firmware/Display/src/ui/ui_assistant.h) / [ui_assistant.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui_assistant.cpp) (deletes `wave_timer`, clears all widget pointers, resets `g_rendered_conv_version` & `g_rendered_ui_state`), and updated `ui_assistant_create()` to sync from `inmp441_is_enabled()` and `assistant_conversation.cpp` immediately.
- **Host Regression Tests ([test_ui_lifecycle_host.py](file:///D:/Cynexis/Testing/test_ui_lifecycle_host.py)):** `8/8` tests (`20` H4 scenarios) passed (`0.001s`).
- **H4 `esp32dev` Build:** `SUCCESS` (`21.91s`), `0` errors, `0` warnings, RAM `33.9%` (`111,112 B`), Flash `45.6%` (`1,435,049 B`).
- **Report:** [VA_3_5_4_H4_IMPLEMENTATION_REPORT.md](file:///D:/Cynexis/docs/VA_3_5_4_H4_IMPLEMENTATION_REPORT.md).
- **Status:** Compiled only (`esp32dev` **not uploaded**).

---

## 33. VA-3.5.5 H5 Rover & Arm Lazy-Loading (Compile-Only — 2026-12-01)

- **Preserved H4 & H5 Backups:** `D:\Cynexis\Backups\VA-3.5.5\` (`bin_h4/firmware.bin` SHA256 `27105F9A40920781647DC29DEF358D25A486E85EB7F5813392561094035CB822`).
- **H5 Implementation:**
  - Switched `SCREEN_ROVER` and `SCREEN_ARM` to `POLICY_LAZY` in [ui.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui.cpp) (all 5 implemented screens now lazy-loaded).
  - Added `ui_rover_destroy()` ([ui_rover.h](file:///D:/Cynexis/Firmware/Display/src/ui/ui_rover.h) / [ui_rover.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui_rover.cpp)) and `ui_arm_destroy()` ([ui_arm.h](file:///D:/Cynexis/Firmware/Display/src/ui/ui_arm.h) / [ui_arm.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui_arm.cpp)) clearing held-button state and all widget pointers while preserving `RoverState` & `ArmState` in 100% MOCK mode.
- **Host Regression Tests ([test_ui_lifecycle_host.py](file:///D:/Cynexis/Testing/test_ui_lifecycle_host.py)):** `6/6` grouped tests (`30` H5 scenarios) passed (`0.001s`).
- **H5 `esp32dev` Build:** `SUCCESS` (`21.05s`), `0` errors, `0` warnings, RAM `33.9%` (`111,112 B`), Flash `45.6%` (`1,435,489 B`).
- **H6 Audit:** Remaining 10 `ScreenId`s (`CAMERA..CALIBRATION`) are log-only stubs with zero eager allocations — H6 recommended as an audited no-op.
- **Report:** [VA_3_5_5_H5_IMPLEMENTATION_REPORT.md](file:///D:/Cynexis/docs/VA_3_5_5_H5_IMPLEMENTATION_REPORT.md).
- **Status:** Compiled only (`esp32dev` **not uploaded**).

---

## 34. VA-3.5.6 H6 Closure & H7 Performance Optimization (Compile-Only — 2026-12-01)

- **Preserved H5 & H7 Backups:** `D:\Cynexis\Backups\VA-3.5.6\` (`bin_h5/firmware.bin` SHA256 `40F81CFF72FB7389AB59AB2840E6AFAA3CC6D60F24FF3984736987EC59554EB4`).
- **H6 Closure:** Audited all `lv_obj_create(NULL)` calls across `Firmware/Display/src/` — confirmed `CAMERA..CALIBRATION` are log-only stubs with zero hidden allocations; H6 closed as an audited no-op.
- **H7 Implementation (`H7.1`–`H7.5`):**
  - `H7.1` ([ui_home.h](file:///D:/Cynexis/Firmware/Display/src/ui/ui_home.h) / [ui_home.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui_home.cpp)): Change-only clock & status updates with `ui_home_get_clock_stats()`.
  - `H7.2` & `H7.3` ([ui_assistant.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui_assistant.cpp)): Incremental conversation bubble append/in-place update/eviction (`g_bubbles[10]`), plus idle waveform & voice-button style-skipping.
  - `H7.4` ([ui_rover.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui_rover.cpp), [ui_arm.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui_arm.cpp)): Change-only mode/headlight/volume/servo label updates in 100% MOCK mode.
  - `H7.5` ([display.h](file:///D:/Cynexis/Firmware/Display/src/display/display.h), [display.cpp](file:///D:/Cynexis/Firmware/Display/src/display/display.cpp), [main.cpp](file:///D:/Cynexis/Firmware/Display/src/main.cpp)): Bounded `[SYS PERF]` instrumentation (`lv_timer_handler` histogram, `my_disp_flush` `us`, `i2s_gap`, `evt_ms`, clock stats).
- **Host Regression Tests ([test_ui_lifecycle_host.py](file:///D:/Cynexis/Testing/test_ui_lifecycle_host.py)):** `4/4` grouped tests (`20` H7 scenarios) passed (`0.000s`).
- **H7 `esp32dev` Build:** `SUCCESS` (`21.31s`), `0` errors, `0` warnings, RAM `34.1%` (`111,616 B`), Flash `45.7%` (`1,437,577 B`).
- **Report:** [VA_3_5_6_H7_PERFORMANCE_OPTIMIZATION_REPORT.md](file:///D:/Cynexis/docs/VA_3_5_6_H7_PERFORMANCE_OPTIMIZATION_REPORT.md).
- **Status:** Compiled only (`esp32dev` **not uploaded**). Awaiting explicit approval before **H8** physical upload & validation on `COM5`.
