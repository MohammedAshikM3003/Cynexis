# CYNEXIS — VA-4A.2 Boot-Allocated Audio Ring Mitigation Report

**Date:** 2026-12-01  
**Experimental Environment:** `esp32dev_tcp_mitigation_heap` (`SHA256: 642DD39FDABA1528A324189AFFCD9CBFED764982DD9752C9312C894F218973ED`)  
**M1 Baseline:** `esp32dev_tcp_diag` (`SHA256: 8373FA57F83BBEB40586CA5F9CE4C3F4488D9B0635EE9E0CB76396FEA8586E78`)  
**Installed on COM5 (Unchanged):** `esp32dev_tcp_diag` v2 (`SHA256: 8A0D08D398619ACEB5BD4174861DAE5092A84D7CAE6104D1C8DFA93D86AD7FE9`)  
**Original H7 Rollback:** `esp32dev` (`SHA256: E096D9F88EDE204F5B5E243C99814F72FE0649E0A9D29EB808D3B717281CA4D7`)

---

## 1. Exact Implementation Changes

- **`Firmware/Display/src/system/inmp441_test.cpp` (guarded by `#ifdef CYNEXIS_HEAP_RING` only):**
  - Replaced static `g_cap_ring[50][320]` + `g_cap_frame_ts[50]` with `int16_t (*g_cap_ring)[320] = nullptr`, `uint32_t *g_cap_frame_ts = nullptr`, `bool g_cap_ring_ready = false`, `bool g_cap_alloc_attempted = false`.
  - In `inmp441_test_setup()` (before `i2s_driver_install()` and before UI/Wi-Fi): allocates `48,000 B` (`75 × 320 × 2`) + `300 B` (`75 × 4`) = `48,300 B` once via `heap_caps_malloc(..., MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)` (does not require `MALLOC_CAP_DMA` since CPU-only staging).
  - On allocation failure: frees partial allocation, sets `g_cap_ring_ready = false`, `g_i2s_ready = false`, `g_capture_active = false`, logs `[INMP441 RING] ERROR: Heap allocation failed`, and returns safely without affecting UI.
  - Added null/ready guards in `capture_push_frame()`, `inmp441_capture_read_frame()`, and `[NET DIAG]` timestamp lookup.
  - Audited all `sizeof`, modulo wraparound (`% INMP441_CAPTURE_RING_FRAMES` with `75`), reset, pre-roll, `END`, `CANCEL`, and `MIC OFF` paths: zero `sizeof` assumptions on `g_cap_ring`.
- **`Firmware/Display/platformio.ini`:**
  - Added `[env:esp32dev_tcp_mitigation_heap]` inheriting `${env:esp32dev_tcp_diag.build_flags}` with `-D CYNEXIS_HEAP_RING=1`, `-D INMP441_CAPTURE_RING_FRAMES=75`, `-D STT_TX_NO_PROGRESS_TIMEOUT_MS=1800`, and `-Wl,-Map,.pio/build/esp32dev_tcp_mitigation_heap/firmware.map`.
  - `[env:esp32dev]` (`50` frames static, `1500 ms`) remains untouched.

---

## 2. Memory Calculations & Linker-Map Analysis

| Metric | M1 (`esp32dev_tcp_diag`, 50 static) | `esp32dev_tcp_mitigation_heap` (75 heap) | Delta |
| :--- | :--- | :--- | :--- |
| Static RAM (`.data` + `.bss`) | `113,136 B` (`34.5%`) | **`80,944 B`** (`24.7%`) | **`-32,192 B`** |
| Removed Static Ring Storage | `32,200 B` | `0 B` | `-32,200 B` |
| New Pointer/Flag Metadata | `0 B` | `~10 B` (`2×4 B` ptr + `2×1 B` bool) | `+10 B` |
| `dram0_0_seg` Capacity (`0x1e6a4`) | `124,580 B` | `124,580 B` | `0 B` |
| Remaining Static `dram0_0_seg` | `11,444 B` | **`43,636 B`** | `+32,192 B` |
| Boot-Time Heap Allocation | `0 B` | `48,300 B` (`+heap` block overhead) | `+48,300 B` |
| **Net Runtime RAM Difference** | Baseline | — | **`+16,108 B`** |
| Flash Usage | `1,443,141 B` (`45.9%`) | `1,443,601 B` (`45.9%`) | `+460 B` |

- **Estimated Runtime Headroom (Not Physically Measured Yet):**
  - Steady Home DMA (`87,640 B` on V2): estimated `~71.0 KB` (`>= 32,768 B` & `>= 51,200 B`).
  - Active Assistant DMA (`64.9–73.5 KB` on V2): estimated **`~48.8–57.4 KB`** (well above `32,768 B` minimum; near `51,200 B` preferred).

---

## 3. Compilation & Host Test Results

- **Build (`platformio run -e esp32dev_tcp_mitigation_heap`):** `SUCCESS` in `98.74 s`, **`0` errors, `0` warnings**.
- **Firmware SHA256:** `642DD39FDABA1528A324189AFFCD9CBFED764982DD9752C9312C894F218973ED` (`Testing/Diagnostics/VA-4A.2/bins/mitigation_heap_firmware.bin`).
- **Host UI Lifecycle Regression (`Testing/test_ui_lifecycle_host.py`, Python mocks):** `4/4` passed (`0.001 s`).
- **Host Fault-Injection Matrix (`Testing/Diagnostics/VA-3.5.12/fault_injection_matrix.py`, Python simulation):** `20` scenarios × `BaseA` (`50f/1500ms`) vs `CandC` (`75f/1800ms`) — `CandC` passed `1,093 ms`, `1,328 ms`, `1,503 ms` stalls and `init_occ=20 + 1,093 ms`.
- **Native C++ (`Testing/test_stt_tx_sm.cpp`):** **NOT RUN** (no host `g++`/`clang++`/`cl` installed).

---

## 4. Staged Physical Validation Plan (Pending Approval)

1. **Phase A (M1 Baseline `8373FA57...`):** Verify `[TCP DIAG]`/`[I2S DIAG]`/`[TCP DIAG SNAP]` UART output + `live_failure_monitor.py`.
2. **Phase B (`esp32dev_tcp_mitigation_heap` `642DD39F...`):**
   - Measure `[INMP441 RING] PRE_ALLOC` / `POST_ALLOC`, I2S, UI (`Home`, `Apps`, `Assistant`, `Rover`, `Arm`), Wi-Fi, and active Assistant DMA (`>= 32,768 B`, `largest_dma >= 16,384 B`).
   - Run stationary Assistant drain (`stt_tcp_drain_test.py`) + `pktmon` + `live_failure_monitor.py`.
   - Restore real AI backend (`scripts/stt_onnx_receiver.py --assistant --no-tts`) and verify real Q&A on TFT (`0` `DX` placeholders).
3. **Rollback:** Flash preserved H7 (`E096D9F8...`) if DMA falls below `32,768 B`, `largest_dma < 16,384 B`, or any boot/UI/WDT regression occurs.

---

## 5. Remaining Risks

- Stalls exceeding `~1.5 s` (`>= 1,800 ms`) will still overflow or time out (`5,760 B` `TCP_SND_BUF` unchanged).
- Physical DMA headroom under `10`-message Assistant + active Wi-Fi must be measured on hardware before declaring acceptance.

