# WinCarry

An original iOS launcher for locally running licensed Windows games, with original iOS host integration. Test hardware: iPhone 13 Pro Max, A15, 6 GB RAM. First game target: Drunken Goddess Reflux, Steam app 4150720.

**Steam and Windows games do not run yet.** FEX's native iOS libraries now build and link into the physical-device app. An original x64 smoke adapter and native JIT diagnostic are present. Wine's ARM64 ntdll DLL is now built and bundled. Our own PE loader runs an original Windows ARM64 diagnostic against its memory API on the physical iPhone. FEX now runs an original x64 Windows program calling Wine code and server-backed NT event services on the phone. A normal Wine-loaded Win32 console program now passes on the Mac and iPhone, exiting 42. Broad API coverage, process scheduling, display, input, and audio remain unfinished.

The UI and host adapter are original. Credited Wine/FEX library ports are direct dependencies; no other launcher's app, UI, or host runtime is included.

**Direct3D/process continuation verified on iPhone:** native MoltenVK GPU clear/readback passes, expanded Wine process services pass, and actual DXVK startup reaches the missing Windows Vulkan driver and stops cleanly. [Three tests, zero failures](docs/evidence/iPhone-direct3d-process-tests.json). [GPU screen](docs/evidence/iPhone-vulkan-screen.png), [DXVK startup screen](docs/evidence/iPhone-direct3d-boundary-screen.png), [implementation and limits](docs/DIRECT3D_PROCESS.md). Direct3D rendering and Steam remain unavailable; the Windows Vulkan bridge, compatible graphics feature path and further process support are unfinished.

**Interactive GUI + GPU test verified on iPhone:** Wine creates a parent/custom child window, actual touch and keyboard text reach its procedure, and original Metal kernels execute GDI fill/copy while a Metal view presents the result. **Run interactive Windows GUI + Metal test** passes alongside cancel/restart: [two tests, zero failures](docs/evidence/iPhone-interactive-tests.json). [Screen](docs/evidence/iPhone-interactive-screen.png), [scope](docs/INTERACTIVE_GPU.md). This is Metal GDI/presentation; Direct3D, general Windows GUI and Steam remain unavailable.

**First Windows window verified on iPhone:** Wine user32 creates an actual popup, its window procedure and message loop run through FEX, and our original software display path delivers a live frame inside WinCarry. The new **Run Wine window/display test** passes: [one device test, zero failures](docs/evidence/iPhone-Wine-window-tests.json). [Screenshot](docs/evidence/iPhone-Wine-window-screen.png), [implementation and limits](docs/WINDOWING.md). This fixed window is an early GUI milestone; Steam, general Windows GUI, input/audio and accelerated graphics remain unavailable.

The first **Wine software bitmap test** now passes on the iPhone: a Windows executable calls Wine win32u through FEX, draws through our original bounded software graphics boundary, and displays the captured bitmap in System. The expanded console also verifies real event queries and handle duplication. [Two final device tests passed](docs/evidence/iPhone-Wine-graphics-services-tests.json); [graphics details and limits](docs/SOFTWARE_GRAPHICS.md). Actual Windows windows/display integration and accelerated graphics remain unfinished.

## Manual installers and shortcuts

1. Open **Files** in WinCarry, then **+ → Import files / Import folder**. Complete-folder import preserves adjacent installer data. Imports copy into **C:\\Inbox**, retaining the selected originals.
2. Browse C:. An item's menu offers **Move to folder**. Moves never overwrite existing items; WinCarry updates affected shortcuts.
3. An executable's menu offers **Run executable** and **Create launcher shortcut**. Set a name, C:-relative working directory, and optional arguments (one per line; spaces within a line are preserved).
4. Shortcuts appear in Library and persist across relaunch. They request direct executable launch in the same Windows environment, without a desktop session. Actual execution still requires the unfinished Wine runtime.

You can also manage content in iOS Files under **On My iPhone → WinCarry → PCVulkan → Windows → drive_c**. The old PCVulkan storage name preserves existing data. Moves outside WinCarry do not update shortcuts automatically; recreate shortcuts if their paths changed.

C: is currently app-managed storage, not yet a bootstrapped Wine prefix. Escaping paths and symbolic links are rejected. Imports stage privately and publish only after a full copy, and need storage for another copy.

