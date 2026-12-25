"""Exercise the production crash-report save: a failed write keeps the previous report."""

from pathlib import Path
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[2]
SOURCE = (ROOT / "lib/hal/HalSystem.cpp").read_text()


def function(signature):
    start = SOURCE.index(signature)
    return SOURCE[start:SOURCE.index("\n}", start) + 2]


harness = r'''
#include <cassert>
#include <cstdint>
#include <string>
#include "FilePublication.h"
constexpr uint32_t PANIC_CAPTURE_MAGIC = 0x50414e49;
uint32_t panicCaptureMarker = 0;
bool panicReboot = true;
void clearLastLogs() {}
void pauseLogRetention(bool) {}
namespace HalSystem {
bool isRebootFromPanic() { return panicReboot; }
std::string getPanicInfo(bool) { return "new report, long enough to be cut"; }
''' + function("void checkPanic()") + r'''
}
constexpr char REPORT[] = "/crash_report.txt";
constexpr char STAGE[] = "/.crosspoint/crash-report.tmp";
const std::string fresh = HalSystem::getPanicInfo(true);
void boot(const char* previous) {
    files.clear();
    directories.clear();
    failRename.clear();
    failRemove.clear();
    failClose = false;
    maxFileSize = SIZE_MAX;
    panicReboot = true;
    panicCaptureMarker = PANIC_CAPTURE_MAGIC;
    if (previous) files[REPORT] = previous;
}
int main() {
    for (const char* previous : {static_cast<const char*>(nullptr), "old report"}) {
        boot(previous);
        HalSystem::checkPanic();
        assert(files.at(REPORT) == fresh && files.size() == 1);
        assert(panicCaptureMarker == 0);
    }
    // A full card: the old report stays whole and no partial file is left behind.
    boot("old report");
    maxFileSize = 10;
    HalSystem::checkPanic();
    assert(files.at(REPORT) == "old report" && !files.count(STAGE));
    assert(panicCaptureMarker == PANIC_CAPTURE_MAGIC);
    // A write whose flush fails counts as failed.
    boot("old report");
    failClose = true;
    HalSystem::checkPanic();
    failClose = false;
    assert(files.at(REPORT) == "old report" && panicCaptureMarker == PANIC_CAPTURE_MAGIC);
    // The swap fails half way: the old report comes back.
    boot("old report");
    failRename.insert(STAGE);
    HalSystem::checkPanic();
    assert(files.at(REPORT) == "old report" && panicCaptureMarker == PANIC_CAPTURE_MAGIC);
    // The next crash still gets its report over the leftovers.
    failRename.clear();
    HalSystem::checkPanic();
    assert(files.at(REPORT) == fresh && !files.count(STAGE) && panicCaptureMarker == 0);
    // Only the backup's cleanup fails: the new report is in place, so the panic counts as saved.
    boot("old report");
    failRemove.insert(FilePublication::BACKUP);
    HalSystem::checkPanic();
    assert(files.at(REPORT) == fresh && panicCaptureMarker == 0);
    // An ordinary boot touches nothing.
    boot("old report");
    panicReboot = false;
    HalSystem::checkPanic();
    assert(files.at(REPORT) == "old report" && files.size() == 1);
}
'''

with tempfile.TemporaryDirectory(prefix="crash-report-save-") as directory:
    path = Path(directory)
    (path / "test.cpp").write_text(harness)
    subprocess.run([
        "c++", "-std=c++20", "-Wall", "-Wextra", "-Werror",
        "-fsanitize=address,undefined", "-fno-omit-frame-pointer", "-DSIMULATOR",
        "-I", str(ROOT / "test/asset_download/stubs"), "-I", str(ROOT / "lib/FsHelpers"),
        str(path / "test.cpp"), "-o", str(path / "test"),
    ], check=True)
    subprocess.run([str(path / "test")], check=True)
print("Crash report save regression passed (ASan/UBSan)")
