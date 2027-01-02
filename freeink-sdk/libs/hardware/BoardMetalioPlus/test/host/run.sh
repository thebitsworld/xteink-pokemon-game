#!/bin/sh
# Host test of the Metalio Plus power sequences. Extra arguments go to the
# compiler, e.g. ./run.sh -DFREEINK_PLUS_CHARGER_WRITE=1.
set -eu
cd "$(dirname "$0")"
BUILD_DIR=$(mktemp -d "${TMPDIR:-/tmp}/freeink-plus-power.XXXXXX")
trap 'rm -rf "$BUILD_DIR"' EXIT
c++ -std=c++17 -Wall -Wextra -Wno-unused-parameter -DFREEINK_DEVICE_METALIO_PLUS=1 \
  -I../../../BoardConfig/include test_ft6336_frame.cpp -o "$BUILD_DIR/test_ft6336_frame"
"$BUILD_DIR/test_ft6336_frame"
c++ -std=c++17 -Wall -Wextra -Wno-unused-parameter -DFREEINK_DEVICE_METALIO_PLUS=1 "$@" \
  -Istubs -I../../include -I../../../BoardConfig/include -I../../../../display/EpdiyLcd/include \
  test_power_sequence.cpp -o "$BUILD_DIR/test_power_sequence"
"$BUILD_DIR/test_power_sequence"
# The default build carries no charger write: the battery guard (BATFET cut, VREG hold) is not in it.
if nm "$BUILD_DIR/test_power_sequence" | grep -i -q 'batteryguard'; then
  echo "FAIL: battery guard built without FREEINK_PLUS_CHARGER_WRITE"; exit 1
fi
if nm "$BUILD_DIR/test_power_sequence" | grep -i -q 'setchargecurrent'; then
  echo "FAIL: charge current write built without FREEINK_PLUS_CHARGER_ICHG"; exit 1
fi
# The supervised build that may write the charger: the battery guard and its BATFET cut.
c++ -std=c++17 -Wall -Wextra -Wno-unused-parameter -DFREEINK_DEVICE_METALIO_PLUS=1 -DFREEINK_PLUS_CHARGER_WRITE=1 "$@" \
  -Istubs -I../../include -I../../../BoardConfig/include -I../../../../display/EpdiyLcd/include \
  test_power_sequence.cpp -o "$BUILD_DIR/test_power_sequence_charger_write"
"$BUILD_DIR/test_power_sequence_charger_write"
# The build that sets the charge current (ICHG 480 mA, watchdog off) at boot; VREG untouched.
c++ -std=c++17 -Wall -Wextra -Wno-unused-parameter -DFREEINK_DEVICE_METALIO_PLUS=1 -DFREEINK_PLUS_CHARGER_ICHG=1 "$@" \
  -Istubs -I../../include -I../../../BoardConfig/include -I../../../../display/EpdiyLcd/include \
  test_power_sequence.cpp -o "$BUILD_DIR/test_power_sequence_ichg"
"$BUILD_DIR/test_power_sequence_ichg"
# The supervised build that may write the gauge's data memory: its unseal, seal and seal read-back.
c++ -std=c++17 -Wall -Wextra -Wno-unused-parameter -DFREEINK_DEVICE_METALIO_PLUS=1 -DFREEINK_PLUS_GAUGE_WRITE=1 "$@" \
  -Istubs -I../../include -I../../../BoardConfig/include -I../../../../display/EpdiyLcd/include \
  test_power_sequence.cpp -o "$BUILD_DIR/test_power_sequence_gauge_write"
"$BUILD_DIR/test_power_sequence_gauge_write"
# The bench build: the [EPDP] marks of each panel power-up.
c++ -std=c++17 -Wall -Wextra -Wno-unused-parameter -DFREEINK_DEVICE_METALIO_PLUS=1 -DTENOR_PRESS_PROBE "$@" \
  -Istubs -I../../include -I../../../BoardConfig/include -I../../../../display/EpdiyLcd/include \
  test_power_sequence.cpp -o "$BUILD_DIR/test_power_sequence_probe"
"$BUILD_DIR/test_power_sequence_probe"
# The PCF8563 through the real Rtc driver on the same recording bus. ESP_PLATFORM selects I2cBusLock.h's Plus lock,
# as in the firmware (xteink-pokemon: without it the lock and the bus rebuild were no-ops and their checks failed).
c++ -std=c++17 -Wall -Wextra -Wno-unused-parameter -DFREEINK_DEVICE_METALIO_PLUS=1 -DESP_PLATFORM "$@" \
  -Istubs -I../../include -I../../../BoardConfig/include -I../../../Rtc/include -I../../../../display/EpdiyLcd/include \
  test_rtc.cpp -o "$BUILD_DIR/test_rtc"
"$BUILD_DIR/test_rtc"
# The 100 kHz Plus bus: nothing begins or clocks the bus at another frequency (no flag needed, 100 kHz is the build).
c++ -std=c++17 -Wall -Wextra -Wno-unused-parameter -DFREEINK_DEVICE_METALIO_PLUS=1 "$@" \
  -Istubs -I../../include -I../../../BoardConfig/include -I../../../Rtc/include -I../../../../display/EpdiyLcd/include \
  test_hz100.cpp -o "$BUILD_DIR/test_hz100"
"$BUILD_DIR/test_hz100"
# The gauge reads of BatteryMonitor on the Plus bus: a short read rebuilds the bus (i2cReadFailed: ESP_PLATFORM too).
c++ -std=c++17 -Wall -Wextra -Wno-unused-parameter -DFREEINK_DEVICE_METALIO_PLUS=1 -DESP_PLATFORM -DFREEINK_BATTERY_I2C_GAUGE=1 "$@" \
  -Istubs -I../../include -I../../../BoardConfig/include -I../../../BatteryMonitor/include -I../../../../display/EpdiyLcd/include \
  test_gauge.cpp -o "$BUILD_DIR/test_gauge"
"$BUILD_DIR/test_gauge"
