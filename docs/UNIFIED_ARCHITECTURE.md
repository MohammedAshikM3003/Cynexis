# CYNEXIS — Unified Architecture Audit & Integration Plan

**Stage:** 1 — Architecture & Repository Audit  
**Root:** `D:\Cynexis`  
**Status:** Audit Complete (Awaiting Approval for Stage 2+)

---

## 1. Existing Project Architecture

CYNEXIS is a distributed 4-node robotic platform coordinated by a central PC:

```text
  [Control Glove ESP32] ── ESP-NOW (Ch 1, 50Hz) ──▶ [Rover ESP32 (192.168.137.200)]
                                                             ▲
                                                             │ (Target: Direct Wi-Fi)
  [Display ESP32 (192.168.137.202)] ── Wi-Fi (:8765) ──▶ [PC Coordinator (192.168.137.1)]
      │                                                      │
      ├─ INMP441 I2S Mic (16kHz PCM)                         ├─ ONNX Whisper tiny.en
      ├─ ILI9341 TFT + XPT2046 Touch (LVGL 8.4.0)            ├─ IntentEngine + SafetyValidator
      └─ Wi-Fi NTP Clock                                     ├─ LocalAssistant / Ollama LLM
                                                             └─ Camera (OpenCV / Mock)
```

- **PC Coordinator (`D:\Cynexis`)**: Runs ONNX Whisper STT (`scripts/stt_onnx_receiver.py`), `IntentEngine`, `SafetyValidator`, `ActionRegistry`, `OllamaLLMProvider`, and `Backend/api` (FastAPI).
- **Display ESP32 (`Firmware/Display`)**: User interface (LVGL 8.4.0 on 240×320 ILI9341 + XPT2046 touch) and INMP441 microphone capture/VAD/TCP streamer.
- **Rover ESP32 (`Firmware/robot_esp32`)**: Real-time motor, servo/PCA9685, ultrasonic, battery ADC, physical E-Stop, and MAX98357A speaker node.
- **Control Glove ESP32 (`Firmware/ControlGlove`)**: Flex sensors + MPU6050 transmitting `GloveToRobotPacket` over ESP-NOW.

---

## 2. Existing Functional Components

| Component | Location | Verified Status |
|---|---|---|
| **INMP441 Audio + ~92 Hz HPF + VAD + Capture** | `Firmware/Display/src/system/inmp441_test.cpp` | **Tested & working** (`16 kHz`, `16-bit` mono PCM, 60 ms onset, 250 ms hangover, `ovf=0`, `drop=0`) |
| **Display & Touch (LVGL 8.4.0)** | `Firmware/Display/src/display/`, `src/touch/`, `src/ui/` | **Working** (`SCREEN_BOOT`, `SCREEN_HOME`, `SCREEN_ROVER`, `SCREEN_ARM`, `SCREEN_APPS`, `SCREEN_ASSISTANT`) |
| **ONNX Whisper `tiny.en` STT Receiver** | `scripts/stt_onnx_receiver.py` + `AI Models/Whisper-ONNX/tiny.en/` | **Tested & working** (`onnxruntime 1.28.0`, ~0.23–0.41 s inference, repetition guard, CYNEXIS cleanup) |
| **Intent Engine** | `AI/Intent/engine.py` | **Working** (19 `ActionName` patterns) |
| **Safety Validator** | `Backend/Robot/Safety/safety.py` | **Working** (whitelist, mode lock, critical battery, arm/rover interlock, speed/angle bounds) |
| **Action Registry** | `AI/Actions/registry.py`, `AI/Actions/actions.py` | **Working** (19 registered actions) |
| **LocalAssistant (torch-free)** | `scripts/stt_onnx_receiver.py` (`LocalAssistant`) | **Tested & working** (routes STT → Intent → Safety → ActionRegistry) |
| **Ollama LLM Provider** | `AI/LLM/ollama_provider.py` | **Imports cleanly** (`torch`-free; requires local Ollama service running) |
| **Control Glove Firmware** | `Firmware/ControlGlove/control_glove/control_glove.ino` | **Implemented** (5 flex + MPU6050 → ESP-NOW `GloveToRobotPacket`) |
| **Rover Sensors / E-Stop / Audio** | `Firmware/robot_esp32/robot_esp32.ino` | **Implemented** (GPIO 4 E-Stop, HC-SR04, I2C, MAX98357A I2S; currently in `AUDIO_HARDWARE_TEST = 1`) |

