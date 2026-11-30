"""
PlatformIO pre-build script: give the crossink-simulator a Metalio E-INK4 Plus panel.

The simulator library (uxjulia/crossink-simulator, unpinned) only knows the Xteink and Sticky
panels. The Metalio Plus simulator env builds on its X4 Pro profile (touch, frontlight, Home key,
SDMMC: the Plus has all of them) and this script patches the env's own copy of the library
(.pio/libdeps/<env>/simulator) for the parts that differ:

  * the panel: 1216x684 instead of 800x480 (EInkDisplay.h), so InkTheme picks its 297 PPI theme;
  * framebuffer offsets in drawImage*: uint16_t overflows past 65535 bytes (152 x 684 = 103968);
  * the window title.

It runs only for envs that define SIMULATOR_DEVICE_METALIO_PLUS. Each patch is skipped when its
marker is already there and stops the build when its anchor is gone (the library moved on).
"""

try:
    Import("env")  # noqa: F821 (SCons-injected global)
except NameError:
    env = None
import os
import re

MARKER = "SIMULATOR_DEVICE_METALIO_PLUS"


def _defines(env):
    flags = env.get("BUILD_FLAGS", [])
    return any(MARKER in str(flag) for flag in flags) or any(
        MARKER == (d[0] if isinstance(d, (list, tuple)) else d) for d in env.get("CPPDEFINES", [])
    )


def _patch(path, pattern, replacement, what, count=1):
    with open(path, encoding="utf-8") as f:
        text = f.read()
    new_text, n = re.subn(pattern, replacement, text, count=count)
    if n == 0:
        raise RuntimeError(
            "simulator_metalio_plus.py: cannot patch %s in %s (the crossink-simulator changed); "
            "update scripts/simulator_metalio_plus.py" % (what, path)
        )
    with open(path, "w", encoding="utf-8") as f:
        f.write(new_text)
    print("Metalio Plus simulator: patched %s (%s)" % (os.path.basename(path), what))


def patch_simulator(env):
    src = os.path.join(env["PROJECT_DIR"], ".pio", "libdeps", env["PIOENV"], "simulator", "src")
    if not os.path.isdir(src):
        raise RuntimeError("simulator_metalio_plus.py: simulator library not found at %s" % src)

    eink = os.path.join(src, "EInkDisplay.h")
    with open(eink, encoding="utf-8") as f:
        if MARKER not in f.read():
            _patch(
                eink,
                r"#if defined\(SIMULATOR_DEVICE_X3\)(\s*static constexpr uint16_t DISPLAY_WIDTH = 792;)",
                "// Metalio E-INK4 Plus: 4.7\" 1216x684, 297 PPI (scripts/simulator_metalio_plus.py).\n"
                "#if defined(SIMULATOR_DEVICE_METALIO_PLUS)\n"
                "  static constexpr uint16_t DISPLAY_WIDTH = 1216;\n"
                "  static constexpr uint16_t DISPLAY_HEIGHT = 684;\n"
                "#elif defined(SIMULATOR_DEVICE_X3)\\1",
                "panel size",
            )

    display = os.path.join(src, "HalDisplay.cpp")
    with open(display, encoding="utf-8") as f:
        text = f.read()
    if MARKER not in text:
        _patch(
            display,
            r"#if defined\(SIMULATOR_DEVICE_STICKY\)(\s*static constexpr const char \*WINDOW_TITLE)",
            "#if defined(SIMULATOR_DEVICE_METALIO_PLUS)\n"
            'static constexpr const char *WINDOW_TITLE = "Simulator - Metalio E-INK4 Plus";\n'
            "#elif defined(SIMULATOR_DEVICE_STICKY)\\1",
            "window title",
        )
    if re.search(r"const uint16_t (destOffset|srcOffset)", text):
        _patch(
            display,
            r"const uint16_t (destOffset|srcOffset)",
            r"const uint32_t \1",
            "32-bit framebuffer offsets",
            count=0,
        )


if env is not None and _defines(env):
    patch_simulator(env)
