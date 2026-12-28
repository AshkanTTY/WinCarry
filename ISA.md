# WinCarry intended behavior

## Scope

Build an iOS launcher that runs the user's licensed Windows games locally.
Test device: iPhone 13 Pro Max, A15, 6 GB RAM, iOS 26.0.
First title: Drunken Goddess Reflux, Steam app 4150720.

## Reference

The user requested Steam Big Picture and an emergency Windows desktop for
installing extra launchers. Valve's own Steam UI is the functional reference;
no custom visual design has been approved yet.

## Criteria

- [ ] Local execution uses a real Windows compatibility runtime, not streaming.
- [ ] The launcher exposes Steam Big Picture.
- [ ] The launcher exposes a fallback desktop in the same persistent environment.
- [ ] Users can install an additional Windows launcher through that desktop;
      compatibility is determined by actual device tests.
- [x] Automatic StikDebug activation is optional and persisted.
- [x] Disabling automatic activation does not claim to disable the runtime's JIT requirement.
- [x] Launch errors explain missing runtime, JIT, or installation prerequisites.
- [ ] The licensed test game is installed through Steam and tested on the device.
- [ ] A device test records startup, rendering, audio, input, memory stability,
      and returning to the launcher.

## Decisions

- Application name: WinCarry (user confirmed).

- Build an original launcher. No code from Madeira, Playport, or other launchers.
- Wine and FEX may be direct dependencies with required attribution (user confirmed).
- Validate runtime execution before claiming the application can play games.
- Steam credentials and game files come from the user's own Steam session.
- Initial graphics and resolution settings remain provisional until device testing.

## Status

Runtime bring-up: Wine console/services, interactive child GUI/Metal GDI and native Vulkan GPU work verified on iPhone. Actual DXVK startup reaches the missing Windows Vulkan driver. Direct3D rendering, general Windows/Steam runtime and complete product acceptance remain pending.

## Direct3D and process continuation

Scope: original host integration, inline tier 2. Extend actual Wine object synchronization before scheduling guest threads or child processes. The user approved credited DXVK and MoltenVK dependencies; no graphics availability flag changes without actual Windows API rendering and device evidence.

- [x] Non-alertable finite single/multiple-object waits use Wine's actual atomic wait operation, including auto-reset consumption, WaitAll behavior, rights and invalid handles. Eval: native Wine-server cases and an original Windows workload through FEX; no query/reset approximation.
- [x] Unnamed mutex/semaphore creation, query and release preserve Wine's ownership, recursive counts, overflow and access checks. Eval: native server and normal Win32 wait/release/error fixtures; no guest scheduling claim.
- [x] Wait deadlines are bounded, use monotonic relative timing, and reject unsupported indefinite/alertable modes without leaving a server wait queued. Eval: finite timeout, invalid input, and subsequent request/repeated-session cleanup tests under sanitizers.
- [x] Process-service additions run through normal Wine initialization on the physical phone before being recorded as device verified. Eval: console fixture, same-process diagnostic report and physical UI test; general threads/child-process support remains unavailable until separately proven.
- [x] Direct3D work records the selected implementation, actual executed API path and first unsupported boundary; neither library presence nor a Metal GDI result establishes Direct3D rendering. Eval: build/import inspection and Windows diagnostic with explicit rendering/failure evidence.
- [x] Direct3D DLL initialization can query basic/full attributes inside the existing private read-only runtime without escaping it or opening special files. Eval: normal Wine loader trace and Windows positive/missing/invalid-pointer/symlink/FIFO fixtures.
- [x] Approved graphics dependencies are pinned, integrity checked, and credited without importing another launcher's host code. Eval: official release hashes, PE/framework inspection, bundled notices and reproducible preparation command.
- [x] MoltenVK executes an original Vulkan image clear and GPU-to-buffer readback on the physical device, reporting actual adapter capabilities and DXVK requirements honestly. Eval: exact pixels, completed GPU fence, native report and device UI test; this alone must not enable Direct3D or Steam.
- [x] Normal Wine startup receives a structurally validated, read-only API-set namespace from the pinned Wine schema, allowing genuine API-set DLL imports to resolve. Eval: malformed namespace parser cases and a real API-set LoadLibrary/export workload through Wine/FEX; no hardcoded contract-to-DLL shortcuts.
- [x] Duplicating the current process/thread pseudo-handles produces genuine Wine handles with tracked query rights and invalidation on close. Eval: normal Windows duplicate/query/limited-rights/close fixture; no child-process scheduling claim.
- [x] NtCreateFile opens existing files inside the admitted read-only runtime and rejects writes/creation without changing host files. Eval: normal Win32 OPEN_EXISTING/read, create denial and invalid output tests; prefix persistence remains unavailable.
- [x] A separate Direct3D startup check runs actual DXVK device creation to the missing Windows Vulkan-driver boundary and stops cleanly, without claiming rendering success. Eval: sanitized host negative oracle and physical report/UI test; unrelated failures cannot satisfy the observed-boundary flag.

