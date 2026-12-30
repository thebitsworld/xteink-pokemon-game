#!/usr/bin/env python3
"""Test the patch hook, fault-inject the real SdFat cache and run its FAT code on a card in memory, without a device.

Usage: python3 test/scripts/test_sdfat_patches.py [/path/to/SdFat-2.3.1]
Without a path it takes the copy a firmware build left under .pio/libdeps, and exits with 77 (skipped) when there is
none. Only temporary copies are changed.
"""
import importlib.util
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location("patch_sdfat", ROOT / "scripts/patch_sdfat.py")
patch = importlib.util.module_from_spec(spec)
spec.loader.exec_module(patch)


def expect_rejection(project, dependency):
    try:
        patch.apply_patches(project, dependency)
    except RuntimeError:
        return
    raise AssertionError("Unsafe patch input was accepted")


def unpatched(source, copy):
    """A copy of the dependency as its registry ships it, whatever patches the source already has."""
    shutil.copytree(source, copy)
    env = dict(os.environ, GIT_CEILING_DIRECTORIES=str(copy.parent))
    for name, relative, upstream, patched in reversed(patch.PATCHES):
        if patch.digest(copy / relative) == patched:
            subprocess.run(["git", "apply", "--reverse", str(ROOT / "scripts/sdfat_patches" / name)], cwd=copy, env=env,
                           check=True)
        assert patch.digest(copy / relative) == upstream, relative
    return copy


FAT_SOURCES = ("FatLib/FatFile", "FatLib/FatFileLFN", "FatLib/FatFileSFN", "FatLib/FatName", "FatLib/FatPartition",
               "FatLib/FatVolume", "common/FmtNumber", "common/FsCache", "common/FsDateTime", "common/FsName",
               "common/FsStructs", "common/FsUtf", "common/upcase")


def build_fat_test(project, dependency, name):
    # millis() only seeds SdFat's short names.
    (project / "stubs/fat.h").write_text(
        "#include <cstring>\nclass __FlashStringHelper;\n"
        "#if TEST_MILLIS\nunsigned long millis();\n#else\n"
        "inline unsigned long millis() { static unsigned long now; return now += 77; }\n#endif\n")
    executable = project / name
    subprocess.run(["c++", "-O2", "-std=c++20", "-include", str(project / "stubs/fat.h"), "-DENABLE_ARDUINO_FEATURES=0",
                    "-DENABLE_ARDUINO_SERIAL=0", "-DENABLE_ARDUINO_STRING=0", "-DUSE_BLOCK_DEVICE_INTERFACE=1",
                    "-DUSE_SEPARATE_FAT_CACHE=1", "-DUSE_UTF8_LONG_NAMES=1", "-DDESTRUCTOR_CLOSES_FILE=1",
                    "-I" + str(project / "stubs"), "-I" + str(dependency / "src"), "-I" + str(ROOT),
                    str(ROOT / "test/sdfat_cache/FatAllocationTest.cpp"),
                    *[str(dependency / "src" / (source + ".cpp")) for source in FAT_SOURCES], "-o", str(executable)],
                   check=True)
    return executable


def results(executable, *arguments):
    done = subprocess.run([str(executable), *arguments], capture_output=True, text=True)
    assert done.returncode == 0 and "\nDONE" in "\n" + done.stdout, done.stdout[-2000:] + done.stderr[-2000:]
    lines = [line.split() for line in done.stdout.splitlines() if line.startswith(("COST ", "CUT "))]
    return {line[1]: {key: int(value) for key, value in (item.split("=") for item in line[2:])} for line in lines}


def fsck(executable, scenario, folder):
    """dosfstools' own opinion of every card a power cut left, and of the same card after more writing.
    Lost clusters, two FAT copies that differ and chains longer than their file are what a cut may leave."""
    folder.mkdir()
    results(executable, "cuts", scenario, str(folder))
    images = sorted(folder.iterdir())
    assert len(images) > 20
    for image in images:
        output = subprocess.run([shutil.which("fsck.vfat", path="/usr/sbin:/sbin:" + os.environ["PATH"]), "-n",
                                 str(image)], capture_output=True, text=True).stdout
        assert not re.search(r"share clusters|Contains a free cluster|beyond limit|chain length is \d", output), (
            image.name + "\n" + output)
    shutil.rmtree(folder)


def test_fat(project, before, after):
    old = build_fat_test(project, before, "fat-before")
    new = build_fat_test(project, after, "fat-after")
    for what in ("full", "hints", "fragmented"):
        results(new, what)
    was, now = results(old, "costs"), results(new, "costs")
    print("sectors read:", was, now, sep="\n  ")
    # The first write after a mount and the one after a low cluster was freed read the FAT of all used space.
    assert was["2GB_hint"]["first"] > 500 and was["14GB_hint"]["after_delete"] > 3500
    assert now["2GB_hint"]["first"] < 10 and now["14GB_hint"]["first"] < 10
    assert all(case["after_delete"] < 10 for case in now.values())
    assert all(now[name]["first"] <= was[name]["first"] for name in was)
    was, now = results(old, "cuts"), results(new, "cuts")
    assert was.keys() == now.keys() and sum(case["damaged"] for case in was.values()) > 50
    for name, case in now.items():
        # A folder being renamed has both names for a moment, in any order of writes.
        assert case["dangling"] == case["damaged"] == 0, (name, case)
        assert case["shared"] == 0 or name.startswith("folders_") and case["shared"] <= was[name]["shared"], (name, case)
    print("power cuts:", sum(case["cuts"] for case in now.values()), "damaged before:",
          sum(case["damaged"] for case in was.values()), "now: 0")
    if shutil.which("fsck.vfat", path="/usr/sbin:/sbin:" + os.environ["PATH"]):
        fsck(new, "delete_and_new", project / "images")


