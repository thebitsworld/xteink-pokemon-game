// Host test for the Metalio E-Ink4 Plus decisions that need no hardware:
// cover-key hits, the under-voltage BATFET cut and
// the charger / TPS65185 register encoding.
#include <string>
#include <cstdio>

#include "MetalioPlusLogic.h"

using namespace freeink::metalio_plus;

static int failures = 0;
#define CHECK(expr)                                              \
  do {                                                           \
    if (!(expr)) {                                               \
      std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #expr); \
      ++failures;                                                \
    }                                                            \
  } while (0)

static void coverKeys() {
  const CoverKeyLayout k = {1216, 1750, 100, 200, 300};
  CHECK(coverKeyAt(100, 1600, k) == CoverKey::Home);
  CHECK(coverKeyAt(200, 1600, k) == CoverKey::Back);
  CHECK(coverKeyAt(300, 1600, k) == CoverKey::Next);
  CHECK(coverKeyAt(100, 1500, k) == CoverKey::Home);  // a unit whose strip sits at ~1500
  // The band's edges are in, one past is out; X splits at the midpoints.
  CHECK(coverKeyAt(149, 1216, k) == CoverKey::Home);
  CHECK(coverKeyAt(150, 1750, k) == CoverKey::Back);
  CHECK(coverKeyAt(250, 1600, k) == CoverKey::Next);
  CHECK(coverKeyAt(600, 1600, k) == CoverKey::Next);
  CHECK(coverKeyAt(200, 1751, k) == CoverKey::None);
  // A point on the panel is never a key.
  CHECK(coverKeyAt(200, 1215, k) == CoverKey::None);
  CHECK(coverKeyAt(0, 0, k) == CoverKey::None);
  // A board without cover keys reports none, even at the key coordinates.
  const CoverKeyLayout none = {0, 1750, 100, 200, 300};
  CHECK(coverKeyAt(100, 0, none) == CoverKey::None);
  CHECK(coverKeyAt(100, 1600, none) == CoverKey::None);
}

static void batfet() {
  // Cuts once with no input at or below 3,100 mV.
  BatfetGuard g;
  CHECK(shouldCutBatfet(g, 3100, true, 0));
  CHECK(!shouldCutBatfet(g, 3050, true, 0));  // already cut this episode
  // Re-arms only above 3,200 mV.
  CHECK(!shouldCutBatfet(g, 3200, true, 0));
  CHECK(!shouldCutBatfet(g, 3150, true, 0));
  CHECK(!shouldCutBatfet(g, 3201, true, 0));
  CHECK(shouldCutBatfet(g, 3000, true, 0));

  // A reading between the two thresholds does not re-arm: no second cut.
  BatfetGuard r;
  CHECK(shouldCutBatfet(r, 3050, true, 0));
  CHECK(!shouldCutBatfet(r, 3150, true, 0));
  CHECK(!shouldCutBatfet(r, 3050, true, 0));

  BatfetGuard h;
  CHECK(!shouldCutBatfet(h, 3101, true, 0));  // above the threshold
  CHECK(!shouldCutBatfet(h, 3000, true, 1));  // adapter present
  CHECK(!shouldCutBatfet(h, 3000, true, 7));
  CHECK(!shouldCutBatfet(h, 3000, false, 0));  // charger did not answer
  CHECK(!shouldCutBatfet(h, 2499, true, 0));   // gauge read failed
  CHECK(!shouldCutBatfet(h, 0, true, 0));
  CHECK(!h.cut);
  CHECK(shouldCutBatfet(h, 2500, true, 0));
}

static void charger() {
  // REG 0x1E: CHG_STAT bits 4:3, VBUS_STAT bits 2:0.
  CHECK(chargeStateFromStatus1(0x00) == ChargeState::NotCharging);
  CHECK(chargeStateFromStatus1(0x08) == ChargeState::PreOrConstantCurrent);
  CHECK(chargeStateFromStatus1(0x10) == ChargeState::ConstantVoltage);
  CHECK(chargeStateFromStatus1(0x18) == ChargeState::TopOff);
  CHECK(chargeStateFromStatus1(0xE7) == ChargeState::NotCharging);  // other bits ignored
  CHECK(vbusStatFromStatus1(0x18) == 0);
  CHECK(vbusStatFromStatus1(0x1D) == 5);
  CHECK(vbusStatFromStatus1(0xFF) == 7);
}