Continuation diagnostic verification: passed on iPhone, 2026-12-28. build/WinCarry-Direct3D-Process-Verified.xcresult records three tests and zero failures. Native Vulkan GPU proof (PID 14580) verifies a completed submission/fence and all 4,096 pixels; real Wine console revision 3 and DXVK startup (PID 14582) verify JIT, finite waits, mutexes/semaphores, API-set resolution, genuine self handles, read-only file operations and a clean stop at the missing Wine Vulkan driver. PE/file-attribute revision 4 independently passes with JIT (PID 14584). Reports/screens are under docs/evidence/iPhone-{vulkan,process-services,direct3d-boundary,startup-revision4}*. Seven process-service cases, four Direct3D-boundary oracles, 386 API-set parser cases, actual GPU/output-guard checks, server/PE sanitizers and older interactive/bitmap regressions pass; simulator compilation passes. The checker found and resolved WaitAll alias underflow and fixture gaps, then found no remaining concrete blocker in the final scoped code review. User approval restored automation after setup timeouts. DXVK 3 still lacks two MoltenVK prerequisites (depth_clip_enable, transform_feedback), and the Windows Vulkan ABI driver bridge remains unimplemented. General guest exception recovery, threads/child processes, persistent prefix, Steam/game startup and full product acceptance remain pending. Native GPU proof and observed DXVK startup are not Direct3D rendering acceptance. See docs/DIRECT3D_PROCESS.md and docs/VERIFICATION.md.

Automation reconnection: passed on iPhone, 2026-12-28. A fresh navigation/preferences UI test passed, one test and zero failures; docs/evidence/iPhone-automation-resume-tests.json. The runner launched and controlled WinCarry without a new approval prompt. Simulator compilation passed again. This recheck relaunches the app, so the saved interactive/JIT report remains historical proof rather than current-process JIT readiness.

## Interactive GUI and Metal increment

Scope: original host/UI integration, inline tier 2; existing System diagnostics remain the reference. Extend actual Wine user32/win32u execution to parent/child windows, focus/capture and external input. Add original Metal GDI raster operations and Metal presentation. This is not Direct3D/Vulkan compatibility or Steam acceptance; the general launch backend remains unavailable.

- [x] Owned child windows expose correct geometry and basic focus/capture behavior through the admitted Wine GUI services. Eval: original Windows parent/child fixture, message counters and invalid/stale handle cases.
- [x] Native touch and keyboard events reach guest window procedures through a bounded cancellable input channel; waiting for input does not block the native UI. Eval: host channel/cancellation tests, Windows event/coordinate assertions and physical automated touch/text input.
- [x] Metal executes admitted GDI fill/copy raster operations with validated storage, clipping and overlap semantics. Eval: GPU-versus-CPU pixel comparisons, invalid-input tests and actual Windows GPU command counters; failure cannot be reported as GPU success.
- [x] A native Metal surface presents the interactive window output and routes input using the displayed content rectangle. Eval: signed device test, completed Metal presentation count, live screenshot and per-process diagnostics; no Direct3D/Steam availability claim.

