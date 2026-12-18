// xteink-pokemon: see include/NimBLEDevice.h.
#include "NimBLEDevice.h"

#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>
#include <stdio.h>
#include <string.h>

#include <atomic>

// xteink-pokemon: -DNIMBLE_IDF_DEBUG=1 logs each GAP / GATT step (connect, discovery, disconnect reason).
#ifndef NIMBLE_IDF_DEBUG
#define NIMBLE_IDF_DEBUG 0
#endif
#if NIMBLE_IDF_DEBUG
#define IDF_DBG(...) printf(__VA_ARGS__)
#else
#define IDF_DBG(...) \
  do {               \
  } while (0)
#endif

#include "host/ble_store.h"
#include "host/util/util.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"

extern "C" void ble_store_config_init(void);

namespace {

std::atomic<bool> s_inited{false};
std::atomic<bool> s_synced{false};
SemaphoreHandle_t s_syncSem = nullptr;
uint8_t s_ownAddrType = BLE_OWN_ADDR_PUBLIC;
uint32_t s_passkey = 123456;
NimBLEScan s_scan;
NimBLEClient* s_client = nullptr;
bool s_clientInUse = false;
portMUX_TYPE s_opMux = portMUX_INITIALIZER_UNLOCKED;

constexpr uint32_t kGattTimeoutMs = 35000;      // NimBLE's own ATT timeout is 30 s
constexpr uint32_t kSecurityTimeoutMs = 35000;  // pairing; a disconnect ends it sooner

uint16_t uuid16Of(const ble_uuid_t* uuid) {
  return uuid != nullptr && uuid->type == BLE_UUID_TYPE_16 ? BLE_UUID16(uuid)->value : 0;
}

void onSync() {
  ble_hs_util_ensure_addr(0);
  uint8_t type = BLE_OWN_ADDR_PUBLIC;
  if (ble_hs_id_infer_auto(0, &type) == 0) s_ownAddrType = type;
  s_synced = true;
  if (s_syncSem) xSemaphoreGive(s_syncSem);
}

void onReset(int) { s_synced = false; }

void hostTask(void*) {
  nimble_port_run();  // returns after nimble_port_stop()
  nimble_port_freertos_deinit();
}

int clientGapEvent(ble_gap_event* event, void* arg) { return static_cast<NimBLEClient*>(arg)->gapEvent(event); }
int scanGapEvent(ble_gap_event* event, void* arg) { return static_cast<NimBLEScan*>(arg)->gapEvent(event); }

uint32_t ticketOf(void* arg) { return static_cast<uint32_t>(reinterpret_cast<uintptr_t>(arg)); }
void* argOf(uint32_t ticket) { return reinterpret_cast<void*>(static_cast<uintptr_t>(ticket)); }

// Results of the discovery in flight (one blocking operation at a time, so one set).
std::vector<ble_gatt_svc> g_svcs;
std::vector<ble_gatt_chr> g_chrs;
std::vector<ble_gatt_dsc> g_dscs;

int svcCb(uint16_t, const ble_gatt_error* error, const ble_gatt_svc* service, void* arg) {
  const uint32_t ticket = ticketOf(arg);
  if (!s_client || !s_client->opIs(ticket)) return BLE_HS_EAPP;
  if (error->status == 0 && service) {
    g_svcs.push_back(*service);
    return 0;
  }
  s_client->finishOp(ticket, error->status == BLE_HS_EDONE ? 0 : error->status);
  return 0;
}

int chrCb(uint16_t, const ble_gatt_error* error, const ble_gatt_chr* chr, void* arg) {
  const uint32_t ticket = ticketOf(arg);
  if (!s_client || !s_client->opIs(ticket)) return BLE_HS_EAPP;
  if (error->status == 0 && chr) {
    g_chrs.push_back(*chr);
    return 0;
  }
  s_client->finishOp(ticket, error->status == BLE_HS_EDONE ? 0 : error->status);
  return 0;
}

int dscCb(uint16_t, const ble_gatt_error* error, uint16_t, const ble_gatt_dsc* dsc, void* arg) {
  const uint32_t ticket = ticketOf(arg);
  if (!s_client || !s_client->opIs(ticket)) return BLE_HS_EAPP;
  if (error->status == 0 && dsc) {
    g_dscs.push_back(*dsc);
    return 0;
  }
  s_client->finishOp(ticket, error->status == BLE_HS_EDONE ? 0 : error->status);
  return 0;
}

void appendMbuf(std::vector<uint8_t>* sink, const os_mbuf* om) {
  if (!sink || !om) return;
  const uint16_t len = OS_MBUF_PKTLEN(om);
  const size_t at = sink->size();
  sink->resize(at + len);
  if (len && os_mbuf_copydata(om, 0, len, sink->data() + at) != 0) sink->resize(at);
}

// ble_gattc_read_long: one call per piece, then BLE_HS_EDONE.
int readLongCb(uint16_t, const ble_gatt_error* error, ble_gatt_attr* attr, void* arg) {
  const uint32_t ticket = ticketOf(arg);
  if (!s_client || !s_client->opIs(ticket)) return BLE_HS_EAPP;
  if (error->status == 0 && attr) {
    appendMbuf(s_client->opSink(), attr->om);
    return 0;
  }
  s_client->finishOp(ticket, error->status == BLE_HS_EDONE ? 0 : error->status);
  return 0;
}

// ble_gattc_read: one call.
int readCb(uint16_t, const ble_gatt_error* error, ble_gatt_attr* attr, void* arg) {
  const uint32_t ticket = ticketOf(arg);
  if (!s_client || !s_client->opIs(ticket)) return BLE_HS_EAPP;
  if (error->status == 0 && attr) appendMbuf(s_client->opSink(), attr->om);
  s_client->finishOp(ticket, error->status);
  return 0;
}

int writeCb(uint16_t, const ble_gatt_error* error, ble_gatt_attr*, void* arg) {
  const uint32_t ticket = ticketOf(arg);
  if (s_client && s_client->opIs(ticket)) s_client->finishOp(ticket, error->status);
  return 0;
}

bool writeHandle(NimBLEClient* client, uint16_t handle, const uint8_t* data, size_t length, bool response) {
  if (!client || !client->isConnected()) return false;
  const uint16_t conn = client->getConnHandle();
  if (!response) return ble_gattc_write_no_rsp_flat(conn, handle, data, length) == 0;
  const uint32_t ticket = client->beginOp();
  const int rc = ble_gattc_write_flat(conn, handle, data, length, writeCb, argOf(ticket));
  if (rc != 0) {
    client->finishOp(ticket, rc);
    client->waitOp(0);
    return false;
  }
  return client->waitOp(kGattTimeoutMs) == 0;
}

}  // namespace

