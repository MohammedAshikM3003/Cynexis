# CYNEXIS — VA-3.5.12 Staged Audio Transport Mitigation Implementation Report

**Date:** 2026-12-01  
**Installed Firmware on COM5 (Unchanged):** `esp32dev_tcp_diag` v2 (`SHA256: 8A0D08D398619ACEB5BD4174861DAE5092A84D7CAE6104D1C8DFA93D86AD7FE9`)  
**Original H7 Production:** `esp32dev` (`SHA256: E096D9F88EDE204F5B5E243C99814F72FE0649E0A9D29EB808D3B717281CA4D7`)

---

## 1. Diagnostic Logging Correction (`M1` — Compiled & Verified)

- **Root Cause Fixed:** `HardwareSerial::setTxBufferSize(512)` must be called **before** `Serial.begin(115200)` (`HardwareSerial.cpp:540-545`), otherwise `_txBufferSize=0` and `availableForWrite()` caps at `128 B`.
- **Changes (`#ifdef CYNEXIS_TCP_DIAG` only):**
  - `Firmware/Display/src/main.cpp`: Added `Serial.setTxBufferSize(512);` before `Serial.begin(115200);`.
  - `Firmware/Display/src/system/tcp_diag.cpp`: Added non-blocking `pump_tx_line()` with static `char g_tx_line[224]`, partial-line `Serial.write()`, snapshot lock (`if (g_dump_active) return;` in `tcp_diag_record_snapshot`), and priority draining of terminal failure snapshots before periodic `[TCP DIAG]`/`[I2S DIAG]` lines.
  - Runtime heap cost of `Serial.setTxBufferSize(512)`: `512 B` allocated once in `uartBegin()`.

---

## 2. Live Failure-Monitor Improvements

- Updated `Testing/Diagnostics/VA-3.5.9/live_failure_monitor.py`:
  - Audible first-failure alert (`winsound.Beep(1200, 350)` + `\a`), persistent failure latch (`suppressed_post_failure` counter prevents post-failure utterances from being counted), reconnect-tolerant `SerialException` handling (`dtr=False, rts=False`, never resets ESP32), and explicit `serial_interrupted` tracking.
- **Replay Test Results (`4/4` preserved logs):**
  - `va357_phase_f_drain_serial.log`: Detected `RING_BUFFER_OVERFLOW` at `line:0271` (`2` utts before failure, `2` suppressed).
  - `va358_phase_b_drain_serial.log`: Detected `RING_BUFFER_OVERFLOW` at `line:0054` (`1` utt before failure, `25` suppressed).
  - `phase_c_drain_serial.log`: `NO unexpected failure detected (60713 lines, utts=31)`.
  - `g5_drain_serial.log`: Detected `RING_BUFFER_OVERFLOW` at `line:5708` (`26` utts before failure, `2` suppressed).

---

## 3. Actual `SO_SNDBUF` Support Findings (`M2` / `M4`)

- **Inspected SDK (`lwip/sockets.h:211`, `lwipopts.h:1169`):**
  - `#define SO_SNDBUF 0x1001 /* Unimplemented: send buffer size */`
  - `#define TCP_SND_BUF CONFIG_LWIP_TCP_SND_BUF_DEFAULT` (`5,760 B`, compile-time fixed in precompiled `liblwip.a`).
  - Live G5 serial log confirmed `lwip_getsockopt(..., SO_SNDBUF, ...)` returned `-1`.
- **Conclusion:** **Outcome B (unsupported in installed ESP32 lwIP without framework rebuild)**. Per protocol, **M4 (`esp32dev_tcp_mitigation_sndbuf`) is `NOT APPLICABLE`** and omitted.

---

## 4. Experimental Configuration Matrix & 5. Exact Implementation Changes

- `Firmware/Display/src/system/inmp441_test.h`: `#ifndef INMP441_CAPTURE_RING_FRAMES` (default `50` preserved).
- `Firmware/Display/src/system/stt_tx_sm.h`: `#ifndef STT_TX_NO_PROGRESS_TIMEOUT_MS` (default `1500` preserved).
- `Firmware/Display/platformio.ini`: Added `[env:esp32dev_tcp_mitigation]` inheriting `esp32dev_tcp_diag` with `-D INMP441_CAPTURE_RING_FRAMES=75` and `-D STT_TX_NO_PROGRESS_TIMEOUT_MS=1800`.
- Production `[env:esp32dev]` remains **100% unchanged** (`50` frames, `1500 ms`).

---

## 6. Audio Integrity Verification & 7. Host Fault-Injection Results (`M5`)

