# Interactive Windows GUI and Metal GDI

The fixed interactive test passes on the iPhone 13 Pro Max. Actual Wine user32 creates a parent and a custom child window. Native touch and on-screen text reach the guest window procedures through FEX, change their drawing, and finish the Windows message loop. Original Metal kernels execute the admitted GDI drawing, and a native Metal view presents the result.

This is GPU-backed GDI fill/copy and presentation. Direct3D/DXGI, Vulkan/OpenGL translation, Steam and game execution remain unavailable. No game performance or complete Windows GUI claim follows from this diagnostic.

## Broader GUI behavior

The original window host now admits child-window ownership, client/screen geometry and coordinate conversion, parent/thread queries, inherited visibility, focus and mouse capture, synchronous 64-bit SendMessage results, filtered PeekMessage and GetMessage, and descendant-first destruction. Compositing/hit testing follows the owned tree's creation order and clips children to their ancestors. Invalid handles/filter ranges return errors; GetMessage errors return -1, distinct from WM_QUIT.

The Windows fixture checks geometry, invalid focus/capture, hidden-parent visibility/focus, posted messages, non-removing/removing peeks and their filters, a 64-bit message result, focus/capture messages, mouse coordinates/button state, text, repainting and destruction. Its child is an original custom control, not the standard Wine BUTTON implementation. Fonts, standard controls, menus, dialogs, resizing, desktop shell and general window management remain unfinished.

## Input path

`InputChannel` is an owned, reference-counted native queue protected by a mutex/condition variable. It bounds events at 256, coalesces adjacent pointer moves, validates event fields and supports cancellation. The guest thread waits there while the native UI remains responsive. Diagnostic input waits have a 30-second limit.

`InteractiveMetalSurface` converts its actual aspect-fit content rectangle to root-client pixels. Touch produces mouse move/down/up events. `UIKeyInput` provides UTF-16 text, Return and deletion; navigation-key presses provide the admitted virtual-key events. The host resolves hit testing, capture and focus on the guest thread, then supplies Windows messages to the actual window procedure. Coordinate transforms use checked arithmetic. Comprehensive layouts/IME, Raw Input, controllers and general asynchronous input behavior are not established.

Closing the sheet cancels the channel and wakes the guest wait. Native and Swift owners retain it until execution/callbacks finish. The physical cancellation test opens the keyboard, closes the session during the resize, waits for cleanup, then starts a fresh session and completes real input.

## GPU path

`MetalRaster.mm` contains original integer Metal compute kernels for clipped 32-bit BI_RGB PATCOPY, BLACKNESS, WHITENESS, DSTINVERT and SRCCOPY. Source snapshots preserve overlapping-copy behavior. Dimensions and storage are bounded independently, command completion is checked, and only completed nonempty GPU commands increment the count. Clipped empty operations return success without a GPU command; errors cannot count as GPU success. The interactive path requires Metal and does not substitute CPU drawing when Metal is unavailable.

The current implementation copies guest pixels into shared Metal buffers and reads them back after completion. Child composition and upload copies still use CPU memory. It is a bring-up path, not a zero-copy compositor or a speed benchmark. The earlier memory-bitmap and popup diagnostics keep their separately verified CPU behavior.

The native `MTKView` uses original vertex/fragment shaders to display BGRA textures. Frames use immutable textures so the CPU cannot replace bytes being sampled by an earlier command. Drawable presentation callbacks count actual device presentations. Callbacks capture their submission-time run UUID; stale presentation/error callbacks cannot credit or cancel a new run. A new run clears cached pixels/textures, and a current-run Metal error invalidates current verification. Simulator compilation excludes the unavailable physical presentation callback and does not infer phone verification.

## Verified results

`build/WinCarry-Interactive-Verified.xcresult` passed **two physical tests, zero failures**, on 2026-12-27: touch/text input and cancellation/restart. [Summary](evidence/iPhone-interactive-tests.json), [device report](evidence/iPhone-interactive-passed.json), [current report](evidence/iPhone-interactive-current.json), [screen](evidence/iPhone-interactive-screen.png), [restart screen](evidence/iPhone-interactive-restart-screen.png), [rendered pixels](evidence/iPhone-interactive.png).

The final reports match process 9232 and the same run UUID. They record interactiveGUIVerified=true, four native input messages, eight completed Metal GDI commands, six drawable presentations, native JIT verification and no presentation error. [All 57,600 pixels match the host result](evidence/interactive-device-pixels.log). General GUI/Windows and Direct3D flags remain false. Historical proof does not establish JIT readiness after relaunch.

[Seven host cases](evidence/interactive-adapter-sanitizers.log) pass under original-adapter ASAN/UBSAN: normal input, virtual-key assertions, wrong exit after rendering, cancellation, wrong character, a window-only false-proof attempt and injected Metal unavailability. [GPU differential tests](evidence/metal-raster-sanitizers.log) compare 300 randomized cases against the independently tested CPU raster, execute 118 actual GPU commands, and check invalid/empty operations. [Input tests](evidence/input-channel-sanitizers.log) check bounds, order, coalescing, cross-thread cancellation and retained lifetime. Existing startup, popup and bitmap regressions and simulator compilation pass. Review's message-error and callback-generation findings are resolved.

These tests do not inject every possible GPU driver fault or force every delayed-callback timing. Current error/epoch handling was also reviewed. The first automation attempts timed out before test execution; resetting the test helper and the user's phone approval restored automation. The final physical workload passes.

Reproduce after the existing pinned toolchain/runtime setup:

    python3 tools/build_window_probe.py
    python3 tools/build_runtime.py host-wine-startup --sanitize
    python3 tools/test_interactive_host.py

`tools/test_metal_raster.cpp` and `tools/test_input_channel.cpp` provide standalone sanitized primitive tests. `tools/verify_bitmap_capture.swift` compares the physical PNG with `build/interactive-interactive.ppm`. The host adapter sanitizer flag does not instrument the unchanged FEX dependency libraries.

The launcher and host code remain original; no other launcher's driver is included. Existing direct Wine/FEX and bundled component notices remain in Credits. No new third-party graphics runtime was added. Steam still needs general GUI and input, Direct3D compatibility, persistent filesystem/prefix behavior, exceptions, threads and child processes, plus actual client/game acceptance. The 128 MiB guest and 64 MiB JIT diagnostic budgets remain provisional.