// --- NimBLEAddress -------------------------------------------------------------
NimBLEAddress::NimBLEAddress(const std::string& addr, uint8_t type) {
  unsigned v[6] = {};
  if (sscanf(addr.c_str(), "%x:%x:%x:%x:%x:%x", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5]) == 6) {
    for (int i = 0; i < 6; ++i) addr_.val[5 - i] = static_cast<uint8_t>(v[i]);
  }
  addr_.type = type;
}

NimBLEAddress::NimBLEAddress(const ble_addr_t& addr) : addr_(addr) {}

std::string NimBLEAddress::toString() const {
  char buf[18];
  snprintf(buf, sizeof(buf), "%02x:%02x:%02x:%02x:%02x:%02x", addr_.val[5], addr_.val[4], addr_.val[3], addr_.val[2],
           addr_.val[1], addr_.val[0]);
  return buf;
}

// --- Descriptors and characteristics -----------------------------------------
NimBLEAttValue NimBLERemoteDescriptor::readValue() const {
  std::vector<uint8_t> bytes;
  if (!client_ || !client_->isConnected()) return NimBLEAttValue();
  const uint32_t ticket = client_->beginOp(&bytes);
  const int rc = ble_gattc_read(client_->getConnHandle(), handle_, readCb, argOf(ticket));
  if (rc != 0) {
    client_->finishOp(ticket, rc);
    client_->waitOp(0);
    return NimBLEAttValue();
  }
  if (client_->waitOp(kGattTimeoutMs) != 0) return NimBLEAttValue();
  return NimBLEAttValue(std::move(bytes));
}

NimBLERemoteCharacteristic::NimBLERemoteCharacteristic(NimBLEClient* client, const ble_gatt_chr& chr,
                                                       uint16_t endHandle)
    : client_(client),
      uuid_(uuid16Of(&chr.uuid.u)),
      defHandle_(chr.def_handle),
      valHandle_(chr.val_handle),
      endHandle_(endHandle),
      props_(chr.properties) {}

NimBLERemoteCharacteristic::~NimBLERemoteCharacteristic() {
  for (NimBLERemoteDescriptor* d : descriptors_) delete d;
}

bool NimBLERemoteCharacteristic::writeValue(const uint8_t* data, size_t length, bool response) {
  // Without Write Without Response the peer only takes a Write Request (NimBLE-Arduino does the same).
  if (!response && !(props_ & BLE_GATT_CHR_PROP_WRITE_NO_RSP)) response = true;
  return writeHandle(client_, valHandle_, data, length, response);
}

