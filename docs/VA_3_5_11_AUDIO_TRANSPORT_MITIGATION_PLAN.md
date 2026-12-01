# CYNEXIS — VA-3.5.11 Targeted Audio Transport Mitigation Plan

**Date:** 2026-12-01  
**Baseline Installed Diagnostic V2:** `esp32dev_tcp_diag` (`SHA256: 8A0D08D398619ACEB5BD4174861DAE5092A84D7CAE6104D1C8DFA93D86AD7FE9`)  
**Original H7 Production:** `esp32dev` (`SHA256: E096D9F88EDE204F5B5E243C99814F72FE0649E0A9D29EB808D3B717281CA4D7`)  
**Stage:** Engineering Study & Host Simulation Only (No Firmware Edits, Compilation, Upload, or Rollback)

---

## 1. Corrected Root Cause Classification

- **Confirmed:**
  - Intermittent TCP transmission no-progress episodes (`290–1,503 ms`).
  - `EAGAIN` backpressure (`416` on `gen=1`; `187` consecutive on `gen=2`).
  - TCP retransmissions and duplicate ACKs (`17` retrans / `70` DUP ACKs on `ESP:49664`; `6` retrans / `21` DUP ACKs on `ESP:49665`).
  - Audio ring-buffer saturation (`50/50` frames) while stationary on Assistant (`scr=5`).
  - No observed zero-window condition (`PC_win_min = 64,240`, `zero_win = 0`).
  - Subsequent stalls immediately after reconnect (`gen=2, req=27`).
- **Not Conclusively Confirmed:**
  - Over-the-air wireless packet loss (Windows `pktmon` observes only host-side adapter delivery, not RF air frames).
  - ACK-return failure (Windows sending an ACK does not prove ESP32 received it).
  - Internal lwIP or Wi-Fi driver resource exhaustion (`CONFIG_LWIP_STATS` disabled).
  - Complete I2S capture continuity (`CYNEXIS_I2S_OVF_DIAG=0`).
  - Universal absence of diagnostic interference (though `max_loop_ms=63 ms` and suppressed `[TCP DIAG]` ticks indicate minimal runtime load).
- **Why Equal Accepted vs Received Bytes (`3,155,753 B`) Does Not Eliminate Temporary Backpressure:**
  - `3,155,753 B` is a **cumulative session total** at socket close (`FIN`), meaning all bytes lwIP accepted *eventually* drained to Windows; it does **not** preclude `1.0–1.5 s` transient stalls where `TCP_SND_BUF` (`5,760 B`) was full and `lwip_send()` returned `EAGAIN`.
- **Reconciling ACK Timing:**
  - `15.70 ms` mean / `<= 1 ms` normal ACK delay = normal Windows TCP delayed-ACK (`40–50 ms` timer or immediate ACK on 2nd segment) + cumulative ACKs.
  - `1,087.82–1,111.68 ms` `max_ack_delay` in `analyze_pcapng.py` = **retransmission-related delay** (time until a missing/out-of-order segment was retransmitted and cumulatively ACKed), **not** slow Python `recv()` processing.

---

## 2. Diagnostic Logging Defect Analysis (`HardwareSerial`)

- **Inspected `HardwareSerial.cpp` (lines 416–419, 546–555):**
  - `SOC_UART_FIFO_LEN = 128` bytes. Without `Serial.setTxBufferSize(n > 128)`, `_txBufferSize = 0`, so `HardwareSerial::availableForWrite()` returns **`<= 128`**.
  - Because `tcp_diag.cpp` gated `[TCP DIAG]`/`[I2S DIAG]` on `availableForWrite() >= 160` and `[TCP DIAG SNAP]` on `>= 170`, **all periodic `[TCP DIAG]`, `[I2S DIAG]`, and `[TCP DIAG SNAP]` lines were suppressed throughout G5**.
  - **Unavailable measurements in G5:** Periodic `c_eagain`/`r_eagain`/`rssi`/`w_disc`/`int`/`dma`, `[I2S DIAG]` A/B/C/D counters, and the 16-entry failure snapshot history.
- **Minimal Diagnostic-Only Correction (Design Only, Not Implemented):**
  1. Call `Serial.setTxBufferSize(512)` in `tcp_diag_init()` (static/init-time `512 B` UART TX ring) **and** chunk/pace output via a fixed `char g_tx_line[192]` + `offset`/`len` cursor using `Serial.availableForWrite()` (`> 0`), draining `min(avail, rem)` bytes per tick without blocking.
  2. Latch `g_dump_locked = true` while draining `g_snaps` so new snapshots cannot overwrite undrained failure evidence.

---

## 3. First-Failure Monitoring Analysis (`req=27` After `req=26`)