static void kickback() {
  CHECK(kickbackVcom2(TPS_AVG_8X, false, 0) == 0x38);  // HiZ + AVG 8x
  CHECK(kickbackVcom2(TPS_AVG_8X, true, 0) == 0xB8);   // + ACQ
  CHECK(kickbackVcom2(0, true, 1) == 0xA1);            // VCOM[8] kept
  // No input ever carries PROG (EEPROM burn); HiZ is always set.
  for (int avg = 0; avg < 256; ++avg)
    for (int acq = 0; acq < 2; ++acq)
      for (int v = 0; v < 256; ++v) {
        const uint8_t r = kickbackVcom2(static_cast<uint8_t>(avg), acq != 0, static_cast<uint8_t>(v));
        CHECK((r & TPS_VCOM2_PROG) == 0 && (r & TPS_VCOM2_HIZ) != 0);
      }
}

static void bleChipVcom() {
  uint16_t mv = 0;
  char panel[80] = {};
  // The vendor's example record.
  CHECK(parseBleChipVcomRecord("AT+RDATA=470,V1|-1380|E0470A14-AF_TEST", mv, panel, sizeof(panel)));
  CHECK(mv == 1380 && std::string(panel) == "E0470A14-AF_TEST");
  CHECK(parseBleChipVcomRecord("AT+RDATA=470,V1|-1000|A", mv, nullptr, 0) && mv == 1000);
  CHECK(parseBleChipVcomRecord("AT+RDATA=470,V1|-3000|a_b-9", mv, panel, sizeof(panel)) && mv == 3000);
  // A short buffer gets a cut, terminated code.
  char small[4];
  CHECK(parseBleChipVcomRecord("AT+RDATA=470,V1|-1380|ABCDEF", mv, small, sizeof(small)) &&
        std::string(small) == "ABC");
  // Rejected: other slot, other version, positive or zero-padded mV, out of range, off a 10 mV step.
  const char* bad[] = {
      "AT+RDATA=471,V1|-1380|P",   "AT+RDATA=470,V2|-1380|P",  "AT+RDATA=470,V1|1380|P",
      "AT+RDATA=470,V1|+1380|P",   "AT+RDATA=470,V1|-01380|P", "AT+RDATA=470,V1|-990|P",
      "AT+RDATA=470,V1|-3010|P",   "AT+RDATA=470,V1|-1385|P",  "AT+RDATA=470,V1|-13800|P",
      "AT+RDATA=470,V1|--1380|P",  "AT+RDATA=470,V1|-|P",      "AT+RDATA=470,V1|-1380|",
      "AT+RDATA=470,V1|-1380",     "AT+RDATA=470,V1|-1380|P Q", "AT+RDATA=470,V1|-1380|P|x",
      "AT+RDATA=470,V1|-1380|P.1", "AT+RDATA=470",             "AT ERROR",
      "",                          " AT+RDATA=470,V1|-1380|P",
  };
  for (const char* r : bad) CHECK(!parseBleChipVcomRecord(r, mv, panel, sizeof(panel)));
  CHECK(!parseBleChipVcomRecord(nullptr, mv, panel, sizeof(panel)));
  // Panel code: 79 characters are taken, 80 are not.
  const std::string code79(79, 'X');
  CHECK(parseBleChipVcomRecord(("AT+RDATA=470,V1|-1500|" + code79).c_str(), mv, panel, sizeof(panel)) &&
        std::string(panel) == code79);
  CHECK(!parseBleChipVcomRecord(("AT+RDATA=470,V1|-1500|" + code79 + "X").c_str(), mv, panel, sizeof(panel)));
  // Range check alone.
  CHECK(bleChipVcomValid(1000) && bleChipVcomValid(3000) && bleChipVcomValid(1380));
  CHECK(!bleChipVcomValid(0) && !bleChipVcomValid(990) && !bleChipVcomValid(3010) && !bleChipVcomValid(1385));

  // The chip's record outranks the NVS key, the TPS value and the fallback; an invalid one is ignored.
  CHECK(chooseVcom(true, 1380, true, 1650, true, 1500).mv == 1380 &&
        chooseVcom(true, 1380, true, 1650, true, 1500).source == VcomSource::BleChip);
  CHECK(chooseVcom(true, 1100, false, 0, false, 0).mv == 1100);  // below the NVS key's 1200 floor: the vendor range
  CHECK(chooseVcom(true, 1385, true, 1650, true, 1500).source == VcomSource::Stored);
  CHECK(chooseVcom(false, 1380, false, 0, true, 1250).source == VcomSource::Fallback);
  CHECK(std::string(vcomSourceName(VcomSource::BleChip)) == "ble_chip");

  // Only the read commands and the headset commands may go to the chip; never a write or another slot.
  CHECK(bleChipCommandAllowed("AT+RX=2\r\n") && bleChipCommandAllowed("AT+MODE=1\r\n"));
  CHECK(bleChipCommandAllowed("AT+TX=1\r\n") && bleChipCommandAllowed("AT+MODE=2\r\n"));
  CHECK(bleChipCommandAllowed("AT+INQUIRING\r\n") && bleChipCommandAllowed("AT+BTSCO=0\r\n"));
  CHECK(bleChipCommandAllowed("AT+PP=1\r\n") && bleChipCommandAllowed("AT+CONNECT=A1B2C3D4E5F6\r\n"));
  CHECK(bleChipCommandAllowed("AT+CONNECT=a1b2c3d4e5f6"));
  CHECK(bleChipCommandAllowed("AT+GVER=1\r\n") && bleChipCommandAllowed("AT+RDATA=470\r\n"));
  CHECK(bleChipCommandAllowed("AT+RDATA=470"));
  const char* refused[] = {"AT+WDATA=470,V1|-1380|P\r\n", "AT+FLUSHDATA=1\r\n", "AT+RDATA=471\r\n",
                           "AT+RDATA=4700\r\n", "AT+RDATA=470;AT+FLUSHDATA=1\r\n", "AT+MODE=3\r\n",
                           "AT+CONNECT=A1B2C3D4E5\r\n", "AT+CONNECT=A1B2C3D4E5F6A\r\n", "AT+CONNECT=G1B2C3D4E5F6\r\n",
                           "AT+CONNECT=A1B2C3D4E5F6\r\nAT+FLUSHDATA=1\r\n", "AT+PP=1;AT+FLUSHDATA=1",
                           "AT+RDATA=470\r\nAT+FLUSHDATA=1\r\n", "", "at+rdata=470\r\n"};
  for (const char* c : refused) CHECK(!bleChipCommandAllowed(c));
  CHECK(!bleChipCommandAllowed(nullptr));
  for (const char* c : BLE_CHIP_COMMANDS) {
    CHECK(std::string(c).find("WDATA") == std::string::npos && std::string(c).find("FLUSH") == std::string::npos);
  }
}

