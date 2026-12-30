#include "HotspotPassword.h"

#include <ArduinoJson.h>
#include <DeviceSecret.h>
#include <HalStorage.h>
#include <Logging.h>
#include <ObfuscationUtils.h>
#include <PersistableStore.h>

namespace hotspotpassword {

std::string get() {
  JsonDocument doc;
  if (PersistableStoreBase::readDocFromFile(FILE_PATH, doc)) {
    obfuscation::DecodeStatus status;
    std::string stored = obfuscation::deobfuscateFromBase64(doc["password_obf"] | "", LENGTH, &status);
    if (isValid(stored)) return stored;
    LOG_ERR("HSPW", "Stored hotspot password unreadable, replacing it");
  }
  uint8_t random[CHARS];
  if (!secureRandomBytes(random, sizeof(random))) return {};
  std::string password = format(random);
  doc.clear();
  doc["password_obf"] = obfuscation::obfuscateToBase64(password);
  if (!PersistableStoreBase::writeDocToFileAtomic(FILE_PATH, doc)) {
    LOG_ERR("HSPW", "Could not save the hotspot password; it lasts for this session only");
  }
  return password;
}

// Removes instead of making one here: the radio is off in Settings. The backup goes too, or the next read restores it.
bool renew() {
  bool removed = true;
  for (const char* suffix : {".bak", ".tmp", ""}) {
    const std::string path = std::string(FILE_PATH) + suffix;
    if (Storage.exists(path.c_str()) && !Storage.remove(path.c_str())) removed = false;
  }
  return removed;
}

}  // namespace hotspotpassword
