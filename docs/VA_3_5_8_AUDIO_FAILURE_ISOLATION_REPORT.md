# CYNEXIS — VA-3.5.8 Production Audio Failure Isolation Report

**Date:** 2026-12-01  
**Firmware Under Test:** `esp32dev` H7 Production Build (`SHA256: E096D9F88EDE204F5B5E243C99814F72FE0649E0A9D29EB808D3B717281CA4D7`)  
**Hardware:** Display ESP32 (`COM5`, MAC `28:05:a5:e2:85:b8`, `ESP32-D0WD-V3 rev v3.1`)  
**Network:** `WhiteShadow` (`192.168.137.1` PC / `192.168.137.157` ESP32, TCP `:8765` audio, `:8766` events)  
**Robot Actuation:** Disabled (`MOCK` only)

---

## 1. Original Failure Timeline (`VA-3.5.7` Phase F)

During `VA-3.5.7` H8 Phase F (`Testing/stt_tcp_drain_test.py`), the Display ESP32 hit **`[MIC] TCP connection reset (ring buffer full)`** twice while **stationary on Assistant (`scr=5`)**:

1. **Baseline before failure (`phase_f_drain_serial.log` lines 1–169):** `scr=5`, `MIC OFF`, `heap=129,628 B`, `dma=84,052 B`, `largest_dma=65,524 B`, `eagain=0`, `max_stall_ms=0`.
2. **Utterance 1 (`reconn=1`, lines 170–212):** User tapped `MIC ON`, spoke `577 ms`, then tapped `MIC OFF` intentionally (`[MIC] Pending utterance cancelled`, `utt_cancel=1`, receiver `56578` logged `Unexpected EOF: discarded_utt=8960B`).
3. **First Unexpected Overflow (`reconn=2`, `56579`, `t=92363.328`, lines 230–277):**
   - Stationary on `scr=5`, `MIC ON`, `VAD STATE=SPEECH`, **no navigation**, **no screen creation/destruction**.
   - `eagain` climbed `0 → 61 → 89 → 164 → 250`; `pending_b=1300`.
   - Over a `503 ms` window, `captured` rose `39 → 63` while `tx` stalled completely (`44 → 44`), `queued` rose `3/50 → 27/50`, `age_ms=560`, `max_stall_ms=548 → 994 ms`.
   - Hit **`[MIC] TCP connection reset (ring buffer full)`** (`cum_ovf=1`, `ovf_cancel=1`, `rej_f=1`, `disc_f=60`, `drop=73`).
   - Receiver `56579` logged `Unexpected EOF: discarded_utt=19200B, rx_rem=2545B, max_recv_ms=1328.00`.
4. **Second Unexpected Overflow (`reconn=3`, `56581`, `t=92366.812`, lines 273–307):**
   - Auto-reconnected (`12 ms`), user still speaking (`VAD STATE=SPEECH`).
   - `tx` stalled completely (`51 → 51` over `504 ms`), `queued` rose `6/50 → 30/50`, `eagain` rose `250 → 325 → 364`, `max_stall_ms=632 → 921 ms`.
   - User tapped `KEYBOARD` (`line 299`) right as the ring hit `50/50` (`line 301`: `[MIC] TCP connection reset (ring buffer full)`, `cum_ovf=2`, `ovf_cancel=2`, `disc_f=110`, `drop=125`).
   - Receiver `56581` logged `Unexpected EOF: discarded_utt=4480B, rx_rem=1260B, max_recv_ms=3047.00`.
5. **Reconciliation of `cum_ovf=2`:** Represents **two separate overflow-cancelled utterance attempts** (`56579` and `56581`) in one continuous `MIC ON` speaking session.
6. **Unavailable Evidence in Firmware Logs:** Wi-Fi RSSI, Wi-Fi disconnect counter (`cum_disc=0` tracks socket/ring disconnects), conversation message count, and I2S hardware DMA overflow / raw generated sample count.

---

## 2. Preserved Evidence

- `VA-3.5.7` original failure logs (preserved untouched in `Testing/Diagnostics/VA-3.5.7/` and copied to `Testing/Diagnostics/VA-3.5.8/`):
  - `Testing/Diagnostics/VA-3.5.8/preserved_va357_phase_f_drain_serial.log` (`30,554` bytes)
  - `Testing/Diagnostics/VA-3.5.8/preserved_va357_phase_f_drain_receiver.log` (`2,494` bytes)
- `VA-3.5.8` Phase B stationary Assistant logs:
  - `Testing/Diagnostics/VA-3.5.8/phase_b_drain_serial.log` (`162,601` bytes)
  - `Testing/Diagnostics/VA-3.5.8/phase_b_drain_receiver.log` (`4,010` bytes)

---

## 3. Stationary Assistant Results (Phase B — **FAIL / Case A Reproduced**)

