# Original Wine host integration

The latest [Direct3D/process continuation](DIRECT3D_PROCESS.md) adds finite Wine waits, mutexes/semaphores, protected API-set resolution, genuine self process/thread handles and private read-only file services. Native Vulkan GPU work passes on the A15. Actual DXVK initialization reaches the missing Windows Vulkan driver and stops cleanly. The guest/native graphics bridge, compatible Direct3D feature path, scheduling and persistent prefix remain unfinished.

The original x64 Wine/server path runs on the physical iPhone. It is not a Steam-capable runtime yet.

The latest [interactive GUI/input/Metal increment](INTERACTIVE_GPU.md) adds owned child geometry, focus/capture and a bounded native input channel. Actual touch/text reaches the Wine procedure, GDI fill/copy executes in original Metal compute kernels, and a native Metal surface presents the result on the phone. Both physical input and cancellation/restart tests pass. Direct3D, standard controls/desktop and general Windows/Steam compatibility remain unfinished; the older sections below describe earlier milestones.

The latest [window diagnostic](WINDOWING.md) now creates an actual Wine user32 popup, runs its guest procedure/message lifecycle through FEX and delivers a live software-painted frame to the native app on the phone. [One physical test passes](evidence/iPhone-Wine-window-tests.json), with a verified per-process live-frame report and matching pixels. This is a bounded original window/display implementation; arbitrary Windows GUI, desktop and accelerated graphics remain unfinished. Earlier sections below retain the earlier diagnostic stages.

Latest increment: the normal Wine-loaded Win32 console also verifies real event queries and same-process handle duplication. A separate Wine win32u/FEX workload draws and captures a software memory bitmap through our original graphics boundary, with a native preview on the phone. [Two device tests pass](evidence/iPhone-Wine-graphics-services-tests.json); [software graphics scope](SOFTWARE_GRAPHICS.md). Earlier sections describe earlier diagnostic stages; none establishes a Windows window, desktop or accelerated graphics driver.

## What runs

WinCarry's own PE32+ loader maps a directly built Wine ARM64 ntdll.dll and an original Windows ARM64 executable. It applies DIR64 relocations, locates the DLL export, and resolves the executable's RtlCompareMemory import. The executable checks equal buffers, a mismatch, and zero length, then returns 42.

The [device report](evidence/iPhone-Wine-loader-passed.json) and [UI-test result](evidence/iPhone-Wine-loader-tests.json) confirm success. The same test passes on the ARM64 Mac harness. It calls a real Wine implementation, with no substitute returning a fabricated success value.

This workload deliberately uses a memory API that needs no thread or process initialization and does not write to mapped image data. DLL entry points and TLS callbacks are not invoked. The diagnostic supports this bundled workload only; arbitrary executables must continue through the unavailable Windows backend.

The newer path executes an original AMD64 Windows program and a Wine AMD64 DLL together inside FEX. An original NT-service gateway binds NtCreateEvent, NtSetEvent, NtResetEvent, NtQueryEvent, and NtClose to Wine's actual server dispatcher. The test calls Wine's RtlCompareMemory implementation, creates an event, observes its state, signals/resets it, closes it, and verifies STATUS_INVALID_HANDLE afterward. The Windows test also checks invalid guest output pointers and unsupported named-object requests.

The [combined test](evidence/iPhone-Wine-process-tests.json) passed on the phone and Mac, returning 42; the [device report](evidence/iPhone-Wine-process-passed.json) independently records the result. This is now a connected FEX/Wine/server path. It is restricted: gateway output buffers must belong to the diagnostic guest stack, and named objects, auto-reset events, heap buffers, and other NT services are not supported yet. The DLL memory function is Wine code; NT import thunks and guest-to-server marshalling are original WinCarry code, rather than the full Wine native syscall dispatcher. It does not run normal DLL entry points, create a TEB/PEB, initialize a normal Wine process, schedule arbitrary guest threads, or launch Steam.

Wine's hybrid ARM64X ntdll also builds, but that alternative native ARM64EC route remains unimplemented. The working restricted route executes AMD64 Wine code in FEX.

## Process environment and DLL startup

The next original frontend, `GuestProcess`, constructs a tracked TEB, PEB, normalized process parameters, TLS array, and guest stack. FEX receives the guest GS base; the host thread register is untouched. It loads an original dependency graph, copies static TLS templates, invokes callbacks and DLL entry points in order, and verifies reverse detach and failed-attach cleanup. This custom startup path skips ntdll's entry point and is not normal Wine initialization.

The Mac startup fixture calls Wine's real heap implementation and exercises virtual memory, process/thread identity, deliberate unaligned memory access, and read-only file APIs. `GuestMemory` tracks ownership, commitment, and protection. `GuestNT` validates gateway buffers against that registry. Unsupported services redirect through private return cells to a controlled guest stop, including when ntdll pages have been made read-only.

