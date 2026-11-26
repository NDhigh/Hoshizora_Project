# HOSHIZORA BETA 10 — MANDATORY RAM & PCB HARDWARE VALIDATION ADDENDUM

Priority: P0 — Mandatory. Owner instruction received 2026-11-04 (Asia/Saigon).
Applies to HOSHIZORA_BETA10_DIRECTIVE.md. This addendum overrides any reading of its execution phases that would serialize unrelated GPU, PCB, RAM or Installer work.

## ASRock PCB — Early Hardware Acceptance

1. Revalidate controller identity and physical PCB LED mapping using current evidence.
2. Verify the known command path, target isolation and ownership.
3. Complete the safety prerequisites for static Lighting.
4. Present a concrete per-device proposal to the Project Owner under Section 11.
5. After approval, execute PCB acceptance through the Beta 10 production runtime immediately; GPU, Lexar and Installer completion are not prerequisites.
6. Record transport result, owner optical observation, Stop/Release and restoration classification separately.

Historical binding or optical results are context only and never Beta 10 Hardware PASS.

## Lexar ARES RGB — Real SDK Diagnostics and Binding

1. Diagnose both Lexar ARES modules through the real SDK runtime, including SDK/ENE initialization and dependencies.
2. Capture raw controller enumeration and genuine available error codes.
3. Distinguish SDK failure, discovery failure, ownership conflicts and mapping failure.
4. Compare against a verified vendor control path when appropriate evidence exists.
5. Complete real controller binding if the supported method permits it.
6. Verify which real RGB target addresses the two DIMMs; SMBIOS records alone do not establish RGB controllers.
7. Once binding and target validation are valid, present a concrete RAM Lighting proposal under Section 11.
8. After approval, validate physical RAM Lighting during Beta 10.

If raw controller count remains zero, never invent phantom controllers or send unverified commands to force PASS. Report confirmed findings, hypotheses not excluded and the next technical step. Diagnostic progress is separate from binding and optical acceptance.

## Independent Execution

Run independently wherever no technical dependency exists:

- Colorful GPU Deadline/Release Verification.
- ASRock PCB Physical Lighting Validation.
- Lexar SDK Enumeration Recovery.

A GPU fault does not automatically block PCB/RAM. Lexar enumeration failure does not block ASRock. Installer completion does not block independent Lighting Hardware Acceptance. Unrelated mock tests are not a reason to postpone hardware acceptance.

## Mandatory Separate Results

ASRock PCB report must contain Binding Result, Physical Target Validation, Optical Result (or specific NOT RUN/BLOCKED reason), Stop/Release and Restoration Classification.

Lexar RAM report must contain SDK Initialization Result, Raw Controller Count, Root-cause Findings, Controller Binding Result and Physical Lighting Result when eligible.

Coolmoon or GPU PASS cannot substitute for either device.

## Hardware Safety and Completion

No unknown HID/SMBus writes, firmware modification or Fan PWM changes. Every physical test follows the Hardware Acceptance Contract and its owner-approved scope. If Computer Use is blocked by product policy, prepare valid manual acceptance; do not bypass policy.

Beta 10 must pursue real PCB lighting evidence and resolve Lexar binding toward physical validation. Do not defer to Beta 11 merely because independent software tests remain in development.

**ASRock: Validate the real PCB lighting.**

**Lexar: Resolve the controller binding and validate physical lighting when ready.**

**HOSHIZORA — ONE UNIVERSE. EVERY LIGHT.**
