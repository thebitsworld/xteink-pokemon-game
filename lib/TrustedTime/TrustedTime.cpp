#include "TrustedTime.h"

#include <Arduino.h>
#ifdef SIMULATOR
#include <freertos/FreeRTOS.h>
#endif
#include <Logging.h>
#ifndef SIMULATOR
#include <Preferences.h>
// Suppress ESP-IDF's legacy inline aliases so the core-locked handoff below
// can call the raw, synchronous lwIP sntp_stop rather than its queued wrapper.
#define ESP_NETIF_COMPONENT_BUILD
#include <esp_netif.h>
#include <esp_random.h>
#include <esp_wifi.h>
#include <esp_sntp.h>
#undef SNTP_OPMODE_POLL
#include <lwip/apps/sntp.h>
#include <lwip/dns.h>
#include <lwip/netdb.h>
#include <lwip/sockets.h>
#include <sys/time.h>
#undef ESP_NETIF_COMPONENT_BUILD
#else
#include <esp_sntp.h>
#endif

#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <mutex>

#include "SntpQuery.h"

namespace trustedtime {

namespace {

// Below this the clock was obviously never set (2025-01-01 UTC).
constexpr int64_t MIN_VALID_EPOCH = 1735689600LL;
// Above this a value is a fault, not a date (2100-01-01 UTC). Every supported
// RTC chip stops at 2099, so anything past this is a dead battery or a corrupt read --
// and the floor never lowers again, so adopting one would lock every real clock
// out from then on.
constexpr int64_t MAX_VALID_EPOCH = 4102444800LL;
// How far ahead of the persisted floor an RTC may read. A chip whose calendar is
// a year past what we have already trusted is faulty rather than right, and the
// days either side cover a long power-off: past this the clock stays on the
// floor until SNTP answers.
constexpr int64_t MAX_RTC_LEAD_SECS = 31536000LL;
// NVS wear guard: only rewrite the floor when it moved by at least this much.
constexpr int64_t MIN_ADVANCE_SECS = 60;

// xteink-pokemon: three NTP servers; syncNow() asks them in turn (SntpQuery.h). With
// pool.ntp.org alone every reader failed to set its clock when the pool's Vietnamese members stopped answering
// (2026-12-15: 4 of 5 tries timed out, time.google.com and time.cloudflare.com answered at once).
#define TRUSTEDTIME_NTP_SERVER_1 "time.google.com"
#define TRUSTEDTIME_NTP_SERVER_2 "time.cloudflare.com"
#define TRUSTEDTIME_NTP_SERVER_3 "pool.ntp.org"

constexpr const char* PREFS_NAMESPACE = "cptime";
constexpr const char* PREFS_KEY = "floor";

// Latest time this boot has seen (or restored from NVS). trustedNow() never
// reports earlier, so a backward clock step (a bad SNTP answer, a manual set)
// cannot reopen an expired loan. Updated from the SNTP callback's lwIP task as
// well as the main task; 64-bit atomics are not lock-free on the C3.
std::mutex persistedFloorLock;
// Background sync and foreground RTC/stats sync share the one lwIP SNTP client.
// Separate from the floor lock: the lwIP callback must persist time while we wait.
std::mutex syncLock;
int64_t ramFloor = 0;
portMUX_TYPE ramFloorLock = portMUX_INITIALIZER_UNLOCKED;

// Raises the in-RAM floor to `value` if higher; returns the resulting floor.
int64_t raiseFloor(const int64_t value) {
  portENTER_CRITICAL(&ramFloorLock);
  if (value > ramFloor) ramFloor = value;
  const int64_t floor = ramFloor;
  portEXIT_CRITICAL(&ramFloorLock);
  return floor;
}

#ifndef SIMULATOR
int64_t readFloor() {
  Preferences prefs;
  if (!prefs.begin(PREFS_NAMESPACE, /*readOnly=*/true)) return 0;
  const int64_t value = prefs.getLong64(PREFS_KEY, 0);
  prefs.end();
  return value;
}

void writeFloor(const int64_t value) {
  Preferences prefs;
  if (!prefs.begin(PREFS_NAMESPACE, /*readOnly=*/false)) return;
  prefs.putLong64(PREFS_KEY, value);
  prefs.end();
}

#else
// Host wall time is the simulator clock; never change the computer clock.
int64_t readFloor() { return 0; }
void writeFloor(int64_t) {}
#endif

// SNTP sync callback (lwIP task context; Preferences/NVS is mutex-guarded).
void onTimeSynced(struct timeval*) { note(); }

#ifndef SIMULATOR
esp_err_t stopBackgroundSntp(void*) {
  // A pending SNTP DNS callback must run under the lwIP core lock before stop.
  dns_clear_cache();
  sntp_stop();
  return ESP_OK;
}

// Wi-Fi stays awake while one lives: in power save the answers wait at the access point, and a phone's hotspot may drop
// them (as src/network/WifiPowerSaveGuard.h does for downloads).
class WifiAwake {
 public:
  WifiAwake() : known_(esp_wifi_get_ps(&before_) == ESP_OK) { esp_wifi_set_ps(WIFI_PS_NONE); }
  ~WifiAwake() {
    if (known_) esp_wifi_set_ps(before_);
  }
  WifiAwake(const WifiAwake&) = delete;
  WifiAwake& operator=(const WifiAwake&) = delete;

