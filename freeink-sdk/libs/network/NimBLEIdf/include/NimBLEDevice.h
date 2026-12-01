#pragma once

// xteink-pokemon: NimBLE-Arduino's <NimBLEDevice.h> API, only the part BleKeyboardHost uses, on IDF's own NimBLE
// host (the one compiled into the framework's libbt.a). For the ESP32-S31 (Metalio Plus): NimBLE-Arduino 2.5/2.6
// do not build against IDF 6 there - its controller glue predates the S31's porting_btdm layer, and its host
// duplicates the framework's. Same class names and shapes as test/host/stubs/NimBLEDevice.h (the host test's
// model of NimBLE-Arduino 2.x), so BleKeyboardHost.cpp compiles unmodified.
//
// Blocking calls (connect, secureConnection, discovery, reads, writes, subscribe) wait on the caller's task for
// the host task's callback, as NimBLE-Arduino does; a disconnect releases any of them. Only 16-bit UUIDs are
// compared (128-bit ones read as 0). One client at a time.

#include <stddef.h>
#include <stdint.h>

#include <string>
#include <vector>

#include "host/ble_gap.h"
#include "host/ble_hs.h"

typedef void (*NimBLENotifyCallback)(class NimBLERemoteCharacteristic*, uint8_t*, size_t, bool);

class NimBLEUUID {
 public:
  NimBLEUUID() = default;
  explicit NimBLEUUID(uint16_t value16) : value16_(value16) {}
  uint16_t value16() const { return value16_; }
  bool operator==(const NimBLEUUID& other) const { return value16_ == other.value16_; }
  bool operator!=(const NimBLEUUID& other) const { return !(*this == other); }

 private:
  uint16_t value16_ = 0;
};

class NimBLEAddress {
 public:
  NimBLEAddress() = default;
  NimBLEAddress(const std::string& addr, uint8_t type);
  explicit NimBLEAddress(const ble_addr_t& addr);
  std::string toString() const;
  uint8_t getType() const { return addr_.type; }
  const ble_addr_t& base() const { return addr_; }

 private:
  ble_addr_t addr_{};
};

// Owns a copy of the bytes (NimBLE-Arduino's NimBLEAttValue does too).
class NimBLEAttValue {
 public:
  NimBLEAttValue() = default;
  explicit NimBLEAttValue(std::vector<uint8_t> bytes) : bytes_(std::move(bytes)) {}
  const uint8_t* data() const { return bytes_.data(); }
  size_t size() const { return bytes_.size(); }
  uint8_t operator[](size_t index) const { return bytes_[index]; }

 private:
  std::vector<uint8_t> bytes_;
};

class NimBLEClient;

class NimBLERemoteDescriptor {
 public:
  NimBLERemoteDescriptor(NimBLEClient* client, uint16_t handle, uint16_t uuid16)
      : client_(client), handle_(handle), uuid_(uuid16) {}
  NimBLEUUID getUUID() const { return uuid_; }
  uint16_t getHandle() const { return handle_; }
  NimBLEAttValue readValue() const;

 private:
  NimBLEClient* client_;
  uint16_t handle_;
  NimBLEUUID uuid_;
};

class NimBLERemoteCharacteristic {
 public:
  NimBLERemoteCharacteristic(NimBLEClient* client, const ble_gatt_chr& chr, uint16_t endHandle);
  ~NimBLERemoteCharacteristic();
  NimBLEUUID getUUID() const { return uuid_; }
  uint16_t getHandle() const { return valHandle_; }
  bool canRead() const { return (props_ & BLE_GATT_CHR_PROP_READ) != 0; }
  bool canWrite() const { return (props_ & (BLE_GATT_CHR_PROP_WRITE | BLE_GATT_CHR_PROP_WRITE_NO_RSP)) != 0; }
  bool canNotify() const { return (props_ & BLE_GATT_CHR_PROP_NOTIFY) != 0; }
  bool canIndicate() const { return (props_ & BLE_GATT_CHR_PROP_INDICATE) != 0; }
  bool writeValue(const uint8_t* data, size_t length, bool response = false);
  NimBLEAttValue readValue() const;
  NimBLERemoteDescriptor* getDescriptor(const NimBLEUUID& uuid);
  bool subscribe(bool notifications, NimBLENotifyCallback callback, bool response = false);
  NimBLENotifyCallback notifyCallback() const { return notifyCallback_; }

