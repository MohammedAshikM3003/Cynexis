# CYNEXIS — VA-3.5.10 Instrumented TCP Physical Validation Report

**Date:** 2026-12-01  
**Baseline Production Firmware (Rollback):** `esp32dev` H7 (`SHA256: E096D9F88EDE204F5B5E243C99814F72FE0649E0A9D29EB808D3B717281CA4D7`)  
**Pre-Fix Diagnostic Firmware (Preserved):** `571F8E4B6C454E473FFEFA0C5DA2C5ADC9C519AFBEA8A42AA36932F7AA713BB9`  
**Corrected Diagnostic Firmware (Uploaded to COM5):** `esp32dev_tcp_diag` (`SHA256: 8A0D08D398619ACEB5BD4174861DAE5092A84D7CAE6104D1C8DFA93D86AD7FE9`)  
**Target Device:** Display ESP32 (`COM5`, MAC `28:05:a5:e2:85:b8`, `ESP32-D0WD-V3 rev v3.1`)

---

## 1. Diagnostic Safety Audit (`Phase A` + `VA-3.5.10.1`)

- **A1 (`SO_ERROR` side effects) — FIXED & VERIFIED:** Removed `SO_ERROR` queries from active-socket snapshots (`-1` sentinel); `query_so_error_terminal()` runs only in `tcp_diag_on_close()` when `fd == g_sock_fd && g_conn_gen > 0`, preserving `errno`.
- **A2 (Serial logging safety) — VERIFIED (with HardwareSerial FIFO note):** `tcp_diag_dump_snapshots()` schedules incremental draining (`availableForWrite() >= 170`). Note: on Arduino-ESP32 without `Serial.setTxBufferSize()`, `HardwareSerial::availableForWrite()` caps at the `128 B` UART HW FIFO, so `[TCP DIAG]`, `[I2S DIAG]`, and `[TCP DIAG SNAP]` lines were skipped cleanly without blocking.
- **A3 (Callback synchronization) — VERIFIED:** `on_wifi_diag_event` uses `portMUX_TYPE g_wifi_diag_mux` (`taskENTER_CRITICAL` / `taskEXIT_CRITICAL`).
- **A4–A7 — VERIFIED:** `CYNEXIS_I2S_OVF_DIAG=0` (I2S RX overflow detection disabled; capture continuity **UNVERIFIED**). `live_failure_monitor.py` acted as sole `COM5` owner and alerted immediately on `RING_BUFFER_OVERFLOW` at `20:04:57`.

---

## 2. Firmware Hash Verification & Preserved Checkpoints

- **Original H7 (`esp32dev`):** `E096D9F88EDE204F5B5E243C99814F72FE0649E0A9D29EB808D3B717281CA4D7` (`Testing/Diagnostics/VA-3.5.10/bins/h7_firmware.bin`)
- **Pre-Fix `esp32dev_tcp_diag`:** `571F8E4B6C454E473FFEFA0C5DA2C5ADC9C519AFBEA8A42AA36932F7AA713BB9` (`Testing/Diagnostics/VA-3.5.10/bins/tcp_diag_firmware.bin`)
- **Corrected `esp32dev_tcp_diag` (v2):** `8A0D08D398619ACEB5BD4174861DAE5092A84D7CAE6104D1C8DFA93D86AD7FE9` (`Testing/Diagnostics/VA-3.5.10/checkpoint_v2/tcp_diag_v2_firmware.bin`)
- **Regression Tests:** `Testing/test_ui_lifecycle_host.py`: `4/4` passed (`0.001 s`). Native C++ `Testing/test_stt_tx_sm.cpp`: **NOT RUN** (no host C++ compiler).

---

## 3. Upload Results (`Checkpoint 2`)

- **Build (`platformio run -e esp32dev_tcp_diag`):** `24.67 s`, `0` errors/warnings, RAM `112,912 B` (`34.5%`, `+1,296 B` static vs H7), Flash `1,442,665 B` (`45.9%`, `+5,088 B` vs H7).
- **Upload (`COM5`):** Uploaded cleanly in `53.17 s` (`MAC: 28:05:a5:e2:85:b8`, `Hash of data verified.`).

---

## 4. First Boot Results (`Checkpoint 2`)