static void vcom() {
  const VcomRegisters def = vcomRegistersFor(VCOM_DEFAULT_MV);  // 1200 mV -> 120 steps
  CHECK(def.vcom1 == 120 && def.vcom2 == 0);
  const VcomRegisters hi = vcomRegistersFor(2560);  // 256 steps -> bit 8 in VCOM2
  CHECK(hi.vcom1 == 0 && hi.vcom2 == 1);
  CHECK(vcomMvFrom(hi.vcom1, hi.vcom2) == 2560);
  CHECK(vcomMvFrom(120, 0) == 1200);
  CHECK(vcomMvFrom(120, 0xC0) == 1200);  // ACQ / PROG bits are not part of the value
  // Out of range saturates at 9 bits.
  // Stored calibration first, then a factory value in range, then the fallback.
  CHECK(chooseVcom(true, 1650, true, 1500).mv == 1650 && chooseVcom(true, 1650, true, 1500).source == VcomSource::Stored);
  // An NVS key outside 1200-3000 or off a 10 mV step: ignored (not clamped to the edge), falls back to the TPS value or the fallback.
  CHECK(chooseVcom(true, 900, false, 0).mv == VCOM_FALLBACK_MV && chooseVcom(true, 900, false, 0).source == VcomSource::Fallback);
  CHECK(chooseVcom(true, 5000, false, 0).mv == VCOM_FALLBACK_MV && chooseVcom(true, 5000, false, 0).source == VcomSource::Fallback);
  CHECK(chooseVcom(true, 1505, true, 1500).mv == 1500 && chooseVcom(true, 1505, true, 1500).source == VcomSource::Factory);
  // A valid key of 3000 is kept, source nvs_key (founder 2026-11-13: when there is a key, the key wins).
  CHECK(chooseVcom(true, 3000, true, 1250).mv == 3000 && chooseVcom(true, 3000, true, 1250).source == VcomSource::Stored);
  // The TPS returns 1250 (its reset value) and there is no key: 1700, source fallback.
  CHECK(VCOM_FALLBACK_MV == 1700);
  CHECK(chooseVcom(false, 0, true, 1250).mv == 1700);
  CHECK(std::string(vcomSourceName(chooseVcom(false, 0, true, 1250).source)) == "fallback");
  CHECK(std::string(vcomSourceName(VcomSource::Stored)) == "nvs_key");
  CHECK(std::string(vcomSourceName(VcomSource::Factory)) == "tps");
  CHECK(std::string(vcomSourceName(VcomSource::Command)) == "command");
  CHECK(chooseVcom(false, 0, true, 1500).mv == 1500 && chooseVcom(false, 0, true, 1500).source == VcomSource::Factory);
  CHECK(chooseVcom(false, 0, true, 0).mv == VCOM_FALLBACK_MV);
  CHECK(chooseVcom(false, 0, true, 2550).source == VcomSource::Fallback);
  // 1250 mV is the TPS65185's reset value (0x7D, VCOM[8] 0): a chip nobody programmed, not a factory calibration.
  CHECK(chooseVcom(false, 0, true, 1250).mv == VCOM_FALLBACK_MV &&
        chooseVcom(false, 0, true, 1250).source == VcomSource::Fallback);
  CHECK(chooseVcom(false, 0, true, 1240).source == VcomSource::Factory);
  CHECK(chooseVcom(false, 0, false, 1500).mv == 1700 && chooseVcom(false, 0, false, 1500).source == VcomSource::Fallback);
  const VcomRegisters sat = vcomRegistersFor(9000);
  CHECK(sat.vcom1 == 0xFF && sat.vcom2 == 1);
  // Stored calibration is clamped to 1200-2000 mV before it can reach the glass.
  CHECK(clampVcomMv(1200) == 1200 && clampVcomMv(1650) == 1650 && clampVcomMv(2000) == 2000);
  CHECK(clampVcomMv(0) == 1200 && clampVcomMv(1199) == 1200);
  CHECK(clampVcomMv(3000) == 3000 && clampVcomMv(3001) == 3000 && clampVcomMv(65535) == 3000);

  // No input ever yields a VCOM2 byte with PROG (EEPROM burn) or any bit above 0.
  for (uint32_t mv = 0; mv <= 65535; mv += 7) {
    const VcomRegisters r = vcomRegistersFor(static_cast<uint16_t>(mv));
    CHECK((r.vcom2 & TPS_VCOM2_PROG) == 0);
    CHECK((r.vcom2 & ~TPS_VCOM2_WRITABLE) == 0);
  }
}