Interactive diagnostic verification: passed on iPhone, 2026-12-27. build/WinCarry-Interactive-Verified.xcresult records two tests, zero failures: actual tap/text input, and cancel/keyboard-resize/restart followed by completed input. Current and saved reports match process 9232 and run 630D5B64-538C-43CA-B9B1-44EF72810954, interactiveGUIVerified=true, input messages=4, Metal GDI commands=8, drawable presentations=6, native JIT verified, no presentation error; Direct3D/general GUI/runtime availability remain false. Final captures/reports are under docs/evidence/iPhone-interactive-*. Every one of 57,600 device pixels matches the verified host output. Seven host cases pass with the original adapter under ASAN/UBSAN; 300 GPU/CPU differential cases execute 118 actual GPU commands and pass; bounded input-channel cancellation/lifetime tests and existing startup/window/bitmap regressions pass. Simulator compilation passes with device-only drawable verification excluded there. Review found and resolved GetMessage error/WM_QUIT confusion and stale presentation callbacks; submission-time callbacks carry run identity, new runs clear textures, current-run Metal errors invalidate current verification. The checker found no remaining blocker. Automation setup timeouts occurred before workload execution; helper reset and the user's phone approval restored testing. Full product, standard controls/fonts/dialogs, general input/GUI, Direct3D, Steam and game acceptance remain pending.

## Earlier Windows window and display increment

Scope: original host integration, inline tier 2. Use the pinned Wine PE libraries, actual guest window procedures, an owned bounded message queue and a native surface. The existing System screen is the reference. Steam/general application support stays unavailable until independently demonstrated.

- [x] Build the directly dependent Wine user32/GDI DLL set reproducibly and trace actual GUI initialization through the normal Wine loader. Eval: original GUI executable, bounded host trace and explicit next unsupported boundary.
- [x] Create and destroy owned Windows classes/windows with bounded names, dimensions, handles and validated guest pointers. Eval: original GUI workload and invalid/duplicate/stale-handle cases.
- [x] Deliver creation, posted, paint and destruction messages to guest window procedures translated by FEX, and honor WM_QUIT. Eval: guest-side lifecycle/message counters, callback trace and negative callback/pointer tests through FEX.
- [x] Present a window-owned software surface in the native app through an original display integration. Eval: host pixels, signed device build, physical screen capture and stored per-process report; memory-only bitmap success cannot satisfy window proof.

Window diagnostic verification: passed on iPhone, 2026-12-27. build/WinCarry-Wine-Window-Retry2.xcresult records one test, zero failures. docs/evidence/iPhone-Wine-window-passed.json records windowDiagnosticVerified=true, nativeJITVerified=true, windowLiveFrames=1 in process 8855. Captures: iPhone-Wine-window-screen.png and iPhone-Wine-window.png; all 57,600 pixels match the verified host window image (wine-window-device-pixels.log). Seven host positive/negative cases pass both normally and with original-adapter ASAN/UBSAN. PE metadata pointer discovery tests and earlier startup/bitmap regressions pass; simulator compilation passes. The scoped checker reviewed the merged callback/display implementation and negative fixtures and found no remaining concrete blocker. The first phone attempts failed during automation setup/trust before executing the workload; the requested fresh retry succeeded. General GUI/Steam flags remain false. This covers a fixed borderless popup, its single-threaded message/lifecycle path and software display, not a desktop, arbitrary Windows applications, input/audio, accelerated graphics, threads/child processes, or full product acceptance.

Owned shared metadata supports GUI-library startup: the pinned ntdll's unique aligned writable non-code 0x7ffe0000 data pointer is rebound to an owned read-only page. Missing/duplicate/RO/code/unaligned pointer cases are checked; clocks refresh at admitted NT boundaries. The host PAGEZERO range is untouched. Arbitrary direct fixed-address shared-page reads and continuous shared-page timing remain outside this diagnostic's support. Optional guest alias queries report actual absence of guest RX/RW aliases. Guest Sleep admits non-alertable relative intervals up to one second; no general waits/scheduling claim is made.

The window DLL build also links Wine's bundled libpng/zlib. Their original notice texts are copied verbatim into the existing bundled license list; corresponding direct dependency credits remain in THIRD_PARTY_NOTICES.md. Resource-only inclusion is checked in the signed app bundle.