 private:
  wifi_ps_type_t before_ = WIFI_PS_MIN_MODEM;
  bool known_;
};

// The three servers over one UDP socket, for sntpquery::ask().
class ServerSocket {
 public:
  ServerSocket() : socket_(::socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP)) {}
  ~ServerSocket() {
    if (socket_ >= 0) ::close(socket_);
  }
  ServerSocket(const ServerSocket&) = delete;
  ServerSocket& operator=(const ServerSocket&) = delete;

  bool ready() const { return socket_ >= 0; }
  static const char* name(const size_t server) { return NAMES[server]; }

  uint32_t now() const { return millis(); }
  uint64_t token() const { return static_cast<uint64_t>(esp_random()) << 32 | esp_random(); }
  void pause(const uint32_t ms) const { delay(ms); }

  bool send(const size_t server, const uint8_t* packet, const size_t length) {
    sockaddr_in& address = addresses_[server];
    if (address.sin_family != AF_INET) {
      addrinfo hints = {};
      hints.ai_family = AF_INET;
      hints.ai_socktype = SOCK_DGRAM;
      addrinfo* found = nullptr;
      if (getaddrinfo(NAMES[server], "123", &hints, &found) != 0 || !found) {
        LOG_INF("TIME", "No address for %s", NAMES[server]);
        return false;
      }
      address = *reinterpret_cast<const sockaddr_in*>(found->ai_addr);
      freeaddrinfo(found);
    }
    return ::sendto(socket_, packet, length, 0, reinterpret_cast<const sockaddr*>(&address), sizeof(address)) ==
           static_cast<int>(length);
  }

  size_t receive(uint8_t* buffer, const size_t capacity, const uint32_t waitMs) {
    timeval wait = {static_cast<time_t>(waitMs / 1000), static_cast<suseconds_t>(waitMs % 1000 * 1000)};
    // A zero wait would mean "for ever" here.
    if (waitMs == 0) wait.tv_usec = 1000;
    ::setsockopt(socket_, SOL_SOCKET, SO_RCVTIMEO, &wait, sizeof(wait));
    const int got = ::recvfrom(socket_, buffer, capacity, 0, nullptr, nullptr);
    return got > 0 ? static_cast<size_t>(got) : 0;
  }

  static constexpr size_t COUNT = 3;

 private:
  static constexpr const char* NAMES[COUNT] = {TRUSTEDTIME_NTP_SERVER_1, TRUSTEDTIME_NTP_SERVER_2,
                                               TRUSTEDTIME_NTP_SERVER_3};
  int socket_;
  sockaddr_in addresses_[COUNT] = {};
};
#endif

void configureSntp() {
  sntp_set_time_sync_notification_cb(&onTimeSynced);
  // SNTP uses UTC epochs regardless of the display timezone. Copy TZ before
  // configTzTime replaces the environment entry.
  const char* currentTz = getenv("TZ");
  char timezone[64];
  snprintf(timezone, sizeof(timezone), "%s", currentTz ? currentTz : "UTC0");
#ifndef SIMULATOR
  configTzTime(timezone, TRUSTEDTIME_NTP_SERVER_1, TRUSTEDTIME_NTP_SERVER_2, TRUSTEDTIME_NTP_SERVER_3);
#endif
}

}  // namespace

void init() {
  std::lock_guard<std::mutex> lock(persistedFloorLock);
  sntp_set_time_sync_notification_cb(&onTimeSynced);
  const int64_t floor = readFloor();
  if (floor < MIN_VALID_EPOCH) return;
  raiseFloor(floor);
  if (static_cast<int64_t>(time(nullptr)) < floor) {
    // Cold boot reset the clock; resume from the floor so time keeps moving
    // forward across power cycles instead of restarting at epoch 0.
    timeval tv = {static_cast<time_t>(floor), 0};
#ifndef SIMULATOR
    settimeofday(&tv, nullptr);
#endif
    LOG_DBG("TIME", "Clock restored to persisted floor");
  }
}