## JIT and FEX diagnostics

System has **Enable JIT with StikDebug** and a saved automatic-JIT preference. The request identifies this app's actual bundle and running PID. Opening StikDebug is not success. On non-TXM devices, WinCarry checks signing/debugging state and executes an original ARM64 memory probe expecting 42.

Unknown TXM capability is held with an explanation. On TXM-protected devices, the configured universal script prepares a 64 MB RX pool and WinCarry creates a separate RW alias, then executes the native proof. The allocator is diagnostic-sized and must be verified on the device before FEX executes.

**Run x64 FEX diagnostic** is physical-device-only and requires native JIT. It runs an original six-byte x64 workload (mov eax, 42; hlt) through FEX. This is a CPU diagnostic, not a Windows executable or Steam test, and supplies no Windows syscall services. Results are saved at Documents/PCVulkan/diagnostics.json. Library linkage does not establish execution success.

The corrected diagnostic has passed on the physical iPhone: native JIT verified and x64 returned 42. The same adapter also passes the standalone ARM64 Mac harness (`python3 tools/build_runtime.py host-smoke`). See [device evidence](docs/evidence/iPhone-FEX-passed.json) and [verification limits](docs/VERIFICATION.md). Successful native-JIT reports are retained in last-verified-JIT.json with the process ID; historical success does not establish readiness after a restart.

**Run Wine PE loader test** in System loads the bundled Wine DLL and original Windows ARM64 executable. It passed on the iPhone, calling Wine's RtlCompareMemory and returning 42. The newer **Run Wine process/server + x64 test** connects FEX, an AMD64 Wine DLL, and embedded Wine server event services; it passes on the iPhone. General Windows process startup remains unavailable. See [Wine host details](docs/WINE_HOST.md) and [device report](docs/evidence/iPhone-Wine-loader-passed.json).

**Run process/DLL startup test** adds an original TEB/PEB/TLS environment and dependency startup/rollback workload. It passes on the Mac and iPhone with real Wine heap calls, confined file reads, and Wine key/directory opens. The separate **Run Wine Win32 console test** uses Wine's own loader and directly built kernel32/kernelbase DLLs. It passes on the Mac and iPhone; [two physical tests passed](docs/evidence/iPhone-Wine-console-tests.json). General Windows/Steam launch remains unavailable. See the [completion roadmap](docs/ROADMAP.md).

## Build

Requires Xcode, Python 3, CMake, Ninja, XcodeGen, Bison 3+, and the pinned macOS LLVM-MinGW toolchain. See [Wine build setup](docs/WINE_HOST.md). Exact revisions and roles are in [Dependencies.lock.json](Dependencies.lock.json).

    python3 tools/build_runtime.py fetch
    python3 tools/build_runtime.py fex
    python3 tools/build_wine.py probe
    python3 tools/build_wine.py x64
    python3 tools/build_wine.py base
    python3 tools/build_wine_server.py ios
    python3 tools/build_startup_probe.py
    xcodegen generate
    xcodebuild -project WinCarry.xcodeproj -scheme WinCarry \
      -destination 'generic/platform=iOS' -derivedDataPath build/Device \
      CODE_SIGNING_ALLOWED=NO build
    swift test

Physical builds target iOS 18+ and link FEX. Simulator builds use an unavailable FEX stub and support the local iOS 17 simulator for UI testing. Simulator results do not establish device JIT or Windows execution.

Open WinCarry.xcodeproj and select your own development signing team. JIT requires a signature preserving get-task-allow, Developer Mode, and StikDebug's pairing/connection setup. The increased-memory entitlement is requested and must be checked after signing.

## Credits and remaining work

FEX upstream contributors and Will Faust's iOS library port are credited in the app and [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). Selected iOS ports include GPL-3.0-or-later contributions. Preserve their notices and corresponding-source obligations when distributing a combined binary. There are no local changes to dependency source trees.

See [runtime status](docs/RUNTIME.md), [verification](docs/VERIFICATION.md), and [intended behavior](ISA.md). No Steam credentials, binaries, game files, game artwork, or game music are bundled. Steam authentication and installation are not implemented. The test game's compatibility remains untested.