## Software graphics bring-up increment

Scope: inline tier 2 under the Development skill. Start with a bounded Wine win32u memory-surface path; full window management, Direct3D/Vulkan/Metal translation, audio and Steam remain separate unfinished work. The existing System diagnostic layout is the native UI reference. No other launcher's driver code is admitted.

- [x] Build and stage the pinned Wine AMD64 win32u DLL and import library reproducibly without editing dependency sources. Eval: build command and machine/import inspection.
- [x] Bind dynamically mapped win32u system calls to the original host boundary, preserving explicit unsupported stops and gateway capacity checks. Eval: normal Wine loader runs an original graphics executable; an unknown graphics call stops by name.
- [x] Provide bounded memory DC, 32-bit BI_RGB DIB, brush selection and clipped raster operations with real handle ownership and cleanup. Eval: Windows pixel/stride/orientation/selection/deletion/error fixtures through Wine/FEX; sanitizer coverage for the software raster core.
- [x] Capture an actual guest-rendered surface only after successful graphics calls, verified Wine startup and process exit; expose it in the existing System diagnostic flow without enabling general Windows launches. Eval: host output pixels, negative no-flush/wrong-exit checks, native build and physical diagnostic capture when the phone is available.
- [x] NtQueryEvent reports the real Wine server event type and state with access/length/pointer validation. Eval: native repeated-session tests and an original Win32 event/handle workload through the normal Wine loader.
- [x] NtDuplicateObject duplicates existing server-owned handles within the admitted process using Wine's access checks, and rejects unsupported close-source/cross-process behavior explicitly. Eval: shared-event state after closing the original handle, reduced-rights and stale-handle negative tests; no private file/section handles are falsely duplicated.

Software graphics verification: passed on iPhone, 2026-12-26. Evidence: docs/evidence/iPhone-Wine-graphics-services-tests.json records two tests and zero failures; iPhone-Wine-services-passed.json records normalWineConsoleVerified=true with service revision 1; iPhone-Wine-bitmap-passed.json records softwareBitmapVerified=true. Native JIT verified in each independent app process. Captures: docs/evidence/iPhone-Wine-bitmap-screen.png and iPhone-Wine-bitmap.png; every one of the 57,600 pixels matches the host capture (wine-graphics-device-pixels.log). Host positive/negative/startup regressions and original adapter, raster and real-server sanitizer checks pass. Simulator build passes after adding explicit unavailable counterparts for the new device-only server APIs. Review found a dynamic gateway-name reference lifetime issue; reference-stable storage fixes it, sanitized DLL loading passes, and the final physical run includes that fix. The same scoped checker reviewed the merged fix and new event/duplication paths and found no remaining blocker. General Windows/GUI availability remains false; full user32/display, input/audio, accelerated graphics, waits, persistence, threads/child processes, Steam/game and product acceptance remain pending. No full product completion is claimed.

Device CPU diagnostic acceptance: passed, 2026-12-26. The user ran the corrected build on the iPhone and reported x64 returned 42. The app independently records native JIT verified and FEX result 42 in docs/evidence/iPhone-FEX-passed.json. This acceptance covers the diagnostic only; Steam/Windows execution remains unavailable.

## Runtime and manual-install increment

- [x] Fetch Wine and FEX directly as credited library dependencies; do not copy another launcher's application or host-driver code.
- [x] Native JIT support checks this app's development-signing state and debugger state.
- [x] StikDebug requests target this bundle and PID, and never infer JIT success from opening its URL.
- [x] Automatic JIT acquisition respects the saved toggle; manual acquisition remains available.
- [x] A bounded executable-memory probe establishes actual readiness before a runtime launch.
- [ ] Users can copy individual installers and complete folders into a persistent inbox visible in Files.
- [x] Users can browse the shared Windows C: storage and move imported items to another directory there.
- [x] Users can create a named shortcut to an executable in C:, with a working directory and argument list.
- [ ] Shortcuts persist across relaunch and start their executable directly, without first opening desktop.
- [ ] All file operations stay inside app-managed Windows storage, reject escaping paths, and preserve source files on copy failure.
- [x] Old library JSON remains readable after introducing shortcuts.
- [ ] A real linked Wine/FEX backend starts Steam on the physical iPhone.
- [ ] Drunken Goddess Reflux is installed through the user's Steam account and tested on the physical iPhone.