void note() {
  std::lock_guard<std::mutex> lock(persistedFloorLock);
  const int64_t now = static_cast<int64_t>(time(nullptr));
  if (now < MIN_VALID_EPOCH) return;
  raiseFloor(now);
  if (now - readFloor() >= MIN_ADVANCE_SECS) writeFloor(now);
}

void adopt(const int64_t epoch) {
  std::lock_guard<std::mutex> lock(persistedFloorLock);
  // Out of range: leave the clock and the floor exactly as they are.
  if (epoch < MIN_VALID_EPOCH || epoch > MAX_VALID_EPOCH) return;
  // Compared against the persisted floor, not the in-RAM one: boot calls this
  // before init(), so the in-RAM floor is still empty and the persisted value is
  // the only record of a time this device has already lived through.
  const int64_t stored = readFloor();
  if (stored >= MIN_VALID_EPOCH && epoch - stored > MAX_RTC_LEAD_SECS) return;
  // Deep sleep keeps the system clock, so a wake arrives with a live clock and
  // an empty floor while the RTC may be the older reading: whichever is newer
  // wins, and only inside the supported window.
  const int64_t now = static_cast<int64_t>(time(nullptr));
  const bool nowPlausible = now >= MIN_VALID_EPOCH && now <= MAX_VALID_EPOCH;
  const int64_t candidate = nowPlausible && now > epoch ? now : epoch;
  if (candidate < raiseFloor(0)) return;  // never rewind below a time we already trust
  raiseFloor(candidate);
  timeval tv = {static_cast<time_t>(candidate), 0};
#ifndef SIMULATOR
  settimeofday(&tv, nullptr);
#endif
  if (candidate - readFloor() >= MIN_ADVANCE_SECS) writeFloor(candidate);
}

void startSync() {
  std::lock_guard<std::mutex> lock(syncLock);
  sntp_set_time_sync_notification_cb(&onTimeSynced);
  if (esp_sntp_enabled()) return;  // running; the sync callback handles the rest
  configureSntp();
}

bool syncNow(const uint32_t timeoutMs) {
  std::lock_guard<std::mutex> lock(syncLock);
#ifndef SIMULATOR
  // The background client would go on setting the clock beside this query.
  const esp_err_t stopResult = esp_netif_tcpip_exec(stopBackgroundSntp, nullptr);
  if (stopResult != ESP_OK) {
    LOG_ERR("TIME", "Failed to stop background NTP: %s", esp_err_to_name(stopResult));
    return false;
  }
  const WifiAwake awake;
  ServerSocket servers;
  if (!servers.ready()) {
    LOG_ERR("TIME", "NTP sync failed: no socket");
    return false;
  }
  const uint32_t startedAt = millis();
  sntpquery::Time answer;
  const int server = sntpquery::ask<ServerSocket::COUNT>(servers, timeoutMs, answer);
  const unsigned long tookMs = millis() - startedAt;
  if (server < 0) {
    LOG_ERR("TIME", "NTP sync failed: no server answered in %lu ms", tookMs);
    return false;
  }
  if (answer.seconds < MIN_VALID_EPOCH || answer.seconds > MAX_VALID_EPOCH) {
    LOG_ERR("TIME", "NTP sync failed: %s sent an impossible time", ServerSocket::name(server));
    return false;
  }
  const timeval tv = {static_cast<time_t>(answer.seconds), static_cast<suseconds_t>(answer.micros)};
  settimeofday(&tv, nullptr);
  LOG_INF("TIME", "Time from %s in %lu ms", ServerSocket::name(server), tookMs);
  note();
  return true;
#else
  // configureSntp() (configTzTime) restarts SNTP if already running.
  configureSntp();
  const unsigned long deadline = millis() + timeoutMs;
  while (sntp_get_sync_status() != SNTP_SYNC_STATUS_COMPLETED && static_cast<long>(deadline - millis()) > 0) {
    delay(100);
  }
  const bool synced = sntp_get_sync_status() == SNTP_SYNC_STATUS_COMPLETED;
  if (synced) note();
  return synced;
#endif
}

int64_t trustedNow() {
  const int64_t now = static_cast<int64_t>(time(nullptr));
  // Never earlier than a time already seen; 0 while neither is trustworthy.
  const int64_t floor = raiseFloor(now >= MIN_VALID_EPOCH ? now : 0);
  return floor >= MIN_VALID_EPOCH ? floor : 0;
}

}  // namespace trustedtime