- **Timeline:** `live_failure_monitor.py` detected `RING_BUFFER_OVERFLOW` immediately at `20:04:57` (`line 5708`), **11 lines before** `gen=2` reconnected (`line 5719`, `9 ms` later).
- **Why `req=27` still ran:**
  1. The ESP32 auto-reconnected in `9 ms` and immediately re-enabled capture (`line 5722`) while the user was still speaking (`line 5723`).
  2. `task-2064` ran as a background agent task without an audible PC beep/GUI alert, and crashed ~9 s later on `ClearCommError` (`PermissionError(13)`), which finally surfaced the `<SYSTEM_MESSAGE>`.
- **Proposed Fix:** Add `winsound.Beep(1000, 400)` + console bell `\a` + reconnect-tolerant `SerialException` retry loop in `live_failure_monitor.py`, and run it in a visible foreground terminal during physical tests.

---

## 4. Audio Storage Calculations (`16 kHz, 16-bit mono = 32,000 B/s`)

| Duration | Frames (`20 ms`) | PCM Payload (`B`) | Protocol Headers (`5 B / 6-frame batch`) | Total Ring + Metadata (`B`, `644 B/frame`) | Total incl. `3`-frame Pre-Roll + `3,845 B` Pending (`B`) |
| :--- | :--- | :--- | :--- | :--- | :--- |
| `20 ms` | `1` | `640` | `5` | `644` | `6,409` |
| `180 ms` | `9` | `5,760` | `10` | `5,796` | `11,561` |
| `1.0 s` (current) | `50` | `32,000` | `45` | `32,200` | `37,965` |
| `1.5 s` | `75` | `48,000` | `65` | `48,300` | `54,065` |
| `2.0 s` | `100` | `64,000` | `85` | `64,400` | `70,165` |
| `3.0 s` | `150` | `96,000` | `125` | `96,600` | `102,365` |
| `5.0 s` | `250` | `160,000` | `210` | `161,000` | `166,765` |
| `10.0 s` | `500` | `320,000` | `420` | `322,000` | `327,765` |
| `30.0 s` | `1,500` | `960,000` | `1,250` | `966,000` | `971,765` |

- **lwIP Send Buffer (`sdkconfig.h`):** `CONFIG_LWIP_TCP_SND_BUF_DEFAULT = 5,760 B` (`4 × 1,436 B` MSS = `180 ms` of audio).

---

## 5. Actual Hardware Memory Capabilities (`ESP32-D0WD-V3`, No PSRAM)

- **PSRAM:** **0 bytes** (`platformio.ini` has no `BOARD_HAS_PSRAM`; `esp32dev` has no external PSRAM).
- **Observed Free DMA/Internal Heap Across H7 Screens:**
  - Steady Home (`scr=1`): `89,028–89,176 B` DMA (`69,620–86,004 B` largest block)
  - Steady Arm (`scr=3`): `75,036 B` DMA (`57,332 B` largest block)
  - Steady Assistant (`scr=5`, `MIC ON`, active): `64,932–73,552 B` DMA (`59,380–63,476 B` largest block), `min_heap=89,816 B`
- **Safe Static RAM Budget for Transport Mitigation:** **`<= 16–24 KB` max** (keeping `>= 40–50 KB` active DMA headroom on Assistant; `>= 3.0 s` (`96 KB`) raw PCM ring is **physically impossible** without PSRAM).

---

## 6. Current Transport Limitations

1. `CONFIG_LWIP_TCP_SND_BUF_DEFAULT = 5,760 B` holds only `180 ms` of audio.
2. `50`-frame capture ring holds `1,000 ms`.
3. `STT_TX_NO_PROGRESS_TIMEOUT_MS = 1,500 ms` aborts on any stall `>= 1.5 s`.
4. Any stall `> 1,000 ms` overflows the ring; any stall `>= 1,500 ms` triggers `tx stall timeout`, cancelling the utterance.

---

## 7. Candidate Architecture Comparisons & 10. Decision Matrix

