# HOSHIZORA RGB Control Center

Pure native Windows x64 lighting control center (**Direct3D 11 + Direct2D / DirectComposition**, zero Electron, zero WebView, zero third-party vendor DLLs), distributed as a **Single-File Portable Executable (`Hoshizora.exe`)**.

---

## Key Features

- **True Single-File Portable (`Hoshizora.exe` only):** All UI fonts, animated cosmic backdrop, component catalog, and hardware control modules are embedded directly inside `Hoshizora.exe` and verified in-memory at runtime.
- **Portable Configuration:** User preferences and themes are saved cleanly beside the executable in `user-data\`.
- **Universal Device Engine & 2D Spatial Canvas:** Unified spatial mapping and real-time lighting effects for GPU RGB, DRAM, motherboard ARGB, and USB ARGB hubs.
- **Built-In Portable Auto-Updater:** Secure HTTPS TLS 1.2+ manifest checks with SHA-256 verification and atomic single-file swap preserving `user-data\`.

---

## Download & SHA-256 Verification

1. Download **`Hoshizora.exe`** (or **`Hoshizora-<version>-portable.zip`**) from the [Releases](https://github.com/NDhigh/Hoshizora_Project/releases) page.
2. Verify the downloaded binary's SHA-256 checksum against the official `*.sha256` file attached to the same release:
   ```powershell
   Get-FileHash .\Hoshizora.exe -Algorithm SHA256
   ```
3. Double-click **`Hoshizora.exe`** to launch. Note that DRAM SMBus and motherboard boot-recovery options require Administrator elevation (`PawnIO` driver) when enabled by the user.

---

## Third-Party Notices

See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) and [COPYING.LGPL-2.1](COPYING.LGPL-2.1).