# Direct3D and Windows process continuation

The approved DXVK and MoltenVK libraries are integrated as direct, credited dependencies. This increment runs actual DXVK into D3D11 device initialization, adds original Wine host services needed to reach that point, and verifies native Vulkan GPU work on the iPhone. It does not complete Direct3D rendering, guest threads/child processes, Steam or game execution.

## Graphics path and the remaining boundary

`tools/prepare_graphics.py` verifies official release archives against GraphicsDependencies.lock.json, stages unmodified DXVK 3.2.1 AMD64 DLLs, and preserves component licenses. The physical build links the public-API MoltenVK 1.4.2 static library. The simulator has an explicit unavailable implementation; it does not substitute a fake GPU result.

`VulkanHost.cpp` creates an actual Vulkan instance/device/graphics queue, an optimal RGBA8 image, a coherent readback buffer and a command buffer. It submits image layout transitions, a magenta clear and an image-to-buffer copy, then checks the fence and all 4,096 pixels. A transfer-to-host barrier precedes CPU readback. Resource destruction waits for device completion. The test does not create a swapchain, compile a shader or draw a triangle. Driver/device-hang recovery remains outside this diagnostic.

The iPhone A15 report advertises Vulkan 1.4.357 through MoltenVK's portability implementation, 4,096-byte push constants and shaderInt64. The native test passes. The report separately records **missing VK_EXT_depth_clip_enable and VK_EXT_transform_feedback**, both required by stock DXVK 3 according to its [driver requirements](https://github.com/doitsujin/dxvk/wiki/Driver-support). This check is a documented prerequisite screen, not exhaustive DXVK compatibility certification. Vulkan instance creation requests the supported version; a deliberately low application version must not be mistaken for a driver limit.

`windows_direct3d_probe.c` is an original Windows D3D11 workload. Its eventual success requires D3D11CreateDevice, a render-target texture, ClearRenderTargetView, CopyResource, a staging Map and every expected pixel. It requests actual hardware rendering rather than a software substitute. It currently cannot reach those rendering checks.

`tools/build_direct3d_probe.py --backend dxvk` stages actual DXVK and its direct Wine DLL closure, including dynamically loaded/forwarded dependencies. Through FEX and Wine's normal loader, the program enters DXVK and logs its real game/version/build information. The real Wine Vulkan DLL then requests the unimplemented native Unix driver interface. The original host identifies that mapped DLL and stops with **Wine Vulkan Unix driver unavailable**. A separate System startup check records this observed boundary; its flag requires the exact failure and never enables Direct3D.

An earlier isolated host attempt without the real Vulkan loader DLL exposed an unhandled guest null-call/native crash. Staging Wine's actual loader and stopping at the missing driver removes that diagnostic path. General guest exception handling is still unimplemented; this is not a general SEH recovery fix. Other optional native-library queries retain their existing absence behavior, including the separately tested win32u path.

The original WineD3D backend can also be staged with `--backend wine`. Its OpenGL Unix interface is unavailable, so DLL initialization fails. It is not a working alternate graphics path.

## Process services added

- Single/multiple-object non-alertable relative waits, up to 64 handles and one second. Each poll uses Wine's real atomic zero-timeout select operation. WaitAny indices, manual events and auto-reset consumption follow real server objects. Unsuccessful WaitAll cannot consume one signaled object. Aliases are detected by actual synchronization-object identity before dispatch, preventing a duplicated semaphore from being consumed twice.
- Relative deadlines use monotonic time and short sleeps outside the server mutex. Unsupported infinite, alertable and absolute modes return an explicit unsupported status before consuming objects. The tests measure elapsed time and verify unsupported waits leave a signaled auto-reset event unchanged. No asynchronous server wait remains queued after a poll.
- Unnamed mutexes and semaphores use real Wine creation/query/release operations: recursive ownership, counts, access checks, release errors and semaphore overflow. Naming, inheritance and general scheduling are not claimed.
- Current process/thread pseudo-handles can be duplicated into actual Wine handles. Query rights come from the server's granted access, and closed handles lose their tracked identity. This does not create threads or child processes.
- The pinned Wine API-set namespace is extracted from its genuine read-only PE data section, structurally validated and copied into protected guest-owned memory at PEB.ApiSetMap. Wine resolves contracts itself. No hardcoded contract-to-DLL map or host pointer is supplied.
- NtCreateFile admits existing read-only files in the current flat private runtime. Creation, writes, deletion, custom security, inheritance and extended attributes remain unavailable. Basic/full attribute queries retain the same confinement, O_NOFOLLOW and nonblocking special-file rejection. This does not create a writable persistent Windows prefix.
- The pinned Wine port's optional shared-futex-table query returns an explicit absent result, allowing Wine's existing single-ntdll-copy fallback. WinCarry does not supply another runtime's shared table.

## Evidence and reproduction

The device evidence and current test counts are recorded in [verification](VERIFICATION.md). Native Vulkan and Win32/FEX reports have separate app process IDs; each proves its recorded run. Relaunching the app does not preserve current-process JIT readiness.

- [Process-service sanitizer cases](evidence/process-services-sanitizers.log): console, read-only attributes and special files, wrong exit, early halt and invalid startup contexts.
- [Actual DXVK boundary oracle](evidence/direct3d-boundary-sanitizers.log): real startup plus unrelated success/initialization failures that must not satisfy the observed-boundary flag.
- [API-set parser](evidence/apiset-sanitizers.log): pinned namespace and malformed/range/alignment/permission/truncation cases.
- [Native Vulkan tests](evidence/vulkan-host-sanitizers.log): real repeated GPU clears/readbacks, output canaries, invalid buffers and successful resource cleanup. Only original wrappers are instrumented; the unchanged MoltenVK binary is not rebuilt with sanitizers.
- [Wine server tests](evidence/process-waits-server-sanitizers.log): repeated sessions, wait atomicity, ownership/counts, actual grants, alias rejection and cleanup.

After the existing pinned Wine/FEX toolchain setup:

    python3 tools/prepare_graphics.py
    python3 tools/build_direct3d_probe.py --backend dxvk
    python3 tools/build_startup_probe.py
    python3 tools/build_wine_server.py macos
    python3 tools/build_runtime.py host-wine-startup --sanitize
    python3 tools/test_process_services.py
    python3 tools/test_direct3d_boundary.py
    python3 tools/test_apiset.py

The native GPU host test links tools/test_vulkan_host.cpp and VulkanHost.cpp against the pinned macOS MoltenVK static library and the Metal/Foundation/QuartzCore/IOSurface/IOKit/CoreGraphics/AppKit frameworks. Device tests use the existing development signing identity and StikDebug flow. Complete product acceptance remains pending.

## Next requirements for Steam

The Windows-to-native Vulkan bridge still needs validated handle/structure marshalling, resource/device lifetime and surface/swapchain presentation. Stock DXVK 3 cannot simply be enabled with this MoltenVK feature set; a compatible implementation or substantive graphics adaptation is required. Native Vulkan readback cannot stand in for this work.

Process work still needs a persistent FEX execution/scheduling model, per-thread TEB/TLS and Wine lifecycle callbacks, guest exceptions, parent/child process state and handles, waits/APCs, writable filesystem/mappings and prefix/registry persistence. Steam also needs network/security services and its actual helper-process workload. Its installer/client architecture must be checked before deciding whether WOW64 is necessary. Audio, full desktop controls and game compatibility remain separate gaps. The current 128 MiB guest/64 MiB JIT budgets are diagnostic limits, not a game configuration.
