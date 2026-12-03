# CYNEXIS — VA-4A.5.1 / VA-4A.5.2 Pre-Upload Corrections & Final Gate

**Date:** 2026-12-02  
**Target Environment:** `esp32dev_tcp_mitigation_heap`  
**VA-4A.5.1 Firmware SHA256:** `2CCDB5EFC6CEA0228D9967FB34BC34AD6F4BFED86404354697A1DB86B56A210B` (`Testing/Diagnostics/VA-4A.5.1/bins/firmware.bin`)  
**Preserved Candidate C Backup SHA256:** `B22A4FE55B32F29D95DDE6415DEEFD0833DF7CC1CE7BF934C124FEA43FB4D28C` (`Testing/Diagnostics/VA-4A.5/candidate_c/bins/firmware.bin`)  
**Preserved Installed Device Firmware SHA256:** `642DD39FDABA1528A324189AFFCD9CBFED764982DD9752C9312C894F218973ED` (unchanged; not uploaded)

---

## 1. VA-4A.5.1 Firmware & Monitor Corrections

| Item | Implementation | Verified Location |
|---|---|---|
| **Capture-independent UART servicing** | `service_tcp_diag_tick()` runs once per `inmp441_test_loop()` (in `!g_i2s_ready`, `!g_capture_active`, and active paths); `[TCP DIAG SNAP_END]` marks dump completion; `tcp_diag_is_tx_busy()` suppresses `[INMP441 DIAG]` during partial-line TX. | [inmp441_test.cpp](file:///D:/Cynexis/Firmware/Display/src/system/inmp441_test.cpp#L964-L1160), [tcp_diag.cpp](file:///D:/Cynexis/Firmware/Display/src/system/tcp_diag.cpp#L291-L345) |
| **Whole-finalization deadline (`5,000 ms`)** | `STT_TX_FINALIZATION_DEADLINE_MS=5000` starts at genuine `SPEECH_END` (`g_stt_fin_start_ms`), never resets on progress/partial writes/new `AUDIO`/`TX_END_PENDING`, clears on `END` completion, `MIC OFF`, or invalidation. | [platformio.ini](file:///D:/Cynexis/Firmware/Display/platformio.ini#L192), [inmp441_test.cpp](file:///D:/Cynexis/Firmware/Display/src/system/inmp441_test.cpp#L679-L690) |
| **Distinct terminal classifications** | `TX_NO_PROGRESS_TIMEOUT`, `TX_PACKET_DEADLINE`, `TX_FINALIZATION_DEADLINE`, `RING_OVERFLOW`, `TX_FATAL_SOCKET_ERROR`. | [stt_tx_sm.h](file:///D:/Cynexis/Firmware/Display/src/system/stt_tx_sm.h#L30-L37), [tcp_diag.cpp](file:///D:/Cynexis/Firmware/Display/src/system/tcp_diag.cpp#L189-L215) |
| **Rollover-safe timestamp validity** | Replaced `> 0` timestamp checks with `tx_active`, `g_conn_active`, `g_prev_loop_valid`; added `fin=` and `vad=` to `[TCP DIAG SNAP %u]`. | [inmp441_test.cpp](file:///D:/Cynexis/Firmware/Display/src/system/inmp441_test.cpp#L502-L525), [tcp_diag.cpp](file:///D:/Cynexis/Firmware/Display/src/system/tcp_diag.cpp#L291-L315) |
| **First-failure monitor** | Latches all 5 failure classes + legacy `"tx stall timeout"`, ignores `"(mic disabled)"`, and exits (`EXIT_CODE=2`) on `[TCP DIAG SNAP_END]` or `2.5 s` bounded fallback (cannot hang on disconnect/reset). | [live_failure_monitor.py](file:///D:/Cynexis/Testing/Diagnostics/VA-3.5.9/live_failure_monitor.py#L44-L165) |

---

## 2. VA-4A.5.2 Audit Findings

1. **Root Cause of `VA-4A.5.1/host_timeout_sim.py` Failure (`1_active_1795ms_pass`):**
   - `1_active_1795ms_pass` simulated `utt_ms=4000` (`50 fps`) with a `1,795 ms` stall (`500..2295 ms`) on a `75`-frame ring (`1,500 ms` nominal capacity + `8` frames in `pkt_buf`).
   - `1,795 ms` of continuous speech generates `90` frames (`57,600 B`), which physically exceeds `75 + 8 = 83` frames, correctly triggering `RING_OVERFLOW` (`audio_gen_b=64,640 B`, `rx=16,000 B`, `disc=48,640 B`).
   - **Correction:** Separated buffer-capacity tests (`1a_active_buf_cap_1500ms_pass` -> `PASS_END_ACK`; `1b_active_buf_exceed_1795ms_ovf` -> `RING_OVERFLOW`) from isolated active-timeout tests (`1c_active_to_1795ms_large_ring` -> `PASS_END_ACK`; `1d_active_to_1800ms_large_ring` -> `TX_NO_PROGRESS_TIMEOUT`).
2. **Minor UART Interleaving Gap Identified & Fixed in VA-4A.5.3 ([main.cpp](file:///D:/Cynexis/Firmware/Display/src/main.cpp#L185-L197)):**
   - `log_system_metrics()` (`[SYS MEM]` / `[SYS PERF]`, printed every `10 s`) is now guarded by `#ifdef CYNEXIS_TCP_DIAG` + `if (!tcp_diag_is_tx_busy())`, deferring without blocking the main loop when a `[TCP DIAG]` line or snapshot dump is draining.
   - Other `Serial` call sites: `[INMP441 DIAG]`/`[NET DIAG]` (`500 ms` periodic block) is already gated by `tcp_diag_is_tx_busy()`; `[TCP DIAG CLOSE]` and `[MIC] TCP connection reset (...)` fire *before* `tcp_diag_dump_snapshots()` starts incremental draining, so critical failure evidence is preserved without mid-line interleaving.

---

## 3. Verification & Build Results

- **VA-4A.5.1 PlatformIO Build (`esp32dev_tcp_mitigation_heap`):** **SUCCESS** in `54.897 s`, `0` errors/warnings; **RAM:** `81,312 B` (`24.8%`), **Flash:** `1,444,725 B` (`45.9%`), **SHA256:** `2CCDB5EFC6CEA0228D9967FB34BC34AD6F4BFED86404354697A1DB86B56A210B` (preserved in `Testing/Diagnostics/VA-4A.5.1/`).
- **VA-4A.5.3 Build (`esp32dev_tcp_mitigation_heap`):** Pending execution of the enclosing `& { ... }` PowerShell verification script (saves artifacts to `Testing/Diagnostics/VA-4A.5.3/`).
- **VA-4A.5.4 Whole-Finalization Simulation Isolation:**
  - **Root cause of `6_multi_pkt_fin_deadline_5000ms` failure:** With `stalls=[]`, `ring_q` was empty at `SPEECH_END` (`t=1200 ms`), and `(1200 % 1200) == 0` allowed `END` (`5 B`) to flush immediately at `t=1200 ms` (`fin_age=0 ms`). Firmware `g_stt_fin_deadline_active` in `inmp441_test.cpp` was audited and confirmed sound.
  - **Fix:** Added deterministic finalization scenarios `6a–6f` (`6a_fin_before_5000ms_pass`, `6b_fin_at_5000ms_pending_fail`, `6c_multi_pkt_fin_deadline_5000ms`, `6d_fin_rollover_zero_pass`, `6e_fin_rollover_zero_deadline`, `6f_mic_off_during_fin`) and fixed `maxR` denominator to display `maxR=90/120` for the isolated `120`-frame fixture.
- **Monitor Replay:** Failure log `EXIT_CODE=2` (`TX_NO_PROGRESS_TIMEOUT` at `line:7656`, `23` suppressed); expected `MIC OFF` `EXIT_CODE=0`.
- **VA-4A.5.5 Final Regression Isolation:**
  - **Python `6b` vs `6b2`:** Preserved `6b_pkt_deadline_precedes_fin` (`pkt_start_ms=500 < fin_start_ms=1000` -> `TX_PACKET_DEADLINE` at `t=5500`) and added `6b2_isolated_fin_deadline_5000ms` (Packet 0 completes at `t=1000`, Packet 1 starts at `t=1005` and drips every `1500 ms` -> at `t=6000`, `fin_age=5000` while `pkt_age=4995 < 5000` and `no_prog=500 < 2800` -> `TX_FINALIZATION_DEADLINE`). Traces enabled for `6b2, 6c, 6d, 6e, 6f`.
  - **C++ Test 9/10/10b ([test_stt_tx_sm.cpp](file:///D:/Cynexis/Testing/test_stt_tx_sm.cpp#L148-L185)):** Separated into Test `9` (expired no-progress `1501 ms` with writable socket -> `TX_STEP_STALLED`, `send_calls == 0`), Test `10` (expired `5001 ms` packet deadline with intermediate positive progress -> `TX_STEP_PKT_DEADLINE`), and Test `10b` (simultaneous-deadline precedence at `5001 ms` without progress -> `TX_STEP_STALLED`).
- **VA-4A.5.6 Final Verification & Compilation:**
  - External native C++ verification (`g++ -std=c++11 -Wall -Wextra -Werror -fsanitize=address,undefined`): **`ALL_21_CPP_STT_TX_SM_TESTS_PASSED=1`**.
  - Supplied `host_timeout_sim_corrected.py` (`18/18 PASS`, `ALL_VA4A55_HOST_SIM_TESTS_PASSED=1`).
  - Guarded PowerShell block replaces `VA-4A.5.1/host_timeout_sim.py` (after backing up previous version), runs all monitor replays & Python suites, compiles `esp32dev_tcp_mitigation_heap` (no upload), and preserves binaries + 11-file source snapshot under `Testing/Diagnostics/VA-4A.5.6/`.
- **Python Simulation ([VA-4A.5.1/host_timeout_sim.py](file:///D:/Cynexis/Testing/Diagnostics/VA-4A.5.1/host_timeout_sim.py)):** Updated with `6a–6f` and timestamped trace for `6c`.