static void batfetWhileCharging() {
  // VBUS_STAT can read 0 with a cable in (DPDM detection off, vendor
  // battery-soc-and-charge.md 5): a gauge that sees charge current wins.
  BatfetGuard g;
  CHECK(!shouldCutBatfet(g, 3000, true, 0, 6));
  CHECK(!g.cut);
  CHECK(shouldCutBatfet(g, 3000, true, 0, 5));  // inside the +-5 mA dead band
  BatfetGuard d;
  CHECK(shouldCutBatfet(d, 3000, true, 0, -120));  // discharging
  BatfetGuard u;
  CHECK(shouldCutBatfet(u, 3000, true, 0, GAUGE_CURRENT_UNKNOWN));  // no current read: vendor rule
}

static void gaugeDataMemory() {
  // Design Capacity 0x929F = 2000 mAh: 9F 92 07 D0, sum 0x208, checksum 0xFF - 0x08.
  const DmWrite dc = encodeDmWrite(0x929F, 2000, 2);
  CHECK(dc.length == 4);
  CHECK(dc.bytes[0] == 0x9F && dc.bytes[1] == 0x92 && dc.bytes[2] == 0x07 && dc.bytes[3] == 0xD0);
  CHECK(dc.checksum == 0xF7);
  CHECK(dc.total == 6);  // address 2 + data 2 + checksum + length
  CHECK(dmChecksumOk(dc.bytes, dc.length, dc.checksum));
  // One bit off anywhere is refused.
  for (uint8_t i = 0; i < dc.length; ++i) {
    for (uint8_t bit = 0; bit < 8; ++bit) {
      DmWrite bad = dc;
      bad.bytes[i] ^= static_cast<uint8_t>(1u << bit);
      CHECK(!dmChecksumOk(bad.bytes, bad.length, bad.checksum));
    }
  }
  CHECK(!dmChecksumOk(dc.bytes, dc.length, static_cast<uint8_t>(dc.checksum + 1)));
  // EDV0 0x92B4 = 3300 mV: B4 92 0C E4.
  const DmWrite edv = encodeDmWrite(0x92B4, 3300, 2);
  CHECK(edv.bytes[2] == 0x0C && edv.bytes[3] == 0xE4);
  CHECK(edv.checksum == static_cast<uint8_t>(0xFF - ((0xB4 + 0x92 + 0x0C + 0xE4) & 0xFF)));
  // Data memory is big-endian.
  const uint8_t be[2] = {0x07, 0xD0};
  CHECK(dmValue(be, 2) == 2000);
  const uint8_t one[1] = {0x0B};
  CHECK(dmValue(one, 1) == 11);
  const DmWrite u8 = encodeDmWrite(0x92B1, 11, 1);
  CHECK(u8.length == 3 && u8.bytes[2] == 0x0B && u8.total == 5);
}

