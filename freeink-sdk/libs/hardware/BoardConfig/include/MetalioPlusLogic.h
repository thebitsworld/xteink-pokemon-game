#pragma once

// Metalio E-Ink4 Plus decisions that need no hardware: cover-key hits, charger
// status decoding, the under-voltage BATFET cut and the TPS65185 VCOM register
// encoding. Kept free of Arduino so the host tests in BoardConfig/test/host can
// run them.

#include <stddef.h>
#include <stdint.h>

namespace freeink {
namespace metalio_plus {

struct Ft6336Contact {
  uint16_t x;
  uint16_t y;
  uint8_t id;
  uint8_t event;
  bool active;
};

inline uint8_t ft6336ReportedContacts(const uint8_t* frame, const size_t length) {
  return frame && length >= 3 ? frame[2] & 0x0F : 0;
}

inline bool ft6336ContactAt(const uint8_t* frame, const size_t length, const uint8_t index, Ft6336Contact& contact) {
  const size_t offset = 3u + static_cast<size_t>(index) * 6u;
  if (!frame || index >= 2 || index >= ft6336ReportedContacts(frame, length) || length < offset + 4u) return false;
  const uint8_t* record = frame + offset;
  contact.event = (record[0] >> 6) & 0x03;
  contact.x = (static_cast<uint16_t>(record[0] & 0x0F) << 8) | record[1];
  contact.y = (static_cast<uint16_t>(record[2] & 0x0F) << 8) | record[3];
  contact.id = record[2] >> 4;
  contact.active = contact.event != 1;
  return true;
}

inline uint8_t ft6336ActiveContacts(const uint8_t* frame, const size_t length) {
  uint8_t active = 0;
  Ft6336Contact contact{};
  for (uint8_t index = 0; index < 2; ++index) {
    if (ft6336ContactAt(frame, length, index, contact) && contact.active) ++active;
  }
  return active;
}

// --- Cover keys ---------------------------------------------------------------
// The FT6336U reports the printed keys below the panel as points beyond the panel's raw Y range, around X 100 / 200 /
// 300 (vendor config.h: Y~1600 +-30). xteink-pokemon: units differ - Mikeung/metalio-4plus-firmware measured the key
// strip at Y~1500 on some and 1570-1630 on others - so a key is any point in the band [rawYMin, rawYMax] below the
// panel, split between the three centres at their midpoints (as Mikeung's front_key_at).
enum class CoverKey : uint8_t { None, Home, Back, Next };

struct CoverKeyLayout {
  uint16_t rawYMin;  // 0 = no cover keys
  uint16_t rawYMax;
  uint16_t homeX;
  uint16_t backX;
  uint16_t nextX;
};

constexpr bool within(uint16_t value, uint16_t centre, uint16_t tolerance) {
  return value + tolerance >= centre && value <= centre + tolerance;
}

constexpr CoverKey coverKeyAt(uint16_t rawX, uint16_t rawY, const CoverKeyLayout& k) {
  if (k.rawYMin == 0 || rawY < k.rawYMin || rawY > k.rawYMax) return CoverKey::None;
  if (rawX < (k.homeX + k.backX) / 2) return CoverKey::Home;
  if (rawX < (k.backX + k.nextX) / 2) return CoverKey::Back;
  return CoverKey::Next;
}

// --- CX25601N charger (I2C 0x6B) ------------------------------------------------
constexpr uint8_t CHARGER_ADDR = 0x6B;
constexpr uint8_t CHARGER_REG_STATUS1 = 0x1E;  // CHG_STAT [4:3], VBUS_STAT [2:0]
constexpr uint8_t CHARGER_REG_CTRL3 = 0x18;    // 0x01 = BATFET shutdown
constexpr uint8_t CHARGER_BATFET_SHUTDOWN = 0x01;

enum class ChargeState : uint8_t { NotCharging = 0, PreOrConstantCurrent = 1, ConstantVoltage = 2, TopOff = 3 };

constexpr ChargeState chargeStateFromStatus1(uint8_t reg) { return static_cast<ChargeState>((reg >> 3) & 0x03); }
// 0 = no input; any other value means an adapter or host is present.
constexpr uint8_t vbusStatFromStatus1(uint8_t reg) { return reg & 0x07; }

// --- Under-voltage BATFET cut -----------------------------------------------------
// Vendor charger task (cx25601n.cc): with no input and a battery at or below
// 3,100 mV, write CTRL3 = 0x01 so the charger opens the BATFET and the cell
// stops draining. Readings under 2,500 mV are treated as a failed gauge read.
// Once cut, it re-arms only after the battery is back above 3,200 mV.
constexpr int32_t UV_CUT_MV = 3100;
constexpr int32_t UV_REARM_MV = UV_CUT_MV + 100;
constexpr int32_t GAUGE_VALID_MIN_MV = 2500;

struct BatfetGuard {
  bool cut = false;  // a cut was already issued in this low-voltage episode
};

// BQ27220 Current() dead band, as the vendor's gauge code (+-5 mA).
constexpr int32_t GAUGE_CURRENT_DEADBAND_MA = 5;
constexpr int32_t GAUGE_CURRENT_UNKNOWN = INT32_MIN;

// Returns true when the BATFET should be opened now. vbusKnown=false (the
// charger did not answer) never cuts: a missed read must not power the unit off.
// A gauge that reads charge current also never cuts: VBUS_STAT can read 0 with
// a cable in once DPDM detection is off (vendor docs/battery-soc-and-charge.md
// 5), and opening the BATFET then would stop the cell from charging.
inline bool shouldCutBatfet(BatfetGuard& g, int32_t vbatMv, bool vbusKnown, uint8_t vbusStat,
                            int32_t currentMa = GAUGE_CURRENT_UNKNOWN) {
  if (vbatMv > UV_REARM_MV) {
    g.cut = false;
    return false;
  }
  if (g.cut || vbatMv < GAUGE_VALID_MIN_MV || vbatMv > UV_CUT_MV) return false;
  if (!vbusKnown || vbusStat != 0) return false;
  if (currentMa != GAUGE_CURRENT_UNKNOWN && currentMa > GAUGE_CURRENT_DEADBAND_MA) return false;
  g.cut = true;
  return true;
}

// --- CX25601N charge-voltage hold (vendor charger_vreg_task) -------------------------
// The hold task is built only with FREEINK_PLUS_CHARGER_WRITE=1. FREEINK_PLUS_CHARGER_ICHG writes VREG once at boot.
// VREG code = mV / 10: bits 4:0 in REG 0x04 [7:3], bits 8:5 in REG 0x05 [3:0]
// (cx25601n.cc set_vreg_hw_mv). The vendor holds 4,400 mV (hw_init_defaults),
// right only for a 4.4 V cell; owner 2026-11-24 13:50 follows the vendor until the pack label says otherwise.
constexpr uint8_t CHARGER_REG_VREG_LO = 0x04;
constexpr uint8_t CHARGER_REG_VREG_HI = 0x05;
constexpr uint8_t CHARGER_REG_CTRL0 = 0x14;  // bit 2 EN_TERM
constexpr uint8_t CHARGER_REG_CTRL1 = 0x16;  // bit 5 EN_CHG, bit 4 HIZ
constexpr uint8_t CHARGER_EN_TERM = 0x04;
constexpr uint8_t CHARGER_EN_CHG = 0x20;
constexpr uint8_t CHARGER_HIZ = 0x10;
constexpr uint16_t CHARGER_VREG_MV = 4400;

struct VregRegisters {
  uint8_t reg04;
  uint8_t reg05;
};

constexpr VregRegisters vregRegistersFor(uint16_t mv, uint8_t old04, uint8_t old05) {
  return {static_cast<uint8_t>((old04 & 0x07) | (((mv / 10) & 0x1F) << 3)),
          static_cast<uint8_t>((old05 & 0xF0) | (((mv / 10) >> 5) & 0x0F))};
}

constexpr uint16_t vregMvFrom(uint8_t reg04, uint8_t reg05) {
  return static_cast<uint16_t>((((reg05 & 0x0F) << 5) | (reg04 >> 3)) * 10);
}

// --- CX25601N charge current (ICHG) ---------------------------------------------------
// ICHG code = mA / 80: bits 1:0 in REG 0x02 [7:6], bits 5:2 in REG 0x03 [3:0]. The chip
// is left at whatever ICHG it holds (80 mA read on a tester unit, 2026-11-24); the vendor
// asks 500 mA at boot, which the 80 mA step rounds down to 480. Map from two public
// ports of the vendor init (no vendor datasheet in hand). CHG_CTRL1 (0x16) bits 1:0
// are the I2C watchdog, which the vendor turns off.
constexpr uint8_t CHARGER_REG_ICHG_LO = 0x02;
constexpr uint8_t CHARGER_REG_ICHG_HI = 0x03;
constexpr uint8_t CHARGER_WDT_MASK = 0x03;
constexpr uint8_t CHARGER_REG_PART_INFO = 0x38;
constexpr uint8_t CHARGER_PART_INFO = 0x02;  // read on every unit so far; another value means another part, so nothing is written
constexpr uint16_t CHARGER_ICHG_MA = 480;    // review 2026-11-24: watchdog off first

struct IchgRegisters {
  uint8_t reg02;
  uint8_t reg03;
};

constexpr IchgRegisters ichgRegistersFor(uint16_t ma, uint8_t old02, uint8_t old03) {
  return {static_cast<uint8_t>((old02 & 0x3F) | (((ma / 80) & 0x03) << 6)),
          static_cast<uint8_t>((old03 & 0xF0) | (((ma / 80) >> 2) & 0x0F))};
}

constexpr uint16_t ichgMaFrom(uint8_t reg02, uint8_t reg03) {
  return static_cast<uint16_t>(((reg02 >> 6) | ((reg03 & 0x0F) << 2)) * 80);
}

// Raise only (2026-11-24): a unit left at a higher ICHG by earlier firmware (1440 mA with IINDPM 1440 read on one) keeps it;
// only a value below 480 mA (the 80 mA stuck reading) is raised.
constexpr bool ichgNeedsRaise(uint16_t ma) { return ma < CHARGER_ICHG_MA; }

constexpr uint8_t chargerWdtOff(uint8_t ctrl1) { return static_cast<uint8_t>(ctrl1 & ~CHARGER_WDT_MASK); }

struct ChargerStep {
  bool enTerm;      // EN_TERM wanted after this pass
  bool kick;        // toggle EN_CHG to restart a terminated charge
  uint32_t nextMs;  // wait before the next pass
};

// One pass of the vendor task (cx25601n.cc:162-208): below VREG, termination is
// off (a taper must not end the charge early) and an idle charger with no current
// is kicked, polled every 2 s; at VREG, termination is on, every 10 s. One change
// from the vendor: a gauge that reads discharge (unit on battery) neither kicks
// nor speeds up, where the vendor toggles EN_CHG every 2 s off the cable.
inline ChargerStep chargerStep(int32_t vbatMv, uint16_t vregMv, bool statKnown, ChargeState state, int32_t currentMa) {
  const bool below = vbatMv >= GAUGE_VALID_MIN_MV && vbatMv < static_cast<int32_t>(vregMv);
  const bool discharging = currentMa < -GAUGE_CURRENT_DEADBAND_MA;
  const bool idle = statKnown && state == ChargeState::NotCharging;
  return {!below, below && idle && !discharging && currentMa < GAUGE_CURRENT_DEADBAND_MA,
          below && !discharging ? 2000u : 10000u};
}

// --- CX25601N OTG boost for USB-C audio (xteink-pokemon) ------------------------------
// The owner's one exception (2026-12-05) to the read-only charger: the firmware may switch the charger's 5 V boost on
// to power USB-C earbuds / a USB DAC from the port, and off again, as mzhBIT/MyPaperS31 does on this board (register
// map and sequence from its docs/S31_USB_AUDIO.md and board file): charging, HIZ and the charger's I2C watchdog off,
// OTG 5,040 mV / 1,000 mA, EN_OTG; back: EN_OTG off, the OTG limits and HIZ / watchdog as they were, charging on.
// Only with no external power. CHARGER_OTG_FIELDS is the whole list of what may change: every write goes through
// chargerOtgWriteAllowed() (BoardMetalioPlus chargerOtgWrite), read-modify-write of the masked bits only. Nothing
// else of the charger (VREG, ICHG, IINDPM, BATFET, ...) and nothing of the gauge is ever written by it.
constexpr uint8_t CHARGER_REG_OTG_I_LO = 0x0A;  // [7:4] OTG current limit code bits 3:0, 20 mA a step
constexpr uint8_t CHARGER_REG_OTG_I_HI = 0x0B;  // [3:0] code bits 7:4
constexpr uint8_t CHARGER_REG_OTG_V_LO = 0x0C;  // [7:6] OTG voltage code bits 1:0, 80 mV a step
constexpr uint8_t CHARGER_REG_OTG_V_HI = 0x0D;  // [4:0] code bits 6:2
constexpr uint8_t CHARGER_EN_OTG = 0x40;        // CTRL3 (0x18) bit 6; bit 0 there is the BATFET cut, never touched
constexpr uint8_t CHARGER_VBUS_STAT_OTG = 7;    // STATUS1 VBUS_STAT while the boost runs
constexpr uint16_t CHARGER_OTG_MV = 5040;
constexpr uint16_t CHARGER_OTG_MA = 1000;

struct ChargerField {
  uint8_t reg;
  uint8_t mask;
};

// Order = ChargerOtgSaved::regs.
constexpr ChargerField CHARGER_OTG_FIELDS[] = {
    {CHARGER_REG_OTG_I_LO, 0xF0},
    {CHARGER_REG_OTG_I_HI, 0x0F},
    {CHARGER_REG_OTG_V_LO, 0xC0},
    {CHARGER_REG_OTG_V_HI, 0x1F},
    {CHARGER_REG_CTRL1, CHARGER_EN_CHG | CHARGER_HIZ | CHARGER_WDT_MASK},
    {CHARGER_REG_CTRL3, CHARGER_EN_OTG},
};
constexpr size_t CHARGER_OTG_FIELD_COUNT = sizeof(CHARGER_OTG_FIELDS) / sizeof(CHARGER_OTG_FIELDS[0]);

// True only for a register of the list and a non-empty mask inside that register's field.
constexpr bool chargerOtgWriteAllowed(uint8_t reg, uint8_t mask) {
  for (size_t i = 0; i < CHARGER_OTG_FIELD_COUNT; ++i) {
    if (CHARGER_OTG_FIELDS[i].reg == reg) return mask != 0 && (mask & static_cast<uint8_t>(~CHARGER_OTG_FIELDS[i].mask)) == 0;
  }
  return false;
}

constexpr uint8_t chargerMerge(uint8_t current, uint8_t mask, uint8_t bits) {
  return static_cast<uint8_t>((current & static_cast<uint8_t>(~mask)) | (bits & mask));
}

struct ChargerWrite {
  uint8_t reg;
  uint8_t mask;
  uint8_t bits;
};

// The six registers of CHARGER_OTG_FIELDS as read before the boost went on.
struct ChargerOtgSaved {
  uint8_t regs[CHARGER_OTG_FIELD_COUNT] = {};
  bool valid = false;
};

constexpr size_t CHARGER_OTG_STEPS = 6;
constexpr uint8_t chargerOtgCurrentCode(uint16_t ma) { return static_cast<uint8_t>(ma / 20); }
constexpr uint8_t chargerOtgVoltageCode(uint16_t mv) { return static_cast<uint8_t>(mv / 80); }

// Boost on, in order: charging (with HIZ and the I2C watchdog) off first, then the limits, then EN_OTG.
inline void chargerOtgOnSteps(ChargerWrite out[CHARGER_OTG_STEPS]) {
  const uint8_t i = chargerOtgCurrentCode(CHARGER_OTG_MA);
  const uint8_t v = chargerOtgVoltageCode(CHARGER_OTG_MV);
  out[0] = {CHARGER_REG_CTRL1, CHARGER_EN_CHG | CHARGER_HIZ | CHARGER_WDT_MASK, 0};
  out[1] = {CHARGER_REG_OTG_I_LO, 0xF0, static_cast<uint8_t>((i & 0x0F) << 4)};
  out[2] = {CHARGER_REG_OTG_I_HI, 0x0F, static_cast<uint8_t>((i >> 4) & 0x0F)};
  out[3] = {CHARGER_REG_OTG_V_LO, 0xC0, static_cast<uint8_t>((v & 0x03) << 6)};
  out[4] = {CHARGER_REG_OTG_V_HI, 0x1F, static_cast<uint8_t>((v >> 2) & 0x1F)};
  out[5] = {CHARGER_REG_CTRL3, CHARGER_EN_OTG, CHARGER_EN_OTG};
}

// Boost off, in order: EN_OTG off first, the OTG limits as saved, then HIZ / watchdog as saved and charging on.
inline void chargerOtgOffSteps(const ChargerOtgSaved& s, ChargerWrite out[CHARGER_OTG_STEPS]) {
  out[0] = {CHARGER_REG_CTRL3, CHARGER_EN_OTG, 0};
  for (size_t k = 0; k < 4; ++k) out[k + 1] = {CHARGER_OTG_FIELDS[k].reg, CHARGER_OTG_FIELDS[k].mask, s.regs[k]};
  out[5] = {CHARGER_REG_CTRL1, CHARGER_EN_CHG | CHARGER_HIZ | CHARGER_WDT_MASK,
            static_cast<uint8_t>((s.regs[4] & (CHARGER_HIZ | CHARGER_WDT_MASK)) | CHARGER_EN_CHG)};
}

// A boost found on at boot (the reader restarted with earbuds in): EN_OTG off and charging on; nothing saved survives
// a reset, so the limits stay as they are (they only matter while EN_OTG is set).
constexpr size_t CHARGER_OTG_BOOT_STEPS = 2;
inline void chargerOtgBootOffSteps(ChargerWrite out[CHARGER_OTG_BOOT_STEPS]) {
  out[0] = {CHARGER_REG_CTRL3, CHARGER_EN_OTG, 0};
  out[1] = {CHARGER_REG_CTRL1, CHARGER_EN_CHG, CHARGER_EN_CHG};
}

enum class OtgRefusal : uint8_t {
  None,
  WrongPart,      // REG38 is not the CX25601N's part code
  ExternalPower,  // VBUS_STAT reports an input, or a PC is on the serial port
  Charging,       // the gauge reads charge current: a cable is in although VBUS_STAT reads 0
  AlreadyOn,      // EN_OTG already set: not ours to take over
};

// Whether the boost may go on. hostLink: the chip's USB-Serial/JTAG sees a PC (start-of-frame packets). VBUS_STAT
// alone is not enough on the Plus: it reads 0 with a cable in once DPDM detection is off, hence the gauge current.
constexpr OtgRefusal chargerOtgRefusal(uint8_t part, uint8_t status1, uint8_t ctrl3, int32_t gaugeCurrentMa,
                                       bool hostLink) {
  return part != CHARGER_PART_INFO                 ? OtgRefusal::WrongPart
         : vbusStatFromStatus1(status1) != 0 || hostLink ? OtgRefusal::ExternalPower
         : gaugeCurrentMa != GAUGE_CURRENT_UNKNOWN && gaugeCurrentMa > GAUGE_CURRENT_DEADBAND_MA
             ? OtgRefusal::Charging
         : (ctrl3 & CHARGER_EN_OTG) != 0 ? OtgRefusal::AlreadyOn
                                         : OtgRefusal::None;
}

// After EN_OTG: the boost counts as running only with EN_OTG read back and VBUS_STAT 7 (boosting) or 0 (this chip
// may not report it); any other VBUS_STAT is an input source on the port.
constexpr bool chargerOtgRunning(uint8_t status1, uint8_t ctrl3) {
  return (ctrl3 & CHARGER_EN_OTG) != 0 &&
         (vbusStatFromStatus1(status1) == CHARGER_VBUS_STAT_OTG || vbusStatFromStatus1(status1) == 0);
}

// While the boost runs (polled): stop at once when an input appears or the cell charges (a charger was plugged in).
constexpr int32_t CHARGER_OTG_STOP_CHARGE_MA = 4 * GAUGE_CURRENT_DEADBAND_MA;
constexpr bool chargerOtgShouldStop(bool statusRead, uint8_t status1, int32_t gaugeCurrentMa) {
  return !statusRead || !(vbusStatFromStatus1(status1) == CHARGER_VBUS_STAT_OTG || vbusStatFromStatus1(status1) == 0) ||
         (gaugeCurrentMa != GAUGE_CURRENT_UNKNOWN && gaugeCurrentMa > CHARGER_OTG_STOP_CHARGE_MA);
}

// --- BQ27220 data memory for the Plus cell ------------------------------------------
// The vendor firmware never configures the gauge: it reads Voltage() (0x08) and
// Current() (0x0C) only and maps 3,300-4,330 mV to 0-100% itself
// (bq27220_gauge.cc:11-16, 132-141). Since the BQ27220 keeps data memory in RAM
// and reloads TI's defaults whenever the cell is disconnected, a Plus gauge runs
// on TI's 3,000 mAh defaults. Targets below:
//   Design Capacity / Learned FCC 2,000 mAh: retail listing (research notes, section 5); check
//     the pack label.
//   Design Energy 7,700 mWh: 2,000 mAh x 3.85 V, the usual nominal of a 4.4 V cell
//     (charge voltage 4,400 mV, cx25601n.cc:322). Assumed, not from vendor code.
//   EDV0 3,300 mV: the vendor's 0% (bq27220_gauge.cc:15), above its 3,100 mV
//     BATFET cut (cx25601n.cc:43), so 0% shows before the cell is cut off.
//   EDV1 3,350 / EDV2 3,400 mV: assumed, kept above EDV0 in the order CEDV needs;
//     tune from a measured discharge.
// Gauging Config and Operation Config (the gauge's modes) are not written: there
// is no vendor value to copy.
// Addresses: CEDV profile 1 in TRM SLUUBD4A. Design Energy at 0x92A1 is assumed
// from the layout (the 2-byte slot between Design Capacity and EMF), which is why
// gaugeAction() checks the word it reads there before replacing it.
enum class GaugeParam : uint8_t { LearnedFcc, DesignCapacity, DesignEnergy, Edv2, Edv1, Edv0, Count };

struct GaugeParamInfo {
  uint16_t address;
  uint16_t target;
  const char* name;
};

constexpr GaugeParamInfo GAUGE_PARAMS[] = {
    {0x929D, 2000, "learned_fcc"}, {0x929F, 2000, "design_capacity"}, {0x92A1, 7700, "design_energy"},
    {0x92BA, 3400, "edv2"},        {0x92B7, 3350, "edv1"},            {0x92B4, 3300, "edv0"},
};
static_assert(sizeof(GAUGE_PARAMS) / sizeof(GAUGE_PARAMS[0]) == static_cast<size_t>(GaugeParam::Count),
              "one entry per GaugeParam");

constexpr const GaugeParamInfo& gaugeParam(GaugeParam p) { return GAUGE_PARAMS[static_cast<uint8_t>(p)]; }
constexpr uint16_t gaugeTarget(GaugeParam p) { return gaugeParam(p).target; }

constexpr uint16_t BQ27220_TI_DESIGN_CAPACITY = 3000;  // TI default, reloaded at every cell connect

enum class GaugeAction : uint8_t { Keep, Write, Skip };

// What to do with one parameter, from the word read back and the Design
// Capacity read back. Skip = leave it and report: someone else loaded it, or
// the address does not hold what this table expects.
constexpr GaugeAction gaugeAction(GaugeParam p, uint16_t value, uint16_t designCapacityRead) {
  const uint16_t target = gaugeTarget(p);
  if (value == target) return GaugeAction::Keep;
  switch (p) {
    case GaugeParam::DesignCapacity:
      return value == BQ27220_TI_DESIGN_CAPACITY ? GaugeAction::Write : GaugeAction::Skip;
    case GaugeParam::LearnedFcc:
      // A learning cycle moves it at most 256 mAh (TRM 1.1.3): one far above the cell stays wrong.
      return value > target + target / 4 ? GaugeAction::Write : GaugeAction::Keep;
    case GaugeParam::DesignEnergy:
      return designCapacityRead != 0 && static_cast<uint32_t>(value) * 1000 >= 3500u * designCapacityRead &&
                     static_cast<uint32_t>(value) * 1000 <= 4000u * designCapacityRead
                 ? GaugeAction::Write
                 : GaugeAction::Skip;
    default:  // EDV0-2, mV
      return value >= 2800 && value <= 3700 ? GaugeAction::Write : GaugeAction::Skip;
  }
}

// One data memory write in the short form: [address LE, data BE] to MACDataControl
// (0x3E, auto-increment), then [checksum, total length] to MACDataSum (0x60).
// checksum = 0xFF - (sum of address and data bytes); total = address 2 + data +
// checksum 1 + length 1.
struct DmWrite {
  uint8_t bytes[6];  // address LE, then the value big-endian
  uint8_t length;    // 2 + size
  uint8_t checksum;
  uint8_t total;
};

constexpr uint8_t dmChecksum(const uint8_t* bytes, uint8_t length) {
  uint8_t sum = 0;
  for (uint8_t i = 0; i < length; ++i) sum = static_cast<uint8_t>(sum + bytes[i]);
  return static_cast<uint8_t>(0xFF - sum);
}

inline DmWrite encodeDmWrite(uint16_t address, uint32_t value, uint8_t size) {
  DmWrite w = {};
  if (size < 1 || size > 4) size = 2;
  w.bytes[0] = static_cast<uint8_t>(address & 0xFF);
  w.bytes[1] = static_cast<uint8_t>(address >> 8);
  for (uint8_t i = 0; i < size; ++i) w.bytes[2 + i] = static_cast<uint8_t>(value >> (8 * (size - 1 - i)));
  w.length = static_cast<uint8_t>(2 + size);
  w.checksum = dmChecksum(w.bytes, w.length);
  w.total = static_cast<uint8_t>(w.length + 2);
  return w;
}

constexpr bool dmChecksumOk(const uint8_t* bytes, uint8_t length, uint8_t checksum) {
  return dmChecksum(bytes, length) == checksum;
}

// A value read from MACData() (0x40), big-endian.
constexpr uint32_t dmValue(const uint8_t* data, uint8_t size) {
  uint32_t v = 0;
  for (uint8_t i = 0; i < size; ++i) v = (v << 8) | data[i];
  return v;
}

// --- TPS65185 VCOM ----------------------------------------------------------------
// VCOM1 (0x03) holds bits 7:0 of the magnitude in 10 mV steps, VCOM2 (0x04) bit 0
// holds bit 8. VCOM2 bit 6 (PROG) burns the value into the chip's EEPROM; this
// code never sets it, and VCOM2 writes keep only bit 0.
constexpr uint8_t TPS_ADDR = 0x68;
constexpr uint8_t TPS_REG_VCOM1 = 0x03;
constexpr uint8_t TPS_REG_VCOM2 = 0x04;
constexpr uint8_t TPS_VCOM2_PROG = 0x40;
constexpr uint8_t TPS_VCOM2_WRITABLE = 0x01;
constexpr uint16_t VCOM_DEFAULT_MV = 1200;  // vendor config.h EPD_VCOM_MV
constexpr uint16_t VCOM_MAX_MV = 5110;      // 9 bits x 10 mV
// Range the firmware accepts from its stored calibration. The vendor ships
// 1200 mV; a corrupted setting outside 1200-2000 must not reach the glass.
constexpr uint16_t VCOM_ACCEPT_MIN_MV = 1200;
constexpr uint16_t VCOM_ACCEPT_MAX_MV = 2000;
// Highest value the firmware itself may set (setVcomMv): other firmware ships 3000 mV,
// its best match of black level against a reference unit. A factory value is
// still taken only inside 1200-2000.
constexpr uint16_t VCOM_SET_MAX_MV = 3000;

constexpr uint16_t clampVcomMv(uint16_t mv) {
  return mv < VCOM_ACCEPT_MIN_MV ? VCOM_ACCEPT_MIN_MV : (mv > VCOM_SET_MAX_MV ? VCOM_SET_MAX_MV : mv);
}

// When neither a stored calibration nor a readable factory value is there: what the
// vendor firmware loaded on the unit measured 2026-10-29 ("saved VCOM=1700mV"). The founder settled on 1700 on 2026-11-13
// after the VCOM 1700-3000 trial (less ghosting than 3000, the same black); going back to 3000 means changing this line.
constexpr uint16_t VCOM_FALLBACK_MV = 1700;

// Where the VCOM of the next panel power-up comes from. Stored: the calibration key in NVS (metalio_hw/vcom_mv);
// Command: a measuring build's serial command (setVcomMvCommand). BleChip (xteink-pokemon): the factory record in the
// Bluetooth/audio chip (parseBleChipVcomRecord below).
enum class VcomSource : uint8_t { Fallback, Factory, Stored, Command, BleChip };
constexpr const char* vcomSourceName(VcomSource s) {
  return s == VcomSource::BleChip   ? "ble_chip"
         : s == VcomSource::Stored  ? "nvs_key"
         : s == VcomSource::Factory ? "tps"
         : s == VcomSource::Command ? "command"
                                    : "fallback";
}
// A stored calibration is used only inside 1200-3000 mV in 10 mV steps; anything else is ignored, never clamped onto
// the glass.
constexpr bool storedVcomValid(uint16_t mv) {
  return mv >= VCOM_ACCEPT_MIN_MV && mv <= VCOM_SET_MAX_MV && mv % 10 == 0;
}
struct VcomChoice {
  uint16_t mv;
  VcomSource source;
};
// The TPS65185's VCOM after reset (0x7D, VCOM[8] 0): a chip no one programmed, so not a factory calibration. Any
// other value in range was written into its EEPROM by someone and is taken as factory.
constexpr uint16_t VCOM_RESET_MV = 1250;
// The stored calibration (when valid), else the factory value the TPS65185 held before
// this firmware wrote it (when it was read, lies in 1200-2000 and is not the reset value), else the fallback.
constexpr VcomChoice chooseVcom(bool stored, uint16_t storedMv, bool factoryRead, uint16_t factoryMv) {
  if (stored && storedVcomValid(storedMv)) return {storedMv, VcomSource::Stored};
  if (factoryRead && factoryMv != VCOM_RESET_MV && factoryMv >= VCOM_ACCEPT_MIN_MV && factoryMv <= VCOM_ACCEPT_MAX_MV)
    return {static_cast<uint16_t>(factoryMv / 10 * 10), VcomSource::Factory};
  return {VCOM_FALLBACK_MV, VcomSource::Fallback};
}

struct VcomRegisters {
  uint8_t vcom1;
  uint8_t vcom2;
};

constexpr VcomRegisters vcomRegistersFor(uint16_t mv) {
  const uint16_t steps = (mv > VCOM_MAX_MV ? VCOM_MAX_MV : mv) / 10;
  return {static_cast<uint8_t>(steps & 0xFF), static_cast<uint8_t>(steps >> 8)};
}

constexpr uint16_t vcomMvFrom(uint8_t vcom1, uint8_t vcom2) {
  return static_cast<uint16_t>((((vcom2 & 0x01) << 8) | vcom1) * 10);
}

// --- TPS65185 kick-back measurement (xteink-pokemon) ---------------------------------------
// Datasheet SLVSAQ8G 8.3.7.1: rails up, VCOM2 HiZ (the VCOM pin floats), the panel scanned with the null waveform, ACQ
// set; INT1 ACQC flags the end and VCOM[8:0] then holds the kick-back in 10 mV steps. AVG[1:0] (VCOM2 bits 4:3) averages
// 1/2/4/8 conversions. VCOM2 bit 6 (PROG) would burn VCOM into the chip's EEPROM: the value below never carries it.
constexpr uint8_t TPS_VCOM2_ACQ = 0x80;
constexpr uint8_t TPS_VCOM2_HIZ = 0x20;
constexpr uint8_t TPS_INT1_ACQC = 0x02;
constexpr uint8_t TPS_AVG_8X = 3;
constexpr uint8_t kickbackVcom2(uint8_t avgCode, bool acquire, uint8_t runVcom2) {
  return static_cast<uint8_t>((acquire ? TPS_VCOM2_ACQ : 0) | TPS_VCOM2_HIZ | ((avgCode & 0x03) << 3) |
                              (runVcom2 & TPS_VCOM2_WRITABLE));
}

// --- Panel calibration record in the Bluetooth/audio chip ----------------------------------
// xteink-pokemon: after CloudZao/Metalio-E-INK4-Plus panel_calibration_storage.cc (MIT, Copyright (c) 2025 Shenzhen
// Xinzhi Future Technology Co., Ltd.). The factory writes each unit's VCOM into data slot 470 of the BLE chip; it is
// read with "AT+RDATA=470" and answered "AT+RDATA=470,V1|<negative mV>|<panel code>", e.g.
// "AT+RDATA=470,V1|-1380|E0470A14-AF_TEST". Read only: this firmware never sends AT+WDATA or AT+FLUSHDATA (they
// overwrite the factory record) - bleChipCommandAllowed() is the list the UART layer checks every line against.
constexpr int BLE_CHIP_VCOM_SLOT = 470;
constexpr uint16_t BLE_CHIP_VCOM_MIN_MV = 1000;
constexpr uint16_t BLE_CHIP_VCOM_MAX_MV = 3000;
constexpr size_t BLE_CHIP_PANEL_CODE_MAX = 79;  // characters, without the terminator

constexpr bool bleChipVcomValid(uint16_t mv) {
  return mv >= BLE_CHIP_VCOM_MIN_MV && mv <= BLE_CHIP_VCOM_MAX_MV && mv % 10 == 0;
}

// The only command lines sent to the BLE chip (each followed by CR LF): mode 1, the chip firmware version and the read
// of slot 470; xteink-pokemon: and the headset commands of mode 2 (Bluetooth headphones: role, mode, scan, music
// profile, play), plus AT+CONNECT=<12 hex digits> (bleChipConnectCommand). Anything else - above all AT+WDATA /
// AT+FLUSHDATA, any other slot - is refused.
constexpr const char* BLE_CHIP_COMMANDS[] = {"AT+RX=2",   "AT+MODE=1",    "AT+GVER=1",  "AT+RDATA=470", "AT+TX=1",
                                             "AT+MODE=2", "AT+INQUIRING", "AT+BTSCO=0", "AT+PP=1"};

// True when only line ends (CR, LF) follow `b`.
inline bool bleChipLineEndsAt(const char* b) {
  while (*b == '\r' || *b == '\n') ++b;
  return *b == 0;
}

// "AT+CONNECT=" and exactly 12 hex digits (a Bluetooth address without separators).
inline bool bleChipConnectCommand(const char* line) {
  const char* b = line;
  for (const char* a = "AT+CONNECT="; *a; ++a, ++b) {
    if (*a != *b) return false;
  }
  for (int i = 0; i < 12; ++i, ++b) {
    const char c = *b;
    if (!((c >= '0' && c <= '9') || (c >= 'A' && c <= 'F') || (c >= 'a' && c <= 'f'))) return false;
  }
  return bleChipLineEndsAt(b);
}

// `line` with or without its trailing CR LF.
inline bool bleChipCommandAllowed(const char* line) {
  if (!line) return false;
  for (const char* cmd : BLE_CHIP_COMMANDS) {
    const char* a = cmd;
    const char* b = line;
    while (*a && *a == *b) ++a, ++b;
    if (*a) continue;
    if (bleChipLineEndsAt(b)) return true;
  }
  return bleChipConnectCommand(line);
}

// Parses the chip's reply line (leading spaces already gone). True only for a record the vendor would take: the
// "AT+RDATA=470," prefix, "V1|", a minus sign and digits without a leading zero lying in 1000-3000 mV on a 10 mV step,
// "|", then 1-79 characters of [A-Za-z0-9_-] and nothing after. `panel` (when given) receives the code.
inline bool parseBleChipVcomRecord(const char* reply, uint16_t& mv, char* panel, size_t panelSize) {
  if (!reply) return false;
  const char* p = reply;
  for (const char* q = "AT+RDATA=470,V1|-"; *q; ++q, ++p) {
    if (*p != *q) return false;
  }
  if (*p < '1' || *p > '9') return false;
  uint32_t value = 0;
  int digits = 0;
  while (*p >= '0' && *p <= '9') {
    if (++digits > 4) return false;
    value = value * 10 + static_cast<uint32_t>(*p++ - '0');
  }
  if (*p++ != '|' || !bleChipVcomValid(static_cast<uint16_t>(value))) return false;
  const char* code = p;
  size_t len = 0;
  for (; *p; ++p, ++len) {
    const char c = *p;
    const bool ok = (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-';
    if (!ok || len >= BLE_CHIP_PANEL_CODE_MAX) return false;
  }
  if (len == 0) return false;
  mv = static_cast<uint16_t>(value);
  if (panel && panelSize) {
    size_t i = 0;
    for (; i < len && i + 1 < panelSize; ++i) panel[i] = code[i];
    panel[i] = 0;
  }
  return true;
}

// Which VCOM runs: the BLE chip's record (read this boot, or the copy cached in NVS from an earlier boot) outranks the
// rest (owner, 2026-12-03); without one, chooseVcom above decides.
constexpr VcomChoice chooseVcom(bool bleChip, uint16_t bleChipMv, bool stored, uint16_t storedMv, bool factoryRead,
                                uint16_t factoryMv) {
  return bleChip && bleChipVcomValid(bleChipMv) ? VcomChoice{bleChipMv, VcomSource::BleChip}
                                                : chooseVcom(stored, storedMv, factoryRead, factoryMv);
}

// --- FT6336U reset while running (N109) -----------------------------------------------
// The front keys are the chip's virtual key strip. A strip that stops answering while the panel still does shows no
// symptom of its own, so a reset is queued only by what the firmware can see: a DEVICE_MODE repair that succeeded, or a
// run of failed reads. It then waits for a quiet moment and is capped, because the pulse blinds the chip for ~310 ms.
constexpr uint32_t TOUCH_RESET_IDLE_MS = 2000;        // no finger on the panel for this long
constexpr uint32_t TOUCH_RESET_GAP_MS = 60000;        // between 2 resets
constexpr uint32_t TOUCH_RESET_HOUR_MS = 3600000;     // window of the hourly cap
constexpr uint8_t TOUCH_RESET_MAX_PER_HOUR = 3;       // resets per hour
constexpr uint16_t TOUCH_RESET_MAX_PER_BOOT = 10;     // resets per boot
constexpr uint32_t TOUCH_RESET_FAILED_READS = 25;     // failed reads in a row (8 ms apart) ponytail: count to be tuned on a machine

struct TouchRuntimeReset {
  uint32_t times[TOUCH_RESET_MAX_PER_HOUR] = {};  // times of the newest resets, newest first
  uint8_t n = 0;
  uint16_t total = 0;
  uint32_t fingerAtMs = 0, failedReads = 0, fixesSeen = 0;
  bool started = false, pending = false;

  // Once per poll: gotData (the read worked), finger (a finger is on the chip), fixes (successful DEVICE_MODE repairs so far).
  void feed(uint32_t now, bool gotData, bool finger, uint32_t fixes) {
    if (!started) fixesSeen = fixes, started = true;  // repairs made before the first poll (boot) do not count
    if (finger) fingerAtMs = now;
    failedReads = gotData ? 0 : failedReads + 1;
    if (fixes != fixesSeen) fixesSeen = fixes, pending = true;
    if (failedReads >= TOUCH_RESET_FAILED_READS) pending = true;
  }
  uint8_t countInHour(uint32_t now) const {
    uint8_t c = 0;
    for (uint8_t i = 0; i < n; ++i) c += now - times[i] < TOUCH_RESET_HOUR_MS;
    return c;
  }
  // busBusy: the shared bus is held (e-ink push, power-up).
  bool shouldReset(uint32_t now, bool busBusy) const {
    if (!pending) return false;                                                     // TOUCH_RESET_1
    if (now - fingerAtMs < TOUCH_RESET_IDLE_MS) return false;                       // TOUCH_RESET_2
    if (busBusy) return false;                                                      // TOUCH_RESET_3
    if (total >= TOUCH_RESET_MAX_PER_BOOT) return false;                            // TOUCH_RESET_4
    if (countInHour(now) >= TOUCH_RESET_MAX_PER_HOUR) return false;                 // TOUCH_RESET_5
    if (n > 0 && now - times[0] < TOUCH_RESET_GAP_MS) return false;                // TOUCH_RESET_6
    return true;
  }
  void record(uint32_t now) {
    for (uint8_t i = TOUCH_RESET_MAX_PER_HOUR - 1; i > 0; --i) times[i] = times[i - 1];
    times[0] = now;
    if (n < TOUCH_RESET_MAX_PER_HOUR) ++n;
    ++total;
    pending = false;
    failedReads = 0;
  }
};

}  // namespace metalio_plus
}  // namespace freeink
