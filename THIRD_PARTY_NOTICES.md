# Third-party notices

WinCarry's launcher, file manager, and host adapters are original project code. No Madeira or Playport launcher UI or host runtime is included.

## FEX (linked only in physical-device builds)

- Upstream: https://github.com/FEX-Emu/FEX — FEX-Emu contributors, MIT.
- iOS library port: https://github.com/willfaust/FEX — Will Faust and contributors.
- Revision: 1dc6ed4932bd231df1c53dd7b8043ffdee0ac34a.
- Port modifications: GPL-3.0-or-later, with the port's supplied additional permission.
- Dependency source is unmodified. Dependencies.lock.json and tools/build_runtime.py identify and fetch the exact source and nested submodule revisions.

The app includes original notices for FEX, its iOS port, fmt, xxHash, unordered_dense, range-v3, VIXL, SoftFloat, and Cephes under Resources/Licenses, accessible through Credits.

Notices do not replace corresponding-source obligations. A distributed combined runtime build must preserve applicable licenses and provide complete corresponding source, local changes, and build instructions.

## Wine (diagnostic DLLs and embedded server library)

- Upstream: https://www.winehq.org/ — Wine project contributors.
- Evaluated port: https://github.com/willfaust/wine .
- Revision: abf22e09603014b8f55bb79bd1cf6badf96c34ca.
- This port identifies itself as GPL-3.0-or-later; bundled third-party works retain their own licenses. See its LICENSE-MADEIRA.md, COPYING, and individual notices.
- ARM64 and AMD64 ntdll.dll builds and directly built Wine base/GUI DLLs are bundled for restricted diagnostics; Wine server objects are linked as a native iOS static library. Required Wine NLS assets are included from the same revision. WinCarry supplies its own native address adapter, NT/window/message boundary and software display integration. The original Windows test executables and PE loader are WinCarry code; another launcher's host runtime is not included.
- Rebuild with tools/build_wine.py probe. The original dependency checkout is unmodified; experimental iOS Unix changes are reproducibly generated in a separate source copy by tools/prepare_wine_ios.py. Preserve the source revision, these adapters/overlay instructions, build tool versions, and the bundled license texts when distributing corresponding source.
- Wine copyright/authorship, port notice, and license copies are retained under Resources/Licenses/Wine-*.

Wine's user32 build statically includes its bundled libpng and zlib. Their authors' notices are preserved verbatim as Resources/Licenses/Wine-libpng.txt and Wine-zlib.txt and appear in the app's bundled license list. These components retain the PNG Reference Library license and zlib license respectively.

## StikDebug / StikJIT

- Reference: https://github.com/StikDebug/StikJIT .
- Revision: a9ccad90c7a8cb547f77ff338890e6633a65ac43.
- MPL-2.0. A license copy is retained.
- Its official URL protocol and capability-query documentation informed this independent integration. No StikJIT framework or script is bundled or linked.

Apple SDK frameworks are used under the development environment's terms. Steam and Steam Big Picture belong to Valve. Games and extra launchers retain their own licenses. No Steam binaries, game files, credentials, or game audiovisual assets are included.

## MoltenVK 1.4.2 and DXVK 3.2.1

The user approved these direct graphics dependencies. No launcher, host driver or application code from another launcher is included.

- MoltenVK: https://github.com/KhronosGroup/MoltenVK, The Brenwill Workshop, Khronos and contributors; Apache-2.0, with supplied third-party terms retained. The official public-API iOS static library is linked for the native Vulkan clear/readback diagnostic. The separate official macOS archive is used for host verification. Private-API archives are not used.
- DXVK: https://github.com/doitsujin/dxvk, Philip Rebohle, Joshua Ashton, Robin Kertels, Jeffrey Ellison and contributors. Version 3.2.1's supplied LICENSE uses the zlib/libpng license. Its original AMD64 d3d11/dxgi DLLs are bundled for the restricted startup diagnostic. Earlier upstream license labels must not replace this exact release's text.
- Exact release URLs and SHA-256 hashes are pinned in GraphicsDependencies.lock.json. Reproduce preparation with `python3 tools/prepare_graphics.py`; reproduce the original DXVK workload and direct Wine closure with `python3 tools/build_direct3d_probe.py --backend dxvk`.
- Unmodified MoltenVK, DXVK, SPIRV-Cross and SPIRV-Headers license texts/notices are available through Credits. SPIRV-Cross revision 6c09849fe88c48eaed08413aa022aaa136a3a057 and SPIRV-Headers revision 29981f65241605e08b0ede4cfeb999fe3b723c6a match the MoltenVK release's ExternalRevisions manifest. Original WinCarry code supplies its diagnostic wrapper; third-party source is not changed.

Native Vulkan GPU proof and DXVK DLL startup do not establish Direct3D rendering. The Windows Vulkan driver bridge and a DXVK implementation compatible with MoltenVK's actual feature set remain required.