static void gaugePlan() {
  // Only TI's power-on defaults (or our own value) are replaced; anything else
  // was loaded by someone and stays.
  CHECK(gaugeAction(GaugeParam::DesignCapacity, 3000, 3000) == GaugeAction::Write);
  CHECK(gaugeAction(GaugeParam::DesignCapacity, 2000, 2000) == GaugeAction::Keep);
  CHECK(gaugeAction(GaugeParam::DesignCapacity, 2100, 2100) == GaugeAction::Skip);
  // Learned FCC: rewritten when more than a quarter above the cell.
  CHECK(gaugeAction(GaugeParam::LearnedFcc, 3000, 3000) == GaugeAction::Write);
  CHECK(gaugeAction(GaugeParam::LearnedFcc, 2500, 3000) == GaugeAction::Keep);
  CHECK(gaugeAction(GaugeParam::LearnedFcc, 2501, 3000) == GaugeAction::Write);
  // Design Energy: only when the word read back is energy for the capacity read
  // (3.5-4.0 V average). Anything else means the address or unit is not what we think.
  CHECK(gaugeAction(GaugeParam::DesignEnergy, 11100, 3000) == GaugeAction::Write);
  CHECK(gaugeAction(GaugeParam::DesignEnergy, 7700, 2000) == GaugeAction::Keep);
  CHECK(gaugeAction(GaugeParam::DesignEnergy, 3000, 3000) == GaugeAction::Skip);
  CHECK(gaugeAction(GaugeParam::DesignEnergy, 1110, 3000) == GaugeAction::Skip);
  CHECK(gaugeAction(GaugeParam::DesignEnergy, 11100, 0) == GaugeAction::Skip);
  // EDV: a sane voltage is set, a word outside 2800-3700 mV is left alone.
  CHECK(gaugeAction(GaugeParam::Edv0, 3000, 3000) == GaugeAction::Write);
  CHECK(gaugeAction(GaugeParam::Edv0, 3300, 3000) == GaugeAction::Keep);
  CHECK(gaugeAction(GaugeParam::Edv0, 0xFFFF, 3000) == GaugeAction::Skip);
  CHECK(gaugeAction(GaugeParam::Edv2, 2799, 3000) == GaugeAction::Skip);
  // The targets: 2000 mAh, 3300 mV at 0% as the vendor's display, EDV ascending.
  CHECK(gaugeTarget(GaugeParam::DesignCapacity) == 2000);
  CHECK(gaugeTarget(GaugeParam::LearnedFcc) == 2000);
  CHECK(gaugeTarget(GaugeParam::Edv0) == 3300);
  CHECK(gaugeTarget(GaugeParam::Edv0) < gaugeTarget(GaugeParam::Edv1));
  CHECK(gaugeTarget(GaugeParam::Edv1) < gaugeTarget(GaugeParam::Edv2));
  const uint32_t de = gaugeTarget(GaugeParam::DesignEnergy);
  CHECK(de * 1000 >= 3500u * 2000 && de * 1000 <= 4000u * 2000);
}

