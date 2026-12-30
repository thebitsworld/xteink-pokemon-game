#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>

// WPA2 password of Create Hotspot, as xxxx-xxxx-xxxx (PLAN 249). Random, made at the first hotspot and kept obfuscated
// on the card like the other credentials. A missing or undecodable one (another reader's card) is replaced. When the
// card cannot be written the password lasts for this session only: the hotspot is never open.
namespace hotspotpassword {

inline constexpr const char* FILE_PATH = "/.crosspoint/hotspot.json";

// 32 symbols, 5 bits each: 12 characters give 60 bits. No l, o, 0 or 1.
inline constexpr char ALPHABET[] = "abcdefghijkmnpqrstuvwxyz23456789";
static_assert(sizeof(ALPHABET) - 1 == 32, "5 bits per character");
inline constexpr size_t CHARS = 12;
inline constexpr size_t LENGTH = CHARS + CHARS / 4 - 1;

inline std::string format(const uint8_t (&random)[CHARS]) {
  std::string password;
  password.reserve(LENGTH);
  for (size_t i = 0; i < CHARS; i++) {
    if (i > 0 && i % 4 == 0) password += '-';
    password += ALPHABET[random[i] & 0x1F];
  }
  return password;
}

// Also turns down a value decoded with another reader's key.
inline bool isValid(const std::string& password) {
  if (password.size() != LENGTH) return false;
  for (size_t i = 0; i < LENGTH; i++) {
    const char c = password[i];
    if (i % 5 == 4 ? c != '-' : (c == '\0' || strchr(ALPHABET, c) == nullptr)) return false;
  }
  return true;
}

// The Wi-Fi QR code phones read. Neither the reader's network name nor the password has a character to escape.
inline std::string wifiQr(const std::string& ssid, const std::string& password) {
  return "WIFI:T:WPA;S:" + ssid + ";P:" + password + ";;";
}

// Call with Wi-Fi on: the hardware RNG needs the radio. Empty when no random bytes can be had.
std::string get();

// Forgets the password, so the next hotspot makes a new one. False when the file cannot be removed.
bool renew();

}  // namespace hotspotpassword
