#pragma once

// Metalio E-Ink4 Plus board support. Pins and the shared I2C helpers are in
// BoardConfig's MetalioPlusBoard.h; this library adds what needs the panel or
// a task: the epdiy wiring, TPS65185 power and VCOM, power-off and the
// battery guard. Every call returns instead of aborting when a chip does not
// answer.

#include <BoardConfig.h>
#include <EpdiyLcd.h>

// Writes to the BQ27220 data memory and the CX25601N charge settings stay out of
// the default build: a wrong data memory write spoils the gauge's percentage
// until the cell is disconnected. Turn on for a supervised test on the unit.
#ifndef FREEINK_PLUS_GAUGE_WRITE
#define FREEINK_PLUS_GAUGE_WRITE 0
#endif
#ifndef FREEINK_PLUS_CHARGER_WRITE
#define FREEINK_PLUS_CHARGER_WRITE 0
#endif
// xteink-pokemon: USB-C audio (the owner's one exception, 2026-12-05): the charger's OTG boost on and off, nothing else
// (MetalioPlusLogic.h CHARGER_OTG_FIELDS). The image's stamp reads "charger=otg".
#ifndef FREEINK_PLUS_CHARGER_OTG
#define FREEINK_PLUS_CHARGER_OTG 0
#endif
// Charge current only (ICHG 480 mA, charger watchdog off), VREG left as the chip holds it.
#ifndef FREEINK_PLUS_CHARGER_ICHG
#define FREEINK_PLUS_CHARGER_ICHG 0
#endif
// N504 (founder 2026-11-26): Design Capacity and Learned FCC of 1,871 mAh written into the gauge after it lost power,
// through lib/hal/HalGaugeCapacity.
#ifndef FREEINK_PLUS_GAUGE_DC
#define FREEINK_PLUS_GAUGE_DC 0
#endif

