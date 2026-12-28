# WinCarry completion roadmap

The target is an original iOS launcher that runs the user's licensed Windows games locally, with Steam Big Picture, an emergency desktop, manual installers, and direct shortcuts. There is no streaming path in this plan. The test target is the iPhone 13 Pro Max and Drunken Goddess Reflux.

We are in runtime bring-up. Native MoltenVK GPU clear/readback passes on the A15. Actual DXVK D3D11 initialization runs through Wine/FEX and stops cleanly at the missing Windows Vulkan driver. Finite object waits, mutexes/semaphores, protected API-set resolution, self process/thread handles and private read-only file services are device verified. Direct3D rendering, the Wine desktop, Steam and the game remain unavailable. Substantial work remains; a percentage or release date would imply precision we do not have.

| Milestone | Current position | Evidence needed to move on |
| --- | --- | --- |
| 1. Native launcher and file workflow | Implemented; file import acceptance still incomplete | Real Files-provider imports, persistent library/shortcuts, folder moves, and user acceptance |
| 2. JIT and x64 translation | Verified on iPhone for original diagnostics | Maintain repeatable StikDebug acquisition and recover correctly after app restart |
| 3. Restricted PE process environment | Verified on iPhone | TEB/PEB/TLS, dependent DLL attach/detach and rollback, Wine heap, file reads, and actual Wine server object checks already pass |
| 4. Normal Wine process startup | First fixed Win32 console verified on Mac and iPhone; broader compatibility remains incomplete | Wine's own loader initializes a real DLL set, runs a normal Windows console application, and exits cleanly on the phone; unsupported calls and exceptions are handled explicitly |
| 5. General Windows services and process lifecycle | Partial; finite atomic waits, mutexes/semaphores, API-set resolution, genuine self-handle queries and read-only file operations verified on iPhone | Persistent FEX execution, per-thread state, general waits/APCs, threads/child processes, exceptions, writable filesystem/mappings and prefix/registry persistence; run a multi-process workload |
| 6. Windows GUI and device integration | Interactive child GUI/Metal GDI and native Vulkan GPU work verified; actual DXVK startup reaches missing Windows Vulkan driver | Validated Windows Vulkan bridge and swapchain presentation, compatible DXVK feature path, standard controls/fonts/desktop, broader input and audio |
| 7. Steam desktop and Big Picture | Not tested | Install the official client, log in, update, download, and operate its helper processes and UI on the phone |
| 8. Drunken Goddess Reflux | Not tested | Install from the user's Steam account, reach gameplay, verify controls/audio/graphics, and measure memory, temperature, stability, and frame times |
| 9. Launcher completion | Partial native UI | Working emergency desktop, manual installer-to-shortcut flow, save persistence, lifecycle recovery, and complete device acceptance |

The sequence is a dependency guide, not nine equal amounts of work. Services, process behavior, and graphics may require revisiting earlier milestones. The six-gigabyte device memory budget and JIT restrictions must be measured against real workloads; passing small diagnostics does not predict game performance.

The graphics boundary is now precise: the A15 executes native Vulkan work, while Windows DXVK reaches Wine's missing native driver interface. Stock DXVK 3 also requires depth-clip and transform-feedback features absent from this MoltenVK report. The next graphics work is the validated guest/native Vulkan interface and a compatible rendering implementation. Scheduling, exceptions and persistent storage remain substantial independent requirements for Steam's helper processes. See [Direct3D/process continuation](DIRECT3D_PROCESS.md), [verification](VERIFICATION.md), and [Wine host integration](WINE_HOST.md).

No other launcher's UI or host implementation is used. Approved direct Wine/FEX/DXVK/MoltenVK dependencies retain their required credits. The general Windows/Steam launch backend remains unavailable until the required runtime paths have been demonstrated.
