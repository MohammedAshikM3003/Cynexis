# CYNEXIS — VA-4A.5 Candidate C State-Aware TCP Timeout Implementation

**Date:** 2026-12-02  
**Target Environment:** `esp32dev_tcp_mitigation_heap`  
**Compiled Firmware SHA256:** `B22A4FE55B32F29D95DDE6415DEEFD0833DF7CC1CE7BF934C124FEA43FB4D28C`  
**Preserved Installed Baseline SHA256:** `642DD39FDABA1528A324189AFFCD9CBFED764982DD9752C9312C894F218973ED` (not uploaded or replaced)

---

## 1. Modified Files & Build Configuration

| File | Change Summary |
|---|---|
| [platformio.ini](file:///D:/Cynexis/Firmware/Display/platformio.ini#L177-L193) | Added `-D CYNEXIS_STATE_AWARE_TIMEOUT=1` and `-D STT_TX_POST_SPEECH_TIMEOUT_MS=2800` to `[env:esp32dev_tcp_mitigation_heap]` only (`esp32dev` untouched at `1500 ms`). |
| [stt_tx_sm.h](file:///D:/Cynexis/Firmware/Display/src/system/stt_tx_sm.h#L12-L75) | Added `STT_TX_POST_SPEECH_TIMEOUT_MS` default (`STT_TX_NO_PROGRESS_TIMEOUT_MS`) and `stt_tx_sm_step_with_timeout(...)` keeping `stt_tx_sm_step(...)` backward compatible; confirmed `STT_TX_PACKET_DEADLINE_MS = 5000` (unchanged). |
| [stt_tx_sm.cpp](file:///D:/Cynexis/Firmware/Display/src/system/stt_tx_sm.cpp#L56-L157) | Parameterized `no_progress_timeout_ms` in `stt_tx_sm_step_with_timeout(...)`; `last_progress_ms` resets **only** on `n > 0`; `packet_start_ms` never resets on partial writes or state transitions. |
| [inmp441_test.cpp](file:///D:/Cynexis/Firmware/Display/src/system/inmp441_test.cpp#L485-L536) | Added `stt_effective_no_progress_timeout_ms()` (explicitly checks `!inmp441_vad_is_speech() && (g_stt_pending_end || g_tx_sm.state == TX_END_PENDING || g_stt_utt_active)` — never `g_user_mic_enabled`); captured terminal snapshot in `invalidate_stt_connection()` **before** `stop()` and `stt_tx_sm_reset()`; sampled `diag_now = millis()` **after** `stt_drain_and_stream()` to fix `noprog=4294967294`. |
| [tcp_diag.h](file:///D:/Cynexis/Firmware/Display/src/system/tcp_diag.h#L10-L60) & [tcp_diag.cpp](file:///D:/Cynexis/Firmware/Display/src/system/tcp_diag.cpp#L12-L456) | Added `no_prog_ms`, `timeout_ms`, `pkt_age_ms`, `pkt_type`, and `cap_active` to `tcp_diag_on_close()`, `tcp_diag_on_tick()`, and `TcpDiagSnapshot` (`TCP_DIAG_LINE_MAX=256`). |
| [live_failure_monitor.py](file:///D:/Cynexis/Testing/Diagnostics/VA-3.5.9/live_failure_monitor.py) | Persistent first-failure latch drains `2.5 s` for terminal snapshots and exits with code `2` by default (`--keep-running` optional). |
| [test_stt_tx_sm.cpp](file:///D:/Cynexis/Testing/test_stt_tx_sm.cpp#L236-L288) | Added C++ tests `17–19` (`1800 ms` active, `2800 ms` post-speech/`END` boundary `2799 vs 2800`, `uint32_t` rollover). |
| [host_timeout_sim.py](file:///D:/Cynexis/Testing/Diagnostics/VA-4A.5/host_timeout_sim.py) | Added `assert`-verified `1000–5000 ms` stall sweep and 18-scenario matrix (`17a_boundary_2795ms_pass` vs `17b_boundary_2800ms_fail`). |

---

## 2. Explicit Design & Diagnostic Verifications

- **Absolute Packet Deadline:** Confirmed `STT_TX_PACKET_DEADLINE_MS = 5000` in [stt_tx_sm.h](file:///D:/Cynexis/Firmware/Display/src/system/stt_tx_sm.h#L18) for both previous (`642DD39F...`) and new (`B22A4FE5...`) builds (no `platformio.ini` override). Only the old VA-3.5.11 Python script had used `3000 ms`.
- **State-Transition Timer Safety:** `stt_effective_no_progress_timeout_ms()` only selects the threshold (`1800 ms` vs `2800 ms`). `last_progress_ms` is updated solely inside `if (n > 0)` in `stt_tx_sm_step_with_timeout()`.
- **Terminal Snapshot Ordering:** `invalidate_stt_connection()` computes `pend_b`, `no_prog`, `pkt_age`, `to_ms`, `pkt_type`, and `g_capture_active` and calls `tcp_diag_on_close(...)` **before** `g_stt_client.stop()` and `stt_tx_sm_reset(&g_tx_sm)`.
- **Independent Native C++ Testing Files:** [stt_tx_sm.h](file:///D:/Cynexis/Firmware/Display/src/system/stt_tx_sm.h), [stt_tx_sm.cpp](file:///D:/Cynexis/Firmware/Display/src/system/stt_tx_sm.cpp), and [test_stt_tx_sm.cpp](file:///D:/Cynexis/Testing/test_stt_tx_sm.cpp) (also copied to `Testing/Diagnostics/VA-4A.5/candidate_c/src/`).

---

## 3. Compilation & Host Test Results

- **PlatformIO Build (`esp32dev_tcp_mitigation_heap`):** **SUCCESS** in **`56.635 s`**, `0` errors/warnings.
  - **Static RAM:** **`81,168 B`** (`24.8%`, `+224 B` vs VA-4A.3's `80,944 B` for expanded `TcpDiagSnapshot` + `g_tx_line[256]`)
  - **Flash:** **`1,443,977 B`** (`45.9%`, `+376 B` vs VA-4A.3's `1,443,601 B`)
  - **Runtime Audio Ring Allocation:** Unchanged (`75` frames / `48,300 B` boot-time heap allocation)
  - **Firmware SHA256:** `B22A4FE55B32F29D95DDE6415DEEFD0833DF7CC1CE7BF934C124FEA43FB4D28C`
- **Monitor Replay (`live_failure_monitor.py --replay`):** `EXIT_CODE=2`, latched `TX_STALL_TIMEOUT` at `line:7657`, suppressed `23` post-failure utterances.
- **Python Fault-Injection Matrix (`host_timeout_sim.py`):** Candidate C recovered `100%` of PCM (`0 B` discarded, `END=1`) for `1000, 1503, 1800, 1822, 2000, 2500 ms` post-speech stalls and `2795 ms` (`< 2800 ms`), boundedly failed at `2800, 3000, 5000 ms`, preserved `CANCELLED_MIC_OFF`, `FAIL_RING_OVERFLOW`, `FAIL_PKT_DEADLINE`, and `uint32_t` rollover, with explicit `assert` verification across all scenarios.
- **Native C++ Tests (`test_stt_tx_sm.cpp`):** **NOT RUN** (no `g++`, `clang++`, or `cl` compiler available on host).

---

## 4. VA-4A.6 Physical Validation Plan (Do Not Execute Until Approved)

1. **Upload & First Boot:** Flash `esp32dev_tcp_mitigation_heap` (`B22A4FE5...`) to `COM5`, capture `115200` boot log (`75` frames / `48,300 B` single allocation).
2. **5-Screen Memory Audit:** Measure `heap`, `min_heap`, `dma >= 32,768 B`, `largest_dma >= 16,384 B`, `stack_hwm` across Home, Apps, Arm, Rover, Assistant (`MOCK` robot actions).
3. **Corrected Diagnostic Verification:** Confirm `noprog` has zero `4294967294` underflows and terminal snapshots include `ptype`, `to`, `age`, `noprog`, `cap`, `ring`, `pend`, `gen`, `req`.
4. **Transport & Long-Stall Recovery (`stt_tcp_drain_test.py` + `live_failure_monitor.py` + `pktmon`):**
   - Verify natural `1,800–2,500 ms` post-speech stall recovery (`0` ring overflow, `100%` PCM integrity).
   - Verify immediate `MIC OFF` cancellation during post-speech finalization.
5. **Real AI Validation (`stt_onnx_receiver.py --assistant --no-tts`):**
   - Whisper `tiny.en` + Ollama `llama3.2:3b` live Q&A on TFT.
   - `30` consecutive voice requests + `15-minute` interaction soak + 5-screen UI regression.

