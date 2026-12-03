# CYNEXIS — Firmware Artifact Manifest

**Updated:** 2026-12-03  
**Policy:** See [AGENTS.md](../AGENTS.md) Section 2 (Immutable Firmware Preservation Policy).

| Milestone / Artifact | Classification | Environment | Size (Bytes) | SHA256 | Preserved Path (Local) | COM5 / Validation Status |
| --- | --- | --- | --- | --- | --- | --- |
| **VA-4A.6** (`VA-4A.5.6`) | Hardware-Validated | `esp32dev_tcp_mitigation_heap` | `1,451,312` | `ECFB0C0BD051C3910668D15EE70B2EF97451152A867CE413110B7C3FC7D46F2F` | `Testing/Diagnostics/VA-4A.5.6/bins/firmware.bin` | Verified on `COM5` (`28:05:a5:e2:85:b8`); primary rollback |
| **VA-4A.5 Baseline** | Hardware-Validated (Prior) | `esp32dev_tcp_mitigation_heap` | `1,450,176` | `642DD39FDABA1528A324189AFFCD9CBFED764982DD9752C9312C894F218973ED` | `Testing/Diagnostics/VA-4A.6/rollback/mitigation_heap_firmware.bin` | Prior rollback preserved before VA-4A.6 |
| **CAM-1G** | Compiled-Only | `esp32dev_tcp_mitigation_heap` | `1,466,544` | `778399B07665922C63D130F3A874A82390BE0943735D5145BF452F4B296343DF` | `Testing/Diagnostics/CAM-1G/artifacts/firmware.bin` | Compiled; not flashed |
| **GAL-1** | Compiled-Only | `esp32dev_tcp_mitigation_heap` | `1,489,600` | `C8764680C7C61C0714A12EEB06A2CF864F3ED8FDE46882CF0591C7FBD3734452` | `Testing/Diagnostics/GAL-1/artifacts/firmware.bin` | Compiled; not flashed |
| **GAL-1H (Flashed)** | Flashed (Pre-APP-INT-1) | `esp32dev_gal_1h_sim` | `1,491,024` | `18EB49A1003DDB6D05EA17A7F510336FE3F4BCA745FE6D30DF483C1E41E3FF6E` | *(Original `.bin` missing from disk; see `GAL-1H/upload.log`)* | Flashed to `COM5`; physical validation pending |
| **GAL-1H (Recovered)** | Recovered (Flash Read) | `esp32dev_gal_1h_sim` | `1,491,024` | `D78D6C4602EFF0AE276BD3B4AF0F33DC3097A5424B4FBF890CD8EAC8F9741189` | `Testing/Diagnostics/APP-INT-1B/recovery/GAL-1H_recovered.bin` | Read from `COM5` `0x10000`; SHA differs from `18EB49A1...` (not labeled original) |
| **GAL-1H (On-Disk)** | Rebuilt | `esp32dev_gal_1h_sim` | `1,492,336` | `1C2D66817EDBC43BDD558EF8720244DE52AA2CA40AA91626CF12B8BD858E32B9` | `Testing/Diagnostics/GAL-1H/artifacts/firmware.bin` | Rebuilt on disk; not flashed |
| **GLV-1** | Compiled-Only | `esp32dev_glv_1h_sim` | `1,507,520` | `CE64F2A4B53A008206C43B7439AB6DC1AC17F578FFA381EF2A5B637B95469BB9` | `Testing/Diagnostics/GLV-1/artifacts/esp32dev_glv_1h_sim_firmware.bin` | Compiled at `0f158f8`; not flashed |
| **APP-INT-1 (Prod)** | Compiled-Only | `esp32dev_tcp_mitigation_heap` | `1,507,312` | `7DD53078078A043629F4D11B538EC3ACBD35B4EB03A4D831D39945D8B3CE9B57` | `Testing/Diagnostics/APP-INT-1/artifacts/esp32dev_tcp_mitigation_heap_firmware.bin` | Compiled at `428eb3b`; not flashed |
| **APP-INT-1 (Diag)** | Compiled-Only | `esp32dev_apps_validation_sim` | `1,508,832` | `A74BF0D7323BEBFAC4CF655FA375677A86B05734E2ACF0313B03FEE6A63133E8` | `Testing/Diagnostics/APP-INT-1/artifacts/esp32dev_apps_validation_sim_firmware.bin` | Compiled at `428eb3b`; superseded by APP-INT-1C |
| **APP-INT-1C (Prod)** | Compiled-Only | `esp32dev_tcp_mitigation_heap` | `1,507,840` | `2CDB5B58CEDD1412E85C511AD6CF1D0A82F6660379C714E1E3B36F730620D0BA` | `Testing/Diagnostics/APP-INT-1C/artifacts/esp32dev_tcp_mitigation_heap_firmware.bin` | Compiled (`ui_control_glove.cpp` reference redesign); not flashed |
| **APP-INT-1C (Diag)** | Compiled-Only | `esp32dev_apps_validation_sim` | `1,509,312` | `56FF3F93AD29047C219D9674B3B663323BD09D84AD76A7F47D8E69BD60251F70` | `Testing/Diagnostics/APP-INT-1C/artifacts/esp32dev_apps_validation_sim_firmware.bin` | Compiled (`ui_control_glove.cpp` reference redesign); superseded by APP-INT-1D |
| **APP-INT-1D (Prod)** | Compiled-Only | `esp32dev_tcp_mitigation_heap` | `1,507,808` | `375C2CDC8B5A85275893EAC72D053FE0580AB0F7ED4A495736D8723CD7FF958E` | `Testing/Diagnostics/APP-INT-1D/artifacts/esp32dev_tcp_mitigation_heap_firmware.bin` | Compiled (ROVER/ARM/STATUS bottom nav icons); not flashed |
| **APP-INT-1D (Diag)** | Compiled-Only | `esp32dev_apps_validation_sim` | `1,509,280` | `A8102EB71CB77C0B0493DB7B46EB82085DC5B363B6E87D1EB98A562281ED8305` | `Testing/Diagnostics/APP-INT-1D/artifacts/esp32dev_apps_validation_sim_firmware.bin` | Compiled (ROVER/ARM/STATUS bottom nav icons); superseded by SH-1 |
| **SH-1 (Prod)** | Compiled-Only | `esp32dev_tcp_mitigation_heap` | `1,515,200` | `6891F32EBAF6E82FA0405976514BB9065F1EBBE15A6ED5F40047F8CDA1A67C59` | `Testing/Diagnostics/SH-1/artifacts/esp32dev_tcp_mitigation_heap_firmware.bin` | Compiled (`STATUS_UI_SIMULATION=0`, Status Glove App); not flashed |
| **SH-1 (Diag)** | Compiled-Only | `esp32dev_apps_validation_sim` | `1,516,832` | `281F148063A7B8FCCAEF6CF258BA04C2163CE08697D8243684F5B3B86FB6156A` | `Testing/Diagnostics/SH-1/artifacts/esp32dev_apps_validation_sim_firmware.bin` | Compiled (5-app diag incl. Status Glove App); superseded by ALR-1 |
| **ALR-1 (Prod)** | Compiled-Only | `esp32dev_tcp_mitigation_heap` | `1,520,000` | `2C1F70CF7E22D80D047FE6298D6E0733FF4B4095C63B9BC539DC7D5631614779` | `Testing/Diagnostics/ALR-1/artifacts/esp32dev_tcp_mitigation_heap_firmware.bin` | Compiled (`ALERTS_UI_SIMULATION=0`, Alerts App); not flashed |
| **ALR-1 (Diag)** | Compiled-Only | `esp32dev_apps_validation_sim` | `1,522,416` | `C67E3C7E968807241015BBC2F39721B5F619AEA9F113E1B262F32A279DE3B6A2` | `Testing/Diagnostics/ALR-1/artifacts/esp32dev_apps_validation_sim_firmware.bin` | Compiled (6-app diag incl. Alerts App); ready for `COM5` upload |

## Shared Bootloader & Partition Table (`esp32dev` / `huge_app.csv`)
- `bootloader.bin` (`0x1000`): `17,536` bytes | SHA256 `3D234A7471F67B013686DABD4DEE7C1FA915C9928463616A94BC9297ACF1ABF8`
- `partitions.bin` (`0x8000`): `3,072` bytes | SHA256 `AAAE2888C5A6A348004B5B436F47ABB25AE32E72D9003902955A998EDA723EDD`