NimBLEAttValue NimBLERemoteCharacteristic::readValue() const {
  std::vector<uint8_t> bytes;
  if (!client_ || !client_->isConnected()) return NimBLEAttValue();
  const uint32_t ticket = client_->beginOp(&bytes);
  const int rc = ble_gattc_read_long(client_->getConnHandle(), valHandle_, 0, readLongCb, argOf(ticket));
  if (rc != 0) {
    client_->finishOp(ticket, rc);
    client_->waitOp(0);
    return NimBLEAttValue();
  }
  if (client_->waitOp(kGattTimeoutMs) != 0) return NimBLEAttValue();
  return NimBLEAttValue(std::move(bytes));
}

bool NimBLERemoteCharacteristic::discoverDescriptors() {
  if (descriptorsKnown_) return true;
  if (!client_ || !client_->isConnected()) return false;
  if (endHandle_ <= valHandle_) {  // no room for a descriptor
    descriptorsKnown_ = true;
    return true;
  }
  g_dscs.clear();
  const uint32_t ticket = client_->beginOp();
  const int rc = ble_gattc_disc_all_dscs(client_->getConnHandle(), valHandle_, endHandle_, dscCb, argOf(ticket));
  if (rc != 0) {
    client_->finishOp(ticket, rc);
    client_->waitOp(0);
    return false;
  }
  if (client_->waitOp(kGattTimeoutMs) != 0) return false;
  for (const ble_gatt_dsc& d : g_dscs) {
    if (d.handle == valHandle_) continue;
    descriptors_.push_back(new NimBLERemoteDescriptor(client_, d.handle, uuid16Of(&d.uuid.u)));
  }
  g_dscs.clear();
  descriptorsKnown_ = true;
  return true;
}

NimBLERemoteDescriptor* NimBLERemoteCharacteristic::getDescriptor(const NimBLEUUID& uuid) {
  if (!discoverDescriptors()) return nullptr;
  for (NimBLERemoteDescriptor* d : descriptors_) {
    if (d->getUUID() == uuid) return d;
  }
  return nullptr;
}

bool NimBLERemoteCharacteristic::subscribe(bool notifications, NimBLENotifyCallback callback, bool) {
  NimBLERemoteDescriptor* cccd = getDescriptor(NimBLEUUID(static_cast<uint16_t>(0x2902)));
  if (!cccd) return false;
  const uint8_t value[2] = {static_cast<uint8_t>(notifications ? 0x01 : 0x02), 0x00};
  // Always a Write Request: some remotes ignore a Write Command to the CCCD.
  if (!writeHandle(client_, cccd->getHandle(), value, sizeof(value), true)) return false;
  notifyCallback_ = callback;
  client_->addNotifyTarget(this);
  return true;
}

// --- Services ------------------------------------------------------------------
NimBLERemoteService::NimBLERemoteService(NimBLEClient* client, const ble_gatt_svc& svc)
    : client_(client), uuid_(uuid16Of(&svc.uuid.u)), startHandle_(svc.start_handle), endHandle_(svc.end_handle) {}

NimBLERemoteService::~NimBLERemoteService() {
  for (NimBLERemoteCharacteristic* c : characteristics_) delete c;
}

bool NimBLERemoteService::discoverCharacteristics() const {
  if (characteristicsKnown_) return true;
  if (!client_ || !client_->isConnected()) return false;
  g_chrs.clear();
  const uint32_t ticket = client_->beginOp();
  const int rc = ble_gattc_disc_all_chrs(client_->getConnHandle(), startHandle_, endHandle_, chrCb, argOf(ticket));
  if (rc != 0) {
    client_->finishOp(ticket, rc);
    client_->waitOp(0);
    return false;
  }
  if (client_->waitOp(kGattTimeoutMs) != 0) return false;
  for (size_t i = 0; i < g_chrs.size(); ++i) {
    const uint16_t end = i + 1 < g_chrs.size() ? static_cast<uint16_t>(g_chrs[i + 1].def_handle - 1) : endHandle_;
    characteristics_.push_back(new NimBLERemoteCharacteristic(client_, g_chrs[i], end));
  }
  g_chrs.clear();
  characteristicsKnown_ = true;
  return true;
}

NimBLERemoteCharacteristic* NimBLERemoteService::getCharacteristic(const NimBLEUUID& uuid) const {
  if (!discoverCharacteristics()) return nullptr;
  for (NimBLERemoteCharacteristic* c : characteristics_) {
    if (c->getUUID() == uuid) return c;
  }
  return nullptr;
}

const std::vector<NimBLERemoteCharacteristic*>& NimBLERemoteService::getCharacteristics(bool) const {
  discoverCharacteristics();
  return characteristics_;
}

// --- Client --------------------------------------------------------------------
NimBLEClient::NimBLEClient() { opDone_ = xSemaphoreCreateBinary(); }

