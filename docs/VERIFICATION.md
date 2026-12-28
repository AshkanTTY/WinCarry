# Verification

Steam and Windows-game execution remain unavailable. The original Wine/iOS host layer is incomplete; its connected x64/Wine/server diagnostic now passes. The evidence below applies to the launcher, file manager, and CPU diagnostics.

## Direct3D/process continuation: device diagnostics verified

The final `build/WinCarry-Direct3D-Process-Verified.xcresult` passed **three tests, zero failures**, on 2026-12-28. [Summary](evidence/iPhone-direct3d-process-tests.json). They cover native Vulkan GPU readback, normal-Wine console services followed by actual DXVK startup, and revision-4 PE/file-attribute execution. [GPU report](evidence/iPhone-vulkan-passed.json), [console revision 3](evidence/iPhone-process-services-passed.json), [observed DXVK boundary](evidence/iPhone-direct3d-boundary.json), [startup revision 4](evidence/iPhone-startup-revision4-passed.json).

Process 14580 verifies actual Vulkan GPU submission, fence completion and all 4,096 readback pixels on the Apple A15 GPU. [Every pixel matches the host GPU result](evidence/vulkan-device-pixels.log); [GPU screen](evidence/iPhone-vulkan-screen.png). The MoltenVK portability report advertises Vulkan 1.4.357, 4,096-byte push constants and shaderInt64, but lacks VK_EXT_depth_clip_enable and VK_EXT_transform_feedback required by stock DXVK 3. Native Vulkan does not require JIT and does not establish Windows Vulkan or Direct3D rendering.

Process 14582 independently verifies JIT, finite atomic waits, unnamed mutexes/semaphores, protected API-set resolution, genuine self process/thread handle queries and private read-only CreateFile operations. Actual DXVK D3D11 startup then reaches the missing Wine Vulkan native driver and stops cleanly. [Visible driver-boundary screen](evidence/iPhone-direct3d-boundary-screen.png). This is observed startup progress, not a successful D3D11 device or rendered frame. Process 14584 independently verifies JIT and revision-4 PE/file-attribute tests. General Windows, Direct3D and Steam availability remain false.

Seven process-service cases, four Direct3D-boundary oracles, 386 malformed API-set cases, native server/PE parsing sanitizers, repeated native GPU/output-guard checks and existing interactive/bitmap regressions pass. [Detailed implementation, commands and limitations](DIRECT3D_PROCESS.md). Review resolved the duplicated-semaphore WaitAll crash risk and test gaps. An isolated missing-loader null-call exposed the still-unimplemented general guest exception path; the real Vulkan loader now stops earlier at its explicitly unavailable driver, without claiming SEH recovery. Simulator compilation passes. Full product acceptance remains pending.

Initial attempts timed out while enabling automation before workload execution. Helper restart and the user's approval restored successful testing. Reports prove each recorded process/run; relaunching WinCarry does not preserve current-process JIT readiness.

## Automation reconnection: passed

On 2026-12-28, a fresh physical navigation/preferences test passed with one test and zero failures. [Result](evidence/iPhone-automation-resume-tests.json). Xcode launched the runner and controlled WinCarry without a new approval prompt. Simulator compilation also passed again. This test relaunches WinCarry; saved interactive/JIT reports below establish their recorded runs, not JIT readiness in the relaunched process.

## Interactive child GUI, input and Metal GDI: device verification passed

`build/WinCarry-Interactive-Verified.xcresult` passed **two tests, zero failures** on 2026-12-27: actual touch/on-screen text into the Wine child window, and cancel/keyboard-resize/restart followed by completed input. [Summary](evidence/iPhone-interactive-tests.json), [report](evidence/iPhone-interactive-passed.json), [current report](evidence/iPhone-interactive-current.json), [screen](evidence/iPhone-interactive-screen.png). Process 9232 records native JIT, interactive GUI verification, four input messages, eight completed Metal GDI commands, six device drawable presentations and no presentation error. [All 57,600 pixels match the host output](evidence/interactive-device-pixels.log).

