#include <gtest/gtest.h>

#include "PlusBattery/PlusBatteryLogic.h"

namespace pb = plus_battery;

namespace {
pb::Reading gaugeOnly(int16_t currentMa, uint16_t soc = 50) {
  pb::Reading r;
  r.socKnown = r.mvKnown = r.currentKnown = true;
  r.soc = soc;
  r.mv = 3800;
  r.currentMa = currentMa;
  return r;
}

uint8_t status1(pb::Phase phase, pb::Source source) {
  return static_cast<uint8_t>((static_cast<uint8_t>(phase) << 3) | static_cast<uint8_t>(source));
}
}  // namespace

TEST(PlusBatteryLogic, Status1Fields) {
  EXPECT_EQ(pb::phaseFromStatus1(0x08), pb::Phase::ConstantCurrent);
  EXPECT_EQ(pb::phaseFromStatus1(0x10), pb::Phase::ConstantVoltage);
  EXPECT_EQ(pb::phaseFromStatus1(0x18), pb::Phase::TopOff);
  EXPECT_EQ(pb::sourceFromStatus1(0x0B), pb::Source::UsbDcp);
  EXPECT_EQ(pb::sourceFromStatus1(0xE1), pb::Source::UsbSdp);  // bits 7:5 are not VBUS_STAT on this part
  EXPECT_FALSE(pb::inputFromStatus1(0x00));
  EXPECT_FALSE(pb::inputFromStatus1(0x07));  // OTG: the board powers the port
  EXPECT_TRUE(pb::inputFromStatus1(0x01));
  EXPECT_TRUE(pb::inputFromStatus1(0x06));
}

TEST(PlusBatteryLogic, ChargingFromChargerOrCurrent) {
  pb::Reading r = gaugeOnly(420);
  EXPECT_EQ(pb::chargeState(r), pb::Charge::Charging);  // VBUS_STAT unknown, current flows in
  r.chargerKnown = true;
  r.status1 = 0;  // VBUS_STAT 0 with a cable in (D+/D- detection off): the current still says charging
  EXPECT_EQ(pb::chargeState(r), pb::Charge::Charging);
  EXPECT_TRUE(pb::externalPower(r));

  r = gaugeOnly(2);
  r.chargerKnown = true;
  r.status1 = status1(pb::Phase::ConstantVoltage, pb::Source::UsbDcp);
  EXPECT_EQ(pb::chargeState(r), pb::Charge::Charging);  // the system takes all the input, the phase runs
}

TEST(PlusBatteryLogic, OnBatteryAndPluggedIdle) {
  pb::Reading r = gaugeOnly(-85);
  r.chargerKnown = true;
  EXPECT_EQ(pb::chargeState(r), pb::Charge::OnBattery);
  EXPECT_FALSE(pb::externalPower(r));

  r.status1 = status1(pb::Phase::Idle, pb::Source::UsbSdp);  // a computer port that cannot keep up
  EXPECT_EQ(pb::chargeState(r), pb::Charge::NotCharging);

  r = gaugeOnly(0, 60);
  r.chargerKnown = true;  // VBUS_STAT 0, the current at rest: the board runs from the cable
  EXPECT_EQ(pb::chargeState(r), pb::Charge::NotCharging);
  EXPECT_FALSE(pb::externalPower(r));  // the USB signal does not trust a quiet current

  r.status1 = status1(pb::Phase::TopOff, pb::Source::None);  // full on a cable: no current, VBUS_STAT 0, phase done
  EXPECT_TRUE(pb::cableFromStatus1(r.status1));
  EXPECT_TRUE(pb::externalPower(r));
  EXPECT_FALSE(pb::cableFromStatus1(status1(pb::Phase::Idle, pb::Source::None)));
  EXPECT_FALSE(pb::cableFromStatus1(status1(pb::Phase::Idle, pb::Source::Otg)));  // our own boost is no cable
}

TEST(PlusBatteryLogic, FullFromFlagOrLevel) {
  pb::Reading r = gaugeOnly(1, 88);
  r.chargerKnown = true;
  r.status1 = status1(pb::Phase::Idle, pb::Source::UsbDcp);
  EXPECT_EQ(pb::chargeState(r), pb::Charge::NotCharging);
  r.statusKnown = true;
  r.status = pb::BQ_STATUS_FC;
  EXPECT_EQ(pb::chargeState(r), pb::Charge::Full);
  r.status = 0;
  r.soc = 100;
  EXPECT_EQ(pb::chargeState(r), pb::Charge::Full);
}