void NimBLEClient::setConnectionParams(uint16_t minInterval, uint16_t maxInterval, uint16_t latency,
                                       uint16_t timeout) {
  connParams_.scan_itvl = 16;
  connParams_.scan_window = 16;
  connParams_.itvl_min = minInterval;
  connParams_.itvl_max = maxInterval;
  connParams_.latency = latency;
  connParams_.supervision_timeout = timeout;
  connParams_.min_ce_len = 0;
  connParams_.max_ce_len = 0;
  haveConnParams_ = true;
}

void NimBLEClient::setClientCallbacks(NimBLEClientCallbacks* callbacks, bool) { callbacks_ = callbacks; }

uint32_t NimBLEClient::beginOp(std::vector<uint8_t>* sink, uint8_t kind) {
  xSemaphoreTake(static_cast<SemaphoreHandle_t>(opDone_), 0);  // a late give from an abandoned operation
  portENTER_CRITICAL(&s_opMux);
  // xteink-pokemon: count on from the last ticket without its "finished" top bit. opTicket_ + 1 on a finished ticket
  // (top bit set) handed out a ticket that opIs() treats as finished, so after the first operation (the connect) every
  // GATT callback was refused and each discovery waited out its 35 s timeout: no remote ever set up on the Plus.
  uint32_t ticket = ((opTicket_ & 0x7FFFFFFFu) + 1) & 0x7FFFFFFFu;
  if (ticket == 0) ticket = 1;
  opTicket_ = ticket;
  opStatus_ = 0;
  opSink_ = sink;
  opKind_ = kind;
  portEXIT_CRITICAL(&s_opMux);
  return ticket;
}

// A ticket with the top bit set is finished; beginOp() never hands one out (2^31 operations).
bool NimBLEClient::opIs(uint32_t ticket) const { return ticket != 0 && !(ticket & 0x80000000u) && ticket == opTicket_; }

void NimBLEClient::finishOp(uint32_t ticket, int status) {
  portENTER_CRITICAL(&s_opMux);
  const bool current = ticket != 0 && !(ticket & 0x80000000u) && ticket == opTicket_;
  if (current) {
    opStatus_ = status;
    opTicket_ = ticket | 0x80000000u;  // done: later callbacks for it are stale
  }
  portEXIT_CRITICAL(&s_opMux);
  if (current) xSemaphoreGive(static_cast<SemaphoreHandle_t>(opDone_));
}

void NimBLEClient::finishKind(int kind, int status) {
  portENTER_CRITICAL(&s_opMux);
  const uint32_t ticket = opTicket_;
  const bool match = kind < 0 || opKind_ == kind;
  portEXIT_CRITICAL(&s_opMux);
  if (match) finishOp(ticket, status);
}

int NimBLEClient::waitOp(uint32_t timeoutMs) {
  const bool done = xSemaphoreTake(static_cast<SemaphoreHandle_t>(opDone_), pdMS_TO_TICKS(timeoutMs)) == pdTRUE;
  portENTER_CRITICAL(&s_opMux);
  const int status = done ? opStatus_ : BLE_HS_ETIMEOUT;
  opTicket_ = opTicket_ | 0x80000000u;
  opSink_ = nullptr;
  portEXIT_CRITICAL(&s_opMux);
  return status;
}

void NimBLEClient::clearCache() {
  for (NimBLERemoteService* s : services_) delete s;
  services_.clear();
  allServicesKnown_ = false;
}

void NimBLEClient::addNotifyTarget(NimBLERemoteCharacteristic* chr) {
  portENTER_CRITICAL(&s_opMux);
  if (notifyTargetCount_ < kMaxNotifyTargets) notifyTargets_[notifyTargetCount_++] = chr;
  portEXIT_CRITICAL(&s_opMux);
}

bool NimBLEClient::connect(const NimBLEAddress& address) {
  if (!s_synced || connected_ || connecting_) {
    lastError_ = BLE_HS_EBUSY;
    return false;
  }
  clearCache();
  peer_ = address.base();
  connecting_ = true;
  const uint32_t ticket = beginOp(nullptr, kOpConnect);
  const int rc = ble_gap_connect(s_ownAddrType, &peer_, static_cast<int32_t>(connectTimeoutMs_),
                                 haveConnParams_ ? &connParams_ : nullptr, clientGapEvent, this);
  if (rc != 0) {
    finishOp(ticket, rc);
    waitOp(0);
    connecting_ = false;
    lastError_ = rc;
    return false;
  }
  const int status = waitOp(connectTimeoutMs_ + 5000);
  IDF_DBG("[NimIdf] connect status=%d connected=%d handle=%u\n", status, connected_ ? 1 : 0, connHandle_);
  if (status == BLE_HS_ETIMEOUT && !connected_ && ble_gap_conn_active()) ble_gap_conn_cancel();
  connecting_ = false;
  if (status != 0) {
    lastError_ = status;
    return false;
  }
  return connected_;
}