Seven sanitized host cases, 300 GPU/CPU differential cases with 118 actual GPU commands, input-channel thread/lifetime tests and the older startup/window/bitmap regressions pass. Simulator compilation passes without claiming physical presentation. Review findings in message error returns and presentation-session identity are resolved; late current-run Metal errors invalidate current verification. [Implementation, limitations and commands](INTERACTIVE_GPU.md). Initial automation setup failed before workload execution; helper reset and the user's approval restored the final successful run.

This proves the fixed custom-child/input/Metal GDI path. Direct3D/general Windows/Steam availability stays false. It does not establish standard controls/fonts/desktop, comprehensive input/audio, arbitrary applications or game performance; full product acceptance remains pending.

## First Windows window and live display: device verification passed

`build/WinCarry-Wine-Window-Retry2.xcresult` passed **one test, zero failures**, on 2026-12-27. [Summary](evidence/iPhone-Wine-window-tests.json), [report](evidence/iPhone-Wine-window-passed.json), [screen](evidence/iPhone-Wine-window-screen.png) and [window pixels](evidence/iPhone-Wine-window.png). Wine user32 creates the original program's popup, FEX runs its window procedure and message loop, and the original software display path delivers its painted frame to the native UI. The report records native JIT, windowDiagnosticVerified=true and windowLiveFrames=1 in process 8855; general GUI/Windows runtime flags stay false. [Every pixel matches the host result](evidence/wine-window-device-pixels.log).

Seven normal and sanitized host cases check lifecycle, failed creation, invalid callbacks, bounded/coalesced posted messages, paint, nested destruction and rejection of hidden/failed/bitmap-only runs as window proof. PE pointer-discovery sanitizer tests and earlier startup/bitmap regressions pass; simulator compilation passes. [Full scope and commands](WINDOWING.md). The earlier automation initialization/trust attempts failed before workload execution; the requested retry passed and automation now works.

This is a fixed borderless popup with software drawing. General windows/controls/fonts/desktop, input, audio, accelerated graphics, process scheduling/persistence, Steam and the game remain unfinished. Full product acceptance remains pending.

## Software bitmap and Windows event services: device verification passed

The final run `build/WinCarry-Wine-Graphics-Services-Final.xcresult` passed **two tests, zero failures** on the iPhone 13 Pro Max: normal Wine console with real event queries/handle duplication, and original software-DIB graphics through Wine win32u and FEX. [Summary](evidence/iPhone-Wine-graphics-services-tests.json), [services](evidence/iPhone-Wine-services-passed.json), [bitmap report](evidence/iPhone-Wine-bitmap-passed.json), [System screen](evidence/iPhone-Wine-bitmap-screen.png), and [guest bitmap](evidence/iPhone-Wine-bitmap.png). Native JIT is independently verified in each process. Windows GUI and general runtime availability remain false.

[Every one of the 57,600 phone pixels matches](evidence/wine-graphics-device-pixels.log) the independently checked host capture. Negative host tests reject absent flush, wrong exit and unknown graphics calls without image publication. The original adapter, software raster and real server sanitizer checks pass; existing startup/rollback/error regressions pass. The final simulator build passes after adding unavailable-service counterparts for the new device-only server APIs. A review-found dynamic syscall-name lifetime issue was fixed with reference-stable storage and checked through the sanitized DLL-loading path before the final phone rerun. [Implementation, commands and limits](SOFTWARE_GRAPHICS.md).

This verifies a fixed memory-surface preview and restricted event/handle semantics. It does not verify user32 windows, display presentation, message queues, input, audio, accelerated graphics, waits, arbitrary applications, guest threads/child processes, persistent prefix operation, Steam or the game. Full product acceptance remains pending.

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

