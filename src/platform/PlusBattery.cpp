#include "PlusBattery.h"

#include <BoardConfig.h>

#include <cstdio>

#if FREEINK_DEVICE_METALIO_PLUS && !defined(SIMULATOR)

#include <MetalioPlusBoard.h>

namespace plus_battery {
namespace {

// One 16-bit standard command of the gauge: the command byte is sent as a register pointer, then two bytes are read.
// readRegisters() holds metalio_plus::i2cLock() for the transfer.
bool gaugeWord(const uint8_t command, uint16_t& out) {
  uint8_t b[2] = {};
  if (!freeink::metalio_plus::readRegisters(GAUGE_ADDR, command, b, 2)) return false;
  out = static_cast<uint16_t>(b[0] | (b[1] << 8));
  return true;
}

}  // namespace

bool supported() { return true; }

bool read(Reading& r) {
  r = Reading{};
  uint16_t v = 0;
  if ((r.socKnown = gaugeWord(BQ_STATE_OF_CHARGE, v))) r.soc = v;
  if ((r.mvKnown = gaugeWord(BQ_VOLTAGE, v))) r.mv = v;
  // A gauge that answers neither is not there: no ten more failed reads (each one rebuilds the bus).
  if (r.socKnown || r.mvKnown) {
    if ((r.currentKnown = gaugeWord(BQ_CURRENT, v))) r.currentMa = static_cast<int16_t>(v);
    if ((r.avgCurrentKnown = gaugeWord(BQ_AVERAGE_CURRENT, v))) r.avgCurrentMa = static_cast<int16_t>(v);
    if ((r.tempKnown = gaugeWord(BQ_TEMPERATURE, v))) r.tempDeciK = v;
    if ((r.statusKnown = gaugeWord(BQ_BATTERY_STATUS, v))) r.status = v;
    if ((r.remainingKnown = gaugeWord(BQ_REMAINING, v))) r.remainingMah = v;
    if ((r.fullKnown = gaugeWord(BQ_FULL_CHARGE, v))) r.fullMah = v;
    if ((r.designKnown = gaugeWord(BQ_DESIGN_CAPACITY, v))) r.designMah = v;
    if ((r.cyclesKnown = gaugeWord(BQ_CYCLE_COUNT, v))) r.cycles = v;
    if ((r.tteKnown = gaugeWord(BQ_TIME_TO_EMPTY, v))) r.tteMin = v;
    if ((r.ttfKnown = gaugeWord(BQ_TIME_TO_FULL, v))) r.ttfMin = v;
    if ((r.opKnown = gaugeWord(BQ_OPERATION_STATUS, v))) r.opStatus = v;
  }
  uint8_t s = 0;
  if ((r.chargerKnown = freeink::metalio_plus::readRegister8(CHARGER_ADDR, CHARGER_STATUS1, s))) r.status1 = s;
  return r.socKnown || r.mvKnown || r.currentKnown || r.chargerKnown;
}

}  // namespace plus_battery

#else  // not the Plus: sample values for the Plus simulator's battery page

namespace plus_battery {

bool supported() {
#if defined(SIMULATOR_DEVICE_METALIO_PLUS)
  return true;
#else
  return false;
#endif
}

bool read(Reading& r) {
  r = Reading{};
  if (!supported()) return false;
  r.socKnown = r.mvKnown = r.currentKnown = r.avgCurrentKnown = r.tempKnown = r.statusKnown = true;
  r.remainingKnown = r.fullKnown = r.designKnown = r.cyclesKnown = r.tteKnown = r.ttfKnown = r.chargerKnown = true;
  r.soc = 76;
  r.mv = 4012;
  r.currentMa = 412;
  r.avgCurrentMa = 398;
  r.tempDeciK = 2984;  // 25.2 C
  r.status = 0;
  r.remainingMah = 1364;
  r.fullMah = 1795;
  r.designMah = 1871;
  r.cycles = 23;
  r.tteMin = BQ_TIME_NONE;
  r.ttfMin = 52;
  r.opKnown = true;
  r.opStatus = 0x0016;  // sealed, VDQ
  r.status1 = static_cast<uint8_t>((static_cast<uint8_t>(Phase::ConstantCurrent) << 3) | static_cast<uint8_t>(Source::UsbDcp));
  return true;
}

}  // namespace plus_battery

#endif

namespace plus_battery {

void reportLines(void (*emit)(const char* line)) {
  if (!emit || !supported()) return;
  Reading r;
  read(r);
  char line[200];
  std::snprintf(line, sizeof(line),
                "battery soc=%d mv=%d ma=%d avg_ma=%d temp_dk=%d status=0x%04x rem=%d fcc=%d dc=%d cycles=%d tte=%d "
                "ttf=%d status1=%s0x%02x charge=%d",
                r.socKnown ? r.soc : -1, r.mvKnown ? r.mv : -1, r.currentKnown ? r.currentMa : -9999,
                r.avgCurrentKnown ? r.avgCurrentMa : -9999, r.tempKnown ? r.tempDeciK : -1,
                r.statusKnown ? r.status : 0xFFFFu, r.remainingKnown ? r.remainingMah : -1,
                r.fullKnown ? r.fullMah : -1, r.designKnown ? r.designMah : -1, r.cyclesKnown ? r.cycles : -1,
                r.tteKnown ? r.tteMin : -1, r.ttfKnown ? r.ttfMin : -1, r.chargerKnown ? "" : "FAIL ", r.status1,
                static_cast<int>(chargeState(r)));
  emit(line);
}

}  // namespace plus_battery