 private:
  bool discoverDescriptors();

  NimBLEClient* client_;
  NimBLEUUID uuid_;
  uint16_t defHandle_;
  uint16_t valHandle_;
  uint16_t endHandle_;
  uint8_t props_;
  bool descriptorsKnown_ = false;
  std::vector<NimBLERemoteDescriptor*> descriptors_;
  NimBLENotifyCallback notifyCallback_ = nullptr;
};

class NimBLERemoteService {
 public:
  NimBLERemoteService(NimBLEClient* client, const ble_gatt_svc& svc);
  ~NimBLERemoteService();
  const NimBLEUUID& getUUID() const { return uuid_; }
  NimBLERemoteCharacteristic* getCharacteristic(const NimBLEUUID& uuid) const;
  // Discovered once per connection; refresh does not throw away characteristics others still point at.
  const std::vector<NimBLERemoteCharacteristic*>& getCharacteristics(bool refresh = false) const;

 private:
  bool discoverCharacteristics() const;

  NimBLEClient* client_;
  NimBLEUUID uuid_;
  uint16_t startHandle_;
  uint16_t endHandle_;
  mutable bool characteristicsKnown_ = false;
  mutable std::vector<NimBLERemoteCharacteristic*> characteristics_;
};

struct NimBLEConnInfo {
  uint16_t connHandle = BLE_HS_CONN_HANDLE_NONE;
};

class NimBLEClientCallbacks;

class NimBLEClient {
 public:
  NimBLEClient();
  bool connect(const NimBLEAddress& address);
  bool disconnect();
  bool isConnected() const { return connected_; }
  bool secureConnection();
  bool cancelConnect();
  int getLastError() const { return lastError_; }
  uint16_t getConnHandle() const { return connHandle_; }
  NimBLERemoteService* getService(const NimBLEUUID& uuid);
  const std::vector<NimBLERemoteService*>& getServices(bool refresh = false);
  void setConnectTimeout(uint32_t timeoutMs) { connectTimeoutMs_ = timeoutMs; }
  void setConnectionParams(uint16_t minInterval, uint16_t maxInterval, uint16_t latency, uint16_t timeout);
  void setClientCallbacks(NimBLEClientCallbacks* callbacks, bool deleteOnDisconnect = true);

  // Shim internals (the host task's GAP/GATT callbacks and the classes above).
  bool released() const { return !connected_ && !connecting_ && !disconnecting_; }
  void clearCache();
  int gapEvent(ble_gap_event* event);
  // One blocking GATT/GAP operation at a time per client: begin() hands out a ticket for the callback, wait()
  // returns its status (BLE_HS_ENOTCONN when the link went down, BLE_HS_ETIMEOUT after timeoutMs).
  enum OpKind : uint8_t { kOpGatt = 0, kOpConnect = 1, kOpSecurity = 2 };
  uint32_t beginOp(std::vector<uint8_t>* sink = nullptr, uint8_t kind = kOpGatt);
  int waitOp(uint32_t timeoutMs);
  void finishOp(uint32_t ticket, int status);
  void finishKind(int kind, int status);  // kind < 0: whatever is waiting
  bool opIs(uint32_t ticket) const;
  std::vector<uint8_t>* opSink() const { return opSink_; }
  std::vector<NimBLERemoteService*>& serviceList() { return services_; }
  void addNotifyTarget(NimBLERemoteCharacteristic* chr);

 private:
  volatile bool connected_ = false;
  volatile bool connecting_ = false;
  volatile bool disconnecting_ = false;
  volatile uint16_t connHandle_ = BLE_HS_CONN_HANDLE_NONE;
  int lastError_ = 0;
  uint32_t connectTimeoutMs_ = 30000;
  ble_gap_conn_params connParams_{};
  bool haveConnParams_ = false;
  NimBLEClientCallbacks* callbacks_ = nullptr;
  ble_addr_t peer_{};
  std::vector<NimBLERemoteService*> services_;
  bool allServicesKnown_ = false;
  void* opDone_ = nullptr;  // SemaphoreHandle_t
  volatile uint32_t opTicket_ = 0;
  volatile int opStatus_ = 0;
  volatile uint8_t opKind_ = kOpGatt;
  std::vector<uint8_t>* opSink_ = nullptr;
  static constexpr int kMaxNotifyTargets = 12;
  NimBLERemoteCharacteristic* notifyTargets_[kMaxNotifyTargets] = {};
  int notifyTargetCount_ = 0;
};