### Host Environment Constraints (Verified)
- Windows Application Control blocks `av._core` (`faster_whisper`), `torch\lib\shm.dll` / `torch._C` (`ctranslate2`, `AI/Vision/vlm.py`), and `pio.exe`.
- `main.py --mock` currently fails at startup because `AI/Vision/__init__.py` unconditionally imports `LocalVLMProvider` (`torch`).
- `onnxruntime 1.28.0`, `numpy`, `soundfile`, `tokenizers`, `fastapi`, `uvicorn`, `IntentEngine`, `SafetyValidator`, and `OllamaLLMProvider` all run cleanly.

---

## 3. Existing Mock / Stub / Blocked Components

| Component | Location | Status |
|---|---|---|
| `MockRoverController` | `Backend/Robot/rover.py` | Active mock in `LocalAssistant` — updates `robot_state` in memory only |
| `MockArmController` / `MockGripperController` | `Backend/Robot/arm.py`, `gripper.py` | Active mocks |
| `MockCamera` | `Backend/Vision/camera.py` | Synthetic 640×480 frame generator (no physical rover camera hardware confirmed) |
| `MockVisionProvider` / `LocalVLMProvider` | `AI/Vision/__init__.py`, `vlm.py` | `LocalVLMProvider` blocked by `torch` DLL policy |
| `WhisperSTTProvider` | `AI/STT/whisper.py` | Preserved intact, but blocked on this host by `av._core` DLL policy |
| `ESP32RoverController` + `SerialBridge` | `Backend/Robot/rover.py`, `Backend/serial_bridge/` | Built for USB-Serial Gateway (`Firmware/ESP32/gateway/gateway.ino`, which has placeholder MACs and `DEFAULT_MOTORS_ENABLED = false`) |
| Display UI Screens (`CAMERA`, `DEMO`, `GALLERY`, `CONTROL`, `STATUS`, `ALERTS`, `EMERGENCY`, `SETTINGS`, `LOGS`, `CALIBRATION`) | `Firmware/Display/src/ui/ui.cpp` | Log tap to Serial only (`pending implementation`) |

---

## 4. Communication Protocol Inventory

| Link | Transport | Format | Status |
|---|---|---|---|
| **Display ESP32 → PC** | Wi-Fi TCP (`192.168.137.1:8765`) | 5-byte `<BI` header (`0x01` AUDIO `640B` 16 kHz int16 PCM, `0x02` END) → `\n`-delimited text reply | **Active & Verified** |
| **Control Glove → Rover** | ESP-NOW (Wi-Fi Ch 1, 50 Hz) | Binary `GloveToRobotPacket` (`0xC1` magic + XOR checksum, `Firmware/Protocol/cynexis_protocol.h`) | **Defined & Implemented** |
| **Rover → Status Glove** | ESP-NOW (10 Hz) | Binary `RobotToStatusPacket` (`0xC2` magic + XOR checksum) | **Defined** (not transmitted in `robot_esp32.ino` yet) |
| **Laptop ↔ Gateway ESP32** | USB Serial (115200) | Newline JSON (`COMMAND`, `ACK`, `NAK`, `PING`, `PONG`, `TELEMETRY`, `STATUS`) | **Implemented** (not used in Direct Wi-Fi path) |
| **PC ↔ Rover ESP32** | Direct Wi-Fi (`192.168.137.1` ↔ `192.168.137.200`) | Audio UDP `:50006` (`'C','Y'` header) exists; **no command/telemetry protocol yet** | **Missing (Stage 2/5)** |
| **PC ↔ Display ESP32 (UI/Events)** | Wi-Fi | **None** beyond single-line STT reply on `:8765` | **Missing (Stage 2/4)** |

---

## 5. Hardware Ownership Map

