# CYNEXIS — APP-INT-1 Integrated Application Firmware Preparation

**Date:** 2026-12-03  
**Branch:** `dev/app-int-1-validation` (branched from `origin/dev/glv-1-control-glove` @ `0f158f8a32de1395c0a4df96e3cabbddc705cb4e`)  
**Worktree:** `C:\Temp\wt_app1`  
**Hardware Status:** Compiled cleanly (`COM5` **NOT** flashed; awaiting explicit upload approval)

---

## 1. GLV-1 Safety Correction Summary
- Audited `Firmware/ControlGlove/control_glove/control_glove.ino` (`createArmCommand`): `GESTURE_FIST` commands `arm.gripper = 20` (close), `GESTURE_OPEN_HAND` commands `arm.gripper = 180` (open), and `GESTURE_POINT_UP`/`POINT_DOWN` move the elbow.
- Updated `Firmware/Display/src/system/glove_controller.cpp`:
  - `glove_controller_is_neutral()` requires `dir == GLV_DIR_NONE` in both `ROVER` and `ARM` modes, and `GLV_GEST_NONE` (`0x00`) in `ARM` mode (neither `FIST` nor `OPEN_HAND` is treated as neutral).
  - `recompute_inhibition()` enforces `control_inhibited = true` whenever an unsupported/invalid gesture is present.
- Updated `Firmware/Display/src/ui/ui_control_glove.cpp` safety hint from `"SET FIST (NEUTRAL) TO UNLOCK"` to `"SET NEUTRAL POSE (NO CMD) TO UNLOCK"`.

---

## 2. Integrated Diagnostic Environment (`esp32dev_apps_validation_sim`)
Extends `esp32dev_tcp_mitigation_heap` (preserving `CYNEXIS_HEAP_RING=1`, `INMP441_CAPTURE_RING_FRAMES=75`, `CYNEXIS_STATE_AWARE_TIMEOUT=1`, `STT_TX_*` timeouts) and enables all 4 verified UI simulation modes:
- `-D CAM_UI_SIMULATION=1`
- `-D GALLERY_UI_SIMULATION=1`
- `-D DEMO_UI_SIMULATION=1`
- `-D GLOVE_UI_SIMULATION=1`

Production defaults (`0` for all 4 flags) remain untouched in `ui_camera.h`, `ui_gallery.h`, `demo_controller.h`, and `glove_controller.h`.

---

## 3. Build Results & Binary Hashes

| Environment | Status | RAM | Flash | Binary Size | SHA256 |
| --- | --- | --- | --- | --- | --- |
| `esp32dev_tcp_mitigation_heap` | SUCCESS | 25.9% (`84888` / `327680` B) | 47.7% (`1500737` / `3145728` B) | `1507312` B | `7DD53078078A043629F4D11B538EC3ACBD35B4EB03A4D831D39945D8B3CE9B57` |
| `esp32dev_apps_validation_sim` | SUCCESS | 25.9% (`84888` / `327680` B) | 47.8% (`1502249` / `3145728` B) | `1508832` B | `A74BF0D7323BEBFAC4CF655FA375677A86B05734E2ACF0313B03FEE6A63133E8` |

Artifacts preserved in [D:\Cynexis\Testing\Diagnostics\APP-INT-1](file:///D:/Cynexis/Testing/Diagnostics/APP-INT-1).

---

## 4. Upload, Monitor & Rollback Commands (DO NOT RUN WITHOUT APPROVAL)

### Verify COM5 & MAC (`28:05:a5:e2:85:b8`)
```powershell
& "$env:USERPROFILE\.platformio\penv\Scripts\python.exe" "$env:USERPROFILE\.platformio\packages\tool-esptoolpy\esptool.py" --port COM5 read_mac
```

### Flash Integrated Diagnostic Firmware (`esp32dev_apps_validation_sim`, APP-INT-1D `A8102EB7...`)
```powershell
& "$env:USERPROFILE\.platformio\penv\Scripts\python.exe" "$env:USERPROFILE\.platformio\packages\tool-esptoolpy\esptool.py" --chip esp32 --port COM5 --baud 230400 write_flash -z --flash_mode dio --flash_freq 40m --flash_size 4MB 0x10000 "D:\Cynexis\Testing\Diagnostics\APP-INT-1D\artifacts\esp32dev_apps_validation_sim_firmware.bin"
```

### Serial Monitor (`115200` baud)
```powershell
& "$env:USERPROFILE\.platformio\penv\Scripts\python.exe" -m platformio device monitor --port COM5 --baud 115200
```

### Rollback to GAL-1H On-Disk Artifact (`1C2D6681...`, `1,492,336` B; note `18EB49A1...` `1,491,024` B was previously flashed per `GAL-1H/upload.log`)
```powershell
& "$env:USERPROFILE\.platformio\penv\Scripts\python.exe" "$env:USERPROFILE\.platformio\packages\tool-esptoolpy\esptool.py" --chip esp32 --port COM5 --baud 230400 write_flash -z --flash_mode dio --flash_freq 40m --flash_size 4MB 0x10000 "D:\Cynexis\Testing\Diagnostics\GAL-1H\artifacts\firmware.bin"
```

### Rollback to VA-4A.6 Verified Voice Baseline (`ECFB0C0B...`, `1,451,312` B)
```powershell
& "$env:USERPROFILE\.platformio\penv\Scripts\python.exe" "$env:USERPROFILE\.platformio\packages\tool-esptoolpy\esptool.py" --chip esp32 --port COM5 --baud 230400 write_flash -z --flash_mode dio --flash_freq 40m --flash_size 4MB 0x10000 "D:\Cynexis\Testing\Diagnostics\VA-4A.5.6\bins\firmware.bin"
```
