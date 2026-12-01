# CYNEXIS — VA-4A Real AI Conversation Stability Validation Report

**Date:** 2026-12-01  
**Installed Firmware (`COM5`):** `esp32dev_tcp_diag` v2 (`SHA256: 8A0D08D398619ACEB5BD4174861DAE5092A84D7CAE6104D1C8DFA93D86AD7FE9`)  
**AI Backend:** `scripts/stt_onnx_receiver.py --host 192.168.137.1 --port 8765 --event-port 8766 --assistant --no-tts` (`ONNX Whisper tiny.en` + `Ollama llama3.2:3b` + `LocalAssistant`)

---

## 1. Current Buffer Sizes (Installed Firmware)

| Buffer | Capacity | Duration / Notes |
| :--- | :--- | :--- |
| **Audio Capture Ring (`INMP441_CAPTURE_RING_FRAMES`)** | **`50` frames (`32,000 B` PCM + `200 B` ts)** | **`1.0 s`** (`640 B`/frame @ `20 ms`, `16 kHz` 16-bit mono) |
| **TX Batch Packet (`SttTxSm`)** | `8` frames (`5,120 B` + `5 B` hdr = `5,125 B`) | `160 ms` per packet |
| **VAD Pre-Roll** | `3` frames (`1,920 B`) | `60 ms` |
| **lwIP `TCP_SND_BUF`** | **`5,760 B`** | `~180 ms` (`4 × 1,436 B` MSS) |
| **I2S RX DMA** | `8 × 512` stereo 32-bit (`32,768 B`) | `256 ms` |

---

## 2. Complete Request Accounting (`#1`–`#21`)

- **Requests `#1`–`#20` (Initial 5-Question Verification):**
  - **12 Completed AI Responses** (all delivered to TFT `[VA3 UI]` with `0` TCP errors): `#1` (`"Hello, how are you?"`, STT `2.40 s`, LLM `1.89 s`), `#3` (`"What is your name?"`, STT `0.67 s`, LLM `0.70 s`), `#5` (`"What is 2 plus 2?"`, STT `0.67 s`), `#6` (`"What is today's date?"`, STT `0.67 s`), `#7` (low-RMS `192.5` ambient Whisper hallucination → safety refusal, STT `0.68 s`, LLM `2.85 s`), `#13` (`"science"`, STT `0.57 s`, LLM `1.94 s`), `#14` (`"What is Senexus?"`, STT `0.70 s`, LLM `1.12 s`), `#16` (`"Hi, Nexus."`, STT `0.59 s`, LLM `0.73 s`), `#17` (`"What is sine axis?"`, STT `1.06 s`), `#18` (`"what is in axis?"`, LLM `0.84 s`), `#19` (`"What is sign Nexus?"`, STT `0.60 s`, LLM `1.19 s`), `#20` (`"what is CYNEXIS?"`, STT `0.61 s`, LLM `0.84 s`).
  - **8 Filtered Non-Speech:** `#2, #4, #8, #9, #10, #12, #15` (`[BLANK_AUDIO]`), `#11` (`(speaking in foreign language)`).
- **Continuation (`#21`+):**
  - `gen=1 req=21` hit **`[MIC] TCP connection reset (ring buffer full)`** (`line 3727`, `eagain=157`, `rssi=-54 dBm`, `10,880 B` discarded on receiver).
  - `gen=2 req=22` hit **`[MIC] TCP connection reset (ring buffer full)`** (`line 3776`, `eagain=166`, `rssi=-52 dBm`, `13,440 B` discarded on receiver).
  - `gen=3 req=23` cancelled by `MIC OFF` (`line 3822`); `#21` (`"Hello? Hello?"`, `17.68 s` / `884` frames, STT `0.38 s`, LLM `1.63 s` → `"I'm here."`) completed, followed by `MIC OFF` cancel (`704,640 B` discarded).

---

## 3. UI, History, Memory & Stop Decision

- **TFT Behavior:** Verified real user questions and Ollama answers displayed on TFT (`[VA3 UI] User #1..#20` and `Assistant #1..#20`), no `DX` or `[DIAG ACK]` placeholders.
- **Memory During AI Testing (`scr=5`):** `heap=106,308–115,216 B`, `dma=68,968–69,640 B`, `largest_dma=57,332 B`, `min_heap=93,020 B`, `max_loop_ms=63–67 ms` during active streaming.
- **Stop Condition Triggered:** Halted VA-4A (`30`-request continuation, UI/history checklist, and `15`-min soak marked **NOT RUN / HALTED**) per Section 6 after `cum_ovf=2` (`ring buffer full`) reproduced during live AI conversation (`gen=1 req=21` and `gen=2 req=22`).
- **Logs Preserved:** `Testing/Diagnostics/VA-3.5.10/ai_assistant_receiver.log`, `Testing/Diagnostics/VA-3.5.10/ai_assistant_serial.log`.

