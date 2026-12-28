# First Windows window and software display

The fixed **Run Wine window/display test** passes on the iPhone 13 Pro Max. Wine's real user32 creates a borderless popup, its guest window procedure receives messages through FEX, and an original software display path delivers painted pixels to the native UI while the diagnostic is running. The program destroys its window and exits 42. This is the first window path, not general Windows GUI, desktop, accelerated graphics or Steam support.

## Execution and ownership

`tools/build_window_probe.py` compiles the original Windows executable and stages the startup import closure directly from the pinned Wine source: ntdll, kernel32, kernelbase, apisetschema, user32, win32u, gdi32, advapi32, sechost, imm32, msvcrt and ucrtbase. Wine's own loader handles imports, relocations and DLL initialization. Source checkouts are unchanged.

`GuestWindows.cpp` implements the admitted USER services at the existing original win32u syscall boundary. The host owns class/window records and a bounded message queue for the admitted single guest thread. These private diagnostic window handles are not a cross-process Wine USER server implementation. Class names are copied and ASCII case-insensitive. Windows have owned CREATESTRUCT/title/class storage and software backing pixels. Application code cannot replace or delete the display DC's backing bitmap.

Windows procedures are validated guest executable addresses. Original AMD64 continuation code calls them inside FEX; it never calls an x64 function as native ARM64 code. Private return tokens, expected guest stack positions, nesting and callback budgets guard the continuation. Per-gateway resume targets restore ordinary syscall returns after each continuation. Failed WM_NCCREATE and WM_CREATE clean up with the admitted destruction messages. A paint callback may synchronously destroy its own window, and its outer dispatch still returns correctly.

The queue admits posted application messages and coalesced whole-window invalidation. GetMessage/DispatchMessage drive the guest procedure, BeginPaint supplies a driver-owned memory DC, and EndPaint snapshots the visible window surface. WM_DESTROY/WM_NCDESTROY, PostQuitMessage and stale-window checks complete the workload.

The EndPaint frame sink copies BGRA pixels synchronously into a locked Swift mailbox. The main actor builds CoreGraphics/UIImage output and updates the existing System screen. A frame observed while the native probe is active increments `windowLiveFrames`; the program briefly sleeps after painting so live delivery is observable. The retained mailbox context lives until the C runtime call returns, and no guest pointer escapes the copy. Verified output additionally requires real Wine startup, exit 42, actual created/destroyed windows and window presentation. A bitmap-only run cannot pass this oracle.

## Bounds and explicit gaps

- Up to 32 registered classes, 16 live windows, 256 queued messages, 16 nested callbacks and 512 guest callback invocations per diagnostic process.
- Unicode procedure path; ASCII class names; basic borderless top-level popup with fixed dimensions from 1 to 1024 pixels. No child windows, menus, custom class storage, ANSI thunks, window decorations or resizing.
- Software BGRA raster operations reuse the bounded memory-surface implementation. No fonts/text, controls/dialogs, compositor, Direct3D/Vulkan/Metal translation, desktop shell, input routing or audio.
- Empty GetMessage waits, filtered queues, marshalled system-message posting, general scheduling, guest threads and child processes stop explicitly rather than pretending to work.
- Non-alertable relative NtDelayExecution up to one second uses actual nanosleep. General alertable/absolute waits are unfinished.
- Fixed diagnostic limits remain: 128 MiB guest allocations and 64 MiB native JIT pool. This does not establish Steam memory capacity or game performance.

GUI library startup also needs shared Windows metadata. The host finds the pinned ntdll's unique aligned `0x7ffe0000` pointer in writable non-executable data, and rebinds that loaded pointer to an owned read-only page. Missing/ambiguous candidates fail before execution. It provides the diagnostic Windows metadata, baseline processor-feature flags and clocks refreshed at NT boundaries. It leaves the native application's PAGEZERO range untouched. Arbitrary application reads of the fixed low address and continuously updated shared-page clocks are not supported. The port's optional guest JIT-alias probe returns actual absence of aliases; the FEX native code pool is separate from guest memory.

General `windowsGUIAvailable` and `windowsRuntimeAvailable` remain false. Only `windowDiagnosticVerified` records the fixed proof. User Steam, game and shortcut execution still use the unavailable backend.

## Verification

`build/WinCarry-Wine-Window-Retry2.xcresult`: **one physical test passed, zero failures**, 2026-12-27. [Summary](evidence/iPhone-Wine-window-tests.json), [per-process report](evidence/iPhone-Wine-window-passed.json), [System screen](evidence/iPhone-Wine-window-screen.png), [actual window pixels](evidence/iPhone-Wine-window.png). Process 8855 records native JIT, window diagnostic verification and one live frame. [All 57,600 pixels match](evidence/wine-window-device-pixels.log) the verified host window output.

Seven [host cases](evidence/wine-window-regressions.log) pass, and pass again with [the original adapter instrumented by ASAN/UBSAN](evidence/wine-window-adapter-sanitizers.log). They cover real paint/pixels and a 256-message queue, then reject hidden/no-display, wrong exit, invalid message output, empty external-input waits and bitmap-only false window proof. The positive executable also checks duplicate classes, invalid procedure/pointer rejection, both failed-creation sequences, invalid dimensions, unregistering a live class, application-message values, WM_QUIT, nested self-destruction and stale handles. [Sanitized trace](evidence/wine-window-sanitized-trace.log).

[PE sanitizer tests](evidence/wine-window-pe-sanitizers.log) check unique-pointer discovery, including missing/duplicate/read-only/unaligned candidates and ignored code occurrences, plus existing malformed-image regressions. [Earlier Wine startup tests](evidence/wine-window-startup-regressions.log) and [bitmap tests](evidence/wine-window-bitmap-regressions.log) still pass. Simulator compilation passes. The scoped reviewer found no remaining concrete blocker in the implemented subset.

The first phone attempt timed out enabling UI automation; another was rejected by iOS developer trust before the workload ran. The requested fresh retry succeeded, and automation is working again. Those failures do not indicate a GUI workload pass or crash.

Reproduce after the existing local toolchain/base runtime setup:

    python3 tools/build_wine.py graphics
    python3 tools/build_window_probe.py
    python3 tools/build_wine_server.py macos
    python3 tools/build_runtime.py host-wine-startup --sanitize
    python3 tools/test_window_host.py
    python3 tools/test_pe_loader.py
    python3 tools/build_wine_server.py ios
    xcodegen generate

`tools/verify_bitmap_capture.swift` compares the physical PNG to `build/wine-window-window.ppm`. The host-adapter sanitizer option does not instrument the unchanged FEX dependency libraries. Full product and Steam/game acceptance remain pending.