| Node | Owned Hardware | Occupied GPIOs |
|---|---|---|
| **Display ESP32** (`Firmware/Display`) | ILI9341 TFT (SPI), XPT2046 Touch, INMP441 Mic (I2S0) | TFT: `2, 4, 5, 18, 19, 23`; Touch CS: `33`; INMP441: `16 (SCK), 17 (WS), 27 (SD)` |
| **Rover ESP32** (`Firmware/robot_esp32`) | Motor Driver (L298N physical / BTS7960 in old code), PCA9685 Servos + INA219 (I2C), HC-SR04, E-Stop, Battery ADC, MAX98357A (I2S0), LED | I2C: `21, 22`; HC-SR04: `5, 18`; E-Stop: `4`; Battery: `36`; LED: `2`; I2S Amp: `19, 25, 33`; Old BTS7960 pins: `12, 13, 14, 15, 26, 27` |
| **Control Glove ESP32** (`Firmware/ControlGlove`) | 5× Flex Sensors, MPU6050 (I2C) | Flex: `34, 35, 32, 33, 39`; I2C: `21, 22` |

---

## 6. Display-to-PC Integration Gaps
1. **No structured UI state channel**: Display only receives a single 255-byte text line after `SPEECH_END` on port `8765`.
2. **No live voice-state push**: Display `ui_assistant.cpp` has local touch/waveform animation only; it does not display live `LISTENING / SPEECH_DETECTED / TRANSCRIBING / PROCESSING / EXECUTING / COMPLETED / FAILED` states, transcript history, or Assistant responses.
3. **No Rover dashboard / Touch command bridge**: `ui_rover.cpp` and `ui_assistant.cpp` touch buttons log to Serial or act locally without sending validated commands to the PC coordinator, and do not receive live Rover telemetry (battery, obstacle distance, E-Stop, connection states).
4. **Camera & sub-screens**: `SCREEN_CAMERA` and other app-drawer screens in `ui.cpp` are stubs; physical rover camera hardware is not connected to the Display ESP32.

---

## 7. PC-to-Rover Integration Gaps
1. **No Wi-Fi command/telemetry listener in `robot_esp32.ino`**: Rover connects to `192.168.137.200` (when `AUDIO_HARDWARE_TEST == 0`) and binds UDP `50006` for audio only.
2. **No `LiveWiFiRoverController` on PC**: `LocalAssistant` uses `MockRoverController`; `ESP32RoverController` only supports USB-Serial `SerialBridge`.
3. **No command IDs, ACKs, NAKs, or telemetry**: `GET_STATUS` currently returns mock success instead of real Rover battery, ultrasonic distance, E-Stop, and motor state.
4. **`AUDIO_HARDWARE_TEST = 1`**: Currently blocks Wi-Fi, ESP-NOW, and motor control in `robot_esp32.ino`.

---

## 8. Gesture-to-Rover Integration Gaps
1. **ESP-NOW + Wi-Fi coexistence**: ESP-NOW requires `WiFi.mode(WIFI_STA)` on the same Wi-Fi channel as the hotspot (`WhiteShadow`). If the hotspot uses a channel != `ESPNOW_WIFI_CHANNEL (1)`, Control Glove ESP-NOW packets will be missed unless channel alignment is verified.
2. **No arbitration between Gesture and Wi-Fi**: `OnDataRecv()` in `robot_esp32.ino` writes `setMotors()` directly without arbitrating against Wi-Fi commands.
3. **Watchdog interaction**: `COMMS_WATCHDOG_MS = 500 ms` in `loop()` stops motors if `lastPacketReceivedMs` is stale. A Wi-Fi disconnect must not break ESP-NOW gesture watchdog or vice versa.

---

## 9. L298N GPIO Verification Requirements
`robot_esp32.ino` currently contains **BTS7960** driver code (`L_RPWM=26, L_LPWM=27, L_EN=14, R_RPWM=12, R_LPWM=13, R_EN=15` at `20 kHz` PWM). There is **no L298N implementation** in the repo.

Before Stage 7 can modify motor pins or enable motors:
1. **Confirm exact physical ESP32 GPIOs** wired to L298N: `ENA`, `IN1`, `IN2`, `ENB`, `IN3`, `IN4`.
2. **Avoid occupied Rover GPIOs**: `2, 4, 5, 18, 19, 21, 22, 25, 33, 36`.
3. **Check boot-strapping pins**: `GPIO 12` (MTDI — must not be pulled HIGH at reset) and `GPIO 15` (MTDO).
4. **Adapt PWM**: L298N needs **2** LEDC PWM channels (`ENA`, `ENB`) at `1–5 kHz` (not 4 channels at `20 kHz`), plus 4 digital direction outputs (`IN1..IN4`).

---