bool NimBLEClient::cancelConnect() {
  if (!ble_gap_conn_active()) return false;
  return ble_gap_conn_cancel() == 0;
}

bool NimBLEClient::disconnect() {
  if (!connected_) return false;
  const int rc = ble_gap_terminate(connHandle_, BLE_ERR_REM_USER_CONN_TERM);
  if (rc == 0 || rc == BLE_HS_EALREADY) {
    disconnecting_ = true;
    return true;
  }
  lastError_ = rc;
  return false;
}

bool NimBLEClient::secureConnection() {
  for (int attempt = 0; attempt < 2; ++attempt) {
    if (!connected_) return false;
    ble_gap_conn_desc desc;
    if (ble_gap_conn_find(connHandle_, &desc) == 0 && desc.sec_state.encrypted) return true;
    const uint32_t ticket = beginOp(nullptr, kOpSecurity);
    const int rc = ble_gap_security_initiate(connHandle_);
    if (rc != 0 && rc != BLE_HS_EALREADY) {
      finishOp(ticket, rc);
      waitOp(0);
      lastError_ = rc;
      return false;
    }
    const int status = waitOp(kSecurityTimeoutMs);
    if (status == 0) return true;
    lastError_ = status;
    // Our bond is gone on the remote's side: forget ours and pair again once (NimBLE-Arduino does too).
    if (status == BLE_HS_HCI_ERR(BLE_ERR_PINKEY_MISSING) && attempt == 0 &&
        ble_gap_conn_find(connHandle_, &desc) == 0) {
      ble_store_util_delete_peer(&desc.peer_id_addr);
      continue;
    }
    return false;
  }
  return false;
}

NimBLERemoteService* NimBLEClient::getService(const NimBLEUUID& uuid) {
  for (NimBLERemoteService* s : services_) {
    if (s->getUUID() == uuid) return s;
  }
  if (allServicesKnown_ || !connected_ || uuid.value16() == 0) return nullptr;
  g_svcs.clear();
  const ble_uuid16_t want = BLE_UUID16_INIT(uuid.value16());
  const uint32_t ticket = beginOp();
  const int rc = ble_gattc_disc_svc_by_uuid(connHandle_, &want.u, svcCb, argOf(ticket));
  if (rc != 0) {
    IDF_DBG("[NimIdf] disc_svc_by_uuid 0x%04x rc=%d\n", uuid.value16(), rc);
    finishOp(ticket, rc);
    waitOp(0);
    return nullptr;
  }
  const uint32_t t0 = xTaskGetTickCount();
  const int st = waitOp(kGattTimeoutMs);
  IDF_DBG("[NimIdf] disc_svc_by_uuid 0x%04x status=%d found=%u ms=%lu\n", uuid.value16(), st,
          static_cast<unsigned>(g_svcs.size()), static_cast<unsigned long>(pdTICKS_TO_MS(xTaskGetTickCount() - t0)));
  if (st != 0) return nullptr;
  NimBLERemoteService* found = nullptr;
  for (const ble_gatt_svc& svc : g_svcs) {
    services_.push_back(new NimBLERemoteService(this, svc));
    if (!found) found = services_.back();
  }
  g_svcs.clear();
  return found;
}

const std::vector<NimBLERemoteService*>& NimBLEClient::getServices(bool) {
  if (allServicesKnown_ || !connected_) return services_;
  g_svcs.clear();
  const uint32_t ticket = beginOp();
  const int rc = ble_gattc_disc_all_svcs(connHandle_, svcCb, argOf(ticket));
  if (rc != 0) {
    IDF_DBG("[NimIdf] disc_all_svcs rc=%d\n", rc);
    finishOp(ticket, rc);
    waitOp(0);
    return services_;
  }
  const int st = waitOp(kGattTimeoutMs);
  IDF_DBG("[NimIdf] disc_all_svcs status=%d found=%u\n", st, static_cast<unsigned>(g_svcs.size()));
#if NIMBLE_IDF_DEBUG
  for (const ble_gatt_svc& svc : g_svcs) {
    char buf[BLE_UUID_STR_LEN];
    printf("[NimIdf]   svc %s %u-%u\n", ble_uuid_to_str(&svc.uuid.u, buf), svc.start_handle, svc.end_handle);
  }
#endif
  if (st != 0) return services_;
  clearCache();
  for (const ble_gatt_svc& svc : g_svcs) services_.push_back(new NimBLERemoteService(this, svc));
  g_svcs.clear();
  allServicesKnown_ = true;
  return services_;
}