- **Test Condition:** Stationary on `ASSISTANT` (`scr=5`), `Testing/stt_tcp_drain_test.py --host 192.168.137.1 --port 8765 --event-port 8766`, `COM5` at `115200` baud.
- **Reproduced Failures (`reconn=5..8`, lines 14–187 of `phase_b_drain_serial.log`):**
  - **4 additional ring-buffer overflows (`cum_ovf: 2 → 6`, `ovf_cancel: 2 → 6`)** while stationary on `scr=5` with `max_stall_ms` reaching `1003 ms`, `1017 ms`, `995 ms`.
  - **1 TX stall timeout (`line 173`, `reconn=8 → 9`):** `[MIC] TCP connection reset (tx stall timeout)`, `max_stall_ms=1503 ms`, `tx_fail: 0 → 1`, `eagain` climbed `417 → 1166`, `drop: 125 → 324`.
- **Subsequent Recovery (`reconn=10`, `rid=1..20` in `phase_b_drain_receiver.log`):**
  - **20 consecutive `END` acknowledgements** succeeded (`10,240 B` to `513,920 B`, `frames=16..803`), with `eagain` frozen at `1443` (`+0`), `max_stall_ms=0..1 ms`, `cum_ovf=6` (`+0`), `tx_fail=1` (`+0`).
- **Stop Decision:** Halted Phase B per mandatory stop rule because stationary Assistant reproduced both `ring buffer full` overflows and `tx stall timeout` (`tx_fail=1`).

---

## 4. Conversation Rendering Isolation (Phase C)

**Status:** **NOT RUN** — Halted at Phase B stop condition per protocol (*"If stationary testing reproduces the failure, do not proceed to navigation testing."*).

---

## 5. Stationary Home Results (Phase D)

**Status:** **NOT RUN** — Halted at Phase B stop condition per protocol.

---

## 6. Controlled Navigation Results (Phase E)

**Status:** **NOT RUN** — Halted at Phase B stop condition per protocol.

---

## 7. Runtime Memory Comparison

| Condition | Total Free Heap | DMA Free Heap | Largest DMA Block | Target (`>=32 KiB` DMA / `>=16 KiB` Block) |
| :--- | :--- | :--- | :--- | :--- |
| Original Full UI (post-Wi-Fi) | — | `15,844 B` | — | Fail (baseline) |
| Original Full UI (lowest active) | — | `4,052 B` | `1,716 B` | Fail (baseline) |
| Stage D2 (post-Wi-Fi) | — | `76,092 B` | — | Pass (diagnostic) |
| Stage D2 (lowest active) | — | `53,644 B` | `51,188 B` | Pass (diagnostic) |
| H7 Steady Home (`scr=1`, boot/sweep) | `134,604–134,752 B` | `89,028–89,176 B` | `69,620–86,004 B` | Pass (idle) |
| H7 Phase F Pre-overflow (`scr=5`, `MIC ON`) | `119,128 B` | `73,552 B` | `63,476 B` | Pass (memory target met) |
| H7 Phase B Overflow/Stall (`scr=5`, `MIC ON`) | `110,508–114,448 B` | `64,932–68,872 B` | `59,380 B` | Pass (memory target met) |
| H7 Phase B Minimum-ever Heap | `89,816 B` | — | — | No OOM / No allocation failure |

**Conclusion:** Memory targets (`>=32 KiB` DMA, `>=16 KiB` block) were exceeded throughout all Phase F and Phase B failures. DMA exhaustion is **ruled out** as the cause of the ring-buffer overflows.

---

## 8. TCP Transmission Analysis

- Every overflow and the `tx stall timeout` occurred during bursts where non-blocking `send()` returned `EAGAIN` continuously for `921–1503 ms` (`0` frames drained over `500 ms` intervals while `captured` kept producing `~24–25` frames per `500 ms`).
- During these stalls, `[NET DIAG] max_loop_ms` on the ESP32 remained `62–72 ms` (`scr=5` Assistant), proving the ESP32 main loop was **not** blocked by LVGL.
- Once `reconn=10` stabilized, `20` consecutive utterances (including `513,920 B` / `803` frames) transmitted with `0` `EAGAIN`s and `0–1 ms` stalls.
- This indicates **intermittent `WhiteShadow` Wi-Fi / TCP link stalls** (between ESP32 Wi-Fi TX and `192.168.137.1`), which exceed the `1,000 ms` (`50 × 20 ms`) software capture ring whenever a stall lasts `>= 1.0 s`.

---

## 9. I2S Capture Integrity Analysis (Phase G)

From `Firmware/Display/src/system/inmp441_test.cpp` (lines 156–167, 824–840):
- **Driver Configuration:** `sample_rate = 16000 Hz`, `bits_per_sample = I2S_BITS_PER_SAMPLE_32BIT` (`4 B`), `channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT` (`2` channels = `8 B` per stereo frame), `dma_buf_count = 8`, `dma_buf_len = 512` frames.
- **DMA Allocation & Nominal Duration:**
  - `512` stereo frames × `8` bytes = `4,096 B` per DMA buffer (`32,768 B` total across `8` buffers).
  - Duration per buffer: `512 / 16000 = 32.0 ms`.
  - Total nominal I2S DMA buffering: `8 × 32.0 ms = 256.0 ms` (`~224–256 ms` before unread RX DMA descriptors wrap).