### Scope decisions

- The user's request authorizes copying files from Files; import defaults to copy so the original remains intact. Moving within C: is an explicit separate action.
- Direct upstream library ports may be evaluated with their authors' attribution. Another launcher's app and host integration are excluded.
- The current launcher layout is the reference for the additional native screens.
- A dependency checkout or JIT-only probe is not evidence that Windows execution works.

## First build acceptance criteria

- [x] Original SwiftUI application builds for iOS. Evidence: unsigned ARM64 device build succeeded.
- [x] Big Picture, desktop, and game actions report runtime prerequisites honestly. Evidence: unavailable backend test and simulator Big Picture alert.
- [x] Automatic JIT preference persists without claiming JIT is optional for execution. Evidence: persistence unit test and relaunch UI test.
- [ ] Local Windows game folders can be imported and listed persistently.
- [x] PE header inspection rejects malformed headers, DLLs, and unsupported architectures. Evidence: executable fixture tests.
- [x] A launch is held when its backend or JIT prerequisite is missing. Evidence: core prerequisite tests.
- [x] Documentation distinguishes the native foundation from a functioning Windows runtime. Evidence: README and docs/RUNTIME.md.

## Wine host integration increment

- [x] Reproduce Wine build tools and Windows DLL builds directly from the pinned Wine source. Eval: tools/build_wine.py probe and pe; LLVM inspection reports ARM64 and ARM64X output.
- [x] Compile original iOS host code against the iPhone SDK without depending on another launcher's host code. Eval: signed device build.
- [x] Validate and map PE images, apply supported relocations, and reject malformed or unsupported images before executing them. Eval: original PE fixture and malformed-image tests.
- [x] Run an original Windows ARM64 PE diagnostic against a real Wine DLL API, while keeping the general Windows backend unavailable. Eval: docs/evidence/iPhone-Wine-loader-passed.json, RtlCompareMemory checks passed and result 42.
- [x] Keep Steam launch unavailable until its required runtime services exist. Eval: launch prerequisite test.
- [x] Recheck the previously blocked physical UI-test runner. Eval: build/WinCarry-Runner-Recheck.xcresult, one physical navigation/preferences test passed.

- [ ] Finish normal Wine DLL/process initialization, TEB/PEB/TLS, exceptions, and FEX/ARM64EC bridging. Eval: original x64 Windows API program running on the physical iPhone.
- [ ] Replace desktop server bootstrap/process assumptions with original iOS integration. Eval: native Wine Unix library build and server protocol workload.

Wine loader diagnostic acceptance: passed on physical iPhone, 2026-12-26, build/WinCarry-Wine-Loader-Handoff.xcresult and docs/evidence/iPhone-Wine-loader-passed.json. This is restricted diagnostic acceptance, not full product acceptance.

## Verification evidence

## Process/server and x64 Wine increment

- [x] Run Wine's real server request dispatcher inside the application, with bounded request transfers and explicit session cleanup, without a desktop bootstrap service. Eval: request/reply test over an app-owned transport on macOS and iOS.
- [x] Create and clean up a Windows process/thread session against that server. Eval: real Wine init and synchronization protocol requests with returned NTSTATUS and process/thread IDs.
- [x] Load original x64 PE code and a Wine DLL in one FEX execution context. Eval: x64 executable calls a Wine API and returns its expected result on the physical iPhone.
- [x] Reject unsupported native services and incomplete process launches without marking Steam available. Eval: negative protocol/launch checks and device diagnostics.
- [x] Leave the original dependency source checkouts unmodified; maintain original host adaptations in the project. Eval: clean dependency status and reproducible overlay/build scripts.