int NimBLEClient::gapEvent(ble_gap_event* event) {
  switch (event->type) {
    case BLE_GAP_EVENT_CONNECT:
      if (event->connect.status == 0) {
        connHandle_ = event->connect.conn_handle;
        connected_ = true;
        // xteink-pokemon: exchange the ATT MTU right away, as NimBLE-Arduino's client does on connect (the X3 and
        // X4 Pro path): some remotes answer no other ATT request until it has run (ShanWan Q36, 2026-12-18).
        const int mtuRc = ble_gattc_exchange_mtu(connHandle_, nullptr, nullptr);
        IDF_DBG("[NimIdf] exchange_mtu rc=%d\n", mtuRc);
        (void)mtuRc;
      }
      finishKind(kOpConnect, event->connect.status);
      return 0;

    case BLE_GAP_EVENT_DISCONNECT: {
      IDF_DBG("[NimIdf] disconnect reason=0x%x\n", event->disconnect.reason);
      connected_ = false;
      connHandle_ = BLE_HS_CONN_HANDLE_NONE;
      portENTER_CRITICAL(&s_opMux);
      notifyTargetCount_ = 0;
      portEXIT_CRITICAL(&s_opMux);
      finishKind(-1, BLE_HS_ENOTCONN);  // whatever waits on this link
      if (callbacks_) callbacks_->onDisconnect(this, event->disconnect.reason);
      disconnecting_ = false;
      return 0;
    }

    case BLE_GAP_EVENT_ENC_CHANGE:
      IDF_DBG("[NimIdf] enc_change status=%d\n", event->enc_change.status);
      finishKind(kOpSecurity, event->enc_change.status);
      return 0;

    case BLE_GAP_EVENT_PASSKEY_ACTION: {
      NimBLEConnInfo info;
      info.connHandle = event->passkey.conn_handle;
      ble_sm_io io{};
      switch (event->passkey.params.action) {
        case BLE_SM_IOACT_DISP:
          io.action = BLE_SM_IOACT_DISP;
          io.passkey = callbacks_ ? callbacks_->onPassKeyDisplay(info) : s_passkey;
          ble_sm_inject_io(info.connHandle, &io);
          break;
        case BLE_SM_IOACT_INPUT:
          if (callbacks_) callbacks_->onPassKeyEntry(info);
          break;
        case BLE_SM_IOACT_NUMCMP:
          if (callbacks_) callbacks_->onConfirmPasskey(info, event->passkey.params.numcmp);
          break;
        default:
          break;
      }
      return 0;
    }

    case BLE_GAP_EVENT_CONN_UPDATE_REQ:
    case BLE_GAP_EVENT_L2CAP_UPDATE_REQ:
      IDF_DBG("[NimIdf] conn param update request (type %d)\n", event->type);
      if (callbacks_ && !callbacks_->onConnParamsUpdateRequest(this, event->conn_update_req.peer_params)) {
        return BLE_ERR_CONN_PARMS;
      }
      return 0;

    case BLE_GAP_EVENT_REPEAT_PAIRING: {
      // The remote lost our bond and pairs again: drop the old one and let it.
      ble_gap_conn_desc desc;
      if (ble_gap_conn_find(event->repeat_pairing.conn_handle, &desc) == 0) {
        ble_store_util_delete_peer(&desc.peer_id_addr);
      }
      return BLE_GAP_REPEAT_PAIRING_RETRY;
    }

    case BLE_GAP_EVENT_NOTIFY_RX: {
      NimBLERemoteCharacteristic* target = nullptr;
      portENTER_CRITICAL(&s_opMux);
      for (int i = 0; i < notifyTargetCount_; ++i) {
        if (notifyTargets_[i]->getHandle() == event->notify_rx.attr_handle) target = notifyTargets_[i];
      }
      portEXIT_CRITICAL(&s_opMux);
      if (!target || !target->notifyCallback()) return 0;
      uint8_t buf[128];
      uint16_t len = OS_MBUF_PKTLEN(event->notify_rx.om);
      if (len > sizeof(buf)) len = sizeof(buf);
      if (len && os_mbuf_copydata(event->notify_rx.om, 0, len, buf) != 0) return 0;
      target->notifyCallback()(target, buf, len, event->notify_rx.indication == 0);
      return 0;  // the host frees the mbuf
    }

    case BLE_GAP_EVENT_MTU:
      IDF_DBG("[NimIdf] mtu=%u\n", event->mtu.value);
      return 0;

    default:
      IDF_DBG("[NimIdf] gap event %d\n", event->type);
      return 0;
  }
}

