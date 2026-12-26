# Verification

Steam and Windows-game execution remain unavailable. The original Wine/iOS host layer is incomplete; its connected x64/Wine/server diagnostic now passes. The evidence below applies to the launcher, file manager, and CPU diagnostics.

## Physical-device CPU execution: passed

The corrected build was installed and opened on the connected iPhone 13 Pro Max. The user enabled JIT through StikDebug and ran the x64 diagnostic, reporting: “x64 probe returned 42: Windows execution remains untested”.

The app report independently confirms:

- Native JIT verified: true.
- FEX linked: true.
- x64 probe returned 42.
- TXM present; development signed.
- Windows runtime available: false.
- Device OS: iOS 27.0 (24A437).

Evidence: [device report](evidence/iPhone-FEX-passed.json), recorded 2026-12-26T05:11:21Z. This proves execution of the original six-byte x64 workload through FEX on the phone. It does not establish Windows API compatibility, general executable loading, or game performance.

Reports are written to Documents/PCVulkan/diagnostics.json. The corrected build also preserves last-verified-JIT.json after a successful native proof, including its process ID, so an app restart cannot erase historical evidence. A previous process's report does not establish JIT readiness for the current process.

## Diagnostic crash correction

The user reported that Run x64 FEX diagnostic crashed the iPhone app. The same adapter crashed in the standalone ARM64 Mac harness. Debugging that reproduction identified a missing guest segment table; the adapter now initializes its own GDT/code segment. Its executable-range callback was also corrected to describe the actual workload mapping. The successful iPhone retest follows those corrections; the original iPhone crash stack was not retrieved.

The corrected adapter also returns 42 on the Mac using the original workload `mov eax, 42; hlt`. Reproduce with:

    python3 tools/build_runtime.py host-smoke

Captured execution: [Mac diagnostic log](evidence/fex-host-smoke.log). FEX still logs a code-buffer guard-page mprotect failure on the Mac. The tiny workload passes despite that warning; page-size/protection behavior needs investigation before the allocator supports a general runtime. Dependency source trees remain unmodified.

## Wine host loader increment: passed on device

The original PE loader maps a directly built Wine ARM64 ntdll DLL and an original Windows ARM64 executable, applies DIR64 relocations, resolves its import, and runs calls to Wine's RtlCompareMemory. The executable checks equal buffers, a partial mismatch, and zero length, then returns 42.

- [Device diagnostic](evidence/iPhone-Wine-loader-passed.json): native JIT verified, Wine loader returned 42, Windows runtime available false.
- [Physical UI-test result](evidence/iPhone-Wine-loader-tests.json): one test passed. Build/WinCarry-Wine-Loader-Handoff.xcresult retains the full test and screen attachment.
- [Mac harness](evidence/wine-host-smoke.log): the same loader and Wine API workload returned 42.
- python3 tools/test_pe_loader.py: mapping, relocations, imports, exports, malformed fixtures and all truncated prefixes passed under ASAN/UBSAN.
- Review caught a negative-test oracle problem: unresolved imports could hide the intended validation failure. Fixed by supplying a successful resolver to those mutation cases; the sanitizer tests passed again.
- Regression: the existing FEX x64 Mac workload still returns 42 after adding the shared diagnostic lock.
- Wine ARM64X ntdll also compiled, and LLVM inspected its output as COFF-ARM64X. It is not bundled or accepted by the restricted loader yet.

This test does not initialize Wine's DLL entry points, TLS/TEB/PEB, exceptions, server, or Windows processes, and does not execute x86 through Wine. The general Windows backend remains unavailable. The experimental Unix build reaches an unsupported macOS bootstrap header; see [remaining host work](WINE_HOST.md).

## Connected x64 Wine/server increment: passed on iPhone

The [final device report](evidence/iPhone-Wine-process-passed.json) records native JIT verified and wineServerAndX64Verified=true. The [physical Xcode result](evidence/iPhone-Wine-process-tests.json) has one passing test with zero failures. The full attachment is in build/WinCarry-Wine-Process-Final.xcresult.

An original Windows AMD64 executable now runs through FEX, calls Wine's AMD64 RtlCompareMemory implementation, and calls five NT services through original WinCarry gateways to the real embedded Wine server. It checks event creation, query, signal, reset, close, STATUS_INVALID_HANDLE, invalid output pointers, and unsupported named-object requests. It returns 42 on the phone and in the [Mac combined test](evidence/fex-wine-process-host.log).