| Candidate | Reliability (Transient Stall) | Static RAM Cost | Flash / CPU / Latency | Protocol Compat | Complexity & Regression Risk |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **A — Existing transport + bounded recovery** (`SO_SNDBUF` / staging / no-abort on transient) | Medium (`<=1.0–1.5 s`) | `0–4 KB` | Negligible / `0` latency | **100% compatible** | Low / Low |
| **B — Capture & transport decoupling** (`2,000 ms`? `80`-frame = `1.6 s` or `75`-frame = `1.5 s` + matched `SO_SNDBUF`) | Medium-High (`<=1.6–1.8 s`) | `+16–20 KB` (`25–30` extra frames) | Negligible / `0` latency | **100% compatible** | Low / Low |
| **C — Acked & resumable chunk protocol** (`sid/rid/seq/offset` + replay buffer) | High (survives socket close) | `+32–64 KB` (cannot fit `>2 s` in RAM) | Low / `+1` RTT | **Breaking** (requires PC+ESP32 protocol v2) | High / Medium |
| **D — Speech compression** (ADPCM 4:1 / Opus) | High (4× buffer time) | `+4–12 KB` | High CPU (Opus) or Low (IMA-ADPCM), `+10–20 ms` | **Breaking** (PC decoder needed; ADPCM degrades Whisper slightly) | High / Medium |
| **E — Ring expansion alone** (`100` frames = `2.0 s`) | Fails at `1,503 ms` (`TX_STALL_TIMEOUT`) | `+32.2 KB` (too tight for `64 KB` DMA!) | `0` | **100% compatible** | Low / Medium (DMA risk) |

---

## 8. Host Simulation Results (`host_transport_sim.py`, Python)

Executed `16` scenarios modeling exact `SttTxSm` + `50`-frame ring + `5,760 B` `TCP_SND_BUF` (`Testing/Diagnostics/VA-3.5.11/host_transport_sim.py`):
- **Current (`50` frames, `5,760 B`):** `1_normal`, `2_repeated_eagain_short`, `3_partial_sends`, `4_stall_200ms`, `5_stall_500ms`, `6_stall_1000ms` (`MaxR=50`), `11_intermittent_stalls`, `14_recovery_after_partial` **PASSED** (`RxB == GenB`, `DiscB=0`).
- **Current Failures:** `7_stall_1328ms`, `8_stall_1503ms`, `9_stall_2000ms`, `10_stall_3000ms` all failed with `FAIL_RING_OVERFLOW` (`DiscB=32,640 B`).
- **Cancel & Close:** `12_conn_closure` → `TCP_CLOSED`; `13_cancel_during_stall` → `CANCELLED_MIC_OFF`.
- **Candidate Check (`100` frames):** `15_candidate_100f_1328ms` **PASSED** (`MaxR=66`), but `16_candidate_100f_1503ms` **FAILED with `FAIL_TX_STALL_TIMEOUT`** (proving ring expansion alone without matching `SO_SNDBUF`/stall envelope fails at `1,500 ms`!).

---

## 9. Recommended Minimum Viable Mitigation & 10. Exact Proposed Source Changes

**Recommendation:** **Bounded Incremental Mitigation (Candidate A + bounded Candidate B envelope)** — **NO protocol rewrite, NO compression, NO new FreeRTOS task**:
1. **Increase socket `SO_SNDBUF` on `:8765` via `lwip_setsockopt`** (e.g., `16,384 B` = `+10.6 KB` dynamic lwIP headroom only while connected, holding `~512 ms` in lwIP instead of `180 ms`) so `lwip_send()` drains `EAGAIN` bursts faster.
2. **Bounded ring increase within safe DMA budget:** `+25` frames (`50 → 75` frames = `1,500 ms` ring, **`+16.1 KB` static RAM**, keeping `~48–57 KB` active DMA headroom — well above `32 KB` target), paired with `STT_TX_NO_PROGRESS_TIMEOUT_MS` matched to `1,800 ms` (only if `SO_SNDBUF` + `75` frames are validated together).
3. **Diagnostic-only fix first:** `Serial.setTxBufferSize(512)` + non-blocking `HardwareSerial` drain in `tcp_diag.cpp` so `[TCP DIAG]` / `[I2S DIAG]` / `[TCP DIAG SNAP]` actually emit.

---

## 11. Acceptance Criteria Proposal (Design Envelope: `<= 1.5 s` Transient Stall)

- `0` silent audio drops; `0` incomplete utterances submitted to Whisper; `0` duplicate requests; clean `MIC OFF` cancel; `0` stale replies; `0` UI freeze/WDT; active DMA `>= 40 KB`; explicit `Audio buffer full` / `Audio TX stalled` only if a stall exceeds the `1.5 s` design envelope.

---

## 12–14. Regression, Physical Validation & Rollback Plan

- **Regression:** Run `Testing/test_ui_lifecycle_host.py`, `Testing/test_stt_tx_sm.cpp` (if compiler available), and `host_transport_sim.py` (`75`-frame + `16 KB` `SO_SNDBUF` envelope).
- **Physical Validation:** First test diagnostic-fix `esp32dev_tcp_diag`, then test mitigated build on `G5` (`E1–E7`) + `pktmon` + `live_failure_monitor.py`, then complete Phase H (`Whisper + Ollama`).
- **Rollback:** Flash preserved H7 binary `E096D9F88EDE204F5B5E243C99814F72FE0649E0A9D29EB808D3B717281CA4D7` (`Backups/VA-3.5.6/bin_h7/firmware.bin`).

