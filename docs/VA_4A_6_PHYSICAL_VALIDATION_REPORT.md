# CYNEXIS — VA-4A.6 Physical Stability Validation Report

**Date:** 2026-12-02  
**Installed Firmware:** `esp32dev_tcp_mitigation_heap` (`VA-4A.5.6`)  
**Firmware SHA256:** `ECFB0C0BD051C3910668D15EE70B2EF97451152A867CE413110B7C3FC7D46F2F` (`1,451,312` bytes)  
**Target Device:** `COM5`, `ESP32-D0WD-V3` (`rev v3.1`), MAC `28:05:a5:e2:85:b8`, `192.168.137.139` (`WhiteShadow` `192.168.137.1`)  
**Preserved Rollback:** `642DD39FDABA1528A324189AFFCD9CBFED764982DD9752C9312C894F218973ED` (`Testing/Diagnostics/VA-4A.6/rollback/`)  
**Result:** **PASS** (`35` valid AI Q&A turns, `20.3`-minute soak, `0` unexpected failures, `REPLAY_EXIT_CODE=0`)

---

## 1. Phase A & B — Preflight, Upload & First Boot

- **Preflight:** Verified `firmware.bin` (`1,451,312 B`, `ECFB0C0B...`), preserved `642DD39F...` rollback, verified `COM5` MAC `28:05:a5:e2:85:b8`.
- **Upload (`upload.log`):** `esptool.py` flashed `bootloader.bin`, `partitions.bin`, `boot_app0.bin`, and `firmware.bin` at `230400` baud in `36.9 s`, `Hash of data verified`.
- **First Boot (`va4a6_serial.log`):**
  - `[INMP441 RING] PRE_ALLOC int=217632 largest=110580 req=48300` -> `POST_ALLOC frames=75 bytes=48300 int=169300` (`48,332 B` consumed once)
  - `[INMP441] I2S Driver Initialized & Started Successfully` (`set_pin = 0`, `start = 0`)
  - `[TCP DIAG] Initialized (snap_cap=16 static_snap_bytes=1472 tx_avail=475)`
  - `[BOOT SCREEN] Animation sequence complete (6.0s)! Transitioning to Home UI...` (`POST_CLEANUP dma=71576 largest_dma=65524`)
  - `[TIME MANAGER] WiFi status: CONNECTED` (`192.168.137.139`), `[VA3 EVT] Connected to 192.168.137.1:8766`, `MIC OFF` default, zero WDT/OOM/assertions, zero UART interleaving.

---

## 2. Phase C — 5-Screen Runtime Memory (`va4a6_serial.log`)

Thresholds: `dma >= 32,768 B`, `largest_dma >= 16,384 B`. All 5 screens passed (`MOCK` robot actions):

| Screen | `heap` (B) | `min_heap` (B) | `dma` (B) | `largest_dma` (B) | `stack_hwm` |
|---|---:|---:|---:|---:|---:|
| `scr=1` (Home) | `105,520 – 117,156` | `70,156 – 111,504` | `59,944 – 71,580` | `24,564 – 65,524` | `588 – 5100` |
| `scr=2` (Apps) | `90,436 – 99,956` | `70,696 – 83,140` | `44,860 – 54,380` | `25,588 – 36,852` | `620 – 700` |
| `scr=3` (Arm) | `96,960 – 99,472` | `70,696 – 83,436` | `51,384 – 53,896` | `25,588 – 36,852` | `620 – 700` |
| `scr=4` (Rover) | `108,460 – 109,132` | `83,140 – 95,740` | `62,884 – 63,556` | `42,996 – 49,140` | `700` |
| `scr=5` (Assistant) | `97,064 – 111,628` | `70,156 – 95,740` | `51,488 – 66,052` | `28,660 – 49,140` | `588 – 700` |

---

## 3. Phase D & E — Real AI Conversation, Soak, Cancellations & UI

- **Backend (`ai_receiver.log`):** `stt_onnx_receiver.py --assistant --no-tts` (`ONNX Whisper tiny.en` + `Ollama llama3.2:3b`).
- **Completed valid speech requests:** **`35`** (`[RESPONSE #2..62]`, exceeding the `30`-request requirement), Whisper inference `0.22–0.47 s`, `0` backend errors, `0` stale responses.
- **Soak duration:** **`1,218 s` (`20.3` minutes)** (`clk=1218/3/1215`, `15,057` serial lines, `utts=68` incl. filtered non-speech & intentional cancellations).
- **Cancellations & UI regression:** `utt_cancel=2` intentional `MIC OFF` cancellations, `reconn=3` clean `MIC OFF/ON` cycles (`reason=mic disabled so_err=0`), repeated Home/Apps/Assistant/Rover/Arm navigation with `0` crashes and `MOCK` robot actions.

---

## 4. Phase F — Network, I2S & Diagnostic Integrity

- **PCM & I2S (`[I2S DIAG]`):** `rx_ovf=0`, `dma_fail=0`, `pauses=0`, `cap_gap=1275 ms` (LVGL screen-switch peak `lv_max=1269(scr=4)`), `samp_r=4,541,245`, `pcm_g=4,376,204`, `frm_g=13,641`, **`frm_q=9,214`**, **`frm_d=0`**, **`frm_tcp=9,214`** (`100%` frame conservation).
- **Transport (`[NET DIAG]`):** `tx_fail=0`, `cum_ovf=0`, `ovf_cancel=0`, `pkt_cancel=0`, `pkt_cf=0`, `rej_f=0`, `cum_disc=0`, `disc_f=0`, `drop=0`, **`eagain=1,096`**, **`partial=65`**, **`ring_hwm=65/75`**, `min_heap=70,156 B`.
- **First-Failure Monitor Replay:** `REPLAY_EXIT_CODE=0` (`NO unexpected failure detected`).
- **Remaining Limitation:** While natural backpressure (`1,096` EAGAINs, `65` partial writes, `ring_hwm=65/75`) was absorbed with `0` overflows or dropped frames, no `> 1,800 ms` post-speech stall occurred naturally during this 20.3-minute run; therefore **`2,800 ms` post-speech stall recovery was verified in host simulation/C++ tests, not physically triggered by a natural `> 1,800 ms` stall in VA-4A.6**.

