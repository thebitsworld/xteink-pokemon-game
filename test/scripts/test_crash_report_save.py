"""Exercise the production crash-report save: a failed write keeps the previous report."""

from pathlib import Path
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[2]
SOURCE = (ROOT / "lib/hal/HalSystem.cpp").read_text()


def paths():
    start = SOURCE.index("constexpr char CRASH_REPORT[]")
    return SOURCE[start:SOURCE.index("\n\n", start) + 1]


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
''' + (paths() + function("void recoverCrashReport()") + function("bool publishCrashReport()") +
       function("void checkPanic()")) + r'''
}
constexpr const char* REPORT = HalSystem::CRASH_REPORT;
constexpr const char* STAGE = HalSystem::CRASH_REPORT_STAGE;
constexpr const char* PREVIOUS = HalSystem::CRASH_REPORT_PREVIOUS;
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
    assert(files.at(REPORT) == "old report" && files.size() == 1 && panicCaptureMarker == PANIC_CAPTURE_MAGIC);
    // The next crash still gets its report.
    failRename.clear();
    HalSystem::checkPanic();
    assert(files.at(REPORT) == fresh && !files.count(STAGE) && panicCaptureMarker == 0);
    // Only the backup's cleanup fails: the new report is in place, so the panic counts as saved.
    boot("old report");
    failRemove.insert(PREVIOUS);
    HalSystem::checkPanic();
    assert(files.at(REPORT) == fresh && panicCaptureMarker == 0);
    // ...and that leftover neither replaces the new report nor blocks the next one.
    failRemove.clear();
    panicReboot = false;
    HalSystem::checkPanic();
    assert(files.at(REPORT) == fresh && files.size() == 1);
    // A failed rename leaves no stage file, whichever rename it was and with or without an old report.
    boot(nullptr);
    failRename.insert(STAGE);
    HalSystem::checkPanic();
    assert(files.empty() && panicCaptureMarker == PANIC_CAPTURE_MAGIC);
    boot("old report");
    failRename.insert(REPORT);
    HalSystem::checkPanic();
    assert(files.at(REPORT) == "old report" && files.size() == 1);
    // Neither rename nor the way back works: nothing is lost, and the next boot finishes the swap.
    boot("old report");
    failRename = {STAGE, PREVIOUS};
    HalSystem::checkPanic();
    assert(files.at(PREVIOUS) == "old report" && files.at(STAGE) == fresh);
    failRename.clear();
    panicReboot = false;
    HalSystem::checkPanic();
    assert(files.at(REPORT) == fresh && files.size() == 1);
    // A transfer's orphaned backup blocks FilePublication for good, but not the crash report.
    for (const char* previous : {static_cast<const char*>(nullptr), "old report"}) {
        boot(previous);
        assert(FilePublication::prepare());
        files[FilePublication::BACKUP] = "someone's book";
        assert(!FilePublication::recover());
        HalSystem::checkPanic();
        assert(files.at(REPORT) == fresh && panicCaptureMarker == 0);
        assert(files.at(FilePublication::BACKUP) == "someone's book" && files.size() == 2);
    }
    // Power cuts, seen at the next ordinary boot. While writing: the partial stage file goes, the old report stays.
    boot("old report");
    panicReboot = false;
    files[STAGE] = "new rep";
    HalSystem::checkPanic();
    assert(files.at(REPORT) == "old report" && files.size() == 1);
    // Between the renames: the complete new report is published.
    boot(nullptr);
    panicReboot = false;
    files[PREVIOUS] = "old report";
    files[STAGE] = fresh;
    HalSystem::checkPanic();
    assert(files.at(REPORT) == fresh && files.size() == 1);
    // Only the old report is left: it comes back.
    boot(nullptr);
    panicReboot = false;
    files[PREVIOUS] = "old report";
    HalSystem::checkPanic();
    assert(files.at(REPORT) == "old report" && files.size() == 1);
    // Before the old report's removal: the new one stays.
    boot(fresh.c_str());
    panicReboot = false;
    files[PREVIOUS] = "old report";
    HalSystem::checkPanic();
    assert(files.at(REPORT) == fresh && files.size() == 1);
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