// --- Scan ----------------------------------------------------------------------
namespace {

// What an advertiser's earlier reports said: a scan response carries the name, and only the advertisement says
// whether the device is connectable. Host task only, but cleared from the caller's task under s_opMux.
struct SeenAdvertiser {
  ble_addr_t addr;
  char name[32];
  bool hid;
  bool haveAppearance;
  uint16_t appearance;
  bool connectable;
};
constexpr int kSeenSlots = 16;
SeenAdvertiser g_seen[kSeenSlots];
int g_seenCount = 0;
int g_seenNext = 0;

void reportAdvertiser(NimBLEScanCallbacks* callbacks, const ble_addr_t& addr, int8_t rssi, const uint8_t* data,
                      uint8_t length, bool scanResponse, bool connectable) {
  ble_hs_adv_fields fields{};
  ble_hs_adv_parse_fields(&fields, data, length);
  bool hid = false;
  for (int i = 0; i < fields.num_uuids16; ++i) {
    if (fields.uuids16[i].value == 0x1812) hid = true;
  }

  NimBLEAdvertisedDevice dev;
  dev.address_ = NimBLEAddress(addr);
  dev.rssi_ = rssi;
  portENTER_CRITICAL(&s_opMux);
  int slot = -1;
  for (int i = 0; i < g_seenCount; ++i) {
    if (ble_addr_cmp(&g_seen[i].addr, &addr) == 0) slot = i;
  }
  if (slot < 0) {
    slot = g_seenCount < kSeenSlots ? g_seenCount++ : g_seenNext;
    g_seenNext = (slot + 1) % kSeenSlots;
    g_seen[slot] = SeenAdvertiser{};
    g_seen[slot].addr = addr;
  }
  SeenAdvertiser& seen = g_seen[slot];
  if (fields.name && fields.name_len) {
    const size_t n = fields.name_len < sizeof(seen.name) - 1 ? fields.name_len : sizeof(seen.name) - 1;
    memcpy(seen.name, fields.name, n);
    seen.name[n] = '\0';
  }
  if (hid) seen.hid = true;
  if (fields.appearance_is_present) {
    seen.haveAppearance = true;
    seen.appearance = fields.appearance;
  }
  if (!scanResponse) seen.connectable = connectable;
  dev.name_ = seen.name;
  dev.hid_ = seen.hid;
  dev.haveAppearance_ = seen.haveAppearance;
  dev.appearance_ = seen.appearance;
  dev.connectable_ = seen.connectable;
  portEXIT_CRITICAL(&s_opMux);

  if (callbacks) callbacks->onResult(&dev);
}

uint16_t scanUnits(uint16_t ms) {
  uint32_t units = static_cast<uint32_t>(ms) * 1000 / 625;
  if (units < 0x0004) units = 0x0004;
  if (units > 0x4000) units = 0x4000;
  return static_cast<uint16_t>(units);
}

}  // namespace

void NimBLEScan::setScanCallbacks(NimBLEScanCallbacks* callbacks, bool wantDuplicates) {
  callbacks_ = callbacks;
  filterDuplicates_ = !wantDuplicates;
}

bool NimBLEScan::start(uint32_t durationMs, bool, bool restart) {
  if (!s_synced) return false;
  if (ble_gap_disc_active()) {
    if (!restart) return true;
    ble_gap_disc_cancel();
  }
  ble_gap_disc_params params{};
  params.itvl = scanUnits(intervalMs_);
  params.window = scanUnits(windowMs_ > intervalMs_ ? intervalMs_ : windowMs_);
  params.filter_policy = 0;
  params.limited = 0;
  params.passive = active_ ? 0 : 1;
  params.filter_duplicates = filterDuplicates_ ? 1 : 0;
  const int32_t duration = durationMs == 0 ? BLE_HS_FOREVER : static_cast<int32_t>(durationMs);
  return ble_gap_disc(s_ownAddrType, duration, &params, scanGapEvent, this) == 0;
}

bool NimBLEScan::isScanning() const { return s_synced && ble_gap_disc_active(); }

bool NimBLEScan::stop() {
  if (s_synced && ble_gap_disc_active()) return ble_gap_disc_cancel() == 0;
  return true;
}

void NimBLEScan::clearResults() {
  portENTER_CRITICAL(&s_opMux);
  g_seenCount = 0;
  g_seenNext = 0;
  portEXIT_CRITICAL(&s_opMux);
}

