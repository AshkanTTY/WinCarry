# WinCarry completion roadmap

The target is an original iOS launcher that runs the user's licensed Windows games locally, with Steam Big Picture, an emergency desktop, manual installers, and direct shortcuts. There is no streaming path in this plan. The test target is the iPhone 13 Pro Max and Drunken Goddess Reflux.

We are in runtime bring-up. The launcher and several restricted Windows diagnostics run on the phone. A general Windows application, Wine desktop, Steam client, and the game have not launched. This is substantial foundational progress, with substantial runtime and integration work remaining. A percentage or release date would imply precision we do not have.

| Milestone | Current position | Evidence needed to move on |
| --- | --- | --- |
| 1. Native launcher and file workflow | Implemented; file import acceptance still incomplete | Real Files-provider imports, persistent library/shortcuts, folder moves, and user acceptance |
| 2. JIT and x64 translation | Verified on iPhone for original diagnostics | Maintain repeatable StikDebug acquisition and recover correctly after app restart |
| 3. Restricted PE process environment | Verified on iPhone | TEB/PEB/TLS, dependent DLL attach/detach and rollback, Wine heap, file reads, and actual Wine server object checks already pass |
| 4. Normal Wine process startup | **Current work** | Wine's own loader initializes a real DLL set, runs a normal Windows console application, and exits cleanly on the phone; unsupported calls and exceptions are handled explicitly |
| 5. General Windows services and process lifecycle | Partial foundations | Registry/prefix persistence, read/write filesystem and mappings, handles/waits, threads, child processes, exceptions, and reliable cleanup; run a multi-process Windows workload |
| 6. Windows GUI and device integration | Not integrated | Render a simple Windows GUI locally, with touch/controller/keyboard, audio, and an appropriate graphics translation path |
| 7. Steam desktop and Big Picture | Not tested | Install the official client, log in, update, download, and operate its helper processes and UI on the phone |
| 8. Drunken Goddess Reflux | Not tested | Install from the user's Steam account, reach gameplay, verify controls/audio/graphics, and measure memory, temperature, stability, and frame times |
| 9. Launcher completion | Partial native UI | Working emergency desktop, manual installer-to-shortcut flow, save persistence, lifecycle recovery, and complete device acceptance |

The sequence is a dependency guide, not nine equal amounts of work. Services, process behavior, and graphics may require revisiting earlier milestones. The six-gigabyte device memory budget and JIT restrictions must be measured against real workloads; passing small diagnostics does not predict game performance.

The immediate target is milestone 4: implement the startup calls encountered by Wine with real semantics and targeted tests, then prove an ordinary Windows program starts through Wine's own loader. Adding an NT entry point alone does not complete that milestone. Current test evidence and the latest stopped loader service are recorded in [verification](VERIFICATION.md) and [Wine host integration](WINE_HOST.md).

No other launcher's UI or host implementation is used. Direct Wine/FEX dependencies retain their required credits. The general Windows/Steam launch backend remains unavailable until the required runtime paths have been demonstrated.