Process/server diagnostic acceptance: passed on the iPhone, including invalid-pointer rejection and the storage identity fix. Evidence: docs/evidence/iPhone-Wine-process-tests.json and iPhone-Wine-process-passed.json; build/WinCarry-Wine-Process-Final.xcresult retains the test capture. Normal Wine process initialization and Steam acceptance remain pending.

## Current verification evidence

## Process environment and DLL initialization increment

- [x] Construct a bounded guest TEB/PEB/process-parameter environment and install the guest GS base without changing the iOS host thread register. Eval: x64 Windows program validates its own thread/process structures under FEX.
- [x] Provide tracked guest virtual memory services with explicit protection and allocation checks. Eval: Wine heap API workload, negative address/range tests, and allocation cleanup checks.
- [x] Load dependent DLLs, initialize static TLS, and execute callbacks/entry points in dependency order, with reverse cleanup on failure. Eval: original multi-DLL x64 startup fixture and failing-attach fixture.
- [x] Exercise Wine startup code with the mapped main image registered in the PEB, and record unsupported services by name instead of silently returning success. Eval: startup trace and device diagnostic distinguish a full Wine startup from restricted PE initialization.
- [x] Continue holding Steam unavailable until actual process startup and its required service set pass. Eval: runtime prerequisite test and device report.

## Earlier verification evidence

- Swift package: 16 tests passed, 0 failures.
- Signed iOS ARM64 device build: passed; installed and opened on the iPhone 13 Pro Max.
- Simulator: 3 UI tests passed, 1 physical-only test skipped; build/WinCarry-Files-Final.xcresult.
- Physical iPhone: native JIT and original FEX x64 diagnostic passed, returning 42. docs/evidence/iPhone-FEX-passed.json.
- Mac harness: same original FEX adapter returned 42. docs/evidence/fex-host-smoke.log.
- Physical Wine PE loader: one automated test passed with native JIT and the original Windows ARM64 API workload returning 42. docs/evidence/iPhone-Wine-loader-tests.json.
- Diagnostic fixes: initialize guest GDT/code segment and provide the mapped executable range.
- The Mac FEX guard-page protection warning remains a portability issue; full runtime allocation is unverified.
- Folder import: implemented; real Files-provider import acceptance remains pending.
- Shortcuts: creation, persistence, direct program request, and relocation tested; actual Windows execution remains blocked by the missing host runtime.
- Visual design approval and complete product acceptance remain pending. See docs/VERIFICATION.md.

Startup robustness evals: malformed TLS directories and callbacks fail before execution; FIFO/symlink file opens reject promptly inside a private temporary fixture root. Commands: tools/test_pe_loader.py and tools/test_startup_host.py.

- [x] Open registry keys and object directories through Wine's real server in an isolated, memory-only namespace; propagate missing-name/invalid-handle errors and reject invalid guest pointers. Eval: Windows startup fixture and repeated server session test; no host registry files or CWD changes. Persistence and value updates remain unavailable.

Process environment diagnostic verification: passed on physical iPhone, 2026-12-26. Evidence: docs/evidence/iPhone-PE-startup-passed.json, iPhone-PE-startup-tests.json, and iPhone-PE-startup.png; full test/capture in build/WinCarry-Wine-Startup-Final.xcresult. One test, zero failures. Native JIT and the original success/rollback fixtures pass, including server-backed key/directory opens. This is restricted diagnostic verification; full product acceptance remains pending.

Mac startup regressions pass: normal custom PE bootstrap, DLL failure rollback, protected-ntdll stop at NtDeleteKey, and temporary FIFO/symlink rejection. Real Wine startup stops explicitly at unsupported NtQuerySystemInformation after actual key lookup; normal Wine initialization and Steam remain unavailable. Sanitized guest memory, malformed TLS parser, and 20 repeated server/event/key/directory session checks pass. Simulator build passes. Independent scoped checker found no remaining blocker after the fixes; allocation/transport fault injection for the new variable payload and registry persistence are not established.

## Wine startup services continuation

