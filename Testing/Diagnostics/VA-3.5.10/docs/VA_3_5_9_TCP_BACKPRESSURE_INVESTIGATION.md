# CYNEXIS — VA-3.5.9 TCP Backpressure Root Cause Investigation

**Date:** 2026-12-01  
**Baseline Firmware (Installed on COM5):** `esp32dev` H7 (`SHA256: E096D9F88EDE204F5B5E243C99814F72FE0649E0A9D29EB808D3B717281CA4D7`)  
**Diagnostic Build (Compiled Only, Not Uploaded):** `esp32dev_tcp_diag` (`SHA256: 571F8E4B6C454E473FFEFA0C5DA2C5ADC9C519AFBEA8A42AA36932F7AA713BB9`)  
**Network:** `WhiteShadow` (`192.168.137.1` PC / `192.168.137.157` ESP32, TCP `:8765` audio, `:8766` events)

---

## 1. Executive Summary

- **VA-3.5.8 Stationary Assistant Reproduction:** Reproduced `4` ring-buffer overflows (`cum_ovf: 2 → 6`) and `1` TX stall timeout (`tx_fail=1`, `max_stall_ms=1,503 ms`) on `reconn=5..8` while stationary on `ASSISTANT` (`scr=5`), with healthy active DMA (`64,932–73,552 B`) and normal loop latency (`62–72 ms`). Subsequent `reconn=10` completed `20` consecutive `END` acknowledgements with `+0` `EAGAIN`s.
- **VA-3.5.9 Phase C (`pktmon` + Stationary Assistant):** Completed **27 consecutive `END` acknowledgements**, **0** ring-buffer overflows, **0** TX failures, **+7** `EAGAIN` events (`1443 → 1450`), max TX stall **33 ms**, largest utterance **640,640 PCM bytes**, **0** zero-window events, and max PC ACK generation delay **57.00 ms** (`13.43–14.23 ms` mean).
- **Qualification:** The failure is **intermittent** and was **not reproduced** during the Phase C packet capture. Root cause is **not yet confirmed**; Windows receiver backpressure and zero-window behavior were not observed in captured runs, but cannot be universally ruled out for uncaptured failure intervals, and Windows `pktmon` does not prove over-the-air delivery or ESP32 ACK receipt.
- **Phases E–I:** Created and compiled `esp32dev_tcp_diag` (`0` errors, `0` warnings, `+1,288 B` static RAM, `+4,868 B` Flash), validated `analyze_pcapng.py`, and built/tested `live_failure_monitor.py`. No firmware was uploaded.

---

## 2. Preserved Evidence (`Testing/Diagnostics/VA-3.5.9/`)

- `sha256_manifest.txt` — SHA256 hashes of preserved logs and binaries
- `bins/h7_firmware.bin` (`E096D9F88EDE204F5B5E243C99814F72FE0649E0A9D29EB808D3B717281CA4D7`)
- `bins/stage_d2_firmware.bin` (`79E40EDC00FB00B910FDBD83312F357050B558B8A452429FE6E93FBFCD5AD82A`)
- `logs/va357_phase_f_drain_serial.log` & `logs/va357_phase_f_drain_receiver.log`
- `logs/va358_phase_b_drain_serial.log` & `logs/va358_phase_b_drain_receiver.log`
- `phase_c_drain_serial.log` (`883,914 B`), `phase_c_drain_receiver.log`, `va359_pktmon.etl` (`16,777,216 B`), `va359_pktmon.pcapng` (`109,548` EPBs)
- `src/` — pre-instrumentation copies of `inmp441_test.*`, `stt_tx_sm.*`, `assistant_conversation.*`, `main.cpp`, `time_manager.cpp`, `platformio.ini`

---

## 3. Original Failure Timeline (`VA-3.5.7` Phase F & `VA-3.5.8` Phase B)

- **`VA-3.5.7` Phase F:** Stationary on `scr=5` (`dma=73,552 B`, `largest_dma=63,476 B`, `max_loop_ms=70–71 ms`), `reconn=2` (`:56579`) and `reconn=3` (`:56581`) hit `[MIC] TCP connection reset (ring buffer full)` (`cum_ovf=1, 2`; `max_stall_ms=994 ms, 921 ms`).
- **`VA-3.5.8` Phase B:** Unattended serial capture continued across `reconn=5..8` until operator check at `19:12:52` triggered immediate halt (`cum_ovf: 2 → 6`, `tx_fail: 0 → 1`).