def spi_reads(project, dependency, name):
    """What the reads of a card on SPI come to with the copy's SdSpiCard.cpp."""
    executable = project / name
    subprocess.run(["c++", "-O2", "-std=c++20", "-include", str(project / "stubs/fat.h"), "-DTEST_MILLIS=1",
                    "-DENABLE_ARDUINO_FEATURES=0", "-DENABLE_ARDUINO_SERIAL=0", "-DUSE_BLOCK_DEVICE_INTERFACE=1",
                    "-DSPI_DRIVER_SELECT=3", "-DSD_CHIP_SELECT_MODE=2", "-I" + str(dependency / "src"),
                    str(ROOT / "test/sdfat_cache/SpiCardReadTest.cpp"),
                    str(dependency / "src/SdCard/SdSpiCard/SdSpiCard.cpp"), "-o", str(executable)], check=True)
    done = subprocess.run([str(executable)], capture_output=True, text=True, timeout=60)
    assert done.returncode == 0, done.stdout + done.stderr
    return {key: int(value) for key, value in (item.split("=") for item in done.stdout.split())}


def test_spi(project, before, after):
    was, now = spi_reads(project, before, "spi-before"), spi_reads(project, after, "spi-after")
    print("card reads on SPI:", was, now, sep="\n  ")
    # The task lost the core while it waited: the card had answered, the read failed all the same. An immediate
    # retry of a failed read never worked either.
    assert was["lost_reads"] > 10 and was["retries_failed"] == 9
    assert now["lost_reads"] == now["retries_failed"] == 0


def run(supplied):
    with tempfile.TemporaryDirectory(prefix="crossink-sdfat-") as tmp:
        project = Path(tmp)
        source = unpatched(supplied, project / "upstream")
        shutil.copytree(ROOT / "scripts/sdfat_patches", project / "scripts/sdfat_patches")
        dependency = project / ".pio/libdeps/test/SdFat"
        shutil.copytree(source, dependency)
        patch.apply_patches(project, dependency)
        paths = [dependency / item[1] for item in patch.PATCHES]
        timestamps = [p.stat().st_mtime_ns for p in paths]
        patch.apply_patches(project, dependency)
        assert timestamps == [p.stat().st_mtime_ns for p in paths], "Reapplied patch rewrote files"
        # Shim only the transport selector; compile FsCache and its interfaces unchanged.
        stub = project / "stubs/SdCard"
        stub.mkdir(parents=True)
        (stub / "SdCard.h").write_text('class __FlashStringHelper;\n#include <common/SysCall.h>\n#include <common/FsBlockDeviceInterface.h>\n')
        for mode in (0, 1):
            executable = project / f"fault-test-{mode}"
            subprocess.run(["c++", "-std=c++17", "-include", "cstring", "-DENABLE_ARDUINO_FEATURES=0",
                            "-DUSE_BLOCK_DEVICE_INTERFACE=1", f"-DUSE_SEPARATE_FAT_CACHE={mode}",
                            f"-DEXPECTED_FAT_CACHE={mode}", "-I" + str(project / "stubs"),
                            "-I" + str(dependency / "src"), str(ROOT / "test/sdfat_cache/FsCacheFaultTest.cpp"),
                            str(dependency / "src/common/FsCache.cpp"), "-o", str(executable)], check=True)
            subprocess.run([str(executable)], check=True)
        before = project / "before"
        shutil.copytree(dependency, before)
        for _, relative, _, _ in patch.PATCHES[2:]:
            shutil.copyfile(source / relative, before / relative)
        test_fat(project, before, dependency)
        test_spi(project, before, dependency)
        # Validate every patch before changing any file (even if the first is pristine).
        paths[0].write_bytes((source / patch.PATCHES[0][1]).read_bytes())
        paths[1].write_text("unrecognized source\n")
        before = paths[0].read_bytes()
        expect_rejection(project, dependency)
        assert before == paths[0].read_bytes()
        (dependency / "library.properties").write_text("version=2.4.0\n")
        expect_rejection(project, dependency)
        expect_rejection(project, source)
        # A symlinked target may not escape the selected dependency directory.
        (dependency / "library.properties").write_text("version=2.3.1\n")
        outside = project / "outside.cpp"
        outside.write_bytes(before)
        paths[0].unlink()
        paths[0].symlink_to(outside)
        expect_rejection(project, dependency)
        assert outside.read_bytes() == before
        class SdkPass(dict):
            def GetLibBuilders(self):
                raise AssertionError("SDK-only pass must not resolve app dependencies")
        patch.patch_selected_dependency(SdkPass(ARDUINO_LIB_COMPILE_FLAG="Build"))
    print("PASS: cache read failures at all 513 lengths in both modes, dirty write retry, FAT allocation, power cuts, SPI waits, patch safety")


if __name__ == "__main__":
    if len(sys.argv) > 1:
        run(Path(sys.argv[1]).resolve())
    else:
        found = sorted(ROOT.glob(".pio/libdeps/*/SdFat/library.properties"))
        if not found:
            print("SKIP: no SdFat under .pio/libdeps; build a firmware first or pass its path")
            sys.exit(77)
        run(found[0].parent)
