# CYNEXIS — VA-4A.3 Experimental Heap Ring Physical Validation

**Date:** 2026-12-01 (Updated 2026-12-02 post-VA-4A.4)  
**Target Environment:** `esp32dev_tcp_mitigation_heap` (`SHA256: 642DD39FDABA1528A324189AFFCD9CBFED764982DD9752C9312C894F218973ED`)  
**Target Device:** `COM5`, `ESP32-D0WD-V3`, MAC `28:05:a5:e2:85:b8`, `192.168.137.94` (`WhiteShadow` `192.168.137.1`)

---

## Checkpoint Summary

| Checkpoint | Status | Key Evidence |
|---|---|---|
| **A — Preflight** | **PASS** | Preserved `h7`, `tcp_diag_v2`, `m1_tcp_diag`, and `mitigation_heap` binaries & manifests in `D:\Cynexis\Testing\Diagnostics\VA-4A.3\`; verified 75-frame indexing, null-pointer/OOM guards, COM5 MAC. |
| **B — M1 Baseline** | **PASS** | `8373FA57...` booted cleanly; `[TCP DIAG] Initialized (snap_cap=16 static_snap_bytes=1152 tx_avail=460)`, `scr=1` `dma=86,752 B`, `largest_dma=81,908 B`. |
| **C — Heap Ring Upload & Boot** | **PASS** | `642DD39F...` allocated `48,300 B` (`75` frames) once (`PRE_ALLOC int=218000` -> `POST_ALLOC int=169668`, `-48,332 B`); `scr=1` `dma=71,576 B` (`largest_dma=65,524 B`). |
| **D — Runtime Memory (5 Screens)** | **PASS** | `checkpoint_d_mem.log` (`2,607` lines, `0` errors): all 5 screens exceeded thresholds (`dma >= 56,432 B` > `32,768 B`; `largest_dma >= 38,900 B` > `16,384 B`). |
| **E — Transport Validation** | **FAILED** | `cum_ovf=0`, `ring_hwm=17/75`, `11` clean `END`s on `gen=1`, then **`gen=1 req=13` failed on `TX_STALL_TIMEOUT` (`1,822 ms` no progress)**. Post-failure recovery (`gen=2`): **`23` clean `END`s** (`2,218,725 B`). |
| **F–G — Real AI & UI Regression** | **DEFERRED** | Deferred pending VA-4A.4 state-aware timeout approval; real AI backend (`stt_onnx_receiver.py --assistant --no-tts`) restored for normal interaction. |

---

## Checkpoint D — 5-Screen Memory Measurements (`checkpoint_d_mem.log`)

| Screen | `heap` (B) | `min_heap` (B) | `dma` (B) | `largest_dma` (B) | `stack_hwm` |
|---|---:|---:|---:|---:|---:|
| `scr=1` (Home) | `115,888` | `85,628` | `70,312` | `53,236` | `764` |
| `scr=2` (Apps) | `102,428` | `86,960` | `56,852` | `40,948` | `764` |
| `scr=3` (Arm) | `102,008` | `86,020` | `56,432` | `38,900` | `764` |
| `scr=4` (Rover) | `111,524` | `77,080` | `65,948` | `53,236` | `700` |
| `scr=5` (Assistant) | `113,876` | `97,956` | `68,300` | `51,188` | `764` |

---

## Checkpoint E — Transport & Packet Evidence

- **Serial (`checkpoint_e_drain_serial.log`):** `127` `[TCP DIAG]` and `127` `[I2S DIAG]` records emitted cleanly (`rx_ovf=0`, `dma_fail=0`, `pauses=0`, `cap_gap=218 ms`). `gen=1 req=13` hit `[TCP DIAG CLOSE] gen=1 fd=49 age_ms=194089 reason=tx stall timeout so_err=0 eagain=299 ok_sends=4170 bytes=4280010` and `SNAP 4` (`ring=17/75`, `pend=670`, `ok_ts=886619`, `ts=888441`, `dma=41,108 B`).
- **Packet capture (`checkpoint_e_pktmon.pcapng`):** `ESP:55785` (`gen=1`) showed missing segments `3890303895..3890305180` (`1,285 B`) and `3890307110..3890309040` (`1,930 B`), 3 PC DupACKs (`win=64240`, `zero_win=0`), `1,920.4 ms` silence before `ESP->PC ACK.FIN`, and post-`FIN` retransmission `530.5 ms` later. `ESP:55787` (`gen=2`) completed `23` consecutive `END`s (`max ack_delay=59.36 ms`).
- See [VA_4A_4_STATE_AWARE_TCP_TIMEOUT_INVESTIGATION.md](file:///D:/Cynexis/docs/VA_4A_4_STATE_AWARE_TCP_TIMEOUT_INVESTIGATION.md) for root-cause reconstruction and recommended fix.