Captured `3,729` bytes in `Testing/Diagnostics/VA-3.5.10/checkpoint_v2/first_boot.log`:
- I2S initialized (`16000 Hz, 32-bit, RIGHT_LEFT, DMA=8x512`, `ESP_OK`); `[TCP DIAG] Initialized (snap_cap=16 static_snap_bytes=1152)`.
- `6.0 s` boot animation → `[BOOT MEM] POST_CLEANUP dma=89,132 largest_dma=81,908`.
- `WhiteShadow` connected (`192.168.137.157`), NTP synced (`19:54:53`, `Tue 01 Dec`), `MIC OFF` default, `0` WDT/OOM/LVGL asserts.

---

## 5. Runtime Overhead Comparison (Steady Home `scr=1`, Post-Wi-Fi)

| Metric | Original H7 (`esp32dev`) | Corrected `esp32dev_tcp_diag` | Delta |
| :--- | :--- | :--- | :--- |
| Static RAM | `111,616 B` | `112,912 B` | `+1,296 B` |
| Total Free Heap | `134,680 B` | `133,216 B` | `-1,464 B` |
| Internal / DMA Free Heap | `89,104 B` | `87,640 B` | `-1,464 B` |
| Largest DMA Block | `81,908 B` | `81,908 B` | `0 B` |
| Min-Ever Free Heap | `129,316 B` | `129,148 B` | `-168 B` |
| Stack High-Water Mark | `5,244` | `5,164` | `-80` |
| Boot `max_lvgl_ms` / `max_loop_ms` | `241 / 241 ms` | `284 / 285 ms` | `+43 / +44 ms` |

---

## 6. Capture Configuration (`Checkpoint 3`)

- **Receiver:** `Testing/stt_tcp_drain_test.py --host 192.168.137.1 --port 8765 --event-port 8766` → `g5_drain_receiver.log`
- **Serial & Monitor:** `live_failure_monitor.py --port COM5 --baud 115200 --out g5_drain_serial.log` (`6,076` lines)
- **Packet Capture:** `pktmon` (`192.168.137.157` TCP `:8765`, `:8766`, `--pkt-size 128`, `512 MB` circular) → `g5_pktmon.etl` → `g5_pktmon.pcapng` (`65,628` packets formatted, **`2` pktmon drops**, `No events lost`).

---

## 7. Stationary Assistant Test Results (`G5`) — **FAIL (Overflow Reproduced & Captured Live)**

- **E1–E5 & start of E6 (`gen=1`, `fd=49`, `rid=1..25`):** `25/25` `END` acknowledgements passed (`0` overflows, `eagain=228`, `ring_hwm=10/50`, `max_stall_ms=130 ms`).
- **E6 (`gen=1`, `req=26`):** Hit **`[MIC] TCP connection reset (ring buffer full)`** at `20:04:57` (`cum_ovf=1`, `tx_fail=0`).
- **Post-reconnect (`gen=2`, `fd=49`, `req=27`):** Hit `1,007 ms` (`consec_eagain=140`) and `1,328 ms` (`consec_eagain=187`) stalls (`rssi=-55..-59 dBm`), completing `rid=26` (`166,400 B`) on receiver.

---

## 8. First-Failure Timeline (`gen=1, req=26`, `g5_drain_serial.log` + `g5_pktmon.pcapng`)

1. `line 5673`: Before `req=26`, `eagain=228`, `ring_hwm=10`, `heap=111,736 B`, `max_loop_ms=49 ms`.
2. `line 5678–5696`: `req=26` hit 4 stall episodes at `rssi=-35 dBm`: `290 ms` (`46` EAGAINs), `357 ms` (`48` EAGAINs), `8 ms` (`1` EAGAIN), then final stall at `ring=19/50, pending_b=182, age_ms=26`.
3. `g5_pktmon.pcapng` (`ESP:49664`, `+215.124s`–`+215.571s`): **3 ESP32→PC segments lost in flight (`1791690571`, `1791695711`, `1791699868`)**, triggering `PC` DUP ACKs (`70` total on `49664`) and `17` retransmissions (`PC_win=64,890..65,535`, PC ACK delay `<= 1 ms`).
4. `g5_pktmon.pcapng` (`+215.571s` → `+216.664s`): **`1,093 ms` gap** with zero ESP32 segments arriving at Windows while ring filled `19/50 → 50/50`.
5. `line 5707–5708`: `[TCP DIAG CLOSE] gen=1 fd=49 age_ms=216219 reason=ring buffer full so_err=0 eagain=416 ok_sends=2857 bytes=3155753` → `g5_drain_receiver.log` confirmed `total_rx=3155753B` (**`0` byte discrepancy**).

