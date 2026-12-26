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
- ARM64 and AMD64 ntdll.dll builds are bundled for restricted diagnostics, and Wine server objects are linked as a native iOS static library. The NLS asset l_intl.nls is included from the same revision. WinCarry supplies its own native address adapter. The original Windows test executable and PE loader are WinCarry code; another launcher's host runtime is not included.
- Rebuild with tools/build_wine.py probe. The original dependency checkout is unmodified; experimental iOS Unix changes are reproducibly generated in a separate source copy by tools/prepare_wine_ios.py. Preserve the source revision, these adapters/overlay instructions, build tool versions, and the bundled license texts when distributing corresponding source.
- Wine copyright/authorship, port notice, and license copies are retained under Resources/Licenses/Wine-*.

## StikDebug / StikJIT

- Reference: https://github.com/StikDebug/StikJIT .
- Revision: a9ccad90c7a8cb547f77ff338890e6633a65ac43.
- MPL-2.0. A license copy is retained.
- Its official URL protocol and capability-query documentation informed this independent integration. No StikJIT framework or script is bundled or linked.

Apple SDK frameworks are used under the development environment's terms. Steam and Steam Big Picture belong to Valve. Games and extra launchers retain their own licenses. No Steam binaries, game files, credentials, or game audiovisual assets are included.