---

## 4. Connection-by-Connection Analysis (`VA-3.5.8` Phase B)

| Connection | Ephemeral Port | Connect / Outcome | EAGAIN Delta | Max Stall | Receiver Status |
| :--- | :--- | :--- | :--- | :--- | :--- |
| `reconn=5` | `:56702` | `10 ms` → `ring buffer full` (`cum_ovf=3`) | `+141` (`417→558`) | `869 ms` (`1003 ms` post-reset) | `Unexpected EOF discarded=7680B, rx_rem=615B, max_recv_ms=1922` |
| `reconn=6` | `:56703` | `8 ms` → `ring buffer full` (`cum_ovf=4`) | `+115` (`570→685`) | `593 ms` (`1017 ms` post-reset) | `Unexpected EOF discarded=23040B, rx_rem=615B, max_recv_ms=4390` |
| `reconn=7` | `:56704` | `8 ms` → `ring buffer full` (`cum_ovf=5`) | `+116` (`751→867`) | `589 ms` (`995 ms` post-reset) | `Unexpected EOF discarded=15360B, rx_rem=615B, max_recv_ms=1937` |
| `reconn=8` | `:56705` | `12 ms` → `tx stall timeout` (`tx_fail=1`) | `+212` (`954→1166`) | `1,503 ms` | `Unexpected EOF discarded=4480B, rx_rem=1260B, max_recv_ms=8906` |
| `reconn=9` | `:56707` | `192 ms` → idle (`STATE=IDLE`) | `+0` (`1166`) | `0 ms` | `Unexpected EOF discarded=8960B, max_recv_ms=60313` |
| `reconn=10` | `:56708` | `20/20` `END` acks (`rid=1..20`, up to `513,920 B`) | `+0` (`1443` flat) | `0–1 ms` | `20/20 END` acked cleanly |

---

## 5. Production vs Diagnostic Source Comparison

- Production `esp32dev` H7 and `esp32dev_net_diag_stage_d2` share identical `inmp441_test.cpp` (`WiFiClient`, `setNoDelay(true)`, `lwip_send(..., MSG_DONTWAIT)`, `g_stt_client.stop()`, `50`-frame ring), `stt_tx_sm.cpp` (`1` send/loop, `1500 ms` no-progress / `3000 ms` deadline), `assistant_conversation.cpp` (`:8766`, `setNoDelay(true)`), and `time_manager.cpp` (`WiFi.setSleep(false)`).
- Installed `sdkconfig.h` defaults: `CONFIG_LWIP_TCP_SND_BUF_DEFAULT=5760`, `WND_DEFAULT=5760`, `MSS=1436`, `RTO=3000 ms`.

---

## 6. Packet Capture Procedure (`Phase C`)

- `pktmon` with `--pkt-size 128` filtered to `192.168.137.157` TCP `:8765` & `:8766` → `va359_pktmon.etl` → `va359_pktmon.pcapng`, paired with `Testing/stt_tcp_drain_test.py` and `COM5` serial capture (`phase_c_drain_serial.log`).
- `109,548` raw EPBs; `78` `pktmon` capture drops reported by `pktmon etl2pcap` (host ETW/capture-buffer drops, not 78 lost over-the-air TCP packets). Circular `16 MB` ETL captured the entire `396.26 s` session (`56914` SYN through `56916` FIN) cleanly.

---

## 7. Packet-Level Findings (`Phase D` — `analyze_pcapng.py`)

Validated 32-bit modular sequence arithmetic, `IDB` `1 µs` timestamp scaling, `WS` option parsing, full 4-tuple connection grouping, component deduplication (`36,516` → `9,129` deduplicated TCP packets), and SYN-to-SYN-ACK vs 3-way handshake RTT:

| Connection | Duration | Pkts (ESP / PC) | SYN→SYN-ACK | 3-Way HS RTT | WS (ESP/PC) | PC Min Win / ZeroWin | Retrans / OOO / DupACK | PC ACK Delay (Mean / Max) |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| `:8765` `ESP:56914` | `61.91 s` | `2,368` (`1,491/877`) | `0.43 ms` | `3.98 ms` | `None/None` | `64,240` / `0` | `0 / 0 / 0` | `14.23 / 56.33 ms` |
| `:8765` `ESP:56915` | `53.26 s` | `2,248` (`1,409/839`) | `0.25 ms` | `4.51 ms` | `None/None` | `64,240` / `0` | `0 / 0 / 0` | `14.22 / 57.00 ms` |
| `:8765` `ESP:56916` | `121.87 s` | `4,390` (`2,769/1,621`) | `0.39 ms` | `4.76 ms` | `None/None` | `64,240` / `0` | `0 / 0 / 0` | `13.43 / 56.78 ms` |
| `:8766` `ESP:56913` | `396.26 s` | `98` (`36/62`) | — | — | `None/None` | `65,535` / `0` | `0 / 0 / 0` | `RST=1` at receiver stop |

---

## 8. Socket Lifecycle Audit

- `g_stt_client.stop()` is called unconditionally before `connect()` and inside `invalidate_stt_connection()`, resetting `g_tx_sm` and `g_cap_queued`.
- `lwip_nonblock_send_cb()` uses `lwip_send(..., MSG_DONTWAIT)`. `SO_SNDBUF`, `SO_RCVBUF`, and `SO_KEEPALIVE` are left at framework defaults.

---

## 9. Network Resource Analysis

- Supported in `esp32dev_tcp_diag`: `SO_ERROR`, `SO_SNDBUF`, `SO_RCVBUF`, `TCP_NODELAY` (via `lwip_getsockopt`), `WiFi.RSSI()`, `WiFi.onEvent` connect/disconnect & reason codes, `ESP.getFreeHeap()`, `ESP.getMinFreeHeap()`, `heap_caps_get_free_size` / `largest_free_block` for `INTERNAL` and `DMA`.
- **Unavailable without framework rebuild:** `lwip_stats` (TCP segments, pbufs, memp pools — `CONFIG_LWIP_STATS` disabled in precompiled `liblwip.a`), private `tcp_pcb` internals, and internal Wi-Fi driver task stack HWM.

---

## 10. I2S Buffering & Capture Continuity Analysis (`Phase F`)

- `8` DMA buffers × `512` stereo 32-bit frames at `16,000 Hz` = `32,768 B` total DMA (`256.0 ms` nominal buffering; `32.0 ms` per buffer).
- `esp32dev_tcp_diag` separates: **A** (`samp_r`: stereo samples read from I2S), **B** (`pcm_g`/`frm_g`: PCM samples & frames generated), **C** (`frm_q`/`frm_d`: ring queued/discarded), **D** (`frm_tcp`: accepted by lwIP), and **E** (receiver `END` bytes), plus `cap_pauses` and `cap_gap`.
- Optional `CYNEXIS_I2S_OVF_DIAG=1` (`esp32dev_tcp_diag_i2s`) installs a 16-entry `i2s_event_t` queue to count `I2S_EVENT_RX_Q_OVF`.

---

## 11. Diagnostic Instrumentation Design (`Phase E`)

- **New files:** `Firmware/Display/src/system/tcp_diag.h`, `Firmware/Display/src/system/tcp_diag.cpp`, `Testing/Diagnostics/VA-3.5.9/live_failure_monitor.py`.
- **Modified files:** `Firmware/Display/platformio.ini` (added `esp32dev_tcp_diag` and `esp32dev_tcp_diag_i2s`; `esp32dev` unchanged), `Firmware/Display/src/system/inmp441_test.cpp` (`#ifdef CYNEXIS_TCP_DIAG` hooks only).
- **Snapshot ring:** Fixed static `TcpDiagSnapshot g_snaps[16]` (zero dynamic allocation) triggered on `NO_PROGRESS_200MS`, `RING_NEAR_FULL` (`>=40`), `RING_OVERFLOW`, `TX_STALL_TIMEOUT`, `UNEXPECTED_CLOSE`, `WIFI_DISCONNECT`.
- **Host monitor:** `live_failure_monitor.py` verified via `--replay` on `va357_phase_f_drain_serial.log` (caught overflow at line 271), `va358_phase_b_drain_serial.log` (caught overflow at line 54), and `phase_c_drain_serial.log` (0 false positives across 60,713 lines).

---

## 12. Diagnostic Build Results (`Phase I`)