- **Comparison with Navigation Gap:** The `1,405 ms` I2S servicing gap observed during `APPS` creation (`813–832 ms` create + flush = `1,228 ms` LVGL) is **`~5.5×` longer** than the `256 ms` I2S DMA ring.
- **Instrumentation Gaps:**
  - Existing firmware **cannot detect** I2S hardware DMA RX overflow (`i2s_read(..., 0)` returns `ESP_OK` silently after wrap; no `I2S_EVENT_RX_Q_OVF` queue), lost I2S samples, delayed DMA reads during capture, or generated-vs-transmitted PCM byte discrepancies.
  - Capture continuity during navigation must therefore be classified as **UNVERIFIED**.

---

## 10. Confirmed Findings

1. **DMA memory is healthy (`64.9–73.5 KB` active DMA free, `59.4–63.5 KB` largest block)** — lazy loading (H1–H5) and H7 rendering optimizations resolved the original `4 KB` memory crisis.
2. **Stationary Assistant reproduces `ring buffer full` (`cum_ovf: 2 → 6`) and `tx stall timeout` (`tx_fail: 0 → 1`, `1,503 ms`)** with normal `62–72 ms` main-loop time.
3. **`APPS` screen creation takes `813–832 ms`** (`1,228 ms` LVGL max, `1,405 ms` I2S gap), exceeding the `256 ms` I2S DMA ring capacity if `MIC ON` during navigation.

---

## 11. Unverified Hypotheses

1. **Root cause of intermittent `1.0–1.5 s` `WhiteShadow` TCP stalls:** Likely Wi-Fi power-save/AP contention/retransmission bursts on the Windows Mobile Hotspot (`192.168.137.1`) or ESP32 Wi-Fi TX queue, not yet isolated with packet capture (`Wireshark`/ping/RSSI logging).
2. **Conversation rendering & navigation audio impact (Phases C, D, E):** Unverified because testing halted at Phase B.

---

## 12. Failure Classification

**Case A — Stationary Assistant Fails:**  
Reproduced in both `VA-3.5.7` Phase F (`cum_ovf=2`) and `VA-3.5.8` Phase B (`cum_ovf=6`, `tx_fail=1`), followed by `20/20` clean utterances on `reconn=10`. Failure is caused by **intermittent `~1.0–1.5 s` TCP backpressure stalls (`EAGAIN`)** outlasting the `1,000 ms` (`50`-frame) capture ring, rather than memory exhaustion or LVGL blocking.

---

## 13. Proposed Targeted Correction Plan (Not Implemented — Proposal Only)

1. **Minimal Diagnostic Instrumentation (First Step):**
   - Log `WiFi.RSSI()`, `WiFi` disconnect count, I2S `I2S_EVENT_RX_Q_OVF` event counter, and per-request `generated_pcm_bytes` vs `transmitted_pcm_bytes` to distinguish Wi-Fi link stalls from I2S DMA drops.
   - *Risk:* Negligible (~few bytes stack/serial).
2. **Wi-Fi / Link Stall Mitigation & Bounded Ring Headroom:**
   - Investigate `WhiteShadow` hotspot power-saving / channel contention (`192.168.137.1`) and evaluate `TCP_NODELAY` / socket send buffer tuning (without blind timeout inflation) or bounded PSRAM/internal ring headroom if link stalls up to `~1.5 s` are inherent to Windows Mobile Hotspot.
   - *Limitation:* Larger ring increases RAM (`~32 KB/sec`), so any increase must stay bounded within the `~65 KB` active DMA headroom.
3. **Navigation-Time Audio Protection (for `813–832 ms` `APPS` creation):**
   - Either **incrementally construct `APPS`** (yielding to `inmp441` / `lv_timer_handler` between tiles so `i2s_gap < 100 ms`) or **defer/pause active utterance capture** during screen creation.
   - *Regression Risk:* Incremental UI construction adds state complexity; pausing capture during navigation is simpler but clips speech if the user taps `APPS` mid-sentence.

---

## 14. Remaining H8 Acceptance Tasks (Pending)

- Resolve/mitigate Case A intermittent TCP stalls on `WhiteShadow`.
- Complete Phase B (`B1–B7`), Phase C (conversation rendering), Phase D (stationary Home), and Phase E (controlled navigation).
- Complete remaining Phase D navigation counts: **3 Rover** and **5 Arm** cycles (plus optional full **Boot 10** log).
- Verify active microphone capture integrity (with I2S overflow & PCM byte accounting).
- Complete 10-minute combined voice & navigation soak.
- Complete Phase H (ONNX Whisper `tiny.en` + Ollama `llama3.2:3b` validation).
- **GitHub Policy:** Do **not** push as a validated H8 release; local WIP/diagnostic backup only if desired.