[Server sanitizer evidence](evidence/wine-server-sanitizers.log) covers 20 repeated process/thread-object sessions, event lifecycles, stable CWD and descriptor count, storage-directory mismatch rejection, and injected dispatcher-driven thread destruction followed by recovery. The review identified and repaired thread-reference lifetime, FEX exception cleanup, and storage-identity validation issues. [FEX failure recovery](evidence/fex-exception-recovery.log) confirms hook restoration and subsequent execution returning 42.

This remains a restricted host boundary. It does not run Wine's normal process/DLL initialization, create a TEB/PEB, execute arbitrary files, schedule Windows threads, or supply the full Windows API set. The general backend still reports windowsRuntimeAvailable=false. The separate ARM64EC path remains unfinished. Steam has not been launched.

## Native app and file manager

- The signed ARM64 WinCarry device build succeeded, installed, and opened. The existing bundle ID and Documents/PCVulkan path preserve user data.
- 16 Swift package tests passed. Coverage includes launch prerequisites, PE inspection, persistence, corrupt-store protection, staged imports, path validation, folder moves, and shortcut relocation.
- Three simulator UI tests passed, with the physical-only diagnostic skipped. Evidence: build/WinCarry-Files-Final.xcresult. These exercise navigation/JIT preferences, persistent shortcut creation, and moving a folder while preserving its shortcut. The simulator is an iPhone 13 Pro Max profile running iOS 17.0; these tests validate native UI only.
- An independent read-only review identified corrupt-library overwrite and noncanonical shortcut-relocation issues. Both were repaired and rechecked.
- Real Files-provider import and user acceptance of the complete manual-install flow remain pending. Imported executables cannot execute until Wine host integration exists.
- The developer-trust block is resolved. [The physical runner recheck](evidence/iPhone-runner-recheck.json) passed navigation/preferences on the iPhone.
- The first Wine device test waited at StikDebug's explicit Enable and Run Script confirmation. The next returned to WinCarry too quickly. The final test accepts that specific request, gives the helper time to attach, returns to WinCarry, and passes. These handoff failures are distinct from developer trust.

## Process/DLL startup increment: passed on physical iPhone

The [startup regression log](evidence/wine-startup-regressions.log) records successful original PE startup, dependency TLS and DLL lifecycle, failed-attach rollback, a controlled stop after making ntdll read-only, and nonblocking FIFO/symlink rejection. The fixture calls Wine's real heap implementation and tests virtual-memory output alias rejection, process/thread identity, file reads and metadata, and deliberate unaligned access through FEX. Special files exist only in a temporary synthetic fixture directory.

The separate real Wine loader test stops explicitly at **NtQuerySystemInformation**. That expected diagnostic failure is not full Wine initialization. `UnavailableWindowsRuntime` remains selected for Steam and user executables.

PE parsing tests under ASAN/UBSAN now cover malformed TLS directories, templates, index storage, and callbacks. [Guest memory sanitizer results](evidence/guest-memory-startup.log) cover commitment/protection/cleanup and injected commit failure rollback. [FEX cleanup regression](evidence/fex-startup-exception-recovery.log) still returns 42 after a failed initialization.

The expanded startup diagnostic passed on the physical iPhone: [device report](evidence/iPhone-PE-startup-passed.json), [one passing Xcode test](evidence/iPhone-PE-startup-tests.json), and [screenshot](evidence/iPhone-PE-startup.png). Full capture: build/WinCarry-Wine-Startup-Final.xcresult. The test runner is trusted and working, including the StikDebug confirmation/handoff. Full product acceptance remains pending.

The fixture also opens real Wine registry keys and object directories, checks missing names, invalid handles/output pointers, and closes them. [Server sanitizer results](evidence/wine-server-startup-sanitizers.log) cover 20 repeated event/key/directory sessions with stable CWD and descriptor counts. Registry values, prefix-file loading/saving, and persistence remain unavailable.

## Remaining product acceptance

General Wine process loading, FEX/ARM64EC integration, process/server support, prefix initialization, display/graphics, audio, input, Steam login/install, and the licensed Drunken Goddess Reflux device test remain unfinished. No game compatibility or performance claim is made.

The previews in docs/previews/ and build/PCVulkan-0.1.0-unsigned.ipa predate the rename and current changes; they are historical artifacts.
