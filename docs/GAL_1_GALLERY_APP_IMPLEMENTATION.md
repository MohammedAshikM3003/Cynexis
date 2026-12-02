# CYNEXIS — GAL-1 Gallery App UI Development and Integration

**Date:** 2026-12-02  
**Target Hardware:** ESP32 Display Controller (`COM5`, MAC `28:05:A5:E2:85:B8`, 320×240 ILI9341 + XPT2046 + LVGL 8.4.0)  
**Compile Environment:** `esp32dev_tcp_mitigation_heap`  
**Status:** **COMPILED & HOST-TESTED — PHYSICAL TFT VALIDATION PENDING (NOT UPLOADED)**

---

## 1. Reference Image & Design System Audit
- Followed the four-state CYNEXIS Gallery reference layout adapted for `320×240`:
  1. **Grid View (`GAL_VIEW_GRID`)**: Header, Filter/Sync toolbar, 4-column scrollable thumbnail grid, bottom navigation.
  2. **Preview Overlay (`GAL_VIEW_PREVIEW`)**: Modal card over dimmed grid with Prev/Next, Fullscreen, Close, metadata, and `DELETE` / `DOWNLOAD` / `INFO`.
  3. **Fullscreen Photo Viewer (`GAL_VIEW_FULLSCREEN_PHOTO`)**: Full `320×240` dark viewer with top-left Close, top-right index, circular Prev/Next, and bottom `DELETE` / `INFO` bar.
  4. **Fullscreen Video Viewer (`GAL_VIEW_FULLSCREEN_VIDEO`)**: Full `320×240` dark viewer with `PLAY/PAUSE`, elapsed/total time, seek slider, `MUTE`/volume slider (UI-only), exit-fullscreen, `DELETE`, and `INFO`.
- Reused existing CYNEXIS design tokens from [ui_camera.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui_camera.cpp) and [ui_rover.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui_rover.cpp):
  - Root glass card `312×232` (`radius=12`, `#E2E8F0` border, `shadow_width=6`), `< APPS` `54×21` header button, `GALLERY` title + `#2563EB` underline, Wi-Fi + link dots, and `96×26` bottom navigation buttons (`CAMERA`, `ROVER`, `ARM`) at `y=199`.
  - LVGL `img_recolor` (`LV_IMG_CF_TRUE_COLOR_ALPHA`) used for blue, white, red, and disabled icon states without duplicate PNGs.

## 2. Asset Inventory
- **Reused Existing Descriptors:** `camera_icon` (`28×28`), `gallery_icon` (`28×28`), `rover_icon` (`28×28`), `arm_icon` (`28×28`), `camera_left_icon` (`7×12`), `camera_right_icon` (`7×12`), `trash_icon` (`22×22`), `speaker_icon` (`16×16`), `keyboard_close_icon` (`16×16`).
- **Converted Supplied PNGs (`Firmware/Display/assets/` preserved untouched):**
  - `photo_icon` (`16×16`, 768 B), `play_icon` (`20×20`, 1,200 B), `pause_icon` (`20×20`, 1,200 B), `sync_icon` (`16×16`, 768 B), `exit_fullscreen_icon` (`16×16`, 768 B), `download_icon` (`18×18`, 972 B), `info_icon` (`18×18`, 972 B), `calendar_icon` (`14×14`, 588 B), `resolution_icon` (`14×14`, 588 B), `mute_icon` (`16×18`, 864 B — aspect-ratio preserved from `53×60`), and `fullscreen_icon` (`16×16`, 768 B — crisp 4-corner symbol for 320×240 readability while preserving original `fullscreen.png`).

