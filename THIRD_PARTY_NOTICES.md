# Third-Party Notices & Attributions

- **HOSHIZORA 0.3.0-beta.19** distributes no proprietary vendor SDKs or drivers. Standard portable packages ship as a single self-contained executable (`Hoshizora.exe`, embedding project binaries, bundled fonts/assets, and the open-source `SmbusI801.bin` module under `COPYING.LGPL-2.1`).
- Optional system display/hardware runtimes already installed by Windows/GPU drivers (such as NVIDIA display drivers) are accessed through public system/driver interfaces without bundling vendor software.
- Direct hardware backends (NVAPI GPU I2C, SMBus DRAM via PawnIO, ASRock USB HID, Nollie USB HID, Lian Li Strimer Plus V2 HID, and Coolmoon/HID LampArray) are original C++17 implementations written against public/documented protocol behavior and open protocol references such as [OpenRGB](https://github.com/CalcProgrammer1/OpenRGB) (GPL-2.0-or-later; referenced at protocol level without copying GPL code).
- Module `SmbusI801.bin` and accompanying `COPYING.LGPL-2.1` (from [namazso/PawnIO.Modules](https://github.com/namazso/PawnIO.Modules)) are licensed under the **GNU Lesser General Public License v2.1 or later (LGPL-2.1-or-later)** and execute separately inside the `PawnIO` kernel driver via an independent `DeviceIoControl` (IOCTL) interface.
- Toolchain note: Built with the Zig/LLVM/MinGW toolchain ([ziglang.org](https://ziglang.org/download/)), which is only required when compiling from source.
- Private UI Fonts (`assets/fonts/`), loaded strictly in-process via DirectWrite / GDI `FR_PRIVATE`:
  - **HarmonyOS Sans** (`HarmonyOS_Sans_Regular.ttf`, `HarmonyOS_Sans_Medium.ttf`, `HarmonyOS_Sans_Bold.ttf`) — Huawei HarmonyOS Sans License.
  - **Azonix** (`Azonix.otf`) — Mixo / Freeware.

Microsoft Win32 reference documentation: [WASAPI loopback](https://learn.microsoft.com/en-us/windows/win32/coreaudio/loopback-recording), [Named Pipe Security](https://learn.microsoft.com/en-us/windows/win32/ipc/named-pipe-security-and-access-rights), [Service Session Isolation](https://learn.microsoft.com/en-us/windows/win32/services/service-changes-for-windows-vista).