Executed `Testing/Diagnostics/VA-3.5.12/fault_injection_matrix.py` (Python simulation, `20` scenarios × `BaseA` vs `CandC`):
- **Baseline A (`50` frames, `1500 ms`):** Passed `01_normal`, `02..04` (`<=1,000 ms`), `11_intermittent`, `13_partial`, `14_slow_catchup_1.5x`, `19_ring_wraparound`, `20_millis_wraparound`; failed `05_stall_1093ms` through `10_stall_3000ms` and `12_init_occ_20_1093ms` (`FAIL_RING_OVERFLOW`, `DiscB=32,640 B`).
- **Candidate C (`75` frames, `1800 ms`):** Passed **`05_stall_1093ms` (`MaxR=55`)**, **`06_stall_1328ms` (`MaxR=66`)**, **`07_stall_1503ms` (`MaxR=75`)**, and **`12_init_occ_20_1093ms` (`MaxR=55`)**; failed cleanly on `08_stall_1800ms`, `09_stall_2000ms`, `10_stall_3000ms` (`FAIL_RING_OVERFLOW`, `DiscB=48,640 B`).
- **UI Regression:** `Testing/test_ui_lifecycle_host.py`: `4/4` passed (`0.001 s`). Native C++ `Testing/test_stt_tx_sm.cpp`: **NOT RUN** (no host C++ compiler).

---

## 8. Memory Budget Analysis & 9. Compilation Results (Gate Triggered)

1. **Corrected Diagnostic Baseline (`esp32dev_tcp_diag`, M1):**
   - **Status:** `SUCCESS` (`25.34 s`, `0` errors, `0` warnings)
   - **RAM:** `113,136 B / 327,680 B` (`34.5%`, `+224 B` static vs V2 `112,912 B`)
   - **Flash:** `1,443,141 B / 3,145,728 B` (`45.9%`)
   - **SHA256:** `8373FA57F83BBEB40586CA5F9CE4C3F4488D9B0635EE9E0CB76396FEA8586E78` (`Testing/Diagnostics/VA-3.5.12/bins/m1_tcp_diag_firmware.bin`)
2. **Experimental Mitigation (`esp32dev_tcp_mitigation`, `75` frames, `1800 ms`):**
   - **Status:** **FAILED AT LINK STAGE (`93.95 s`, `ld.exe` Exit 1)**
   - **Exact Linker Error:** `region 'dram0_0_seg' overflowed by 4664 bytes` (`section '.dram0.bss' will not fit in region 'dram0_0_seg'`).
   - **Root Cause:** ESP32 static `.dram0.bss` + `.dram0.data` segment (`dram0_0_seg`, `~124,572 B` available before dynamic heap) had only `~11,436 B` of remaining static headroom in `esp32dev_tcp_diag` (`113,136 B`). Adding `25` static ring frames (`25 × 644 B = +16,100 B`) pushed static DRAM to `~129,236 B`, overflowing `dram0_0_seg` by **`4,664 bytes`**.
3. **Gate Action (Section 11):** Stopped per protocol without removing UI functionality or forcing a workaround.

---

## 10. Firmware Hashes (All Preserved)

- **Original H7 (`esp32dev`):** `E096D9F88EDE204F5B5E243C99814F72FE0649E0A9D29EB808D3B717281CA4D7`
- **Installed Diagnostic V2:** `8A0D08D398619ACEB5BD4174861DAE5092A84D7CAE6104D1C8DFA93D86AD7FE9`
- **M1 Corrected Diagnostic:** `8373FA57F83BBEB40586CA5F9CE4C3F4488D9B0635EE9E0CB76396FEA8586E78`

---

## 11. Recommended Experimental Configuration (Next Step)

Because `75` static frames overflow `dram0_0_seg` by `4,664 B`:
1. **Option 1 (Smallest Static Ring):** `INMP441_CAPTURE_RING_FRAMES = 64` (`1,280 ms` ring, `+9,016 B` static BSS → fits `dram0_0_seg` with `~2,420 B` static margin; `STT_TX_NO_PROGRESS_TIMEOUT_MS = 1600`) — **or** `60` frames (`1,200 ms`, `+6,440 B` static BSS, `~5,000 B` static margin).
2. **Option 2 (Heap-Allocated `75`-Frame Ring at `inmp441_test_setup()`):** Keeps `.dram0.bss` unchanged (`113,136 B`) and allocates `48,300 B` once at boot from the `~139 KB` pre-boot heap (or `~64 KB` active DMA headroom — note this reduces active Assistant DMA from `~65–73 KB` to `~48–57 KB`, still above `32 KB`, and avoids `dram0_0_seg` static overflow).

---

## 12–14. Physical Validation Plan, Rollback & Limitations

- **Physical Validation Plan:** Once a smaller static (`60–64` frames) or boot-allocated `75`-frame build is approved and compiled, run M1/mitigation comparison on `G5` (`E1–E7`) + `pktmon` + `live_failure_monitor.py`.
- **Rollback:** Flash preserved H7 (`E096D9F8...`) in `Testing/Diagnostics/VA-3.5.12/bins/h7_firmware.bin`.
- **Limitations:** `SO_SNDBUF` is unimplemented in ESP32 lwIP; `1,800 ms` timeout does not guarantee `1,800 ms` storage; arbitrary `>= 1.5–2 s` stalls remain unrecoverable without PSRAM or a resumable protocol.