static void chargerHold() {
  // VREG: code = mV / 10, bits 4:0 in 0x04[7:3], bits 8:5 in 0x05[3:0].
  const VregRegisters r = vregRegistersFor(4400, 0x07, 0xF0);
  CHECK(r.reg04 == ((0x18 << 3) | 0x07));  // 440 = 0x1B8: low 5 bits 0x18
  CHECK(r.reg05 == (0xF0 | 0x0D));         // high 4 bits 0x0D, other bits kept
  CHECK(vregMvFrom(r.reg04, r.reg05) == 4400);
  CHECK(vregMvFrom(0x00, 0x00) == 0);
  CHECK(vregMvFrom(0xFF, 0xFF) == 5110);

  // Below VREG with the charger idle and no current: termination off, kick, 2 s.
  ChargerStep s = chargerStep(4200, 4400, true, ChargeState::NotCharging, 0);
  CHECK(!s.enTerm && s.kick && s.nextMs == 2000);
  // At VREG: termination on, no kick, 10 s.
  s = chargerStep(4400, 4400, true, ChargeState::NotCharging, 0);
  CHECK(s.enTerm && !s.kick && s.nextMs == 10000);
  // Still charging: no kick.
  s = chargerStep(4200, 4400, true, ChargeState::ConstantVoltage, 40);
  CHECK(!s.enTerm && !s.kick);
  // Status unknown: no kick.
  CHECK(!chargerStep(4200, 4400, false, ChargeState::NotCharging, 0).kick);
  // On battery (discharging): no kick and the slow cadence, so a unit off the
  // cable does not toggle EN_CHG every 2 s.
  s = chargerStep(3900, 4400, true, ChargeState::NotCharging, -80);
  CHECK(!s.kick && s.nextMs == 10000);
  // A failed gauge read (< 2500 mV) is never "below VREG".
  s = chargerStep(0, 4400, true, ChargeState::NotCharging, 0);
  CHECK(s.enTerm && !s.kick);
}

