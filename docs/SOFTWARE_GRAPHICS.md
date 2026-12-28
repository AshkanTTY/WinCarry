# First software graphics integration

The fixed **Run Wine software bitmap test** passes on the physical iPhone 13 Pro Max. This is a memory-DIB diagnostic, not a Windows window, desktop, accelerated graphics driver, or Steam-capable runtime.

## Execution path

Wine's own loader initializes the original AMD64 executable and directly compiled Wine kernel32/kernelbase/win32u DLLs inside FEX. The unmodified Wine win32u PE syscall stubs are bound, in mapped guest memory, to WinCarry's original NT boundary. The host implements the admitted graphics operations; this does not reuse another launcher's driver or Wine's native Unix graphics engine. Wine's optional native Unix-library load request returns STATUS_NOT_SUPPORTED rather than a fictitious function table.

The executable creates a memory DC and 32-bit BI_RGB DIB, selects owned solid brushes, draws clipped rectangles and copies pixels. It checks guest pixel values and handle failures, flushes a diagnostic snapshot, releases its graphics objects and exits 42 through Wine. Only a verified initial Wine handoff, actual process exit 42, no unsupported call, and a flushed surface permit the native capture API to publish pixels. SwiftUI displays the copied top-down BGRA buffer through CoreGraphics. No arbitrary executable launch uses this path.

## Admitted subset

| System call | Behavior |
| --- | --- |
| NtGdiCreateCompatibleDC | Owned memory DC; no display/printer DC |
| NtGdiCreateDIBSection | Private 32-bit BI_RGB, positive width, signed height, no shared section/color-space options |
| NtGdiCreateSolidBrush | Owned RGB solid brush |
| NtGdiSelectBitmap / NtGdiSelectBrush | Validate ownership; a DIB cannot be selected into two DCs; restore private default handles |
| NtGdiPatBlt | Identity coordinates, clipped PATCOPY/BLACKNESS/WHITENESS/DSTINVERT |
| NtGdiBitBlt | Clipped SRCCOPY with an overlapping-source snapshot |
| NtGdiDeleteObjectApp | Release objects; reject stale handles and selected bitmap/brush deletion |
| NtGdiFlush | Diagnostic snapshot of exactly one selected DIB; does not present a Windows display |

The diagnostic caps each dimension at 1024, each graphics object category at 64 objects, and live DIB pixel storage at 16 MiB within the existing 128 MiB guest allocation budget. DIB storage belongs to tracked guest memory. Guest NT buffer accesses are checked before native drawing/copying. DIB ownership prevents direct NT free/protection changes through those services; cleanup releases the backing allocation. Native 16 KiB page and guest exception limitations documented in WINE_HOST.md still apply.

Other graphics services or raster modes stop explicitly by name. There are no windows, GDI fonts/text, transforms, regions, menus, compositor, message queue, input routing, Direct3D/Vulkan/Metal translation, audio, or live display presentation yet. The general backend remains UnavailableWindowsRuntime.

## Windows service additions

NtQueryEvent returns actual Wine-server manual/automatic type and state with required-length, pointer, access and stale-handle checks. NtDuplicateObject uses the real Wine duplicate-handle request for admitted same-process server handles and Wine's access checks. Duplicates share object state and survive source closure. Reduced-rights handles stay restricted. CLOSE_SOURCE, cross-process duplication, and private diagnostic file/section handle duplication remain unavailable. Win32 CreateEventW now admits empty object attributes; named/security/inherited event creation is still unsupported. Waits and guest scheduling are not established by these tests.

## Reproduction and evidence

    python3 tools/build_wine.py graphics
    python3 tools/build_startup_probe.py
    python3 tools/build_graphics_probe.py
    python3 tools/build_wine_server.py macos
    python3 tools/build_runtime.py host-wine-startup --sanitize
    python3 tools/test_graphics_host.py

The sanitizer flag instruments the original host adapter; dependency libraries are unchanged. The separate `tools/test_software_raster.cpp` is compiled with address/undefined-behavior sanitizers and checks 1000 randomized copies against an independent logical-coordinate model, plus clipping, orientation, odd stride, color, guard-byte and capture checks. `tools/build_wine_server.py macos --sanitize` separately instruments the real embedded server and runs 20 session lifecycles.

The final physical run, `build/WinCarry-Wine-Graphics-Services-Final.xcresult`, passed two tests and zero failures: expanded Win32 console/services and software graphics. [Result summary](evidence/iPhone-Wine-graphics-services-tests.json), [service report](evidence/iPhone-Wine-services-passed.json), [bitmap report](evidence/iPhone-Wine-bitmap-passed.json), [native screen](evidence/iPhone-Wine-bitmap-screen.png), and [actual 320×180 guest bitmap](evidence/iPhone-Wine-bitmap.png) retain the proof. Reports have separate process IDs; neither infers JIT or other diagnostic results across processes.

`tools/verify_bitmap_capture.swift` compares the decoded physical PNG with the host PPM; [all 57,600 pixels match](evidence/wine-graphics-device-pixels.log). [Host regressions](evidence/wine-graphics-host-regressions.log) reject missing flush, wrong exit and unknown graphics service without publishing an image. [Adapter sanitizer runs](evidence/wine-graphics-adapter-sanitizers.log), [Win32 service sanitizer trace](evidence/wine-services-adapter-sanitizers.log), [server sanitizers](evidence/wine-graphics-server-sanitizers.log), and [raster sanitizer result](evidence/wine-graphics-raster-sanitizers.log) pass. Dynamic gateway names use reference-stable storage so mapping win32u cannot invalidate the currently dispatched syscall's name.

Tracked Wine and FEX dependency sources remain unchanged. See THIRD_PARTY_NOTICES.md for direct dependency credits. Full product, Steam, and game acceptance remain pending.
