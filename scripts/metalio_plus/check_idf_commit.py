# PlatformIO pre-script for the Metalio Plus env: lib/hal/S31Sleep.cpp re-creates two fixes inside ESP-IDF's S31
# pmu_sleep.c at fixed points of one commit's code. Stop the build when the prebuilt Arduino libraries carry another
# ESP-IDF commit, so the wraps are reviewed against that commit's pmu_sleep.c before a unit sleeps on them.
from pathlib import Path

Import("env")  # noqa: F821

PINNED = "94639ab7251"

libs = env.PioPlatform().get_package_dir("framework-arduinoespressif32-libs")  # noqa: F821
versions = Path(libs or "") / "esp32s31" / "versions.txt"
if not versions.is_file():
    versions = Path(libs or "") / "versions.txt"
text = versions.read_text() if versions.is_file() else ""
idf = next((line.split(":", 1)[1].strip() for line in text.splitlines() if line.startswith("esp-idf:")), "")
if PINNED not in idf:
    raise SystemExit(
        f"Metalio Plus: the Arduino libraries carry ESP-IDF '{idf or 'unknown'}', not {PINNED}. lib/hal/S31Sleep.cpp "
        "patches that commit's esp32s31 pmu_sleep.c (MPLL init, PSRAM clock handoff): review it against the new "
        "pmu_sleep.c, then update PINNED in scripts/metalio_plus/check_idf_commit.py."
    )