---

## 9. ESP32 Diagnostic Snapshots

- `[TCP DIAG SNAP]` lines were not emitted because `Serial.availableForWrite()` on Arduino-ESP32 without `Serial.setTxBufferSize()` caps at `128 B < 170 B`. All `[TCP DIAG CONN]`, `[TCP DIAG STALL_START]`, `[TCP DIAG STALL_END]`, `[TCP DIAG CLOSE]`, `[NET DIAG]`, and `[INMP441 CAPTURE]` records were captured cleanly.

---

## 10. Windows Packet-Level Evidence (`g5_pktmon.pcapng`)

| Connection | Duration | Pkts (ESP/PC) | SYN→SYN-ACK | HS RTT | PC Min Win / ZeroWin | Retrans / OOO / DupACK | Max ACK Delay |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| `:8765` `ESP:49664` (`gen=1`) | `216.67 s` | `5,048` (`3,143/1,905`) | `0.54 ms` | `6.20 ms` | `64,240` / `0` | **`17` / `0` / `70`** | `1,111.68 ms` |
| `:8765` `ESP:49665` (`gen=2`) | `9.11 s` | `334` (`204/130`) | `0.45 ms` | `4.51 ms` | `64,250` / `0` | **`6` / `0` / `21`** | `1,087.82 ms` |
| `:8766` `ESP:49663` | `207.26 s` | `81` (`29/52`) | — | — | `65,535` / `0` | `0` / `0` / `0` | — |

On `ESP:49665`, `pktmon` also captured `1,006.0 ms` (`+6.171s`) and `1,087.4 ms` (`+7.673s`) ESP32→PC delivery gaps matching ESP32's `1,007 ms` and `1,328 ms` `STALL_START`/`STALL_END` episodes.

---

## 11. I2S and PCM Accounting

- `CYNEXIS_I2S_OVF_DIAG=0` (`rx_ovf` disabled). During `gen=1` (`216.22 s`), `tx=4,901` frames, `drop=58` (`50` ring + `8` pending pkt), `bytes=3,155,753 B` accepted by lwIP == `total_rx=3,155,753 B` on Windows. Capture continuity remains **UNVERIFIED**.

---

## 12. Confirmed Findings

1. **Classification: C (ESP32-to-PC delivery interruption) + E (ESP32 TCP send-buffer saturation under `5,760 B` `TCP_SND_BUF`)** — **NOT** A (receiver backpressure), **NOT** B (zero/small receive window), **NOT** G (diagnostic interference).
2. **`total_rx == lwIP bytes` (`3,155,753 B`)** proves zero silent byte loss between lwIP and the Python receiver.
3. **`pktmon` directly observed ESP32→PC packet loss (`retrans=17, dup_ack=70` on `gen=1`; `retrans=6, dup_ack=21` on `gen=2`) and `1,006–1,093 ms` delivery blackouts at `rssi=-35..-59 dBm`**. Because `CONFIG_LWIP_TCP_SND_BUF_DEFAULT = 5,760 B` (`~180 ms` of audio), any `>=1 s` RF/retransmission stall saturates `TCP_SND_BUF`, triggers `EAGAIN`, and overflows the `1,000 ms` (`50`-frame) ring.

---

## 13. Remaining Hypotheses

1. Why `WhiteShadow` (`ESP32-D0WD-V3` ↔ `Intel AX211` Mobile Hotspot) experiences intermittent `~1 s` packet-loss/retransmission bursts at `-35 dBm` (2.4 GHz coex/BT/WLAN, AX211 hotspot power-save, or ESP32 AMPDU/TX_BA_WIN stall).

---

## 14. Proposed Next Action (Awaiting Approval)

1. Do **not** enlarge timeouts/buffers blindly yet; evaluate targeted `SO_SNDBUF` / Wi-Fi coex/AMPDU or Stage D2 (`G3`) comparison under `pktmon` to confirm whether the `1 s` RF/retransmission bursts occur identically in Stage D2.

---

## 15. Rollback Readiness

Verified H7 production binary (`E096D9F88EDE204F5B5E243C99814F72FE0649E0A9D29EB808D3B717281CA4D7`) is preserved in `Testing/Diagnostics/VA-3.5.10/bins/h7_firmware.bin` and `Backups/VA-3.5.6/bin_h7/firmware.bin`.