TEST(PlusBatteryLogic, UnknownWithoutChips) {
  pb::Reading r;
  EXPECT_EQ(pb::chargeState(r), pb::Charge::Unknown);
  r.chargerKnown = true;
  EXPECT_EQ(pb::chargeState(r), pb::Charge::OnBattery);
}

TEST(PlusBatteryLogic, TemperatureAndHealth) {
  EXPECT_EQ(pb::deciCelsius(2984), 252);
  EXPECT_EQ(pb::deciCelsius(2700), -32);
  pb::Reading r;
  uint16_t h = 0;
  EXPECT_FALSE(pb::healthPercent(r, h));
  r.fullKnown = r.designKnown = true;
  r.fullMah = 1795;
  r.designMah = 1871;
  ASSERT_TRUE(pb::healthPercent(r, h));
  EXPECT_EQ(h, 96);
  r.designMah = 0;
  EXPECT_FALSE(pb::healthPercent(r, h));
}

TEST(PlusBatteryLogic, Times) {
  EXPECT_FALSE(pb::timeKnown(0xFFFF));
  EXPECT_FALSE(pb::timeKnown(0));
  EXPECT_TRUE(pb::timeKnown(52));
}

TEST(PlusBatteryLogic, VoltageEstimate) {
  EXPECT_EQ(pb::percentFromMillivolts(3000), 0);
  EXPECT_EQ(pb::percentFromMillivolts(3300), 0);
  EXPECT_EQ(pb::percentFromMillivolts(3481), 10);
  EXPECT_EQ(pb::percentFromMillivolts(3702), 50);
  EXPECT_EQ(pb::percentFromMillivolts(4211), 100);
  EXPECT_EQ(pb::percentFromMillivolts(4400), 100);
  EXPECT_EQ(pb::percentFromMillivolts(4116), 95);  // halfway 4021..4211
  EXPECT_EQ(pb::percentFromMillivolts(3800, true), 50);
  EXPECT_EQ(pb::percentFromMillivolts(4300, true), 100);
}

TEST(PlusBatteryLogic, DisplayPercentPrefersGauge) {
  uint16_t p = 0;
  ASSERT_TRUE(pb::displayPercent(true, 63, true, 3700, p));
  EXPECT_EQ(p, 63);
  ASSERT_TRUE(pb::displayPercent(true, 3, true, 3400, p));  // a real low level
  EXPECT_EQ(p, 3);
  ASSERT_TRUE(pb::displayPercent(true, 0, true, 3310, p));
  EXPECT_EQ(p, 0);
  // SoC 0 on a full cell: the gauge has not measured yet, the voltage speaks.
  ASSERT_TRUE(pb::displayPercent(true, 0, true, 4021, p));
  EXPECT_EQ(p, 90);
  // SoC did not answer.
  ASSERT_TRUE(pb::displayPercent(false, 0, true, 3702, p));
  EXPECT_EQ(p, 50);
  ASSERT_TRUE(pb::displayPercent(true, 250, true, 3702, p));
  EXPECT_EQ(p, 50);
  // Nothing usable: the caller keeps its last value.
  EXPECT_FALSE(pb::displayPercent(false, 0, false, 0, p));
  EXPECT_FALSE(pb::displayPercent(false, 0, true, 120, p));
}

TEST(PlusBatteryLogic, LearningFromOperationStatus) {
  pb::Reading r;
  EXPECT_EQ(pb::learningState(r, false), pb::Learning::Unknown);
  r.opKnown = true;
  r.opStatus = 0x0006;  // sealed, nothing else
  EXPECT_EQ(pb::learningState(r, false), pb::Learning::NotQualified);
  r.opStatus = 0x0016;  // VDQ
  EXPECT_EQ(pb::learningState(r, false), pb::Learning::Qualified);
  EXPECT_EQ(pb::learningState(r, true), pb::Learning::Charging);
  r.opStatus = 0x001E;  // VDQ + EDV2
  EXPECT_EQ(pb::learningState(r, false), pb::Learning::AtEdv2);
  r.opStatus = 0x0416;  // CONFIG UPDATE wins
  EXPECT_EQ(pb::learningState(r, false), pb::Learning::ConfigMode);
  EXPECT_EQ(pb::learningMinCurrentMa(1871), 176);
  EXPECT_EQ(pb::learningMinCurrentMa(3000), 282);
}