## 3. Navigation & State Architecture
```text
SCREEN_APPS / SCREEN_CAMERA (NAV_GALLERY)
   └──► SCREEN_GALLERY (POLICY_LAZY)
          ├── GAL_VIEW_GRID ──(card tap)──► GAL_VIEW_PREVIEW
          │      ▲                               │
          │      └────(close / delete empty)─────┤
          │                                      ├──(fullscreen photo)──► GAL_VIEW_FULLSCREEN_PHOTO
          │                                      └──(fullscreen video)──► GAL_VIEW_FULLSCREEN_VIDEO
          └──(< APPS / CAMERA / ROVER / ARM)──► ui_switch_to(...) + ui_gallery_destroy()
```
- **Centralized State (`GalleryUiState` in [ui_gallery.h](file:///D:/Cynexis/Firmware/Display/src/ui/ui_gallery.h)):** `filter`, `view`, `selected_id`, `selected_index`, `visible_count`, `total_count`, `wifi_connected`, `conn_state`, `sync_state`, `playback_state` (`IDLE..UNAVAILABLE`), `playback_pos_s`, `playback_dur_s`, `volume_pct`, `muted`, `download_state`, `download_pct`, `delete_confirm_open`, `info_open`.
- **Production (`GALLERY_UI_SIMULATION=0`, default):** 0 media items, `GAL_CONN_OFFLINE`, empty/offline card, unavailable actions disabled/guarded, no fabricated media or playback.
- **Simulation (`GALLERY_UI_SIMULATION=1`):** Deterministic 12-item fixture (8 photos, 4 videos), filtering, Prev/Next, 1s playback timer, seek bar, volume/mute UI, delete confirmation, simulated download progress, and simulated sync.

## 4. Memory Protection Strategy
- Zero full-screen (`153,600 B`) or 640×480 (`614,400 B`) framebuffers allocated.
- Bounded `GALLERY_MAX_ITEMS = 12` metadata array and 12 reusable grid card widgets (hidden/shown in-place on filter change).
- All timers (`toast_timer`, `sim_play_timer`, `sim_sync_timer`, `sim_dl_timer`) deleted and all static LVGL pointers nulled in `ui_gallery_destroy()`.
- `SCREEN_GALLERY` registered with `POLICY_LAZY` in [ui.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui.cpp).

## 5. Modified & Added Files
- [Firmware/Display/src/ui/ui_gallery.h](file:///D:/Cynexis/Firmware/Display/src/ui/ui_gallery.h) *(new)*
- [Firmware/Display/src/ui/ui_gallery.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui_gallery.cpp) *(new)*
- [Firmware/Display/src/ui/ui.cpp](file:///D:/Cynexis/Firmware/Display/src/ui/ui.cpp) *(registered `SCREEN_GALLERY` under `POLICY_LAZY`)*
- [Firmware/Display/convert_icons.py](file:///D:/Cynexis/Firmware/Display/convert_icons.py) *(aspect-ratio-preserving conversion + Gallery icon entries)*
- `Firmware/Display/src/ui/assets/*_icon.{c,h}` *(11 Gallery icon descriptors)*
- [Testing/test_gallery_ui_host.py](file:///D:/Cynexis/Testing/test_gallery_ui_host.py) *(new, 9 test methods covering all 16 GAL-1G cases)*

## 6. Verification & Build Results
- **Host Tests (`pytest Testing/test_ui_lifecycle_host.py Testing/test_gallery_ui_host.py -v`):** **13 passed** (`0.08 s`).
- **Firmware Build (`esp32dev_tcp_mitigation_heap`):** **SUCCESS** (`71.01 s`, `0` errors, `0` warnings in `ui_gallery.cpp`/`ui.cpp`).
  - **Static RAM:** `25.5%` (`83,608` B / `327,680` B)
  - **Flash:** `47.1%` (`1,483,017` B / `3,145,728` B)
  - **Baseline (`CAM-1G`):** `1,466,544` B (`SHA256: 778399B07665922C63D130F3A874A82390BE0943735D5145BF452F4B296343DF`)
  - **GAL-1 `firmware.bin`:** `1,489,600` B (`+23,056` B; `SHA256: C8764680C7C61C0714A12EEB06A2CF864F3ED8FDE46882CF0591C7FBD3734452`)
  - **GAL-1 `bootloader.bin`:** `17,536` B (`SHA256: 3D234A7471F67B013686DABD4DEE7C1FA915C9928463616A94BC9297ACF1ABF8`)
  - **GAL-1 `partitions.bin`:** `3,072` B (`SHA256: AAAE2888C5A6A348004B5B436F47ABB25AE32E72D9003902955A998EDA723EDD`)
- **Preserved Artifacts:** [Testing/Diagnostics/GAL-1/](file:///D:/Cynexis/Testing/Diagnostics/GAL-1) (`backup/`, `artifacts/`, `src/`, `tests/`, `logs/`).

## 7. GAL-1H Simulation Diagnostic & First-Boot Results
- **Diagnostic Build (`esp32dev_gal_1h_sim`, `-D GALLERY_UI_SIMULATION=1`):** **SUCCESS** (`82.99 s`, `0` errors)
  - **Static RAM:** `25.5%` (`83,608` B / `327,680` B) | **Flash:** `47.2%` (`1,484,441` B / `3,145,728` B)
  - **GAL-1H `firmware.bin`:** `1,491,024` B (`SHA256: 18EB49A1003DDB6D05EA17A7F510336FE3F4BCA745FE6D30DF483C1E41E3FF6E`)
  - **GAL-1H `bootloader.bin`:** `17,536` B (`SHA256: 3D234A7471F67B013686DABD4DEE7C1FA915C9928463616A94BC9297ACF1ABF8`)
  - **GAL-1H `partitions.bin`:** `3,072` B (`SHA256: AAAE2888C5A6A348004B5B436F47ABB25AE32E72D9003902955A998EDA723EDD`)
  - **Preserved Artifacts:** [Testing/Diagnostics/GAL-1H/](file:///D:/Cynexis/Testing/Diagnostics/GAL-1H)
- **Phase A–C First-Boot Verification (`COM5`, MAC `28:05:a5:e2:85:b8`):**
  - Upload (`upload.log`): `38.0 s`, `Hash of data verified`.
  - Wi-Fi connected (`192.168.137.96`), NTP synced (`Asia/Kolkata`), Home clock active, Microphone OFF by default (`rx_ovf=0`, `dma_fail=0`, `frm_g=0`), `heap=113,512` B, `min_heap=107,944` B, `dma=67,936` B (`>= 32,768`), `largest_dma=63,476` B (`>= 16,384`), zero unexpected resets or LVGL errors.

## 8. Remaining Limitations & Physical Validation Checklist (GAL-1H Phase D / GAL-1I Pending)
- Backend media retrieval, JPEG/MP4 decoding, cloud sync, real delete, and audio speaker output are not implemented in GAL-1.
- Physical TFT validation on `COM5` (layout alignment, touch feedback, scroll, DMA heap >= `32,768` B / largest DMA >= `16,384` B, and INMP441/AI assistant non-regression) is **pending explicit upload approval**.