static void chargeCurrent() {
  // ICHG: code = mA / 80, bits 1:0 in 0x02[7:6], bits 5:2 in 0x03[3:0]. Readings of a tester unit 2026-11-21 to 24 (charger register dump).
  CHECK(ichgMaFrom(0x40, 0x03) == 1040);
  CHECK(ichgMaFrom(0xA0, 0x01) == 480);
  CHECK(ichgMaFrom(0xC0, 0x00) == 240);
  CHECK(ichgMaFrom(0x40, 0x00) == 80);
  const IchgRegisters r = ichgRegistersFor(CHARGER_ICHG_MA, 0x6A, 0xF0);
  CHECK(r.reg02 == (0x80 | 0x2A));  // 480 mA = code 6: low 2 bits 0b10, other bits kept
  CHECK(r.reg03 == (0xF0 | 0x01));
  CHECK(ichgMaFrom(r.reg02, r.reg03) == 480);
  CHECK(CHARGER_ICHG_MA == 480);  // the vendor's 500 mA request, rounded down to the 80 mA step
  // Raise only: below 480 is raised, 480 and above (1440 read on one unit 2026-11-24) kept.
  CHECK(ichgNeedsRaise(80) && ichgNeedsRaise(400) && !ichgNeedsRaise(480) && !ichgNeedsRaise(ichgMaFrom(0x80, 0x04)));
  // Watchdog: CHG_CTRL1 (0x16) bits 1:0 cleared, the rest kept (0xA1 read on rc.11).
  CHECK(chargerWdtOff(0xA1) == 0xA0 && chargerWdtOff(0xA3) == 0xA0 && chargerWdtOff(0xA0) == 0xA0);
}

