# HOSHIZORA `0.3.0-beta.17` (`Hoshizora_Phase2A`)

Native C++17 RGB Control Center built on **Direct3D 11 + DXGI FLIP_SEQUENTIAL + Direct2D / DirectComposition**, zero third-party vendor DLLs, and a modular service/UI architecture.

---

## Architecture Overview

- `src/core/` — Application identity, portable paths, settings/profile storage, startup helper, and HTTPS/SHA-256 portable auto-updater.
- `src/ipc/` — Named-pipe client/server protocol between GUI, background service, and elevated/session helpers.
- `src/lighting/` — Effect engine, 2D spatial matrix compositor, capability routing, and frame pacing.
- `src/backends/` — Native C++17 hardware drivers and protocol adapters (NVIDIA NVAPI I2C, PawnIO SMBus DRAM, ASRock HID, Nollie/NOS USB HID, Lian Li Strimer Plus V2, Coolmoon/HID LampArray).
- `src/apps/` — GUI host orchestration, lighting service engine, session helper, and startup/update applier.
- `src/ui/` — Crystal Glass Win32 + Direct3D 11 / Direct2D UI (`HarmonyOS Sans` + `Azonix`), Device Discovery, Lighting Studio, Beyond The Lightning RGB Horizon (2D Spatial Canvas), Diagnostics, and Personal Universe Settings.
- `assets/` — Icons, Win32 manifests/resources, private fonts (`assets/fonts/`), `update-channel.json`, backdrop video, and JSON component catalog (`assets/catalog/components/`).
- `third_party/pawnio/` — Open-source `SmbusI801.bin` (`LGPL-2.1-or-later`) and `COPYING.LGPL-2.1`.

---

## Building & Running (Windows x64 / Zig 0.15.2)

Run PowerShell from `Hoshizora_Phase2A/`:

1. **Build offline test targets (`dist/`):**
   ```powershell
   powershell -NoProfile -ExecutionPolicy Bypass -File tools\build\build.ps1 -Configuration Release
   ```
2. **Build standalone `dist-system/` and `dist-portable/` packages:**
   ```powershell
   powershell -NoProfile -ExecutionPolicy Bypass -File tools\build\Build-Runnable.ps1 -Configuration Release
   ```
3. **Run parity & GUI self-test suite:**
   ```powershell
   powershell -NoProfile -ExecutionPolicy Bypass -File tools\testing\Test-Beta13-Parity.ps1 -Configuration Release
   ```
4. **Package a portable release archive (`report/release/`):**
   ```powershell
   powershell -NoProfile -ExecutionPolicy Bypass -File tools\packaging\Build-UpdateRelease.ps1
   ```
5. **Run Portable Mode:**
   Launch `dist-portable\Hoshizora.exe` (or run `tools\packaging\Start-Portable-LiveTrial.ps1` in an elevated PowerShell when testing background service startup). User configuration and themes persist in `dist-portable\user-data\`.

---

## Safety & Verification Notes

- Offline/mock test suites validate IPC, rendering, update verification, and routing without touching live hardware LEDs.
- Third-party attributions and font licenses are documented in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