That earlier increment stopped Wine's own loader at **NtQuerySystemInformation**. The newer console continuation is recorded below. `UnavailableWindowsRuntime` remains selected for Steam and user executables.

PE parsing tests under ASAN/UBSAN now cover malformed TLS directories, templates, index storage, and callbacks. [Guest memory sanitizer results](evidence/guest-memory-startup.log) cover commitment/protection/cleanup and injected commit failure rollback. [FEX cleanup regression](evidence/fex-startup-exception-recovery.log) still returns 42 after a failed initialization.

The expanded startup diagnostic passed on the physical iPhone: [device report](evidence/iPhone-PE-startup-passed.json), [one passing Xcode test](evidence/iPhone-PE-startup-tests.json), and [screenshot](evidence/iPhone-PE-startup.png). Full capture: build/WinCarry-Wine-Startup-Final.xcresult. The test runner is trusted and working, including the StikDebug confirmation/handoff. Full product acceptance remains pending.

The fixture also opens real Wine registry keys and object directories, checks missing names, invalid handles/output pointers, and closes them. [Server sanitizer results](evidence/wine-server-startup-sanitizers.log) cover 20 repeated event/key/directory sessions with stable CWD and descriptor counts. At that revision, registry values, prefix-file loading/saving, and persistence were unavailable; the continuation adds bounded memory-only value operations.

## Wine startup services and normal console continuation

[Host regressions](evidence/wine-console-host-regressions.log) pass the expanded PE/DLL workload, read-only-image controlled stop, explicit unknown system/Unix calls, confined FIFO/symlink rejection, section quota reuse, and a normal Wine-loaded Win32 console program exiting 42. [The console trace](evidence/wine-console-host.log) records actual `NtContinue` and both self-termination phases after Win32 API checks. Early HLT, malformed context, mismatched RIP, and exit code zero all fail the success oracle.

[Server sanitizers](evidence/wine-console-server-sanitizers.log) pass 20 repeated process/thread/event/token/key/value sessions, thread enumeration and self-termination, stable CWD/descriptors, storage-identity rejection, and dispatcher-lifetime recovery. [PE parser](evidence/wine-console-pe-sanitizers.log), [guest VM](evidence/wine-console-memory-sanitizers.log), and [FEX cleanup](evidence/wine-console-fex-cleanup.log) checks pass. The simulator build passes at build/SimulatorWineStartup.

The original Windows workload additionally tests 4 KiB image protections sharing a 16 KiB host page, adjacent writable output buffers, mapped DLL execution/remapping, executable-thunk rewrite/cache invalidation, section/view lifetime, real NLS conversion/normalization and quota reuse, memory-only registry values, tokens, thread enumeration, and WOW64/debug-port queries.

The restarted [physical run passed two tests with zero failures](evidence/iPhone-Wine-console-tests.json): normal Wine console and expanded revision-3 startup/service diagnostics. [Console report](evidence/iPhone-Wine-console-passed.json), [startup report](evidence/iPhone-startup-revision3-passed.json), [console screenshot](evidence/iPhone-Wine-console.png), and [startup screenshot](evidence/iPhone-startup-revision3.png) preserve the evidence. Full result/captures: build/WinCarry-Wine-Console-Retry.xcresult. The reports have separate app process IDs and independently verified JIT. The earlier pending-unlock run ended with canceled runner authentication; retry succeeded after the phone was unlocked.

The console proof is fixed and synchronous. It does not validate general context restoration, exception delivery, arbitrary user applications, persistent prefix storage, guest child processes, GUI/graphics, audio, input, Steam, or the game. General runtime availability stays false.

## Remaining product acceptance

General Wine process loading, FEX/ARM64EC integration, process/server support, prefix initialization, display/graphics, audio, input, Steam login/install, and the licensed Drunken Goddess Reflux device test remain unfinished. No game compatibility or performance claim is made.

The previews in docs/previews/ and build/PCVulkan-0.1.0-unsigned.ipa predate the rename and current changes; they are historical artifacts.
