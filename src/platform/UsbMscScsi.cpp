// xteink-pokemon: SCSI commands TinyUSB leaves to the application, for USB Drive (UsbMassStorage).
//
// Arduino's tud_msc_scsi_cb (cores/esp32/USBMSC.cpp) means to fail every command it does not know, but keeps the
// length in a uint16_t: its -1 becomes 65535, is clipped to the host's buffer and goes back as success with that
// buffer unwritten. Windows never asked for those commands; phones and tablets do (MODE SENSE(10), READ CAPACITY(16),
// SYNCHRONIZE CACHE...). Linked in with -Wl,--wrap=tud_msc_scsi_cb on the envs with USB Drive; TinyUSB already answers
// TEST UNIT READY, INQUIRY, READ CAPACITY(10), READ FORMAT CAPACITIES, MODE SENSE(6), REQUEST SENSE and START STOP.

#if defined(ESP_PLATFORM) && !defined(SIMULATOR) && CROSSINK_APP_CAP_USB_DRIVE

#include <cstdint>
#include <cstring>

extern "C" {
bool tud_msc_set_sense(uint8_t lun, uint8_t sense_key, uint8_t add_sense_code, uint8_t add_sense_qualifier);
bool tud_msc_is_writable_cb(uint8_t lun);

int32_t __wrap_tud_msc_scsi_cb(uint8_t lun, uint8_t const scsi_cmd[16], void* buffer, uint16_t bufsize) {
  constexpr uint8_t kSenseIllegalRequest = 0x05;
  switch (scsi_cmd[0]) {
    case 0x1E:  // PREVENT ALLOW MEDIUM REMOVAL
    case 0x35:  // SYNCHRONIZE CACHE(10): every write already reached the card
      return 0;
    case 0x5A: {  // MODE SENSE(10): an 8-byte header, no block descriptors or pages; write protect from the card
      uint8_t header[8] = {0, 6, 0, 0, 0, 0, 0, 0};
      if (!tud_msc_is_writable_cb(lun)) header[3] = 0x80;
      const uint16_t allocation = static_cast<uint16_t>((scsi_cmd[7] << 8) | scsi_cmd[8]);
      uint16_t len = sizeof(header);
      if (len > allocation) len = allocation;
      if (len > bufsize) len = bufsize;
      std::memcpy(buffer, header, len);
      return len;
    }
    default:
      tud_msc_set_sense(lun, kSenseIllegalRequest, 0x20, 0x00);  // INVALID COMMAND OPERATION CODE
      return -1;
  }
}
}

#endif