- [x] NtQuerySystemInformation supplies bounded Wine build/host metadata and basic information about the admitted guest environment; rejects invalid guest pointers and short buffers, and names unsupported classes explicitly. Eval: x64 Windows success/short-buffer/invalid-pointer fixture through FEX, then the physical startup test.
- [x] Continue Wine's own loader beyond system-information queries using actual host/server semantics, recording the next unsupported boundary without claiming full startup. Eval: bounded host startup trace and targeted Windows API fixtures for each newly admitted service.
- [x] Maintain a milestone roadmap that distinguishes verified phone behavior from incomplete normal Wine startup, GUI services, Steam, and game acceptance. Eval: docs/ROADMAP.md agrees with current evidence and backend availability.

Decisions for this increment: keep the current original launcher and host integration; do not modify dependency sources. Extend the existing NT gateway. The guest is currently one thread with a 128 MiB allocation budget, 16 KiB host pages, and 64 KiB allocation granularity. System basic information describes this admitted environment, not a claim to expose all iPhone RAM or cores. Unsupported classes stop with their class number; no synthetic success for unimplemented services.

- [x] Token opens and TokenUser queries use Wine server-owned tokens, preserve SID structure and guest pointer rebasing, and reject short/invalid output buffers or invalid handles. Eval: repeated server tests plus x64 Windows fixture on host and phone. Other token classes stay explicit unsupported boundaries.

- [x] NtCreateKey creates/opens real Wine registry objects in the memory-only namespace, reports new/existing disposition, bounds payloads, and rejects unsupported class/security/options. Eval: repeated server and Windows relative-key creation/open tests; registry persistence remains unimplemented.

- [x] Virtual-memory queries preserve allocation base/initial protection across page-protection splits, and ProcessImageInformation reports validated main PE metadata. Eval: split-region regression, PE metadata fixture, Windows query checks, and real Wine loader trace past module registration.

- [x] Initialize the guest activation-context/static Unicode TEB state and route missing Wine Unix dispatch through an explicit named guest boundary rather than a null pointer. Eval: Wine activation-context query, malformed/writable-data export tests, controlled Unix-call fixture, and bounded real-loader regression. No Unix service is claimed from installing this boundary.

- [x] Reproduce the AMD64 kernel32/kernelbase/API-set DLL build from pinned Wine and stage it separately from the restricted fixture bundle. Eval: tools/build_wine.py base and machine/import inspection; compilation alone never enables Steam.

- [x] Wine debug output reads validated bounded guest buffers and writes to the app diagnostic stream, with a per-process byte budget. Eval: valid/invalid Unix debug-write fixture and real Wine missing-DLL message; other Unix functions stop explicitly.

- [x] The private read-only filesystem reports the optional FSCTL_GET_OBJECT_ID request as unsupported without host device I/O, allowing Wine to use its documented fallback. Eval: Windows status/I/O-status fixture and base-DLL loader trace reaching image-section support. Other control codes remain named unsupported stops.

- [x] Create/query/map/unmap bounded private AMD64 SEC_IMAGE sections from already-open runtime files; preserve section/view lifetime and image memory identity, without native execution or arbitrary host mappings. Eval: x64 file-to-image fixture including invalid inputs, handle-close/view survival, query/protection/unmap, and bounded Wine base-DLL loader trace.

- [x] Map pinned Wine locale/case/codepage data read-only into tracked guest memory, expose an explicit en-US guest locale, and cleanly unmap it. Eval: NLS pointer/size/error fixtures, real Wine case/codepage conversion, and loader trace past locale initialization; no host locale is misreported.

- [x] Enumerate actual Wine server threads for the admitted process, validate returned handles for basic thread queries, and keep Wine-owned TLS startup separate from the custom fixture TLS setup. Eval: first/next/closed-handle Windows enumeration test and bounded normal-loader trace. No thread creation/scheduling is claimed.

- [x] FEX discovers newly mapped executable image ranges through the original host adapter, while rejecting unmapped/non-executable ranges. Eval: execute an original function from a dynamically mapped DLL, then the normal Wine loader trace.

- [x] ProcessWow64Information reports no WOW64 environment for the admitted AMD64 process, with correct length and pointer handling. Eval: Windows positive/short/invalid-output checks and real loader progress.