- **Build command:** `platformio run -e esp32dev_tcp_diag`
- **Flags:** `${env:esp32dev.build_flags} -D CYNEXIS_TCP_DIAG=1 -D CYNEXIS_I2S_OVF_DIAG=0`
- **Duration:** `106.52 s` (`0` errors, `0` warnings)
- **RAM:** `112,904 B / 327,680 B` (`34.5%`) — **Static overhead: `+1,288 B`** vs H7 (`111,616 B`)
- **Flash:** `1,442,445 B / 3,145,728 B` (`45.9%`) — **Flash overhead: `+4,868 B`** vs H7 (`1,437,577 B`)
- **Runtime overhead:** `0 B` dynamic allocation; bounded 2,000 ms serial tick + 1-shot stall/snapshot logs.
- **Diagnostic Binary SHA256:** `571F8E4B6C454E473FFEFA0C5DA2C5ADC9C519AFBEA8A42AA36932F7AA713BB9`
- **Preserved H7 SHA256:** `E096D9F88EDE204F5B5E243C99814F72FE0649E0A9D29EB808D3B717281CA4D7` (`Backups/VA-3.5.6/bin_h7/firmware.bin` & `Testing/Diagnostics/VA-3.5.9/bins/h7_firmware.bin`)
- **Host Tests:** `Testing/test_ui_lifecycle_host.py` (Python mocks): `4/4` passed (`0.001 s`). Native C++ `Testing/test_stt_tx_sm.cpp`: not run (no host `g++`/`clang++`/`cl` installed).

---

## 13. Confirmed Findings

1. `VA-3.5.8` stationary Assistant failure (`reconn=5..8`) occurred with `64.9–73.5 KB` active DMA and `62–72 ms` loop time.
2. `VA-3.5.9` Phase C passed `27/27` utterances (`0` overflows, `max_stall_ms=33 ms`, `<=57 ms` PC ACK delay, `0` zero-window events).
3. `esp32dev_tcp_diag` compiles cleanly with `+1,288 B` static RAM and `+4,868 B` Flash overhead, leaving `esp32dev` production isolated.

---

## 14. Remaining Hypotheses

1. Intermittent `WhiteShadow` RF/link or per-connection Wi-Fi/TCP state stalls (`>=1.0 s`) cause `EAGAIN` backpressure only on affected connections/episodes.
2. Uncaptured failure intervals could still involve transient receiver or link stalls not seen in Phase C.

---

## 15. Proposed Controlled Comparison Matrix (`Phase G`)

Execute in order on `WhiteShadow` (`192.168.137.1:8765/8766`), same physical placement, `live_failure_monitor.py` + `pktmon`:
- **G1:** Original H7 (`esp32dev`), stationary Assistant (fresh & persistent connections)
- **G2:** Original H7 (`esp32dev`), stationary Home with persistent `MIC ON`
- **G3:** Stage D2 (`esp32dev_net_diag_stage_d2`), stationary Assistant
- **G4:** Synthetic network diagnostic (`esp32dev_net_diag`), stationary Assistant
- **G5:** Instrumented H7 (`esp32dev_tcp_diag`), stationary Assistant
- **G6:** Instrumented H7 + I2S overflow queue (`esp32dev_tcp_diag_i2s`), stationary Assistant & navigation

---

## 16. Proposed Targeted Mitigation (Not Implemented)

Await G5/G6 failure capture before selecting mitigation. Candidates to evaluate after root-cause confirmation: socket/TCP option tuning (`SO_SNDBUF`), Wi-Fi link/event handling, and incremental `APPS` creation or capture-pause during screen construction.

---

## 17. Remaining H8 Acceptance Tasks

- Capture a live failure with `esp32dev_tcp_diag` + `pktmon` + `live_failure_monitor.py`.
- Complete Phase D remaining counts (`3` Rover, `5` Arm), Phase F stationary/navigation audio integrity, 10-minute soak, and Whisper + Ollama Phase H validation.

---

## 18. Rollback Procedure

To restore the exact H7 production firmware (`E096D9F88EDE204F5B5E243C99814F72FE0649E0A9D29EB808D3B717281CA4D7`) after any future diagnostic upload:
1. Verify `Backups/VA-3.5.6/bin_h7/firmware.bin` SHA256 matches `E096D9F88EDE204F5B5E243C99814F72FE0649E0A9D29EB808D3B717281CA4D7`.
2. Flash via `esptool.py --port COM5 --baud 230400 write_flash 0x10000 D:\Cynexis\Backups\VA-3.5.6\bin_h7\firmware.bin` (or `platformio run -e esp32dev -t upload --upload-port COM5`).

