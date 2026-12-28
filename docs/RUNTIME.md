# Runtime integration status

The latest [Direct3D/process continuation](DIRECT3D_PROCESS.md) adds finite Wine waits, mutexes/semaphores, protected API-set resolution, genuine self process/thread handles and private read-only file services. Native Vulkan GPU work passes on the A15. Actual DXVK initialization reaches the missing Windows Vulkan driver and stops cleanly. The guest/native graphics bridge, compatible Direct3D feature path, scheduling and persistent prefix remain unfinished.

## What is present

The newest diagnostic extends the popup to parent/custom child ownership, geometry, focus/capture and native touch/text input. Original Metal kernels perform the admitted GDI fill/copy, and an MTKView presents device drawables. Both physical input and cancel/restart tests pass; current GPU/input reports and every pixel match the verified host path. [Interactive GUI/input/Metal scope](INTERACTIVE_GPU.md). Direct3D and general runtime flags remain false.

The newest fixed GUI path creates a real Wine user32 popup, delivers its messages to the x64 procedure through FEX, and presents a live software frame in the native UI. It passes on the iPhone with matching host/device pixels. [Window integration](WINDOWING.md) describes the bounds, original callback/display implementation and owned shared metadata. General GUI/Windows availability stays false.

- Direct Wine, FEX, and StikJIT reference revisions are pinned in Dependencies.lock.json.
- FEX's native ARM64 iOS libraries build from source and link into the device app.
- WinCarry's own x64 diagnostic adapter uses FEX public APIs and an original six-byte workload (mov eax, 42; hlt).
- WinCarry owns its host-side code, allocator, diagnostic adapter, launcher, and file manager. No other launcher's host runtime is copied.
- StikDebug URL requests identify the current bundle and PID; TXM devices select the one developer-configured universal script.
- Native signing and device-tree capability probes are implemented.
- A 64 MB diagnostic JIT pool uses separate RX/RW mappings, with the RX region prepared through the published universal breakpoint protocol where TXM is present.
- FEX's executable-allocation hook carves only from that prepared pool and uses its matching write offset. Non-executable allocations use normal mappings.
- The ARM64 proof must return 42 before JIT is reported ready. FEX's separate x64 proof must return 42 before translation execution is reported verified.
- No success is inferred from opening StikDebug or linking a library.

The allocator is sized for diagnostics, not the full Steam client. On-device results and failures belong in docs/VERIFICATION.md and the app's diagnostics.json.

## Device observations

The connected iPhone 13 Pro Max reported iOS 27.0 (24A437), with Developer Mode enabled. The original requested OS was 26.0. Its initial diagnostic confirmed development signing, FEX linkage, and TXM present. The first JIT attempt correctly stopped because the original non-TXM-only allocator was insufficient. The TXM-aware implementation subsequently passed: the user enabled JIT through StikDebug, and the app recorded both native JIT verified and the FEX x64 workload returning 42. See the [device evidence](evidence/iPhone-FEX-passed.json).

The original diagnostic crash was corrected by initializing the guest segment table and reporting the correct executable range. The same adapter returns 42 in the Mac harness. FEX still logs a code-buffer guard-page protection failure on the Mac, so general allocator support remains to be investigated. See [verification](VERIFICATION.md).

## What is still missing

Wine's native ARM64 ntdll.dll is built and bundled for a restricted loader test. Our original loader maps the DLL and an original Windows ARM64 executable, performs relocations and import resolution, and runs the executable against Wine's RtlCompareMemory API. This test passed on the physical iPhone. It bypasses DLL/process initialization and does not use FEX; it does not establish a normal Windows process.

The app still uses UnavailableWindowsRuntime for all user-selected Windows/Steam launches. The basic FEX CPU diagnostic provides no Windows services. Later diagnostics run Wine's own loader and a fixed Win32 console, including real server-backed event queries and handle duplication. A Wine win32u/FEX workload also draws a software memory bitmap through the original host boundary and shows its native preview on the phone. These fixed paths do not supply broad application, window/display, or accelerated graphics support. Wine's hybrid ARM64X ntdll also builds, but native ARM64EC interoperability remains unfinished. See [Wine host integration](WINE_HOST.md) and [software graphics](SOFTWARE_GRAPHICS.md).

Original integration work remains for:

1. Expand the directly built Wine DLL set and fixed normal startup path to general applications. Expand the working x64 FEX/Wine route or implement native ARM64EC interoperability.
2. Generalize the working PE/TLS/TEB path and implement exception/signal translation.
3. Wine's process/server semantics adapted to the iOS app's lifetime and process restrictions.
4. Prefix initialization and the registry/system DLL installation.
5. Actual Windows window/message support, a native display driver and accelerated graphics translation beyond the verified memory bitmap.
6. Windows input, audio, synchronization, filesystem semantics, and session cleanup.
7. Installing Valve's official Steam client and verifying its login, download, and multi-process behavior.
8. Installing the licensed Steam app 4150720 and measuring rendering, input, audio, saves, memory, and stability on the real device.

FEX CPU execution is a prerequisite; it does not supply any of these Wine/platform services.

## Files, installers, and direct shortcuts

C: is Documents/PCVulkan/Windows/drive_c, preserving the old application storage path. The native file manager can stage-copy individual installers or folders into Inbox, browse C:, and move items without overwriting destinations. It preserves originals during import and rejects escaping paths and symbolic links.

Shortcuts store a name, canonical C:-relative executable, working directory, and argument array. LaunchTarget.program requests that executable directly rather than starting the desktop. Internal moves update shortcut paths. Old JSON without shortcuts remains readable; unreadable JSON cannot be silently overwritten.

This is currently app-managed file storage, not an initialized Wine prefix. Windows execution remains unavailable until the original host runtime is completed.

## JIT control

Automatic acquisition is a saved preference. When off, users enable JIT explicitly. Both routes use the same coordinator and readiness proof. Unknown TXM capability is a held error, never assumed absent. A pre-existing unrelated debugger is refused on TXM devices before issuing breakpoint calls.

The external StikDebug path is implemented. No built-in helper extension, pairing-file management, or StikJIT framework is bundled. StikDebug manages its own pairing/DDI/connection setup.

Protocol reference: https://github.com/StikDebug/StikJIT/blob/main/INTEGRATION.md

## Game target

Steam app 4150720 is Drunken Goddess Reflux. Its published PC requirements include 8 GB RAM and a GTX 1050 Ti 4 GB. Those figures do not directly measure iOS memory use. No playability or performance claim is made before a real game test.

Source: https://store.steampowered.com/app/4150720/

## Original process/DLL startup diagnostic

`GuestProcess` adds a restricted original TEB/PEB/TLS environment and dependent DLL startup/rollback sequence. On the Mac and physical iPhone, the Windows fixture passes Wine heap and read-only file API checks through FEX, plus real Wine key/directory opens. The separate normal-loader route now passes a fixed Win32 console program on the Mac and iPhone, including Wine DLL initialization and exit 42. General Windows startup remains unavailable. The System startup diagnostic runs the original fixtures only. The expanded physical-device test passed with native JIT verified and normalWineInitializationAvailable=false. See [verification evidence](VERIFICATION.md).

The continuation supplies bounded system information, actual Wine token/registry-value/thread services, private image sections and FEX invalidation, and read-only Wine NLS data. A separate System console action records `normalWineConsoleVerified`; it does not change the general backend. The legacy `normalWineInitializationAvailable` flag reserves general launch capability and remains false. Guest defaults are en-US and UTC. See the [roadmap](ROADMAP.md) and [host boundary](WINE_HOST.md) for scope and incomplete exception/process/GUI support.