- [x] Image map/unmap and image protection changes invalidate FEX code/range caches before guest execution resumes. Eval: remap original DLL functions returning different values and bounded loader regression; use the library cache APIs without dependency edits.

- [x] Track 4 KiB SEC_IMAGE protection regions independently inside 16 KiB host pages; preserve each region's old protection, merge only native permissions, and honor logical protections in NT buffers and FEX executable lookup. Eval: adjacent code/data protection regression, output buffers in a writable neighboring 4 KiB image page, and normal Wine loader execution. Direct guest data fault fidelity within a mixed host page remains outside current acceptance.

- [x] Time-zone system-information classes 93/102 describe the explicit UTC guest configuration with valid names, lengths and disabled daylight rules. Eval: Windows structure/short-buffer tests and Wine startup trace. Guest locale/timezone defaults are not claims about the iPhone settings.

- [x] Query and set bounded registry values through Wine's real memory-only registry, with correct partial/full/basic information headers, required lengths, short-buffer results, rights and invalid-handle errors. Eval: repeated native server tests and x64 Windows round-trip/error fixtures; persistence remains unavailable.

- [x] ProcessDebugPort reports zero for the admitted process with no Windows debugger; the host JIT helper is not misreported as a guest debugger. Eval: Windows query/error checks and loader trace.

- [x] Normal Wine startup places its initial CONTEXT on the owned guest stack, leaves import resolution/TLS initialization to Wine, and reaches an original Win32 console entry point through a restricted integer/control-state NtContinue handoff. Eval: bounded host console test and physical proof before claiming that path works on iPhone. Exceptions/general context switching remain unimplemented.

- [x] Self process termination uses the real Wine server lifecycle, permits DLL shutdown before final guest stop, records the requested exit code, and never exits/signals the native iOS process. Eval: repeated native sessions and original Win32 console exit 42 through Wine. Other processes/threads remain unimplemented.

- [x] System exposes a separate fixed Wine Win32-console diagnostic, serializes it with other native diagnostics, and stores its verified result separately from general runtime availability. Eval: physical UI test and same-process JSON; existing launcher design remains the reference.

- [x] Console success requires a completed FEX stop, the configured initial continuation, an actual process-exit record with code 42, and no unsupported call; early HLT/zero return, wrong exit codes and malformed startup contexts cannot pass. Eval: host-only fault injection modes plus zero-exit console negative fixture.

Continuation status: host verification passed for the expanded service fixture and Wine's own loader running the original Win32 console through ExitProcess(42). Evidence: docs/evidence/wine-console-host.log and wine-console-host-regressions.log. Negative checks reject early HLT without exit, invalid context flags/RIP, wrong exit code, missing base DLLs, unknown system/Unix calls, and unsafe file inputs. Native server, guest memory and PE parser sanitizers and FEX cleanup checks passed; simulator compilation passed. The scoped checker reviewed and resolved live-quota, 4 KiB output-alias, and success-oracle findings, and found no remaining blocker in its final fix review.

The expanded physical run at build/WinCarry-Wine-Console.xcresult is waiting for the phone to be unlocked. Do not infer console/section/NLS device acceptance from the earlier revision-2 phone test. Unchecked continuation criteria requiring phone proof remain open; full product acceptance and Steam/game execution remain pending. The original UI and host integration remain ours; tracked Wine/FEX dependency sources are unchanged.

Physical continuation verification: passed on iPhone 13 Pro Max, 2026-12-26. build/WinCarry-Wine-Console-Retry.xcresult records two passing tests and zero failures. Separate saved reports retain each app process's actual result: docs/evidence/iPhone-Wine-console-passed.json (normalWineConsoleVerified=true, exit 42) and iPhone-startup-revision3-passed.json (expanded PE/service test). Captures: iPhone-Wine-console.png and iPhone-startup-revision3.png; summary: iPhone-Wine-console-tests.json. Native JIT verified in both reports; windowsRuntimeAvailable remains false. Earlier pending-unlock notes describe the earlier attempt, which ended in canceled runner authentication; the restarted run completed successfully. Verification covers the fixed diagnostics and first Win32 console path, not full product or Steam/game acceptance.