`GuestFiles` uses a held private directory descriptor, accepts a restricted C: filename namespace, and rejects writes, traversal, symlinks, and special files. Nonblocking opens prevent a FIFO from hanging before its type can be rejected. This is diagnostic storage, not the user C: drive or a complete Wine filesystem driver.

## Wine loader and original Win32 console

The separate normal-startup path now passes on the Mac and physical iPhone 13 Pro Max. The [host trace](evidence/wine-console-host.log) runs Wine's own `LdrInitializeThunk`, loads directly built AMD64 kernel32/kernelbase DLLs, lets Wine perform main-image and DLL relocations/import binding, initializes its TLS and DLL entry points, restores the original thread-start context, and runs an original Win32 console program. The program checks process/thread IDs, its main module, last-error storage, and heap allocation/free, then calls `ExitProcess(42)`. Wine's shutdown path and actual server self-termination request run before the guest context stops and the native frontend cleans up. This does not exit the native app.

The initial CONTEXT is on the owned guest stack. `NtContinue` supports only that configured initial integer/control context, target routine, stack, and PEB. It is not a general exception/context-switch implementation. Console success requires a completed FEX stop, that continuation, an actual process-exit record with code 42, and no unsupported service. [Negative regressions](evidence/wine-console-host-regressions.log) reject a clean early HLT/zero return, a zero exit code, invalid context flags, and a mismatched RIP.

System has separate **Run process/DLL startup test** and **Run Wine Win32 console test** actions. The console has its own `normalWineConsoleVerified` result and `last-verified-Wine-console.json` history. `normalWineInitializationAvailable` is the existing general-capability flag and remains false, as does `windowsRuntimeAvailable`; the fixed console proof does not enable arbitrary programs or Steam. The console and expanded service tests passed on the phone: [console report](evidence/iPhone-Wine-console-passed.json), [revision-3 startup report](evidence/iPhone-startup-revision3-passed.json), [two passing Xcode tests](evidence/iPhone-Wine-console-tests.json), and [console capture](evidence/iPhone-Wine-console.png). Full result: build/WinCarry-Wine-Console-Retry.xcresult. Each saved report belongs to its own app process; one test does not imply that every diagnostic ran in that same process. Full product acceptance remains pending.

### Services added during continuation

- System-information classes 0/114 describe the one-thread guest with a 128 MiB allocation budget; 1000 supplies the actual configured Wine version and host metadata. Classes 93/102 describe the explicit UTC guest timezone. Guest locale defaults to en-US; these settings do not claim to mirror the phone.
- Tokens, key/directory opens, key creation, bounded registry-value get/set, thread enumeration, and self-termination use Wine's real server objects. Registry data lives in memory; persistence and prefix bootstrapping remain incomplete.
- Owned PE image sections support create/query/map/unmap, handle/view lifetime, source-file identity, and live quota reuse. FEX discovers new executable ranges, including owned executable allocations, and invalidates cached translations when mappings/protections change. Original functions returning 42 and 77 and a rewritten thunk exercise the path.
- PE images retain separate 4 KiB logical protections inside 16 KiB native pages. Native permissions are the union needed by the subpages; NT output validation and FEX executable lookup honor the logical protections. Direct guest data faults within a mixed native page do not yet have complete Windows fault semantics. General exception delivery remains unfinished.
- Wine's actual locale, case, codepage, sorting, and normalization files map read-only from a held private directory. Tests exercise map/unmap quota reuse, CP1252 conversion, case conversion, and NFC/NFD normalization.
- The private read-only filesystem reports optional Windows object-ID control as unsupported, which Wine handles through its filename fallback. Native host device I/O is not exposed.

The [roadmap](ROADMAP.md) separates this first console milestone from general process services, GUI/device integration, Steam, and game acceptance.

## Original code and dependency boundary

- Sources/Runtime/PEImage.{h,cpp}: bounded parsing, mapping, relocations, named/ordinal import resolution callbacks, and executable export lookup. The custom mapper rejects unsupported relocation types, forwarders, delay imports, managed images, and unresolved imports. The normal console path delegates relocation/import/forwarder resolution to Wine.
- Sources/Runtime/GuestMemory, GuestNT, GuestFiles, GuestProcess: original bounded process environment, NT gateways, read-only file services, and startup fixtures.
- Sources/Runtime/WineHost.cpp: restricted loader diagnostic, using WinCarry's verified RX/RW JIT pool. TLS is rejected by this diagnostic.
- Sources/WineHost/EmbeddedRegistry.inc: original memory-only namespace setup included into the isolated Wine overlay.
- Sources/WineHost/NativeAddress.c: native ARM64 direct-mapping address policy supplied to the Wine library build. ARM64EC emulation redirection is not implemented by this function.
- tools/windows_loader_probe.c: original Windows test executable; no CRT or game content.
- tools/build_wine.py: pinned Wine tools, standalone ARM64 DLL, hybrid ARM64X DLL, and experimental iOS Unix build.
- tools/prepare_wine_ios.py: separate, isolated Wine source overlay. It removes macOS-only optical-device assumptions, uses Wine's POSIX directory path on iOS, and excludes legacy macOS main-thread setup. It does not alter Dependencies/Wine or import another launcher's host code.