// xteink-pokemon: the owner's one charger exception, USB-C audio's OTG boost.
static void chargerOtg() {
  // The whitelist: exactly six fields, masked.
  CHECK(chargerOtgWriteAllowed(0x0A, 0xF0) && chargerOtgWriteAllowed(0x0B, 0x0F));
  CHECK(chargerOtgWriteAllowed(0x0C, 0xC0) && chargerOtgWriteAllowed(0x0D, 0x1F));
  CHECK(chargerOtgWriteAllowed(0x16, 0x33) && chargerOtgWriteAllowed(0x16, 0x20) && chargerOtgWriteAllowed(0x18, 0x40));
  CHECK(!chargerOtgWriteAllowed(0x18, 0x01));  // the BATFET cut
  CHECK(!chargerOtgWriteAllowed(0x18, 0x41) && !chargerOtgWriteAllowed(0x18, 0xFF));
  CHECK(!chargerOtgWriteAllowed(0x16, 0x34) && !chargerOtgWriteAllowed(0x0A, 0x0F) && !chargerOtgWriteAllowed(0x0D, 0x20));
  CHECK(!chargerOtgWriteAllowed(0x0A, 0x00));
  for (int reg = 0; reg < 256; ++reg) {
    const bool listed = reg == 0x0A || reg == 0x0B || reg == 0x0C || reg == 0x0D || reg == 0x16 || reg == 0x18;
    if (!listed) CHECK(!chargerOtgWriteAllowed(static_cast<uint8_t>(reg), 0x01) && !chargerOtgWriteAllowed(static_cast<uint8_t>(reg), 0xFF));
  }
  // VREG, ICHG, the gauge's address range: never.
  CHECK(!chargerOtgWriteAllowed(CHARGER_REG_VREG_LO, 0xF8) && !chargerOtgWriteAllowed(CHARGER_REG_ICHG_LO, 0xC0));

  // Boost on: charging off first, EN_OTG last, every step inside the whitelist.
  ChargerWrite on[CHARGER_OTG_STEPS];
  chargerOtgOnSteps(on);
  for (const auto& w : on) CHECK(chargerOtgWriteAllowed(w.reg, w.mask) && (w.bits & ~w.mask) == 0);
  CHECK(on[0].reg == 0x16 && on[0].mask == 0x33 && on[0].bits == 0);
  CHECK(on[5].reg == 0x18 && on[5].mask == 0x40 && on[5].bits == 0x40);
  // 1000 mA = code 50 = 0x32: 0x0A[7:4] = 2, 0x0B[3:0] = 3. 5040 mV = code 63: 0x0C[7:6] = 3, 0x0D[4:0] = 15.
  CHECK(on[1].bits == 0x20 && on[2].bits == 0x03 && on[3].bits == 0xC0 && on[4].bits == 0x0F);
  CHECK(chargerMerge(0x5A, on[1].mask, on[1].bits) == 0x2A);
  CHECK(chargerMerge(0xA1, on[0].mask, on[0].bits) == 0x80);  // CTRL1 0xA1: EN_CHG and WDT off, bit 7 kept
  CHECK(chargerMerge(0x8B, on[5].mask, on[5].bits) == 0xCB);  // CTRL3: BATFET bit and the rest kept

  // Boost off: EN_OTG first, then the saved limits, charging on with HIZ / watchdog as they were.
  ChargerOtgSaved saved;
  saved.regs[0] = 0x7A; saved.regs[1] = 0xC5; saved.regs[2] = 0x40; saved.regs[3] = 0xE3;
  saved.regs[4] = 0x91; saved.regs[5] = 0x08;
  saved.valid = true;
  ChargerWrite off[CHARGER_OTG_STEPS];
  chargerOtgOffSteps(saved, off);
  for (const auto& w : off) CHECK(chargerOtgWriteAllowed(w.reg, w.mask));
  CHECK(off[0].reg == 0x18 && off[0].mask == 0x40 && off[0].bits == 0);
  CHECK(chargerMerge(0x2A, off[1].mask, off[1].bits) == 0x7A);
  CHECK(chargerMerge(0x13, off[2].mask, off[2].bits) == 0x15);
  CHECK(chargerMerge(0xC0, off[3].mask, off[3].bits) == 0x40);
  CHECK(chargerMerge(0x0F, off[4].mask, off[4].bits) == 0x03);
  CHECK(off[5].reg == 0x16 && chargerMerge(0x80, off[5].mask, off[5].bits) == (0x80 | 0x20 | 0x10 | 0x01));

  ChargerWrite boot[CHARGER_OTG_BOOT_STEPS];
  chargerOtgBootOffSteps(boot);
  for (const auto& w : boot) CHECK(chargerOtgWriteAllowed(w.reg, w.mask));
  CHECK(boot[0].reg == 0x18 && boot[0].bits == 0 && boot[1].reg == 0x16 && boot[1].bits == 0x20);

  // Refusals: another part, any input, a PC on the serial port, a charging cell, a boost already on.
  CHECK(chargerOtgRefusal(0x02, 0x00, 0x00, -120, false) == OtgRefusal::None);
  CHECK(chargerOtgRefusal(0x02, 0x00, 0x00, GAUGE_CURRENT_UNKNOWN, false) == OtgRefusal::None);
  CHECK(chargerOtgRefusal(0x03, 0x00, 0x00, -120, false) == OtgRefusal::WrongPart);
  CHECK(chargerOtgRefusal(0x02, 0x01, 0x00, -120, false) == OtgRefusal::ExternalPower);
  CHECK(chargerOtgRefusal(0x02, 0x07, 0x00, -120, false) == OtgRefusal::ExternalPower);
  CHECK(chargerOtgRefusal(0x02, 0x00, 0x00, -120, true) == OtgRefusal::ExternalPower);
  CHECK(chargerOtgRefusal(0x02, 0x00, 0x00, 300, false) == OtgRefusal::Charging);
  CHECK(chargerOtgRefusal(0x02, 0x00, 0x00, 5, false) == OtgRefusal::None);  // the gauge's dead band
  CHECK(chargerOtgRefusal(0x02, 0x00, 0x40, -120, false) == OtgRefusal::AlreadyOn);

  CHECK(chargerOtgRunning(0x07, 0x40) && chargerOtgRunning(0x00, 0x40));
  CHECK(!chargerOtgRunning(0x07, 0x00) && !chargerOtgRunning(0x01, 0x40));
  CHECK(!chargerOtgShouldStop(true, 0x07, -200) && !chargerOtgShouldStop(true, 0x00, GAUGE_CURRENT_UNKNOWN));
  CHECK(chargerOtgShouldStop(false, 0x07, -200) && chargerOtgShouldStop(true, 0x02, -200));
  CHECK(chargerOtgShouldStop(true, 0x07, 150));
}

int main() {
  coverKeys();
  batfet();
  batfetWhileCharging();
  charger();
  vcom();
  bleChipVcom();
  kickback();
  gaugeDataMemory();
  gaugePlan();
  chargerHold();
  chargeCurrent();
  chargerOtg();
  if (failures) {
    std::printf("%d check(s) failed\n", failures);
    return 1;
  }
  std::printf("metalio plus host test: ok\n");
  return 0;
}