int NimBLEScan::gapEvent(ble_gap_event* event) {
  switch (event->type) {
    case BLE_GAP_EVENT_DISC: {
      const auto& d = event->disc;
      const bool scanResponse = d.event_type == BLE_HCI_ADV_RPT_EVTYPE_SCAN_RSP;
      const bool connectable =
          d.event_type == BLE_HCI_ADV_RPT_EVTYPE_ADV_IND || d.event_type == BLE_HCI_ADV_RPT_EVTYPE_DIR_IND;
      reportAdvertiser(callbacks_, d.addr, d.rssi, d.data, d.length_data, scanResponse, connectable);
      return 0;
    }
#if MYNEWT_VAL(BLE_EXT_ADV)
    case BLE_GAP_EVENT_EXT_DISC: {
      const auto& d = event->ext_disc;
      if (d.data_status == BLE_GAP_EXT_ADV_DATA_STATUS_INCOMPLETE) return 0;  // the rest follows
      const bool scanResponse = (d.props & BLE_HCI_ADV_SCAN_RSP_MASK) != 0;
      const bool connectable = (d.props & BLE_HCI_ADV_CONN_MASK) != 0;
      reportAdvertiser(callbacks_, d.addr, d.rssi, d.data, d.length_data, scanResponse, connectable);
      return 0;
    }
#endif
    default:
      return 0;
  }
}

// --- Device ----------------------------------------------------------------------
bool NimBLEDevice::init(const std::string&) {
  if (s_inited) return true;
  if (!s_syncSem) s_syncSem = xSemaphoreCreateBinary();
  xSemaphoreTake(s_syncSem, 0);
  s_synced = false;
  if (nimble_port_init() != ESP_OK) return false;
  ble_hs_cfg.sync_cb = onSync;
  ble_hs_cfg.reset_cb = onReset;
  ble_hs_cfg.store_status_cb = ble_store_util_status_rr;
  ble_store_config_init();
  nimble_port_freertos_init(hostTask);
  s_inited = true;
  // Scans and connects need the host in sync with the controller.
  if (xSemaphoreTake(s_syncSem, pdMS_TO_TICKS(3000)) != pdTRUE) {
    deinit(true);
    return false;
  }
  return true;
}

bool NimBLEDevice::deinit(bool) {
  if (!s_inited) return true;
  if (s_synced && ble_gap_disc_active()) ble_gap_disc_cancel();
  if (nimble_port_stop() != 0) return false;
  nimble_port_deinit();
  s_inited = false;
  s_synced = false;
  if (s_client) s_client->clearCache();
  return true;
}

bool NimBLEDevice::isInitialized() { return s_inited; }

bool NimBLEDevice::setMTU(uint16_t mtu) { return ble_att_set_preferred_mtu(mtu) == 0; }

void NimBLEDevice::setSecurityAuth(bool bonding, bool mitm, bool sc) {
  ble_hs_cfg.sm_bonding = bonding;
  ble_hs_cfg.sm_mitm = mitm;
  ble_hs_cfg.sm_sc = sc;
}

void NimBLEDevice::setSecurityIOCap(uint8_t iocap) { ble_hs_cfg.sm_io_cap = iocap; }
void NimBLEDevice::setSecurityPasskey(uint32_t passkey) { s_passkey = passkey; }
void NimBLEDevice::setSecurityInitKey(uint8_t key) { ble_hs_cfg.sm_our_key_dist = key; }
void NimBLEDevice::setSecurityRespKey(uint8_t key) { ble_hs_cfg.sm_their_key_dist = key; }
uint32_t NimBLEDevice::getSecurityPasskey() { return s_passkey; }

bool NimBLEDevice::injectPassKey(const NimBLEConnInfo& connInfo, uint32_t passkey) {
  ble_sm_io io{};
  io.action = BLE_SM_IOACT_INPUT;
  io.passkey = passkey;
  return ble_sm_inject_io(connInfo.connHandle, &io) == 0;
}

bool NimBLEDevice::injectConfirmPasskey(const NimBLEConnInfo& connInfo, bool accept) {
  ble_sm_io io{};
  io.action = BLE_SM_IOACT_NUMCMP;
  io.numcmp_accept = accept;
  return ble_sm_inject_io(connInfo.connHandle, &io) == 0;
}

NimBLEScan* NimBLEDevice::getScan() { return &s_scan; }

NimBLEClient* NimBLEDevice::createClient() {
  if (s_clientInUse) return nullptr;
  if (!s_client) s_client = new NimBLEClient();  // kept for good: late host callbacks may still name it
  s_clientInUse = true;
  return s_client;
}

bool NimBLEDevice::deleteClient(NimBLEClient* client) {
  if (!client || client != s_client || !s_clientInUse) return false;
  if (client->isConnected()) client->disconnect();
  client->clearCache();
  s_clientInUse = false;
  return true;
}

NimBLEClient* NimBLEDevice::getDisconnectedClient() {
  return s_clientInUse && s_client && s_client->released() ? s_client : nullptr;
}

bool NimBLEDevice::deleteBond(const NimBLEAddress& address) {
  if (!s_synced) return false;
  return ble_gap_unpair(&address.base()) == 0;
}

uint8_t NimBLEDevice::ownAddrType() { return s_ownAddrType; }