The desktop Unix ntdll build still encounters macOS bootstrap APIs. The embedded server bypasses the desktop executable/bootstrap by linking Wine's real server objects into the app with original process policy and internal socketpair transport. It does not need a desktop wineserver executable or fork. The remainder of Unix ntdll is not linked.

## Process and server boundary

Sources/WineHost/EmbeddedServer.c owns a serialized namespace and real Wine process/thread objects. Requests and replies use private nonblocking socketpairs, bounded transfers, and a small whitelist. Initialization, event operations, token queries/opens, registry key/value operations, object-directory opens, thread enumeration, and self-termination are admitted. The registry uses Wine's actual key objects in a memory-only namespace with Machine, default-user, and current-user roots. It does not load/save desktop registry files or install save timers; value get/set is bounded to the current diagnostic protocol, and persistence remains unavailable. Unimplemented services return an error; host process IDs are never used as Wine virtual process IDs. Registry persistence, file operations through the server, generic waits, child processes, and guest scheduling are outside this boundary.

Temporary mapping files use openat/unlinkat in private app storage, without changing the app's working directory. Storage is bound to a directory identity (device/inode), and a request for a different directory fails without redirecting the existing namespace. Dispatcher-driven thread destruction is handled with retained object references. Fatal server invariant failures poison the boundary and require app restart; cleanup or retry after such a failure is not claimed.

The host test exercises 20 normal sessions, stable file-descriptor counts and CWD, a different-directory rejection, and injected dispatcher-driven thread destruction followed by recovery. It passes under ASAN/UBSAN. FEX initialization failure injection verifies hook/offset restoration followed by successful execution. FEX threads have original frontend setup for the guest segment table and the required call/return stack; no dependency source is edited.

## Build setup

Use the source revisions in Dependencies.lock.json. Install Bison 3+ (macOS's built-in Bison 2.3 is too old), CMake, Ninja, and XcodeGen. The build script uses /opt/homebrew/opt/bison/bin on this Apple Silicon Mac.

Download the official macOS LLVM-MinGW archive identified by Toolchains.lock.json, verify its SHA-256, and unpack it into build/. The expected directory is build/llvm-mingw-20261215-ucrt-macos-universal. The cross-compiler is a build tool and is not bundled in WinCarry.

    python3 tools/build_runtime.py fetch
    python3 tools/build_wine.py probe
    python3 tools/test_pe_loader.py
    python3 tools/build_wine.py x64
    python3 tools/build_wine.py base
    python3 tools/build_wine_server.py macos
    python3 tools/build_wine_server.py ios
    python3 tools/build_runtime.py host-wine-process
    python3 tools/build_startup_probe.py
    python3 tools/test_startup_host.py
    python3 tools/test_guest_memory.py
    python3 tools/build_runtime.py host-wine
    python3 tools/build_wine.py pe
    python3 tools/build_runtime.py fex
    xcodegen generate

The probe build produces build/WineDiagnostic/ntdll.dll and loader-probe.exe, included as a folder resource in the app. The pe action separately produces build/Wine-PE/dlls/ntdll/aarch64-windows/ntdll.dll, inspected as COFF-ARM64X; it is not the diagnostic asset.

The experimental command below currently fails at the known server bootstrap dependency. Its output records the next native boundary to port:

    python3 tools/build_wine.py ios

No errors are ignored or converted to success. Tracked dependency sources remain unmodified. License and authorship texts are under Resources/Licenses/Wine-* and THIRD_PARTY_NOTICES.md.

## Before Steam can launch

1. Expand the working fixed console path to ordinary applications: persistent prefix/registry, broad filesystem/API coverage, exceptions, and guest process/thread scheduling.
2. Expand the working FEX/AMD64 Wine route beyond the restricted event gateway, or implement the alternative native ARM64EC route.
3. Supply iOS server/process support, synchronization, prefix initialization, registry, and the rest of the required Wine DLL set. Steam's process tree must be supported, not just its first executable.
4. Implement the native display, graphics, input, and audio path.
5. Install Valve's Steam client through the functioning runtime, test authentication and downloads, then test the user's licensed game.

The Steam and user executable actions remain held until normal process/DLL initialization and the remaining services are implemented and exercised on the phone. The combined diagnostic is available in System as Run Wine process/server + x64 test. Reports include wineServerAndX64Verified and are preserved in Documents/PCVulkan/last-verified-Wine-process.json with the process ID.
