#pragma once
// Metalio Plus: this unit's panel VCOM from the factory record in the Bluetooth/audio chip (slot 470; findings in
// docs/development/metalio-e-ink4-plus.md "Panel VCOM"). The read takes a few seconds on UART1, so it runs in a
// background task after boot; the value it finds is cached in NVS (namespace "plus_vcom") so the next boot's first
// frame already runs at it. The chip's record outranks every other source (BoardMetalioPlus setBleChipVcomMv), and
// nothing here ever writes to the chip. Every call does nothing on other readers.
//
// Without a record the panel runs 1700 mV until the owner calibrates it (Settings > Display > Screen calibration >
// Panel VCOM): a TPS65185 kick-back measurement or the number on the panel's label, kept in the same namespace and
// handed to the board as its stored value (BoardMetalioPlus setVcomMv: below the chip's record, above 1700).

#include <cstdint>

namespace plus_vcom {

enum class CalibrationKind : uint8_t { None = 0, Measured = 1, Entered = 2 };

struct Calibration {
  uint16_t mv = 0;  // 0 = none
  CalibrationKind kind = CalibrationKind::None;
  bool tempKnown = false;  // the panel temperature the measurement ran at (TPS65185 thermistor)
  int8_t tempC = 0;
};

// What the panel runs now and where it came from.
struct InUse {
  uint16_t mv = 0;
  enum class Source : uint8_t { Default, Factory, Calibrated, Test } source = Source::Default;
};

struct Measurement {
  int runs = 0;
  int okRuns = 0;
  uint16_t mv = 0;      // mean of the good runs, rounded to the TPS65185's 10 mV step
  uint16_t spread = 0;  // max - min of the good runs
  bool tempKnown = false;
  int8_t tempC = 0;
  const char* error = nullptr;  // the first failed run's reason
  // A result worth keeping: four runs in five answered, they agree within 30 mV, and it lies in 1200-3000 mV.
  bool usable() const;
};

// Before display.begin(): hands the value cached by an earlier boot to the board, so the first power-up uses it.
void loadCached();
// After setup: reads the chip once in a background task (no-op when already started this boot).
void startRead();
// CMD:BOARD lines: what was cached, what the chip said, which VCOM runs.
void reportLines(void (*emit)(const char* line));

bool supported();  // the Plus outside the simulator
InUse inUse();
Calibration calibration();
// `runs` kick-back measurements (BoardMetalioPlus measureVcomKickback). The caller holds the RenderLock: the
// measurement powers the panel and scans null frames, so no page may be pushed meanwhile. Applies nothing.
Measurement measure(int runs = 5);
// Keeps a value (1200-3000 mV, 10 mV steps) in NVS and hands it to the board; the next panel power-up runs it.
bool saveCalibration(const Calibration& cal);
// Forgets the calibration: back to the chip's record, else 1700 mV.
bool clearCalibration();

}  // namespace plus_vcom
