# CYNEXIS — Agent & GitHub Checkpoint Policy

## 1. GitHub Checkpoint Policy
1. **Dedicated Development Branches Only:**
   - Never commit or push experimental, unvalidated, or in-progress UI/firmware checkpoints directly to the stable branch (`main`), and never create stable release tags until physical hardware validation is complete and approved by the user.
   - Use feature/stage development branches (e.g., `dev/gal-1-gallery`) for checkpoints.
2. **No Destructive History Operations:**
   - Never force-push (`git push --force`), rewrite published Git history, or overwrite existing tags.
   - Never stash, reset, or discard unrelated uncommitted changes in the active working tree.
3. **Strict Exclusions (Never Commit):**
   - Credentials, Wi-Fi passwords, API keys, `.env` files, `*.secret`, `secrets.json`, `config.local.*`.
   - Build outputs and caches: `.pio/`, `*.bin`, `*.elf`, `*.hex`, `*.map`, `*.log`, `__pycache__/`, `.venv/`.
   - Large binary/reference archives (`*.zip`, `AI Models/`, `Photos/`, `Videos/`, `Recordings/`).
4. **Reproducibility Verification (`GIT-CP-02` Rule):**
   - Every checkpoint must be verified in an **isolated temporary `git worktree`** checked out at the pushed commit before declaring it reproducible.
   - Both host tests and target PlatformIO firmware builds (e.g., `esp32dev_tcp_mitigation_heap`, `esp32dev_gal_1h_sim`) must compile cleanly in the isolated worktree without relying on uncommitted files in the active working tree.
   - Firmware SHA256 hashes, sizes, and validation status must be recorded in the corresponding `docs/` report.
5. **Hardware & Baseline Preservation:**
   - Preserve verified rollback baselines (such as VA-4A.6 and CAM-1G) and never upload firmware to `COM5` without explicit user approval.
   - Keep `GALLERY_UI_SIMULATION=0`, `CAM_UI_SIMULATION=0`, `DEMO_UI_SIMULATION=0`, and `GLOVE_UI_SIMULATION=0` as production defaults; simulation flags belong in dedicated diagnostic PlatformIO environments only.

## 2. Immutable Firmware Preservation Policy
1. Never overwrite a hardware-validated firmware artifact.
2. Every new firmware build receives a unique artifact directory.
3. Record binary size, SHA256, environment, source commit, and build date.
4. Preserve bootloader, partition table, and application firmware.
5. Record the exact firmware uploaded to each ESP32 device.
6. Record device MAC, COM port, and upload verification result.
7. Distinguish hardware-validated, compiled-only, recovered, and rebuilt artifacts.
8. Verify rollback artifacts before every new firmware upload.
9. Never push sensitive flash backups, credentials, or raw binary archives to GitHub.
10. Preserve previous baselines when creating new checkpoints.

