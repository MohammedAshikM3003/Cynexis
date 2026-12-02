# CYNEXIS — VA-4A.4 State-Aware TCP Timeout Investigation

**Date:** 2026-12-02  
**Installed Firmware:** `esp32dev_tcp_mitigation_heap` (`SHA256: 642DD39FDABA1528A324189AFFCD9CBFED764982DD9752C9312C894F218973ED`)  
**Device:** `COM5`, `ESP32-D0WD-V3`, MAC `28:05:a5:e2:85:b8`, `192.168.137.94` (`WhiteShadow` `192.168.137.1`)  
**Mode:** Read-only firmware investigation + Python host fault-injection simulation (no firmware edits, compilation, or upload).

---

## 1. Executive Summary

During **VA-4A.3 Checkpoint E**, `esp32dev_tcp_mitigation_heap` (`75`-frame boot-heap ring, `1,800 ms` no-progress timeout) **eliminated ring-buffer overflow** (`cum_ovf=0`, `ring_hwm=17/75`), but `gen=1 req=13` failed on `TX_STALL_TIMEOUT` after **`1,822 ms`** of no `lwip_send()` progress.

Key findings from serial, receiver, `pktmon`, firmware, and lwIP inspection:
1. **Speech had already ended (`SPEECH_END`) ~266–500 ms into the stall:** `req=13` lasted `834 ms` (`44` frames = `28,160 B`). `25` frames (`16,000 B`) were already received by the drain server, `2` frames (`1,280 B`) were partially sent in `g_tx_sm.pkt_buf` (`615 B` sent including `5 B` header, `pending_b=670 B`), and **`17` frames (`10,880 B`)** sat in the ring while `VAD` was `IDLE` for the remaining ~`1,300 ms`.
2. **Root cause of the `1,822 ms` EAGAIN stall:** Two segments (`seq=3890303895..3890305180` (`1,285 B`) and `3890307110..3890309040` (`1,930 B`)) were missing from `pktmon`, leaving `3890309655 - 3890303895 = 5,760 B` unacknowledged — **100% of `CONFIG_LWIP_TCP_SND_BUF_DEFAULT=5760`**. With `CONFIG_LWIP_TCP_RTO_TIME=3000`, `STT_TX_NO_PROGRESS_TIMEOUT_MS=1800` fired *before* lwIP's RTO retransmitted `3890303895` (`+27.431 s`, `530.5 ms` *after* `FIN`).
3. **Timestamp underflow (`noprog=4294967294`):** Diagnostic-only defect caused by `inmp441_test_loop()` sampling `now = millis()` *before* `stt_tx_sm_step()` updates `last_progress_ms = t1 = millis()` (`~2 ms` later). It causes false `NO_PROGRESS_200MS` snapshots in `tcp_diag.cpp`, **not** transport control errors. Separately, `tcp_diag_on_close()` hardcodes `no_prog_ms = 0`, masking the `1,822 ms` duration in `SNAP 4`.
4. **Smallest justified corrective action (awaiting approval):** Adopt **Candidate C (State-Aware Timeout)** — keep `1,800 ms` during active speech capture (`VAD` `SPEECH`/`HANGOVER`) and allow `2,800 ms` only after speech capture has ended (`!inmp441_vad_is_speech()` with `g_stt_pending_end` or `TX_END_PENDING`), bounded by `STT_TX_PACKET_DEADLINE_MS = 5000`, while fixing the diagnostic `now`/terminal `no_prog_ms` reporting.

---

## 2. Checkpoint E Preservation & Live Monitor Audit