namespace freeink {

// Board config for EpdiyLcdDriver; build with
// -DFREEINK_EPDIY_LCD_CONFIG=metalioPlusEpdiyConfig.
const EpdiyLcdConfig& metalioPlusEpdiyConfig();

namespace metalio_plus {

// VCOM the next panel power-up loads, in mV (magnitude; the panel runs at
// minus this), chosen by chooseVcom (MetalioPlusLogic.h): the calibration key
// read from NVS, handed over with setVcomMv() before display.begin() (ignored
// outside 1200-3000 or off a 10 mV step); else the factory value; else
// VCOM_FALLBACK_MV. setVcomMvCommand() (measuring builds) overrides all of
// them, clamped into 1200-3000. vcomSource() says which.
void setVcomMv(uint16_t mv);
void setVcomMvCommand(uint16_t mv);
uint16_t vcomMv();
uint16_t vcomStoredKeyMv();  // the NVS key handed to setVcomMv(), as read (0 = none); log only, not the value that runs
VcomSource vcomSource();

// xteink-pokemon: this unit's factory VCOM from the Bluetooth/audio chip's record (MetalioPlusLogic.h
// parseBleChipVcomRecord), read by the app or taken from its NVS cache; outranks every source above but the serial
// command. Kept in RAM: the next panel power-up loads it, a running frame keeps its VCOM. 0 forgets it; a value outside
// 1000-3000 mV or off a 10 mV step is refused (false).
bool setBleChipVcomMv(uint16_t mv);
uint16_t bleChipVcomMv();  // 0 = none

// xteink-pokemon: the TPS65185 thermistor, read at each panel power-off (signed degrees C). False until the first
// read went through. panelTemperatureHook is EpdiyLcd's getTemperature (-100 when unknown: EpdiyLcd then takes 20 C).
bool panelTemperatureC(int8_t& out);
float panelTemperatureHook();

// The VCOM registers as read in STANDBY before this firmware's first write this boot, handed over by the caller
// that already read them, so the choice and its source are known before the first power-up (which then skips its
// own read). Ignored once a read was made.
void noteFactoryVcom(const VcomRegisters& v);

// VCOM registers as the TPS65185 held them before this firmware first wrote
// them, read on the first power-up whose REVID read answered. false until
// then, or when the read failed.
bool factoryVcom(VcomRegisters& out);

// xteink-pokemon: one TPS65185 kick-back measurement (MetalioPlusLogic.h kickbackVcom2): rails up, VCOM pin HiZ, null
// scans of the panel (the glass keeps its image), ACQ with 8x averaging, the result once INT1 ACQC is set, then the
// VCOM in use is written back and the rails go down. Never sets PROG. The caller keeps every other push out (render
// lock). `mv` is the kick-back magnitude; it is not applied.
struct KickbackRun {
  bool ok = false;
  uint16_t mv = 0;
  uint8_t vcom1 = 0, vcom2 = 0, int1 = 0;
  uint16_t frames = 0;  // null scans after ACQ
  bool tempRead = false;
  int8_t tempC = 0;     // the TPS65185 thermistor, read after the measurement
  const char* error = nullptr;
};
bool measureVcomKickback(KickbackRun& out);

// REVID of the TPS65185 from the last power-up, 0 if never read.
uint8_t tpsRevision();

// Panel power hooks wired into metalioPlusEpdiyConfig().
bool panelPrepare();
bool panelPowerOn();
void panelPowerOff();
// xteink-pokemon: light-sleep standby (inkdesk-metalio / CloudZao v2.0.83 order). After epdiyLcdEnd(): drives the
// 8-bit bus and its control pins low as plain GPIOs, then latch=true holds them (gpio_hold_en) through the
// sleep; latch=false releases the holds. panelPrepare() at the next boot also releases them.
void panelBusHoldLow();
void panelBusLatch(bool latch);

#if defined(TENOR_PRESS_PROBE)
// Bench builds: the steps of the last panelPowerOn, printed as one [EPDP] line by the
// panelPowerOff after it (after the scan, outside [EPDT] update_us). micros(), the
// esp_timer clock of [EPDT]; the *Us steps count from the start of the last attempt,
// totalUs from the start of the call.
struct PowerOnMarks {
  uint32_t n = 0;          // panelPowerOn calls since boot
  bool fromSleep = false;  // WAKEUP was low at the call
  uint32_t gapMs = 0;      // since WAKEUP last went low; 0 when it has not since boot
  uint8_t tries = 0;       // attempts in the call
  bool ok = false;
  uint32_t wakeUs = 0, revidUs = 0, pwrupUs = 0, pwrGoodUs = 0, pgUs = 0, xoeUs = 0, totalUs = 0;
  uint16_t revidPolls = 0, pwrGoodPolls = 0, pgPolls = 0;
  int16_t int1 = -1, int2 = -1;  // INT1 / INT2 read after the last failed attempt; -1 none
};
const PowerOnMarks& lastPowerOnMarks();
#endif

#if FREEINK_PLUS_CHARGER_WRITE
// Starts the 10 s charger task: with no input, no charge current and the
// battery at or below 3,100 mV it opens the BATFET; it also holds VREG at
// 4,400 mV and kicks a terminated charge as the vendor does (MetalioPlusLogic.h
// chargerStep). Every path writes the charger, so it exists only in the
// -DFREEINK_PLUS_CHARGER_WRITE=1 build. Safe to call more than once.
bool startBatteryGuard();
#endif

#if FREEINK_PLUS_CHARGER_ICHG
// What the charger held before setChargeCurrent wrote it (REG02, REG03, REG16, REG04, REG05), for the log.
struct ChargerBefore {
  bool read = false;
  uint8_t ichgLo = 0, ichgHi = 0, ctrl1 = 0, vregLo = 0, vregHi = 0;
};

// Checks the part (REG38), turns the charger watchdog off, raises ICHG to
// CHARGER_ICHG_MA when below it (high bits first), sets VREG to CHARGER_VREG_MV
// as the vendor does (low byte first), writing only registers that differ, one
// retry, then reads all back. Every other charger register stays as it is.
// False when the part is not the CX25601N, the charger does not answer, or the
// read back differs. Call once at boot.
bool setChargeCurrent(ChargerBefore& before);
#endif

// Write build: reads the BQ27220 data memory the Plus cell needs (MetalioPlusLogic.h
// GAUGE_PARAMS) and emits one line per parameter with the planned action.
// The default build leaves the gauge sealed and only reads OperationStatus and
// DesignCapacity(). Built with -DFREEINK_PLUS_GAUGE_WRITE=1 it unseals to read
// the data memory, writes it only when `apply` is true, and seals again. Blocks
// about 4 s (reading) or 12 s (writing) in that build; call from the task that
// runs the bring-up screen.
bool configureGauge(plus_bringup::Emit emit, bool apply);

// Read-only charger registers for the bring-up log: 0x02-0x07, 0x14-0x18, 0x1E.
struct ChargerRegisters {
  uint8_t ichgIindpm[6];  // 0x02..0x07
  uint8_t ctrl[5];        // 0x14..0x18
  uint8_t status1;        // 0x1E
};
bool readChargerRegisters(ChargerRegisters& out);

#if FREEINK_PLUS_CHARGER_OTG
// xteink-pokemon: the 5 V boost for USB-C earbuds (MetalioPlusLogic.h "CX25601N OTG boost"). Every charger write of
// these goes through one function that checks chargerOtgWriteAllowed() and changes only the masked bits.
enum class OtgResult : uint8_t {
  On,             // boosting; `saved` holds what to put back
  NoCharger,      // the charger or the gauge did not answer
  WrongPart,      // not the CX25601N
  ExternalPower,  // VBUS_STAT reports an input, or a PC is on the serial port
  Charging,       // the cell is charging: a cable is in
  AlreadyOn,      // EN_OTG was already set
  WriteFailed,    // a write or its read-back failed (rolled back)
  NoBoost,        // EN_OTG written but the charger does not report boosting (rolled back)
};
struct OtgDiag {
  uint8_t status1 = 0, ctrl1 = 0, ctrl3 = 0;  // before (On: STATUS1 after)
  int32_t currentMa = GAUGE_CURRENT_UNKNOWN;
};
// Checks (part, STATUS1, CTRL3, gauge current, `hostLink`), saves the six registers, then the boost-on steps; waits
// 30 ms and checks the boost. A failure after the first write puts the saved values back.
OtgResult chargerOtgOn(bool hostLink, ChargerOtgSaved& saved, OtgDiag& diag);
// EN_OTG off, the saved limits back, charging on. Three tries; false when a write still failed.
bool chargerOtgOff(const ChargerOtgSaved& saved);
// At boot: a boost left on by a reset is switched off and charging enabled. True when it found one.
bool chargerOtgOffAtBoot();
// While boosting, every ~1 s: false = an input appeared or the cell charges (switch off now).
bool chargerOtgStillAlone(OtgDiag& diag);
#endif

}  // namespace metalio_plus
}  // namespace freeink
