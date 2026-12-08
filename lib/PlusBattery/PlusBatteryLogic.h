#pragma once

// Metalio E-INK4 Plus battery and charger readings, decoded without hardware (host test: test/plus_battery).
// Everything here is READ-ONLY: the firmware never writes the BQ27220 gauge or the CX25601N charger (the
// "PLUS-WRITES:gauge=0;charger=0" stamp, scripts/metalio_plus/flash_plus.py). src/platform/PlusBattery reads the
// registers below; lib/hal uses the same decoding for the battery percent and the USB/charging signal.

#include <stdint.h>

namespace plus_battery {

// --- BQ27220 fuel gauge (I2C 0x55), standard commands, 16-bit little-endian (TI SLUUBD4A) -----------------------
constexpr uint8_t GAUGE_ADDR = 0x55;
constexpr uint8_t BQ_TEMPERATURE = 0x06;       // 0.1 K
constexpr uint8_t BQ_VOLTAGE = 0x08;           // mV
constexpr uint8_t BQ_BATTERY_STATUS = 0x0A;    // flags below
constexpr uint8_t BQ_CURRENT = 0x0C;           // signed mA, positive = into the battery
constexpr uint8_t BQ_REMAINING = 0x10;         // RemainingCapacity, mAh
constexpr uint8_t BQ_FULL_CHARGE = 0x12;       // FullChargeCapacity, mAh
constexpr uint8_t BQ_AVERAGE_CURRENT = 0x14;   // signed mA
constexpr uint8_t BQ_TIME_TO_EMPTY = 0x16;     // minutes, 0xFFFF = not discharging
constexpr uint8_t BQ_TIME_TO_FULL = 0x18;      // minutes, 0xFFFF = not charging
constexpr uint8_t BQ_CYCLE_COUNT = 0x2A;
constexpr uint8_t BQ_STATE_OF_CHARGE = 0x2C;   // percent
constexpr uint8_t BQ_DESIGN_CAPACITY = 0x3C;   // mAh
constexpr uint8_t BQ_OPERATION_STATUS = 0x3A;  // flags below; a standard command, answers while sealed

constexpr uint16_t BQ_STATUS_DSG = 1u << 0;    // discharging
constexpr uint16_t BQ_STATUS_FC = 1u << 9;     // full charge detected
constexpr uint16_t BQ_STATUS_FD = 1u << 15;    // full discharge detected
constexpr uint16_t BQ_TIME_NONE = 0xFFFF;
// OperationStatus() (SLUUBD4A 2.27): EDV2 = the cell is below the EDV2 threshold (near empty); VDQ = this discharge
// qualifies for a FullChargeCapacity update (1.1.3); CFGUPDATE = CONFIG UPDATE mode, gauging suspended.
constexpr uint16_t BQ_OP_EDV2 = 1u << 3;
constexpr uint16_t BQ_OP_VDQ = 1u << 4;
constexpr uint16_t BQ_OP_CFGUPDATE = 1u << 10;

// Current() dead band, as the vendor firmware and MetalioPlusLogic.h (GAUGE_CURRENT_DEADBAND_MA): +-5 mA is noise.
constexpr int16_t CURRENT_DEADBAND_MA = 5;

// --- CX25601N charger (I2C 0x6B), REG 0x1E STATUS1 (vendor cx25601n.cc) -----------------------------------------
constexpr uint8_t CHARGER_ADDR = 0x6B;
constexpr uint8_t CHARGER_STATUS1 = 0x1E;  // CHG_STAT [4:3], VBUS_STAT [2:0]

enum class Phase : uint8_t { Idle = 0, ConstantCurrent = 1, ConstantVoltage = 2, TopOff = 3 };
// VBUS_STAT: 0 no input, 1 USB SDP (computer), 2 USB CDP, 3 USB DCP (wall charger), 4 unknown adapter,
// 5 non-standard adapter, 6 adapter, 7 OTG (the board powers the port).
enum class Source : uint8_t { None = 0, UsbSdp = 1, UsbCdp = 2, UsbDcp = 3, Unknown = 4, NonStandard = 5, Adapter = 6, Otg = 7 };

constexpr Phase phaseFromStatus1(uint8_t reg) { return static_cast<Phase>((reg >> 3) & 0x03); }
constexpr Source sourceFromStatus1(uint8_t reg) { return static_cast<Source>(reg & 0x07); }
// A cable that supplies the board: any VBUS_STAT but "none" and OTG.
constexpr bool inputFromStatus1(uint8_t reg) { return (reg & 0x07) != 0 && (reg & 0x07) != 7; }
// A cable by either field: VBUS_STAT, or a charge phase (the charger only runs one, or reports the top-off / done
// phase, with an input; with D+/D- detection off VBUS_STAT reads 0 even then). A full cell on a cable draws no
// current, so the gauge cannot tell there; the phase can.
constexpr bool cableFromStatus1(uint8_t reg) {
  return inputFromStatus1(reg) || ((reg & 0x07) != 7 && phaseFromStatus1(reg) != Phase::Idle);
}

// One sample of both chips. Every field has its own "known": a register that did not answer stays unknown.
struct Reading {
  bool socKnown = false;
  uint16_t soc = 0;
  bool mvKnown = false;
  uint16_t mv = 0;
  bool currentKnown = false;
  int16_t currentMa = 0;
  bool avgCurrentKnown = false;
  int16_t avgCurrentMa = 0;
  bool tempKnown = false;
  uint16_t tempDeciK = 0;
  bool statusKnown = false;
  uint16_t status = 0;
  bool remainingKnown = false;
  uint16_t remainingMah = 0;
  bool fullKnown = false;
  uint16_t fullMah = 0;
  bool designKnown = false;
  uint16_t designMah = 0;
  bool cyclesKnown = false;
  uint16_t cycles = 0;
  bool tteKnown = false;
  uint16_t tteMin = BQ_TIME_NONE;
  bool ttfKnown = false;
  uint16_t ttfMin = BQ_TIME_NONE;
  bool chargerKnown = false;
  uint8_t status1 = 0;
  bool opKnown = false;
  uint16_t opStatus = 0;
};

enum class Charge : uint8_t {
  Unknown,      // neither chip answered
  OnBattery,    // no input
  Charging,     // the charger runs a phase, or current flows into the cell
  Full,         // input present, charge done
  NotCharging,  // input present, the charger idle below full
};

// Charge state from both chips. The gauge's current decides first: the vendor firmware turns the charger's D+/D-
// detection off, after which VBUS_STAT reads 0 with a cable in (inkdesk-metalio docs/battery-soc-and-charge.md 4.1,
// 5; seen here in USB Drive), while Current() still shows the charge. A current inside the dead band means the board
// runs from the cable (awake on battery it always draws more than 5 mA): plugged in, full or idle.
constexpr Charge chargeState(const Reading& r) {
  const bool flowingIn = r.currentKnown && r.currentMa > CURRENT_DEADBAND_MA;
  const bool flowingOut = r.currentKnown && r.currentMa < -CURRENT_DEADBAND_MA;
  const bool idleCurrent = r.currentKnown && !flowingIn && !flowingOut;
  const bool phaseRuns = r.chargerKnown && phaseFromStatus1(r.status1) != Phase::Idle;
  const bool vbusIn = r.chargerKnown && inputFromStatus1(r.status1);
  if (flowingIn || (phaseRuns && !flowingOut)) return Charge::Charging;
  if (flowingOut) return vbusIn ? Charge::NotCharging : Charge::OnBattery;
  if (vbusIn || idleCurrent) {
    const bool full = (r.statusKnown && (r.status & BQ_STATUS_FC) != 0) || (r.socKnown && r.soc >= 95);
    return full ? Charge::Full : Charge::NotCharging;
  }
  if (r.chargerKnown) return Charge::OnBattery;
  return Charge::Unknown;
}

// External power for the USB/charging signal: the charger sees an input or runs a phase, or the gauge sees charge
// current. Stricter than chargeState(): a quiet current alone does not count (a sleeping board can draw under 5 mA).
constexpr bool externalPower(const Reading& r) {
  return (r.chargerKnown && cableFromStatus1(r.status1)) || (r.currentKnown && r.currentMa > CURRENT_DEADBAND_MA);
}

// Degrees C x10 from the gauge's 0.1 K.
constexpr int16_t deciCelsius(uint16_t deciKelvin) { return static_cast<int16_t>(static_cast<int32_t>(deciKelvin) - 2732); }

// FullChargeCapacity over DesignCapacity, percent. false when either is unknown or zero.
constexpr bool healthPercent(const Reading& r, uint16_t& out) {
  if (!r.fullKnown || !r.designKnown || r.designMah == 0 || r.fullMah == 0) return false;
  out = static_cast<uint16_t>((static_cast<uint32_t>(r.fullMah) * 100u + r.designMah / 2) / r.designMah);
  return true;
}

constexpr bool timeKnown(uint16_t minutes) { return minutes != BQ_TIME_NONE && minutes != 0; }

// Capacity learning (CEDV, SLUUBD4A 1.1.3): the gauge relearns FullChargeCapacity after a "qualified discharge" - from
// full (RemainingCapacity >= FCC - Near Full) down to the EDV2 voltage (about 7% left) with no charge of 10 mAh or
// more on the way, no more than 256 mAh of estimated self-discharge, and a current of at least 3C/32 when EDV2 is
// reached. OperationStatus()[VDQ] is set while the discharge under way still qualifies.
enum class Learning : uint8_t {
  Unknown,       // OperationStatus did not answer
  ConfigMode,    // CONFIG UPDATE: the gauge is not gauging at all
  Charging,      // a charge clears VDQ; the next discharge from full starts a new chance
  Qualified,     // this discharge counts so far
  AtEdv2,        // qualified and down at EDV2: the update is due now (if the current was high enough)
  NotQualified,  // this discharge no longer counts (did not start from full, or a charge / long rest broke it)
};

constexpr Learning learningState(const Reading& r, bool charging) {
  if (!r.opKnown) return Learning::Unknown;
  if ((r.opStatus & BQ_OP_CFGUPDATE) != 0) return Learning::ConfigMode;
  if (charging) return Learning::Charging;
  if ((r.opStatus & BQ_OP_VDQ) == 0) return Learning::NotQualified;
  return (r.opStatus & BQ_OP_EDV2) != 0 ? Learning::AtEdv2 : Learning::Qualified;
}

// The least discharge current at EDV2 for the update (3C/32, C = DesignCapacity): about 175 mA for 1,871 mAh.
constexpr uint16_t learningMinCurrentMa(uint16_t designMah) {
  return static_cast<uint16_t>((static_cast<uint32_t>(designMah) * 3u + 31u) / 32u);
}

// The old estimate, from the voltage alone, as the vendor firmware draws it (inkdesk-metalio bq27220_gauge.cc
// VoltageToPercent): on battery, its measured discharge of the 2,000 mAh cell (about 1 A down to 3.3 V, 1,870.7 mAh,
// a point every 10%); charging, a line from 3,300 to 4,300 mV. Used only when StateOfCharge does not answer or
// cannot be right.
constexpr uint16_t DISCHARGE_MV[11] = {3300, 3481, 3565, 3624, 3663, 3702, 3757, 3828, 3919, 4021, 4211};
constexpr uint16_t percentFromMillivolts(uint16_t mv, bool charging = false) {
  if (mv <= DISCHARGE_MV[0]) return 0;
  if (charging) return mv >= 4300 ? 100 : static_cast<uint16_t>((static_cast<uint32_t>(mv - 3300) * 100u + 500u) / 1000u);
  for (int i = 1; i < 11; ++i) {
    if (mv <= DISCHARGE_MV[i]) {
      const uint32_t span = DISCHARGE_MV[i] - DISCHARGE_MV[i - 1];
      return static_cast<uint16_t>((i - 1) * 10 + (static_cast<uint32_t>(mv - DISCHARGE_MV[i - 1]) * 10u + span / 2) / span);
    }
  }
  return 100;
}

// What the battery percent shows: the gauge's StateOfCharge; the voltage estimate when the SoC did not answer, reads
// above 100, or reads 0 with a cell far above empty (a gauge that has not finished its first measurement since the
// cell was connected). false when neither gives a value (the caller keeps its last one).
constexpr bool plausibleMv(uint16_t mv) { return mv >= 2500 && mv <= 4600; }
constexpr bool socUsable(bool socKnown, uint16_t soc, bool mvKnown, uint16_t mv) {
  return socKnown && soc <= 100 && !(soc == 0 && mvKnown && plausibleMv(mv) && mv >= 3600);
}
constexpr bool displayPercent(bool socKnown, uint16_t soc, bool mvKnown, uint16_t mv, uint16_t& out,
                              bool charging = false) {
  if (socUsable(socKnown, soc, mvKnown, mv)) {
    out = soc;
    return true;
  }
  if (!mvKnown || !plausibleMv(mv)) return false;
  out = percentFromMillivolts(mv, charging);
  return true;
}

}  // namespace plus_battery
