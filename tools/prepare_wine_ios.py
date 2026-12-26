"""Prepare a separate Wine source overlay with WinCarry's original iOS changes.

The pinned dependency remains untouched. Copies are isolated, and an interrupted
initial copy is never treated as a complete overlay. No launcher or external
host integration is fetched.
"""
from pathlib import Path
import shutil
import subprocess
import tempfile


def prepare(source: Path, destination: Path) -> Path:
    revision = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=source, text=True).strip()
    marker = destination / ".wincarry-source-revision"
    if not marker.exists() or marker.read_text() != revision:
        with tempfile.TemporaryDirectory(prefix="Wine-overlay-", dir=destination.parent) as temporary:
            staged = Path(temporary) / "source"
            shutil.copytree(source, staged, ignore=shutil.ignore_patterns(".git"))
            (staged / marker.name).write_text(revision)
            # Only the generated build overlay is replaced; never the dependency.
            if destination.exists():
                shutil.rmtree(destination)
            staged.replace(destination)

    def write(relative, content):
        target = destination / relative
        with tempfile.NamedTemporaryFile(mode="w", prefix=target.name, dir=target.parent, delete=False) as temporary:
            temporary.write(content)
            staged = Path(temporary.name)
        staged.replace(target)

    # Optical/physical device ioctls have no public sandboxed iOS interface.
    # Use Wine's existing unsupported-device paths instead of macOS headers.
    name = "dlls/ntdll/unix/cdrom.c"
    text = (source / name).read_text()
    text = text.replace("#ifdef __APPLE__", "#if defined(__APPLE__) && !defined(WINE_IOS)")
    text = text.replace("#elif defined(__APPLE__)", "#elif defined(__APPLE__) && !defined(WINE_IOS)")
    text = text.replace("#elif defined __APPLE__", "#elif defined(__APPLE__) && !defined(WINE_IOS)")
    write(name, text)

    name = "dlls/ntdll/unix/file.c"
    text = (source / name).read_text()
    # Use the POSIX directory enumeration path; the optimized macOS path
    # depends on vnode types that the iOS public SDK does not expose.
    text = text.replace("#ifdef HAVE_GETATTRLIST", "#if defined(HAVE_GETATTRLIST) && !defined(WINE_IOS)")
    text = text.replace("#elif defined(__FreeBSD__) || defined(__FreeBSD_kernel__) || defined(__APPLE__)",
                        "#elif defined(__FreeBSD__) || defined(__FreeBSD_kernel__) || (defined(__APPLE__) && !defined(WINE_IOS))")
    write(name, text)

    name = "dlls/ntdll/unix/loader.c"
    text = (source / name).read_text()
    start = text.index("#pragma clang diagnostic push", text.index("static void apple_main_thread(void)"))
    end = text.index("    CFNotificationCenterGetDistributedCenter();", start) + len("    CFNotificationCenterGetDistributedCenter();")
    text = text[:start] + "#ifndef WINE_IOS\n" + text[start:end] + "\n#endif\n" + text[end:]
    write(name, text)
    # Embedded server code uses logical process objects rather than desktop
    # Mach bootstrap/debugger services. The original host policy supplies the
    # tracing interface and explicitly refuses unsupported scheduler services.
    name = "server/process.h"
    text = (source / name).read_text().replace("#ifdef __APPLE__\n#define USE_MACH", "#if defined(WINCARRY_EMBEDDED_SERVER)\n/* Host process policy supplied by WinCarry. */\n#elif defined(__APPLE__)\n#define USE_MACH")
    write(name, text)
    name = "server/thread.c"
    text = (source / name).read_text().replace("#elif defined(__APPLE__)", "#elif defined(__APPLE__) && !defined(WINCARRY_EMBEDDED_SERVER)")
    write(name, text)
    name = "server/unicode.c"
    text = (source / name).read_text().replace("static char *get_nls_dir(void)\n{", "static char *get_nls_dir(void)\n{\n#ifdef WINCARRY_EMBEDDED_SERVER\n    extern const char *wc_server_nls_directory(void);\n    return strdup(wc_server_nls_directory());\n#endif")
    write(name, text)
    name = "server/mapping.c"
    text = (source / name).read_text().replace("static int create_temp_file( file_pos_t size )\n{", "static int create_temp_file( file_pos_t size )\n{\n#ifdef WINCARRY_EMBEDDED_SERVER\n    extern int wc_server_temporary_mapping(file_pos_t size);\n    return wc_server_temporary_mapping(size);\n#endif")
    write(name, text)
    for name in ["server/request.c", "server/object.c"]:
        text = (source / name).read_text()
        text = text.replace('#include "config.h"', '#include "config.h"\n#ifdef WINCARRY_EMBEDDED_SERVER\n#include "WinCarryServerInternal.h"\n#endif')
        if name.endswith("request.c"):
            text = text.replace("    exit(1);", "#ifdef WINCARRY_EMBEDDED_SERVER\n    wc_server_abort();\n#else\n    exit(1);\n#endif")
        else:
            text = text.replace("    _exit( 0xDE );", "#ifdef WINCARRY_EMBEDDED_SERVER\n    wc_server_abort();\n#else\n    _exit( 0xDE );\n#endif")
        write(name, text)
    name = "server/registry.c"
    text = (source / name).read_text()
    text += '\n#ifdef WINCARRY_EMBEDDED_SERVER\n#include "WinCarryServerInternal.h"\n#include "EmbeddedRegistry.inc"\n#endif\n'
    write(name, text)
    return destination
