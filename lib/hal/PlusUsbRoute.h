#pragma once

// Metalio E-INK4 Plus USB Drive (xteink-pokemon): the board's USB-C data lines go through an analog switch, ANA_SW
// (GPIO36): high to the chip's USB-Serial/JTAG (the COM port), low to the USB-OTG HS controller (the drive). The
// sequence is inkdesk-metalio's metalio_usb_disk.cc, which enumerated the drive on the owner's PC (27 Nov 2026).
// Implemented in HalPowerManager.cpp beside the boot-time switch to the serial port.
#if FREEINK_DEVICE_METALIO_PLUS && !defined(SIMULATOR)

// After TinyUSB started (USB.begin): the device disconnected, the serial port's pad off and 600 ms for the PC to see
// it unplugged, the cable switched to the OTG controller, reconnected, and VBUS / B-session forced if the PHY reports
// none. Returns false if the switch did not read back low.
bool plusUsbRouteToOtg();
// The cable back to the serial port, then a system restart (RTC watchdog: resets the peripherals, keeps RTC memory),
// as esp_restart() leaves the S31's USB-Serial/JTAG enumerated but not answering.
[[noreturn]] void plusUsbRouteToSerialAndRestart();

// USB-C audio (xteink-pokemon, src/platform/PlusUsbAudio): the cable to the OTG controller for IDF's USB host, no
// TinyUSB, no restart; and back to the serial port. The serial console is gone in between. Returns false if the
// switch did not read back low.
bool plusUsbRouteToOtgHost();
void plusUsbRouteHostBackToSerial();

#endif
