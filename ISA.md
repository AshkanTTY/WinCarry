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

Native launcher and CPU diagnostic in progress; complete product acceptance pending.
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

- [ ] NtQuerySystemInformation supplies bounded Wine build/host metadata and basic information about the admitted guest environment; rejects invalid guest pointers and short buffers, and names unsupported classes explicitly. Eval: x64 Windows success/short-buffer/invalid-pointer fixture through FEX, then the physical startup test.
- [ ] Continue Wine's own loader beyond system-information queries using actual host/server semantics, recording the next unsupported boundary without claiming full startup. Eval: bounded host startup trace and targeted Windows API fixtures for each newly admitted service.
- [ ] Maintain a milestone roadmap that distinguishes verified phone behavior from incomplete normal Wine startup, GUI services, Steam, and game acceptance. Eval: docs/ROADMAP.md agrees with current evidence and backend availability.

Decisions for this increment: keep the current original launcher and host integration; do not modify dependency sources. Extend the existing NT gateway. The guest is currently one thread with a 128 MiB allocation budget, 16 KiB host pages, and 64 KiB allocation granularity. System basic information describes this admitted environment, not a claim to expose all iPhone RAM or cores. Unsupported classes stop with their class number; no synthetic success for unimplemented services.

- [ ] Token opens and TokenUser queries use Wine server-owned tokens, preserve SID structure and guest pointer rebasing, and reject short/invalid output buffers or invalid handles. Eval: repeated server tests plus x64 Windows fixture on host and phone. Other token classes stay explicit unsupported boundaries.

- [ ] NtCreateKey creates/opens real Wine registry objects in the memory-only namespace, reports new/existing disposition, bounds payloads, and rejects unsupported class/security/options. Eval: repeated server and Windows relative-key creation/open tests; registry persistence remains unimplemented.

- [ ] Virtual-memory queries preserve allocation base/initial protection across page-protection splits, and ProcessImageInformation reports validated main PE metadata. Eval: split-region regression, PE metadata fixture, Windows query checks, and real Wine loader trace past module registration.

- [ ] Initialize the guest activation-context/static Unicode TEB state and route missing Wine Unix dispatch through an explicit named guest boundary rather than a null pointer. Eval: Wine activation-context query, malformed/writable-data export tests, controlled Unix-call fixture, and bounded real-loader regression. No Unix service is claimed from installing this boundary.

- [ ] Reproduce the AMD64 kernel32/kernelbase/API-set DLL build from pinned Wine and stage it separately from the restricted fixture bundle. Eval: tools/build_wine.py base and machine/import inspection; compilation alone never enables Steam.

- [ ] Wine debug output reads validated bounded guest buffers and writes to the app diagnostic stream, with a per-process byte budget. Eval: valid/invalid Unix debug-write fixture and real Wine missing-DLL message; other Unix functions stop explicitly.

- [ ] The private read-only filesystem reports the optional FSCTL_GET_OBJECT_ID request as unsupported without host device I/O, allowing Wine to use its documented fallback. Eval: Windows status/I/O-status fixture and base-DLL loader trace reaching image-section support. Other control codes remain named unsupported stops.

- [ ] Create/query/map/unmap bounded private AMD64 SEC_IMAGE sections from already-open runtime files; preserve section/view lifetime and image memory identity, without native execution or arbitrary host mappings. Eval: x64 file-to-image fixture including invalid inputs, handle-close/view survival, query/protection/unmap, and bounded Wine base-DLL loader trace.

- [ ] Map pinned Wine locale/case/codepage data read-only into tracked guest memory, expose an explicit en-US guest locale, and cleanly unmap it. Eval: NLS pointer/size/error fixtures, real Wine case/codepage conversion, and loader trace past locale initialization; no host locale is misreported.

- [ ] Enumerate actual Wine server threads for the admitted process, validate returned handles for basic thread queries, and keep Wine-owned TLS startup separate from the custom fixture TLS setup. Eval: first/next/closed-handle Windows enumeration test and bounded normal-loader trace. No thread creation/scheduling is claimed.
