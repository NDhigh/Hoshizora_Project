# STOP — DO NOT RUN THE THREE COPIED BETA 11 EXECUTABLES

`dist/HoshizoraSetup-x64.exe`, `dist/Uninstall.exe`, and `dist/Hoshizora-AudioFix-Candidate.exe` are stale Beta 11 files. They are not Beta 12 deliverables. Do not launch them, install from them, or use them to remove an installation. They remain in `dist` because deletion was blocked by policy. Beta 12 build inputs do not include these files.

# HOSHIZORA 0.3.0-beta.12 — RAM/Luma parity diagnostic branch

Status: **Phase 0 prepared; offline/mock verification only. Not hardware-qualified and not an installer release.** This isolated Beta 12 copy is based on Beta 11 and exists to collect project-owned diagnostics for the Lexar RAM optical failure. Read `HOSHIZORA_BETA12_RAM_LUMA_PARITY_DIRECTIVE.md`, `report/BETA12_RAM_LUMA_PARITY_REPORT.vi.md`, and `report/RAM_R1_PROPOSAL.vi.md` before use.

## RAM finding

The owner reports that LumaRGB controls the same two Lexar DIMMs. Beta 11 enumerated DRAM0/DRAM1 (raw/accepted 2/2) but the owner's static red 20% / 15-second Production trial was an optical FAIL. The owner associates that trial with the latest Beta 11 trace. It records `ready-binding-no-color` at tick 14443593 and a second RAM `pre-init-uninit` at 14458671, a 15078 ms interval. The initial ready marker precedes later color frames; the trace has no submit/OFF/park timestamps, frame-read count, optical state, or effective worker identity. Timing correlates indirectly with the 15-second hold but does not prove the second initialization was OFF or that park caused the failure.

Beta 12 adds project-owned trace and bridge instrumentation plus opt-in diagnostic modes R1/R2/R3. All modes require explicit environment selection, a writable measured session, and a matching RAM target scope. They are not enabled by default. No Beta 12 physical RAM test has been run.

## Safety and evidence

- Do not run R1, R2, or R3 until the owner approves that specific step and launches it. Use the proposal's stop conditions. R3 initializes the GPU module as a declared side effect but sends output only to RAM.
- A transport acceptance or bridge read is not proof of visible LEDs. Record owner optical observation separately.
- No vendor DLL patch, unknown SMBus/HID writes, CTIIO service/ACL change, fan/PWM operation, or Luma service/profile synchronization is part of this branch.
- `report/evidence/BETA11_LATEST_SDK_TRACE.log` is an unchanged copy of the Beta 11 trace. New S1-S3 runtime evidence can only be generated during an approved owner-run session.

## Offline build

Toolchain: repository-local Zig 0.15.2. From this directory, run `tools/build.ps1 -Configuration Release` in PowerShell, then `tools/Finalize-Beta12-RamParity.ps1 -Configuration Release`. The build creates Beta 12 GUI/service/session binaries and runs offline/mock fixtures; it does not start the SDK or issue hardware writes. Finalization records source, fixture, binary and archived-trace hashes. Build logs and fixture hashes are stored under `report/logs/final-build-Release`. The proprietary iGame SDK is not bundled in Beta 12 `dist`; a future owner-approved trial must explicitly point to a licensed external vendor directory.

This branch has no Beta 12 installer. `dist` still contains copied installer, uninstaller, and AudioFix executables from Beta 11; they are stale and must not be run or represented as Beta 12 deliverables. The inherited installer tooling is pinned to Beta 10 and is not a Beta 12 package path. Existing service/pipe identity in the inherited source is not a qualified isolated installation configuration. Do not install or run this branch as a background service.

## Result labels

- **Static-read:** source or binary structure; not runtime proof.
- **Runtime trace:** process/bridge/SDK logging; not optical proof.
- **Owner optical observation:** visible device state reported by the owner.
- **PASS/FAIL:** scoped to the explicit criterion and binary used; transport acceptance never substitutes for optical PASS.
