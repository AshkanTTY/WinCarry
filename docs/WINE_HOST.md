# Original Wine host integration

The original x64 Wine/server path runs on the physical iPhone. It is not a Steam-capable runtime yet.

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

The real Wine `LdrInitializeThunk` path is tested separately on the Mac. It now gets through heap, current-directory setup, and an actual registry lookup, then stops at the unimplemented service **NtQuerySystemInformation**. Its first null-image crash was repaired by registering the main image in the PEB before entry. It is not exposed as a full-startup action on the phone.

The System action **Run process/DLL startup test** runs only the original success and failed-attach fixtures. Its report uses `peStartupVerified` separately from `normalWineInitializationAvailable`, which remains false. The expanded diagnostic passed on the physical iPhone: [device report](evidence/iPhone-PE-startup-passed.json), [Xcode result](evidence/iPhone-PE-startup-tests.json), and [capture](evidence/iPhone-PE-startup.png). Full product acceptance remains pending.

## Original code and dependency boundary

- Sources/Runtime/PEImage.{h,cpp}: bounded parsing, mapping, relocations, named/ordinal import resolution callbacks, and executable export lookup. Unsupported relocation types, forwarders, delay imports, managed images, and unresolved imports fail explicitly.
- Sources/Runtime/GuestMemory, GuestNT, GuestFiles, GuestProcess: original bounded process environment, NT gateways, read-only file services, and startup fixtures.
- Sources/Runtime/WineHost.cpp: restricted loader diagnostic, using WinCarry's verified RX/RW JIT pool. TLS is rejected by this diagnostic.
- Sources/WineHost/EmbeddedRegistry.inc: original memory-only namespace setup included into the isolated Wine overlay.
- Sources/WineHost/NativeAddress.c: native ARM64 direct-mapping address policy supplied to the Wine library build. ARM64EC emulation redirection is not implemented by this function.
- tools/windows_loader_probe.c: original Windows test executable; no CRT or game content.
- tools/build_wine.py: pinned Wine tools, standalone ARM64 DLL, hybrid ARM64X DLL, and experimental iOS Unix build.
- tools/prepare_wine_ios.py: separate, isolated Wine source overlay. It removes macOS-only optical-device assumptions, uses Wine's POSIX directory path on iOS, and excludes legacy macOS main-thread setup. It does not alter Dependencies/Wine or import another launcher's host code.

The desktop Unix ntdll build still encounters macOS bootstrap APIs. The embedded server bypasses the desktop executable/bootstrap by linking Wine's real server objects into the app with original process policy and internal socketpair transport. It does not need a desktop wineserver executable or fork. The remainder of Unix ntdll is not linked.

## Process and server boundary

Sources/WineHost/EmbeddedServer.c owns a serialized namespace and real Wine process/thread objects. Requests and replies use private nonblocking socketpairs, bounded transfers, and a small whitelist. Initialization, event operations, registry-key opens, and object-directory opens are admitted. The registry uses Wine's actual key objects in a memory-only namespace with Machine, default-user, and current-user roots. It does not load/save desktop registry files or install save timers; values and persistence remain unavailable. Unimplemented services return an error; host process IDs are never used as Wine virtual process IDs. Registry persistence, file operations through the server, generic waits, child processes, and guest scheduling are outside this boundary.

Temporary mapping files use openat/unlinkat in private app storage, without changing the app's working directory. Storage is bound to a directory identity (device/inode), and a request for a different directory fails without redirecting the existing namespace. Dispatcher-driven thread destruction is handled with retained object references. Fatal server invariant failures poison the boundary and require app restart; cleanup or retry after such a failure is not claimed.

The host test exercises 20 normal sessions, stable file-descriptor counts and CWD, a different-directory rejection, and injected dispatcher-driven thread destruction followed by recovery. It passes under ASAN/UBSAN. FEX initialization failure injection verifies hook/offset restoration followed by successful execution. FEX threads have original frontend setup for the guest segment table and the required call/return stack; no dependency source is edited.

## Build setup

Use the source revisions in Dependencies.lock.json. Install Bison 3+ (macOS's built-in Bison 2.3 is too old), CMake, Ninja, and XcodeGen. The build script uses /opt/homebrew/opt/bison/bin on this Apple Silicon Mac.

Download the official macOS LLVM-MinGW archive identified by Toolchains.lock.json, verify its SHA-256, and unpack it into build/. The expected directory is build/llvm-mingw-20261215-ucrt-macos-universal. The cross-compiler is a build tool and is not bundled in WinCarry.

    python3 tools/build_runtime.py fetch
    python3 tools/build_wine.py probe
    python3 tools/test_pe_loader.py
    python3 tools/build_wine.py x64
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

No errors are ignored or converted to success. Dependency checkouts remain unmodified. License and authorship texts are under Resources/Licenses/Wine-* and THIRD_PARTY_NOTICES.md.

## Before Steam can launch

1. Finish Wine's own loader initialization, registry/prefix support, exceptions, and process/thread scheduling. The restricted original TEB/PEB/TLS fixture is not a replacement for that work.
2. Expand the working FEX/AMD64 Wine route beyond the restricted event gateway, or implement the alternative native ARM64EC route.
3. Supply iOS server/process support, synchronization, prefix initialization, registry, and the rest of the required Wine DLL set. Steam's process tree must be supported, not just its first executable.
4. Implement the native display, graphics, input, and audio path.
5. Install Valve's Steam client through the functioning runtime, test authentication and downloads, then test the user's licensed game.

The Steam and user executable actions remain held until normal process/DLL initialization and the remaining services are implemented and exercised on the phone. The combined diagnostic is available in System as Run Wine process/server + x64 test. Reports include wineServerAndX64Verified and are preserved in Documents/PCVulkan/last-verified-Wine-process.json with the process ID.