- **Preserved artifacts (`D:\Cynexis\Testing\Diagnostics\VA-4A.3\`):**
  - `checkpoint_e_drain_serial.log` (`11,809` lines)
  - `checkpoint_e_drain_receiver.log`
  - `checkpoint_e_pktmon.etl` & `checkpoint_e_pktmon.pcapng` (`55,992` raw EPBs, `4,666` deduplicated TCP packets)
  - `bins/` + `sha256_manifest.txt` (`642DD39FDABA1528A324189AFFCD9CBFED764982DD9752C9312C894F218973ED`)
- **Classification:** Checkpoint E is marked **FAILED** on `gen=1 req=13` (`TX_STALL_TIMEOUT`). The subsequent **`23` clean `END`s** on `gen=2` (`ESP:55787`, `2,218,725 B`) are recorded separately as **post-failure recovery evidence**.
- **Why `live_failure_monitor.py` did not stop the session at `req=13`:**
  - Replay (`--replay checkpoint_e_drain_serial.log`) confirms `FailureDetector` **did** latch `TX_STALL_TIMEOUT` at `line:7657` (`Counted utts before failure: 13`, `Post-failure utterances suppressed by latch: 23`).
  - However, `run_live()` in [live_failure_monitor.py](file:///D:/Cynexis/Testing/Diagnostics/VA-3.5.9/live_failure_monitor.py#L145-L165) only sets `alerted = True`, calls `alert_beep()`, prints `[ALERT]`, and continues its `while True:` loop indefinitely without exiting or stopping the receiver.

---

## 3. Request 13 State & Byte-Level Reconstruction

From [checkpoint_e_drain_serial.log](file:///D:/Cynexis/Testing/Diagnostics/VA-4A.3/checkpoint_e_drain_serial.log) (lines `7577–7668`) and `checkpoint_e_drain_receiver.log`:

| Quantity | Value | Source / Accounting |
|---|---:|---|
| `req=12` end `g_stt_tx_frames` | `6,629` frames | Line `7578`: `[INMP441 STT] "OK" (tx=6629 drop=0)` |
| `req=13` `SPEECH_START` | Line `7584` | `rms=31787.8`, `noise=8833.2`, `enter=26499.7` |
| Pre-stall frames accepted (`req=13`) | `25` frames (`16,000 B`) | `tx=6654 - 6629 = 25` (`discarded_utt=16000B` on receiver) |
| Pending packet in `g_tx_sm.pkt_buf` | `2` frames (`1,285 B` total) | `5 B` hdr + `1,280 B` PCM; `615 B` sent (`rx_rem=615B`), **`pending_b=670 B`** |
| Receiver total bytes (`gen=1`) | `4,280,010 B` | Exact match to `[TCP DIAG CLOSE] bytes=4280010` |
| `SPEECH_END` (`req=13`) | `duration_ms=834` (Line `7622`) | `captured=44` frames (`28,160 B` PCM), `queued=17/75`, `tx=6654` |
| Byte conservation check | `25 + 2 + 17 = 44` frames | `16,000 + 1,280 + 10,880 = 28,160 B` (`0` dropped, `0` overflow) |
| `VAD` state during remaining ~`1,300 ms` | `IDLE` (Lines `7631–7654`) | `captured` stayed `44`, `queued` stayed `17/75` |
| `STT_PKT_END` status | **Not queued** | `g_stt_pending_end=true`, but `TX_AUDIO_PENDING` & `avail=17 > 0` |
| `cap=0` in `SNAP 4` | `cap_active=false` | `tcp_diag_on_close()` ([tcp_diag.cpp](file:///D:/Cynexis/Firmware/Display/src/system/tcp_diag.cpp#L196)) passes `false` |
| I2S continuity during stall | Uninterrupted | `reads=30–32`, `err=0`, `samples=7665–8176` / `500 ms`, `rx_ovf=0`, `dma_fail=0` |

**Conclusion:** The ring did **not** absorb `1,822 ms` of continuous audio. Speech ended after `834 ms` (`44` frames); `17` tail frames (`340 ms`) remained safely in the `75`-frame ring (`58` free) for the rest of the stall until `TX_STALL_TIMEOUT` fired (`ok_ts=886619` -> `ts=888441`, `1,822 ms`).

---

## 4. Timestamp Underflow & Terminal `noprog=0` Audit

1. **Cause of `noprog=4294967294` (`uint32_t(-2)`):**
   - [inmp441_test.cpp](file:///D:/Cynexis/Firmware/Display/src/system/inmp441_test.cpp#L911) captures `uint32_t now = millis();` at the top of `inmp441_test_loop()`.
   - Later in the same loop, `stt_drain_and_stream(now)` -> `stt_tx_sm_step()` ([stt_tx_sm.cpp](file:///D:/Cynexis/Firmware/Display/src/system/stt_tx_sm.cpp#L89-L99)) samples `t1 = millis()` *after* `lwip_send()` and sets `sm->last_progress_ms = t1;` (`~2 ms` later than `now`).
   - Line `1074` computes `(uint32_t)(now - g_tx_sm.last_progress_ms)`, underflowing to `0xFFFFFFFE` (`4294967294`).
   - In [tcp_diag.cpp](file:///D:/Cynexis/Firmware/Display/src/system/tcp_diag.cpp#L313), `no_prog_ms >= 200` evaluates `true`, firing **false** `NO_PROGRESS_200MS` snapshots (`SNAP 1..3`) immediately after successful sends (`ts == ok_ts`).
2. **Control-path impact:** **None.** `stt_tx_sm_step()` samples fresh `t0 = millis()` and `t1 = millis()` internally (`t1 >= t0 >= last_progress_ms`), so transport deadline enforcement is unaffected.
3. **Terminal `SNAP 4` `noprog=0`:** [tcp_diag.cpp](file:///D:/Cynexis/Firmware/Display/src/system/tcp_diag.cpp#L196) hardcodes `no_prog_ms = 0` in `tcp_diag_on_close()`, hiding the true `1,822 ms` elapsed no-progress duration.
4. **Recommended strategy:** Sample `uint32_t diag_now = millis();` *after* `stt_drain_and_stream(now)` (or guard `(now >= last_progress_ms) ? (now - last_progress_ms) : 0` for diagnostics), and pass actual `(millis() - g_last_ok_send_ms)` into `tcp_diag_on_close()`.

---

## 5. Installed lwIP Config & Packet Timeline Correlation

From `tools/sdk/esp32/sdkconfig` & `lwipopts.h`:
- `CONFIG_LWIP_TCP_RTO_TIME=3000` (`3,000 ms`), `CONFIG_LWIP_TCP_TMR_INTERVAL=250` (`250 ms` timer tick)
- `CONFIG_LWIP_TCP_HIGH_SPEED_RETRANSMISSION=y`, `CONFIG_LWIP_TCP_MAXRTX=12`, `CONFIG_LWIP_TCP_SYNMAXRTX=6`
- `CONFIG_LWIP_TCP_MSS=1436`, `CONFIG_LWIP_TCP_SND_BUF_DEFAULT=5760`, `CONFIG_LWIP_TCP_WND_DEFAULT=5760`
- `STT_TX_PACKET_DEADLINE_MS=5000` ([stt_tx_sm.h](file:///D:/Cynexis/Firmware/Display/src/system/stt_tx_sm.h#L15))

**Packet timeline (`ESP:55785` in [checkpoint_e_pktmon.pcapng](file:///D:/Cynexis/Testing/Diagnostics/VA-4A.3/checkpoint_e_pktmon.pcapng)):**
- `+24.412 s`: PC ACKs `3890303895` (`win=64250`, `zero_win=0`).
- Observed TCP sequence gaps (unobserved in PC `pktmon`; RF vs AP drop cannot be separated by PC capture alone): `3890303895..3890305180` (`1,285 B`) and `3890307110..3890309040` (`1,930 B`).
- `+24.882 s` – `+24.980 s`: Out-of-order segments `3890305180`, `3890305825`, `3890309040` arrive; PC sends **3 DupACKs** (`ack=3890303895`). Unacked bytes in flight = `3890309655 - 3890303895 = 5,760 B` (**exact `TCP_SND_BUF` saturation**).
- `+24.980 s` -> `+26.900 s` (`1,920.4 ms` silence): Firmware hits `1,800 ms` `TX_STALL_TIMEOUT` (`886,619 -> 888,441 ms`) and calls `stop()`, emitting `ESP->PC ACK.FIN` (`seq=3890309655`).
- `+27.431 s` – `+27.445 s` (`530.5 ms` *after* `FIN`): lwIP retransmits `3890303895` (`1,285 B`), `3890307110` (`645 B`), and `3890307755` (`1,285 B`); PC ACKs all outstanding data + `FIN` cleanly.

---

## 6. Timeout Candidate Evaluation & Host Simulation

- **Candidate A (Existing `75`-frame + `1,800 ms` fixed):** Fails on post-speech-end stalls `>= 1,800 ms` (like `req=13`'s `1,822 ms` and lwIP's `~2,550 ms` RTO recovery).
- **Candidate B (`1,800 ms` active / `2,800 ms` post-`SPEECH_END`):** Recovers `1,800–2,500 ms` post-speech-end stalls; misses stalls that occur specifically on `TX_END_PENDING` if `END` is treated separately.
- **Candidate C (State-Aware: `1,800 ms` active capture / `2,800 ms` post-speech-end or `TX_END_PENDING`, bounded by `STT_TX_PACKET_DEADLINE_MS=5000`):** Preserves `1,800 ms` bound during active speech (where `75` frames = `1,500 ms` capacity), recovers `1,800–2,500 ms` stalls during post-speech drain and `END` transmission, preserves immediate `MIC OFF` cancellation and `cum_ovf` abort, and bounds worst-case stall wait to `2,800 ms` (`<= 5,000 ms` packet deadline).

### Python Host Fault-Injection Simulation ([host_timeout_sim.py](file:///D:/Cynexis/Testing/Diagnostics/VA-4A.4/host_timeout_sim.py))
*Note: Python transport simulation (distinct from native C++ `stt_tx_sm` unit tests).*

| Scenario | Candidate A (`1800 ms`) | Candidate B (`2800 ms` post-speech) | Candidate C (`2800 ms` state-aware) |
|---|---|---|---|
| `speech_ends_during` `1000`, `1503 ms` | `PASS_END_ACK` (`26,880 B`) | `PASS_END_ACK` (`26,880 B`) | `PASS_END_ACK` (`26,880 B`) |
| `speech_ends_during` `1800`, `1822`, `2000`, `2500 ms` | `FAIL_TX_STALL_TIMEOUT` (`10,880 B` disc) | `PASS_END_ACK` (`26,880 B`, `0` disc) | `PASS_END_ACK` (`26,880 B`, `0` disc) |
| `speech_ends_during` `3000 ms` | `FAIL_TX_STALL_TIMEOUT` | `FAIL_TX_STALL_TIMEOUT` (`10,880 B` disc) | `FAIL_TX_STALL_TIMEOUT` (`10,880 B` disc) |
| `cont_speech_1503ms` / `1822ms` | `PASS` / `FAIL_RING_OVERFLOW` | `PASS` / `FAIL_RING_OVERFLOW` | `PASS` / `FAIL_RING_OVERFLOW` |
| `pending_final_audio_2500ms` | `FAIL_TX_STALL_TIMEOUT` | `PASS_END_ACK` | `PASS_END_ACK` (`32,000 B`, `0` disc) |
| `pending_end_pkt_2000ms` | `FAIL_TX_STALL_TIMEOUT` | `PASS_END_ACK` | `PASS_END_ACK` (`32,000 B`, `0` disc) |
| `repeated_stalls_3x` / `partial_tcp_progress_5s` | `PASS_END_ACK` | `PASS_END_ACK` | `PASS_END_ACK` |
| `mic_off_during_finalization` | `CANCELLED_MIC_OFF` | `CANCELLED_MIC_OFF` | `CANCELLED_MIC_OFF` |
| `abs_pkt_deadline_expiry` / `millis_wraparound_32bit` | `FAIL_TX_STALL_TIMEOUT` / `FAIL` | `FAIL_TX_STALL_TIMEOUT` / `PASS` | `FAIL_TX_STALL_TIMEOUT` / `PASS_END_ACK` |

---

## 7. Recommendation (Awaiting Approval Before Firmware Edits)

Implement **Candidate C** in `esp32dev_tcp_mitigation_heap` only:
1. Pass `bool post_speech_drain = (!inmp441_vad_is_speech() && (g_stt_pending_end || g_tx_sm.state == TX_END_PENDING || g_stt_utt_active))` (or explicit timeout parameter `timeout_ms = post_speech_drain ? 2800 : 1800`) into `stt_tx_sm_step()`, keeping `STT_TX_PACKET_DEADLINE_MS = 5000`.
2. Fix the diagnostic-only `now` sampling order in `inmp441_test_loop()` and pass actual `no_prog_ms` into `tcp_diag_on_close()`.