class NimBLEClientCallbacks {
 public:
  virtual ~NimBLEClientCallbacks() = default;
  virtual void onDisconnect(NimBLEClient*, int) {}
  virtual void onPassKeyEntry(NimBLEConnInfo&) {}
  virtual uint32_t onPassKeyDisplay(NimBLEConnInfo&) { return 0; }
  virtual void onConfirmPasskey(NimBLEConnInfo&, uint32_t) {}
  virtual bool onConnParamsUpdateRequest(NimBLEClient*, const ble_gap_upd_params*) { return true; }
};

class NimBLEAdvertisedDevice {
 public:
  NimBLEAddress getAddress() const { return address_; }
  bool haveName() const { return !name_.empty(); }
  std::string getName() const { return name_; }
  int getRSSI() const { return rssi_; }
  bool haveAppearance() const { return haveAppearance_; }
  uint16_t getAppearance() const { return appearance_; }
  bool isAdvertisingService(const NimBLEUUID& uuid) const { return uuid.value16() == 0x1812 && hid_; }
  bool isConnectable() const { return connectable_; }

  NimBLEAddress address_;
  std::string name_;
  int rssi_ = 0;
  bool haveAppearance_ = false;
  uint16_t appearance_ = 0;
  bool hid_ = false;
  bool connectable_ = false;
};

class NimBLEScanCallbacks {
 public:
  virtual ~NimBLEScanCallbacks() = default;
  virtual void onResult(const NimBLEAdvertisedDevice*) {}
};

class NimBLEScan {
 public:
  enum Phy : uint8_t { SCAN_1M = 0x01, SCAN_CODED = 0x02, SCAN_ALL = 0x03 };
  void setScanCallbacks(NimBLEScanCallbacks* callbacks, bool wantDuplicates = false);
  void setActiveScan(bool active) { active_ = active; }
  void setDuplicateFilter(uint8_t enabled) { filterDuplicates_ = enabled != 0; }
  void setInterval(uint16_t intervalMs) { intervalMs_ = intervalMs; }
  void setWindow(uint16_t windowMs) { windowMs_ = windowMs; }
  void setMaxResults(uint8_t) {}  // results are never kept
  void setPhy(Phy) {}             // ble_gap_disc: the controller's default PHYs
  bool start(uint32_t durationMs, bool isContinue = false, bool restart = true);
  bool isScanning() const;
  bool stop();
  void clearResults();

  // Shim internal: the host task's discovery events.
  int gapEvent(ble_gap_event* event);

 private:
  NimBLEScanCallbacks* callbacks_ = nullptr;
  bool active_ = false;
  bool filterDuplicates_ = false;
  uint16_t intervalMs_ = 100;
  uint16_t windowMs_ = 100;
};

class NimBLEDevice {
 public:
  static bool init(const std::string& deviceName);
  static bool deinit(bool clearAll = false);
  static bool isInitialized();
  static bool setMTU(uint16_t mtu);
  static void setSecurityAuth(bool bonding, bool mitm, bool sc);
  static void setSecurityIOCap(uint8_t iocap);
  static void setSecurityPasskey(uint32_t passkey);
  static void setSecurityInitKey(uint8_t key);
  static void setSecurityRespKey(uint8_t key);
  static uint32_t getSecurityPasskey();
  static bool injectPassKey(const NimBLEConnInfo& connInfo, uint32_t passkey);
  static bool injectConfirmPasskey(const NimBLEConnInfo& connInfo, bool accept);
  static NimBLEScan* getScan();
  static NimBLEClient* createClient();
  static bool deleteClient(NimBLEClient* client);
  static NimBLEClient* getDisconnectedClient();
  static bool deleteBond(const NimBLEAddress& address);
  static uint8_t ownAddrType();
};
