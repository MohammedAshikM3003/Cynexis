# CYNEXIS — VA-4A.1 Request Accumulation Investigation

**Date:** 2026-12-01  
**Scope:** Read-only audit of source code (`inmp441_test.cpp`, `stt_tx_sm.cpp`, `assistant_conversation.cpp`, `diag_main.cpp`) and all preserved `VA-3.5.7`, `VA-3.5.8`, `VA-3.5.9`, `VA-3.5.10`, and `VA-4A` logs.

---

## 1. Executive Conclusion

**No progressive per-request resource accumulation exists.** The apparent "15–25 successful requests before failure" pattern is **statistical clustering of intermittent `>= 1.0 s` `WhiteShadow` TCP stalls** combined with a `50`-frame (`1,000 ms`) capture ring and `5,760 B` lwIP `TCP_SND_BUF`.  
Direct counterexample: in `VA-4A`, `gen=1` ran `20` requests (`302.1 s`, `1.28 MB`) with **`0` EAGAINs** before overflowing on `req=21`, whereas **`gen=2` overflowed on its very first request (`req=22`) after only `1.67 s` and `13,475 B`** (`reconn=5..8` in `VA-3.5.8` similarly failed on `1st` requests at `4.4–23.0 KB`).

---

## 2. Verification of the 10 Investigation Points

1. **Ring Head, Tail & Occupancy After Every Request:**
   - `inmp441_test.cpp:566-573` calls `reset_vad_and_capture()` → `inmp441_capture_reset()` on `TX_STEP_COMPLETED` for `STT_PKT_END`, resetting `g_cap_head = 0`, `g_cap_tail = 0`, `g_cap_queued = 0`. Logs confirm `queued=0/50` between every request.
2. **Pending TX Packet State After `END`:**
   - `stt_tx_sm_step()` resets `state = TX_IDLE`, `pkt_len = 0`, `pkt_sent = 0` on completion; logs confirm `pending_b=0`, `age_ms=0` between requests.
3. **Per-Request vs Cumulative `EAGAIN`:**
   - `VA-4A gen=1` had `eagain=0` across `req=1..20`, then `157` EAGAINs inside `req=21` alone. `VA-3.5.9 Phase C` had `+7` EAGAINs total across `27` requests (`1443 → 1450`) with `0` failures.
4. **Resources Allocated Between Requests:**
   - None. All ring/TX buffers are static; `g_stt_client` reuses `fd=49` cleanly (`g_stt_client.stop()` called unconditionally in `invalidate_stt_connection()` and before `connect()`).
5. **Connection Age & Transmitted Bytes Before Failure (Cross-Session Comparison):**

| Session / Connection | Outcome | Requests on Conn | Conn Age (`ms`) | Bytes Accepted (`B`) | EAGAIN on Conn |
| :--- | :--- | :--- | :--- | :--- | :--- |
| `VA-3.5.8 reconn=5..8` | `4` overflows/timeout | `1` each | Few seconds | `4,480–23,040` | `115–212` each |
| `VA-3.5.9 Phase C` | **PASS (`27/27`)** | `27` across `3` conns | `53–122 s` | `2,937,425+` | `+7` total |
| `VA-3.5.10 G5 gen=1` | `ring buffer full` | `26` (`25` OK + fail) | `216,219` (`3.6 m`) | `3,155,753` | `416` |
| `VA-4A gen=1` | `ring buffer full` | `21` (`20` OK + fail) | `302,143` (`5.0 m`) | `1,283,930` | `157` (all in `req=21`) |
| `VA-4A gen=2` | `ring buffer full` | **`1` (`req=22`)** | **`1,671` (`1.67 s`)** | **`13,475`** | `166` |
| `VA-4A gen=4` | `MIC OFF` (clean) | Continuous | `42,314` | `1,276,215` | `0` |

6. **Socket Lifecycle & Descriptor Reuse:** `fd=49` is consistently closed via `g_stt_client.stop()` and re-acquired on reconnect (`9–61 ms`) with `so_err=0`.
7. **Heap & DMA Trends:**
   - `VA-3.5.9 Phase C` (`27` drain requests): `heap 116,740 → 116,612 B` (`-128 B` net).
   - `VA-4A Real AI` (empty → `10`-message LVGL conversation): `dma 83,672 → 67,456 B`, `largest_dma 69,620 → 57,332 B`, `min_heap=93,020 B` (well above `32 KB` / `16 KB` targets).
8. **Correlation:** Failures correlate **only** with **intermittent `>= 1.0 s` TCP stall / retransmission episodes** (`g5_pktmon.pcapng`: `17` retrans, `70` DUP ACKs, `1,093 ms` gap), **not** request count, connection age, or cumulative bytes.
9. **Conversation History & Event Channel:** `g_bubbles[10]` is statically bounded to `10` messages (`VA-4A gen=1` had `0` EAGAINs while reaching `10` messages), and `:8766` drains up to `512 B/loop` with `TCP_NODELAY=1`.
10. **72-Request Synthetic (`diag_main.cpp`) vs Production:** `diag_main.cpp` uses the same `50`-frame ring and `lwip_send(..., MSG_DONTWAIT)`, without LVGL/SPI overhead and with deterministic inter-test pauses; passing `72` synthetic bursts (or `27` in Phase C) reflects lower burst/stall coincidence rather than a structural per-request leak.

---

## 3. Unavailable Measurements

- `lwip_stats` PCB/pbuf pool counts (`CONFIG_LWIP_STATS=0` in precompiled `liblwip.a`).
- Per-frame RF air retries on `Intel AX211` / `ESP32-D0WD-V3`.
- `[TCP DIAG]`/`[I2S DIAG]`/`[TCP DIAG SNAP]` lines in `V2` builds (suppressed by `128 B` `HardwareSerial` FIFO — fixed in `VA-3.5.12` M1, not yet uploaded).

---

## 4. Recommended Smallest Justified Corrective Action

1. **Upload & verify `VA-3.5.12` M1 (`esp32dev_tcp_diag`, `8373FA57...`)** or a **bounded `60–64` frame static ring (`1,200–1,280 ms`, fits `dram0_0_seg` without linker overflow)** with matched `STT_TX_NO_PROGRESS_TIMEOUT_MS = 1600` to absorb `1.0–1.25 s` transient stalls while keeping full UI functionality and safe `dram0_0_seg` / DMA headroom.