## 10. Safety & Command-Arbitration Gaps
1. **No unified priority arbiter on Rover ESP32**: Must enforce locally:
   `Physical E-Stop (GPIO 4) > EMERGENCY_STOP > STOP > Validated Movement (Wi-Fi or Gesture) > Non-movement`.
2. **No bounded movement duration for voice**: A discrete voice command (`FORWARD`) needs a hardware-enforced `duration_ms` cap (e.g., `1000–1500 ms`) so it stops automatically without needing a continuous stream.
3. **No `cmd_id` deduplication on Rover**: Retransmitted Wi-Fi commands must be deduplicated.
4. **E-Stop latching & reconnect safety**: `STATE_EMERGENCY` must remain latched until an explicit safe reset, and Wi-Fi reconnection must never resume prior movement.
5. **Dual-source conflict**: Simultaneous Wi-Fi and Gesture movement commands must be arbitrated cleanly (e.g., active source lock or `STOP` wins immediately).

---

## 11. Proposed Folder & Module Structure

- `docs/UNIFIED_ARCHITECTURE.md` — Master architecture & stage tracker (this document)
- `docs/PROTOCOL_SPEC.md` — Versioned JSON/TCP/UDP schemas for Display↔PC and PC↔Rover (Stage 2)
- `Backend/Robot/wifi_rover.py` — `WiFiRoverController` with `cmd_id`, ACK/NAK, timeout, dedup, telemetry (Stage 3/5)
- `scripts/stt_onnx_receiver.py` — Central PC coordinator integration (`Whisper ONNX` + `LocalAssistant` + `Ollama` fallback + Display event push + Rover dispatch) (Stage 3)
- `Firmware/Display/src/system/inmp441_test.*` + `src/ui/ui_assistant.*`, `ui_rover.*`, `ui_apps.*` — Bidirectional Display↔PC status/transcript/touch controls (Stage 4)
- `Firmware/robot_esp32/robot_esp32.ino` — Direct Wi-Fi command/telemetry server, command arbiter, bounded motion, and verified L298N driver (Stages 5–7)

---

## 12. Exact Files Requiring Modification (By Stage)

| Stage | Files |
|---|---|
| **Stage 1** | `docs/UNIFIED_ARCHITECTURE.md` (created) |
| **Stage 2** | `docs/PROTOCOL_SPEC.md` (protocol definitions) |
| **Stage 3** | `scripts/stt_onnx_receiver.py`, `Backend/Robot/wifi_rover.py`, `AI/Vision/__init__.py` (optional lazy import so `main.py` avoids `torch` if needed) |
| **Stage 4** | `Firmware/Display/src/system/inmp441_test.h/.cpp`, `Firmware/Display/src/ui/ui_assistant.cpp`, `ui_rover.cpp`, `ui.cpp` (preserving touch calibration, display pins, and navigation) |
| **Stage 5–6** | `Firmware/robot_esp32/robot_esp32.ino` (Wi-Fi command/telemetry listener + arbiter; `AUDIO_HARDWARE_TEST` stays `1` or motors disabled until Stage 7) |
| **Stage 7** | `Firmware/robot_esp32/robot_esp32.ino` (verified L298N pins & driver) |

---

## 13. Implementation Order & Test Plan

1. **Stage 1 (Done)**: Architecture & repository audit (`docs/UNIFIED_ARCHITECTURE.md`).
2. **Stage 2**: Define exact Display↔PC and PC↔Rover message schemas & error codes.
3. **Stage 3**: PC backend coordination (`LocalAssistant` + `Ollama` conversational path + `WiFiRoverController` stub/client, `STOP`/`EMERGENCY_STOP` bypassing LLM).
4. **Stage 4**: Full TFT Assistant, Rover dashboard, touch controls, and notifications in LVGL (preserving calibration & pins).
5. **Stage 5**: Direct Wi-Fi PC↔Rover command/telemetry link (with motors still disabled / wheels off).
6. **Stage 6**: Rover command arbitration (Wi-Fi + ESP-NOW + GPIO 4 E-Stop), dedup, bounded duration, watchdog.
7. **Stage 7**: L298N motor driver integration (only after user confirms exact `ENA, IN1, IN2, ENB, IN3, IN4` GPIOs).
8. **Stage 8**: Integrated Gesture + Voice + Touch arbitration test (wheels lifted).
9. **Stage 9**: End-to-end reliability, disconnect/reconnect, E-Stop, and controlled floor validation.

