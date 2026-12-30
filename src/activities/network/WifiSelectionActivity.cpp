#include "WifiSelectionActivity.h"

#include <GfxRenderer.h>
#include <HalClock.h>
#include <I18n.h>
#include <Logging.h>
#include <TrustedTime.h>
#include <WiFi.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#ifndef SIMULATOR
#include <esp_heap_caps.h>
#include <esp_mac.h>
#include <esp_system.h>
#endif

#include <algorithm>

#include "CrossPointSettings.h"
#include "MappedInputManager.h"
#include "SdCardFontSystem.h"
#include "WifiCredentialStore.h"
#include "activities/util/KeyboardEntryActivity.h"
#include "components/TouchActionButtons.h"
#include "components/InkTheme.h"
#include "components/TouchHeaderBackButton.h"
#include "components/UITheme.h"
#include "components/UIThemeTokens.h"
#include "components/UiAppHelpers.h"
#include "fontIds.h"

namespace fui = freeink::ui;

namespace {

constexpr fui::ActionId ACTION_ROW = 1;

// xteink-pokemon: the save and forget prompts (a bold title, two lines, then the two buttons) are one block centred
// from the font heights; fixed 40/80 px steps let the lines and buttons overlap with the Plus's bigger fonts.
int promptButtonsHeight() { return TouchActionButtons::defaultHeight() * 2 + TouchActionButtons::defaultGap(); }

// Below the header and the MAC caption: where the status messages and prompts are centred (centred on the whole
// screen they ran into the header in landscape).
Rect messageArea(const GfxRenderer& renderer, const MappedInputManager& input, const Rect& screen) {
  const int top =
      TouchHeaderBackButton::contentTop(renderer, input, screen.y) + UITheme::getInstance().getMetrics().tabBarHeight;
  return Rect{screen.x, top, screen.width, std::max(0, screen.y + screen.height - top)};
}

int promptGap(const GfxRenderer& renderer) { return renderer.getLineHeight(UI_10_FONT_ID) / 2; }

int promptTextHeight(const GfxRenderer& renderer) {
  return renderer.getLineHeight(UI_12_FONT_ID) + renderer.getLineHeight(UI_10_FONT_ID) * 2 + promptGap(renderer);
}

int promptTop(const GfxRenderer& renderer, const Rect& screen) {
  const int block = promptTextHeight(renderer) + promptGap(renderer) * 2 + promptButtonsHeight();
  return screen.y + std::max(0, (screen.height - block) / 2);
}

TouchActionButtons::Layout promptActionLayout(const GfxRenderer& renderer, const Rect& screen,
                                              const ThemeMetrics& metrics) {
  const int top = promptTop(renderer, screen) + promptTextHeight(renderer) + promptGap(renderer) * 2;
  return TouchActionButtons::vertical(Rect{screen.x + metrics.contentSidePadding, top,
                                           std::max(1, screen.width - metrics.contentSidePadding * 2),
                                           promptButtonsHeight()},
                                      2);
}

// Title, network and question lines of a prompt; returns the y under them.
int drawPromptText(const GfxRenderer& renderer, const Rect& screen, const ThemeMetrics& metrics, const char* title,
                   const std::string& network, const char* question) {
  const int width = screen.width - metrics.contentSidePadding * 2;
  int y = promptTop(renderer, screen);
  UITheme::drawCenteredText(renderer, screen, UI_12_FONT_ID, y, title, true, EpdFontFamily::BOLD);
  y += renderer.getLineHeight(UI_12_FONT_ID) + promptGap(renderer);
  const std::string networkLine = renderer.truncatedText(UI_10_FONT_ID, network.c_str(), width);
  UITheme::drawCenteredText(renderer, screen, UI_10_FONT_ID, y, networkLine.c_str());
  y += renderer.getLineHeight(UI_10_FONT_ID);
  const std::string questionLine = renderer.truncatedText(UI_10_FONT_ID, question, width);
  UITheme::drawCenteredText(renderer, screen, UI_10_FONT_ID, y, questionLine.c_str());
  return y + renderer.getLineHeight(UI_10_FONT_ID);
}

#ifndef SIMULATOR
uint8_t sLastStaDisconnectReason = 0;
bool sConnectionAttemptLoggingActive = false;
bool sWifiEventLoggingRegistered = false;
#endif

std::string getDisplayMacAddress() {
  uint8_t mac[6] = {};

#ifndef SIMULATOR
  if (esp_read_mac(mac, ESP_MAC_WIFI_STA) != ESP_OK) {
    LOG_ERR("WIFI", "Failed to read station MAC address");
  }
#else
  WiFi.macAddress(mac);
#endif

  char macStr[64];
  snprintf(macStr, sizeof(macStr), "%s %02x-%02x-%02x-%02x-%02x-%02x", tr(STR_MAC_ADDRESS), mac[0], mac[1], mac[2],
           mac[3], mac[4], mac[5]);
  return std::string(macStr);
}

#ifndef SIMULATOR
void logWifiStationEvent(WiFiEvent_t event, WiFiEventInfo_t info) {
  if (!sConnectionAttemptLoggingActive) {
    return;
  }

  switch (event) {
    case ARDUINO_EVENT_WIFI_STA_CONNECTED:
      LOG_INF("WIFI", "STA event: connected to AP");
      break;
    case ARDUINO_EVENT_WIFI_STA_GOT_IP: {
      const uint8_t* ip = reinterpret_cast<const uint8_t*>(&info.got_ip.ip_info.ip.addr);
      LOG_INF("WIFI", "STA event: got IP %u.%u.%u.%u", ip[0], ip[1], ip[2], ip[3]);
      break;
    }
    case ARDUINO_EVENT_WIFI_STA_DISCONNECTED: {
      uint8_t reason = info.wifi_sta_disconnected.reason;
      if (reason == 0) {
        reason = WIFI_REASON_UNSPECIFIED;
      }
      sLastStaDisconnectReason = reason;
      LOG_INF("WIFI", "STA event: disconnected reason=%u(%s)", reason,
              WiFi.disconnectReasonName(static_cast<wifi_err_reason_t>(reason)));
      break;
    }
    case ARDUINO_EVENT_WIFI_STA_LOST_IP:
      LOG_INF("WIFI", "STA event: lost IP");
      break;
    default:
      break;
  }
}

void ensureWifiEventLoggingRegistered() {
  if (sWifiEventLoggingRegistered) {
    return;
  }
  WiFi.onEvent(logWifiStationEvent, ARDUINO_EVENT_WIFI_STA_CONNECTED);
  WiFi.onEvent(logWifiStationEvent, ARDUINO_EVENT_WIFI_STA_GOT_IP);
  WiFi.onEvent(logWifiStationEvent, ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
  WiFi.onEvent(logWifiStationEvent, ARDUINO_EVENT_WIFI_STA_LOST_IP);
  sWifiEventLoggingRegistered = true;
}
#else
void ensureWifiEventLoggingRegistered() {}
#endif

// Investigating a user-reported crash while connecting to WiFi: the captured
// panic registers symbolicated into FreeRTOS's own vTaskSwitchContext, i.e.
// memory corruption elsewhere that only surfaced later at a context switch,
// with no descriptive panic reason (a raw exception never reaches
// __wrap_panic_abort). Enabling FreeRTOS's hardware stack watchpoint would
// catch this precisely, but that requires a custom_sdkconfig entry, which
// forces X4 Pro away from pioarduino's prebuilt component graph (risking its
// USB-OTG/tinyusb setup) - not worth that trade for a still-unconfirmed
// theory. This is the same diagnostic value with no sdkconfig/framework
// change: heap_caps_check_integrity is a plain runtime API. Scoped to
// MALLOC_CAP_INTERNAL (where task stacks/TCBs live, unlike the PSRAM-backed
// framebuffer heap) to keep each check fast. A real hit calls
// esp_system_abort() so the crash report finally gets a descriptive reason
// instead of a bare register dump.
#ifndef SIMULATOR
void assertHeapIntegrity(const char* where) {
  if (!heap_caps_check_integrity(MALLOC_CAP_INTERNAL, true)) {
    esp_system_abort(where);
  }
}
#else
void assertHeapIntegrity(const char*) {}
#endif

const char* wifiStatusName(const wl_status_t status) {
  switch (status) {
    case WL_IDLE_STATUS:
      return "IDLE";
    case WL_NO_SSID_AVAIL:
      return "NO_SSID_AVAIL";
    case WL_CONNECTED:
      return "CONNECTED";
    case WL_CONNECT_FAILED:
      return "CONNECT_FAILED";
#ifndef SIMULATOR
    case WL_CONNECTION_LOST:
      return "CONNECTION_LOST";
#endif
    case WL_DISCONNECTED:
      return "DISCONNECTED";
#ifndef SIMULATOR
    case WL_NO_SHIELD:
      return "NO_SHIELD";
    case WL_STOPPED:
      return "STOPPED";
    case WL_SCAN_COMPLETED:
      return "SCAN_COMPLETED";
#endif
    default:
      return "UNKNOWN";
  }
}

bool wifiStatusIsConnectionFailure(const wl_status_t status) {
  if (status == WL_CONNECT_FAILED || status == WL_NO_SSID_AVAIL) {
    return true;
  }
#ifndef SIMULATOR
  return status == WL_CONNECTION_LOST;
#else
  return false;
#endif
}

const char* wifiAuthName(const int authMode) {
  switch (authMode) {
    case WIFI_AUTH_OPEN:
      return "OPEN";
#ifndef SIMULATOR
    case WIFI_AUTH_WEP:
      return "WEP";
    case WIFI_AUTH_WPA_PSK:
      return "WPA_PSK";
#endif
    case WIFI_AUTH_WPA2_PSK:
      return "WPA2_PSK";
#ifndef SIMULATOR
    case WIFI_AUTH_WPA_WPA2_PSK:
      return "WPA_WPA2_PSK";
    case WIFI_AUTH_WPA2_ENTERPRISE:
      return "WPA2_ENTERPRISE";
    case WIFI_AUTH_WPA3_PSK:
      return "WPA3_PSK";
    case WIFI_AUTH_WPA2_WPA3_PSK:
      return "WPA2_WPA3_PSK";
    case WIFI_AUTH_WAPI_PSK:
      return "WAPI_PSK";
    case WIFI_AUTH_OWE:
      return "OWE";
    case WIFI_AUTH_WPA3_ENT_192:
      return "WPA3_ENT_192";
#endif
    default:
      return "UNKNOWN";
  }
}

}  // namespace

WifiSelectionActivity::WifiSelectionActivity(GfxRenderer& renderer, MappedInputManager& mappedInput,
                                             const bool autoConnect, const bool useReaderButtonHints)
    : Activity("WifiSelection", renderer, mappedInput),
      allowAutoConnect(autoConnect),
      useReaderButtonHints(useReaderButtonHints),
      uiTarget(makeUiTarget(renderer)),
      app(uiTarget, uiTarget.deviceContext()) {}

void WifiSelectionActivity::onRowEvent(const fui::ActionEvent& event, void* user) {
  auto* self = static_cast<WifiSelectionActivity*>(user);
  if (self->state != WifiSelectionState::NETWORK_LIST) return;
  if (event.value < 0 || event.value >= static_cast<int16_t>(self->networks.size())) return;
  self->selectedNetworkIndex = static_cast<size_t>(event.value);
  // Long-press a saved network to forget it (mirrors the Left-button hold in loop()).
  if (event.longPress) {
    if (self->networks[self->selectedNetworkIndex].hasSavedPassword) {
      self->selectedSSID = self->networks[self->selectedNetworkIndex].ssid;
      self->state = WifiSelectionState::FORGET_PROMPT;
      self->forgetPromptSelection = 0;  // Default to "Cancel"
      self->app.clearTapFlash();
      self->requestUpdate();
    }
    return;
  }
  // Selection leaves this screen (password entry / connecting); a lingering
  // flash would gray an unrelated row.
  self->app.clearTapFlash();
  self->selectNetwork(static_cast<int>(self->selectedNetworkIndex));
}

void WifiSelectionActivity::onEnter() {
  Activity::onEnter();
  LOG_INF("WIFI", "selection enter free=%u maxAlloc=%u stack=%u", ESP.getFreeHeap(), ESP.getMaxAllocHeap(),
          static_cast<unsigned>(uxTaskGetStackHighWaterMark(nullptr)));
  // WiFi startup needs several contiguous driver buffers. Release the SD-font
  // catalog as well as the active font before the radio allocates them.
  sdFontSystem.releaseForNetwork(renderer);
  ensureWifiEventLoggingRegistered();
  LOG_INF("WIFI", "event logging registered free=%u maxAlloc=%u", ESP.getFreeHeap(), ESP.getMaxAllocHeap());

  // Reset state
  selectedNetworkIndex = 0;
  networkRowItems.clear();
  networkStatuses.clear();
  networks.clear();
  realNetworkCount = 0;
  state = WifiSelectionState::SCANNING;
  selectedSSID.clear();
  connectedIP.clear();
  connectionError.clear();
  enteredPassword.clear();
  usedSavedPassword = false;
  tearDownWifiOnExit = false;
  savePromptSelection = 0;
  forgetPromptSelection = 0;
  autoConnecting = false;
  lastConnectionStatusLogTime = 0;
  lastLoggedWifiStatus = -1;
  manualNetworkListRequested = false;
  firstAutoAttemptFailed = false;
  autoAttemptedSsids.clear();
  LOG_INF("WIFI", "loading credentials free=%u maxAlloc=%u", ESP.getFreeHeap(), ESP.getMaxAllocHeap());
  const size_t savedCredentialCount = WIFI_STORE.getCredentialCount();
  LOG_INF("WIFI", "credentials loaded count=%u free=%u maxAlloc=%u stack=%u",
          static_cast<unsigned>(savedCredentialCount), ESP.getFreeHeap(), ESP.getMaxAllocHeap(),
          static_cast<unsigned>(uxTaskGetStackHighWaterMark(nullptr)));
  autoAttemptedSsids.reserve(savedCredentialCount);

  // Cache MAC address for display
  cachedMacAddress = getDisplayMacAddress();

  uiReady = false;
  visibleRows = 1;
  topIndex = 0;
  applySharedUiTheme(app, uiTarget);
  LOG_INF("WIFI", "MAC/theme initialized free=%u maxAlloc=%u", ESP.getFreeHeap(), ESP.getMaxAllocHeap());
  app.on(ACTION_ROW, &WifiSelectionActivity::onRowEvent, this);
  app.setScreen(&WifiSelectionActivity::listScreen, this);

  // Trigger first update to show scanning message
  requestUpdate();
  LOG_INF("WIFI", "starting auto-connect/scan free=%u maxAlloc=%u", ESP.getFreeHeap(), ESP.getMaxAllocHeap());

  // Attempt to auto-connect to known networks. Try the last successful
  // network first for speed, then scan and try any visible saved networks by
  // signal strength. The user can interrupt this and show the scan result.
  if (allowAutoConnect && savedCredentialCount != 0) {
    const std::string lastSsid = WIFI_STORE.getLastConnectedSsid();
    if (!lastSsid.empty()) {
      const auto cred = WIFI_STORE.findCredential(lastSsid);
      if (cred && tryAutoConnectCredential(*cred)) {
        return;
      }
    }

    startWifiScan(true);
    return;
  }

  // Fallback to scanning
  startWifiScan();
}

void WifiSelectionActivity::onExit() {
  Activity::onExit();

  // Stop any ongoing WiFi scan
  WiFi.scanDelete();

  // Successful connections leave WiFi up for the parent activity. Canceled
  // flows own their cleanup because no parent may be present to tear WiFi down.
  if (tearDownWifiOnExit) {
#ifndef SIMULATOR
    sConnectionAttemptLoggingActive = false;
#endif
    WiFi.disconnect(false);
    delay(30);
    WiFi.mode(WIFI_OFF);
  }

  LOG_DBG("WIFI", "Free heap at onExit end: %d bytes", ESP.getFreeHeap());
}

void WifiSelectionActivity::releaseWifiForNetworkList() {
  LOG_INF("WIFI", "Releasing WiFi before network list free=%u maxAlloc=%u", ESP.getFreeHeap(), ESP.getMaxAllocHeap());

  WiFi.scanDelete();
  if (!WiFi.disconnect(false)) {
    LOG_DBG("WIFI", "WiFi disconnect before network list did not report success");
  }
  delay(30);

  const bool modeOff = WiFi.mode(WIFI_OFF);
  if (!modeOff) {
    LOG_ERR("WIFI", "Failed to switch WiFi off before network list");
  }

  LOG_INF("WIFI", "WiFi released before network list mode=%d free=%u maxAlloc=%u", static_cast<int>(WiFi.getMode()),
          ESP.getFreeHeap(), ESP.getMaxAllocHeap());
  rebuildNetworkRowItems();
}

void WifiSelectionActivity::showWifiScanFailure() {
  networkRowItems.clear();
  networkStatuses.clear();
  networks.clear();
  realNetworkCount = 0;
  appendHiddenNetworkEntry();
  autoConnecting = false;
  manualNetworkListRequested = false;
  releaseWifiForNetworkList();
  state = WifiSelectionState::NETWORK_LIST;
  selectedNetworkIndex = 0;
  requestUpdate();
}

void WifiSelectionActivity::startWifiScan(const bool autoScan) {
  autoConnecting = autoScan;
  manualNetworkListRequested = false;
  topIndex = 0;
  state = WifiSelectionState::SCANNING;
  networkRowItems.clear();
  networkStatuses.clear();
  networks.clear();
  requestUpdate();

  // Set WiFi mode to station
  LOG_INF("WIFI", "Starting WiFi scan (mode=%d status=%d/%s heap=%u maxAlloc=%u)", static_cast<int>(WiFi.getMode()),
          static_cast<int>(WiFi.status()), wifiStatusName(WiFi.status()), ESP.getFreeHeap(), ESP.getMaxAllocHeap());
  if (!WiFi.mode(WIFI_STA)) {
    LOG_ERR("WIFI", "Failed to set station mode before WiFi scan");
    showWifiScanFailure();
    return;
  }
  scanRetriesLeft = SCAN_RETRIES;
  requestScan();
}

void WifiSelectionActivity::requestScan() {
  WiFi.disconnect();
  delay(100);

  // Start async scan
  scanRequestedAt = millis();
  const int scanStartResult = WiFi.scanNetworks(true);  // true = async scan
  scanRefused = scanStartResult != WIFI_SCAN_RUNNING;
  LOG_INF("WIFI", "WiFi scan requested (result=%d)", scanStartResult);
}

void WifiSelectionActivity::processWifiScanResults() {
  const int16_t scanResult = scanRefused ? WIFI_SCAN_FAILED : WiFi.scanComplete();

  if (scanResult == WIFI_SCAN_RUNNING) {
    // Scan still in progress
    return;
  }

  if (scanResult == WIFI_SCAN_FAILED) {
    // The radio refuses a scan while it is still busy with a join that just failed: ask again, from the activity
    // loop, before showing an empty list. A scan that ran and then timed out is not repeated.
    const unsigned long sinceRequest = millis() - scanRequestedAt;
    if (scanRetriesLeft > 0 && sinceRequest < SCAN_REFUSED_WITHIN_MS) {
      if (sinceRequest < SCAN_RETRY_DELAY_MS) return;
      scanRetriesLeft--;
      LOG_INF("WIFI", "WiFi scan refused, asking again (%u left)", static_cast<unsigned>(scanRetriesLeft));
      requestScan();
      return;
    }
    LOG_INF("WIFI", "WiFi scan failed");
    showWifiScanFailure();
    return;
  }

  LOG_INF("WIFI", "WiFi scan complete: rawNetworks=%d", scanResult);

  // Scan complete, process results: deduplicate in-place, keeping strongest signal
  networkRowItems.clear();
  networkStatuses.clear();
  networks.clear();
  networks.reserve(scanResult);
  int hiddenNetworks = 0;
  int duplicateNetworks = 0;

  for (int i = 0; i < scanResult; i++) {
    char ssid[33];
    strlcpy(ssid, WiFi.SSID(i).c_str(), sizeof(ssid));
    const int32_t rssi = WiFi.RSSI(i);
    const int authMode = WiFi.encryptionType(i);

    // Skip hidden networks (empty SSID)
    if (ssid[0] == '\0') {
      hiddenNetworks++;
      continue;
    }

    auto it =
        std::find_if(networks.begin(), networks.end(), [&ssid](const WifiNetworkInfo& n) { return n.ssid == ssid; });
    if (it != networks.end()) {
      duplicateNetworks++;
    }
    if (it == networks.end()) {
      WifiNetworkInfo network;
      network.ssid = ssid;
      network.rssi = rssi;
      network.isEncrypted = (authMode != WIFI_AUTH_OPEN);
      network.hasSavedPassword = WIFI_STORE.hasSavedCredential(network.ssid);
      networks.push_back(std::move(network));
    } else if (rssi > it->rssi) {
      it->rssi = rssi;
      it->isEncrypted = (WiFi.encryptionType(i) != WIFI_AUTH_OPEN);
    }
  }

  // Sort: saved-password networks first, then by signal strength (strongest first)
  std::sort(networks.begin(), networks.end(), [](const WifiNetworkInfo& a, const WifiNetworkInfo& b) {
    if (a.hasSavedPassword != b.hasSavedPassword) {
      return a.hasSavedPassword;
    }
    return a.rssi > b.rssi;
  });

  realNetworkCount = networks.size();
  appendHiddenNetworkEntry();

  WiFi.scanDelete();
  LOG_INF("WIFI", "WiFi scan usable networks=%zu hidden=%d duplicates=%d", realNetworkCount, hiddenNetworks,
          duplicateNetworks);

  if (autoConnecting && !manualNetworkListRequested && tryNextSavedNetworkFromScan()) {
    return;
  }

  autoConnecting = false;
  manualNetworkListRequested = false;
  releaseWifiForNetworkList();
  state = WifiSelectionState::NETWORK_LIST;
  selectedNetworkIndex = 0;
  requestUpdate();
}

void WifiSelectionActivity::appendHiddenNetworkEntry() {
  // Synthetic list entry that lets the user type an SSID that is not broadcast.
  // ESP32 can join hidden APs as long as the SSID is supplied to WiFi.begin().
  WifiNetworkInfo placeholder;
  placeholder.rssi = 0;
  placeholder.isEncrypted = true;  // Treated as encrypted; an empty password still connects open APs
  placeholder.hasSavedPassword = false;
  placeholder.isHiddenPlaceholder = true;
  networks.push_back(std::move(placeholder));
}

void WifiSelectionActivity::rebuildNetworkRowItems() {
  networkRowItems.clear();
  networkStatuses.clear();
  networkStatuses.reserve(networks.size());
  networkStatuses.resize(networks.size());

  networkRowItems.reserve(networks.size());

  // Build all strings before taking their c_str() pointers. The vectors keep
  // their capacity for the lifetime of the rendered list, so these borrowed
  // pointers remain valid until the next cache invalidation.
  for (size_t i = 0; i < networks.size(); i++) {
    const auto& network = networks[i];
    if (!network.isHiddenPlaceholder) {
      // Words instead of the old "+ * ||||" marks and their legend line: "Saved · 82%", "Open · 40%".
      std::string status;
      if (network.hasSavedPassword) status = std::string(tr(STR_GB_SAVED)) + " · ";
      if (!network.isEncrypted) status += std::string(tr(STR_OPEN)) + " · ";
      networkStatuses[i] = status + getSignalStrengthIndicator(network.rssi);
    }
  }

  for (size_t i = 0; i < networks.size(); i++) {
    const auto& network = networks[i];
    fui::ListItem item;
    item.label = network.isHiddenPlaceholder ? tr(STR_ADD_HIDDEN_NETWORK) : network.ssid.c_str();
    if (!networkStatuses[i].empty()) item.value = networkStatuses[i].c_str();
    item.actionValue = static_cast<int16_t>(i);
    networkRowItems.push_back(item);
  }
}

void WifiSelectionActivity::selectNetwork(const int index) {
  if (index < 0 || index >= static_cast<int>(networks.size())) {
    return;
  }

  const auto& network = networks[index];

  // Synthetic "Add hidden network..." entry: prompt the user to type the SSID first
  if (network.isHiddenPlaceholder) {
    promptHiddenSsid();
    return;
  }

  selectedSSID = network.ssid;
  selectedRequiresPassword = network.isEncrypted;
  usedSavedPassword = false;
  enteredPassword.clear();
  autoConnecting = false;

  // Check if we have saved credentials for this network
  const auto savedCred = WIFI_STORE.findCredential(selectedSSID);
  if (savedCred && !savedCred->password.empty()) {
    // Use saved password - connect directly
    enteredPassword = savedCred->password;
    usedSavedPassword = true;
    LOG_INF("WIFI", "Selected network: ssid=%s encrypted=%d saved=1 rssi=%d", selectedSSID.c_str(),
            selectedRequiresPassword, network.rssi);
    attemptConnection();
    return;
  }

  if (selectedRequiresPassword) {
    promptPasswordEntry();
  } else {
    // Connect directly for open networks
    LOG_INF("WIFI", "Selected open network: ssid=%s rssi=%d", selectedSSID.c_str(), network.rssi);
    attemptConnection();
  }
}

void WifiSelectionActivity::promptPasswordEntry() {
  // Show password entry
  state = WifiSelectionState::PASSWORD_ENTRY;
  // Don't allow screen updates while changing activity
  startActivityForResult(std::make_unique<KeyboardEntryActivity>(renderer, mappedInput, tr(STR_ENTER_WIFI_PASSWORD),
                                                                 "",  // No initial text
                                                                 64,  // Max password length
                                                                 InputType::Credential),
                         [this](const ActivityResult& result) {
                           if (result.isCancelled) {
                             state = WifiSelectionState::NETWORK_LIST;
                           } else {
                             enteredPassword = std::get<KeyboardResult>(result.data).text;
                             // state will be updated in next loop iteration
                           }
                         });
}

void WifiSelectionActivity::promptHiddenSsid() {
  selectedSSID.clear();
  selectedRequiresPassword = true;  // Hidden networks are usually encrypted; empty password still joins open APs
  usedSavedPassword = false;
  enteredPassword.clear();
  autoConnecting = false;

  // Suppress rendering during the activity transition (see render()).
  state = WifiSelectionState::HIDDEN_SSID_ENTRY;
  startActivityForResult(std::make_unique<KeyboardEntryActivity>(renderer, mappedInput, tr(STR_ENTER_WIFI_SSID),
                                                                 "",  // No initial text
                                                                 32,  // Max SSID length (IEEE 802.11: 32 bytes)
                                                                 InputType::Credential),
                         [this](const ActivityResult& result) {
                           if (result.isCancelled) {
                             state = WifiSelectionState::NETWORK_LIST;
                             return;
                           }
                           selectedSSID = std::get<KeyboardResult>(result.data).text;
                           if (selectedSSID.empty()) {
                             state = WifiSelectionState::NETWORK_LIST;
                           }
                           // Otherwise stay in HIDDEN_SSID_ENTRY; loop() continues the flow.
                         });
}

bool WifiSelectionActivity::hasAttemptedAutoSsid(const std::string& ssid) const {
  return std::find(autoAttemptedSsids.begin(), autoAttemptedSsids.end(), ssid) != autoAttemptedSsids.end();
}

bool WifiSelectionActivity::tryAutoConnectCredential(const WifiCredential& cred) {
  if (hasAttemptedAutoSsid(cred.ssid)) {
    return false;
  }

  LOG_DBG("WIFI", "Attempting saved network: %s", cred.ssid.c_str());
  autoAttemptedSsids.push_back(cred.ssid);
  selectedSSID = cred.ssid;
  enteredPassword = cred.password;
  selectedRequiresPassword = !cred.password.empty();
  usedSavedPassword = true;
  autoConnecting = true;
  manualNetworkListRequested = false;
  attemptConnection();
  requestUpdate();
  return true;
}

bool WifiSelectionActivity::tryNextSavedNetworkFromScan() {
  for (const auto& network : networks) {
    if (!network.hasSavedPassword || hasAttemptedAutoSsid(network.ssid)) {
      continue;
    }

    const auto cred = WIFI_STORE.findCredential(network.ssid);
    if (cred && tryAutoConnectCredential(*cred)) {
      return true;
    }
  }
  return false;
}

void WifiSelectionActivity::handleAutoConnectFailure() {
  LOG_DBG("WIFI", "Saved network failed: %s", selectedSSID.c_str());
  firstAutoAttemptFailed = true;
  WiFi.disconnect();

  if (!networks.empty()) {
    if (tryNextSavedNetworkFromScan()) {
      return;
    }
    autoConnecting = false;
    releaseWifiForNetworkList();
    state = WifiSelectionState::NETWORK_LIST;
    selectedNetworkIndex = 0;
    requestUpdate();
    return;
  }

  // The quick attempt before scanning can fail while the radio or AP is
  // settling. Let the scan try that saved network once more if it is visible.
  // Once scan results exist, the branch above keeps attempts bounded to one
  // per saved SSID and falls back to the picker when they are exhausted.
  autoAttemptedSsids.clear();
  startWifiScan(true);
}

void WifiSelectionActivity::showNetworkListFromAutoConnect() {
  WiFi.disconnect();
  autoConnecting = false;
  manualNetworkListRequested = true;

  if (networks.empty()) {
    startWifiScan(false);
    return;
  }

  releaseWifiForNetworkList();
  state = WifiSelectionState::NETWORK_LIST;
  selectedNetworkIndex = 0;
  requestUpdate();
}

void WifiSelectionActivity::attemptConnection() {
  state = autoConnecting ? WifiSelectionState::AUTO_CONNECTING : WifiSelectionState::CONNECTING;
  connectionStartTime = millis();
  connectedIP.clear();
  connectionError.clear();
  lastConnectionStatusLogTime = 0;
  lastLoggedWifiStatus = -1;
#ifndef SIMULATOR
  sLastStaDisconnectReason = 0;
  sConnectionAttemptLoggingActive = false;
#endif
  requestUpdate();

  LOG_INF("WIFI", "Connecting to ssid=%s auto=%d saved=%d encrypted=%d passProvided=%d heap=%u maxAlloc=%u",
          selectedSSID.c_str(), autoConnecting, usedSavedPassword, selectedRequiresPassword, !enteredPassword.empty(),
          ESP.getFreeHeap(), ESP.getMaxAllocHeap());

  WiFi.persistent(false);  // Credentials are managed by WifiCredentialStore; suppress SDK NVS auto-connect
  if (!WiFi.mode(WIFI_STA)) {
    LOG_ERR("WIFI", "Failed to set station mode before connecting to %s", selectedSSID.c_str());
    connectionError = tr(STR_ERROR_GENERAL_FAILURE);
#ifndef SIMULATOR
    sConnectionAttemptLoggingActive = false;
#endif
    if (autoConnecting) {
      handleAutoConnectFailure();
    } else {
      state = WifiSelectionState::CONNECTION_FAILED;
      requestUpdate();
    }
    return;
  }
  // Match upstream: clear the driver's AP configuration and restart the radio
  // before begin(). Saved networks remain in WifiCredentialStore.
  if (!WiFi.disconnect(true, true)) {
    LOG_ERR("WIFI", "WiFi reset before begin failed; continuing with explicit begin");
  }
  delay(100);
#ifndef SIMULATOR
  sLastStaDisconnectReason = 0;
  sConnectionAttemptLoggingActive = true;
#endif

  // Scan all channels so networks with multiple APs use the strongest matching
  // BSSID instead of the first match found by the framework's default fast scan.
  WiFi.setScanMethod(WIFI_ALL_CHANNEL_SCAN);
  WiFi.setSortMethod(WIFI_CONNECT_AP_BY_SIGNAL);

  // Set hostname so routers show "Inkdex-AABBCCDDEEFF" instead of "esp32-XXXXXXXXXXXX"
  // The station is stopped after disconnect(true, true), so read the hardware
  // address directly rather than depending on an active WiFi interface.
  uint8_t mac[6] = {};
#ifndef SIMULATOR
  const bool macRead = esp_read_mac(mac, ESP_MAC_WIFI_STA) == ESP_OK;
#else
  WiFi.macAddress(mac);
  const bool macRead = true;
#endif
  if (macRead) {
    char hostname[sizeof("Inkdex-") + 12];
    snprintf(hostname, sizeof(hostname), "Inkdex-%02X%02X%02X%02X%02X%02X", mac[0], mac[1], mac[2], mac[3],
             mac[4], mac[5]);
    WiFi.setHostname(hostname);
  } else {
    LOG_ERR("WIFI", "Failed to read station MAC for hostname");
  }

  assertHeapIntegrity("heap corrupt before WiFi.begin");
  wl_status_t beginStatus = WL_IDLE_STATUS;
  if (selectedRequiresPassword && !enteredPassword.empty()) {
    beginStatus = WiFi.begin(selectedSSID.c_str(), enteredPassword.c_str());
  } else {
    beginStatus = WiFi.begin(selectedSSID.c_str());
  }
  LOG_INF("WIFI", "WiFi.begin returned status=%d/%s", static_cast<int>(beginStatus), wifiStatusName(beginStatus));
}

unsigned long WifiSelectionActivity::connectionTimeoutMs() const {
  // The first automatic attempt often needs the full time to join. Later ones give up sooner, so the next saved
  // network gets its turn.
  return autoConnecting && firstAutoAttemptFailed ? AUTO_CONNECTION_TIMEOUT_MS : CONNECTION_TIMEOUT_MS;
}

void WifiSelectionActivity::checkConnectionStatus() {
  if (state != WifiSelectionState::CONNECTING && state != WifiSelectionState::AUTO_CONNECTING) {
    return;
  }

  const wl_status_t status = WiFi.status();
  const unsigned long now = millis();

  if (lastLoggedWifiStatus != static_cast<int>(status) ||
      now - lastConnectionStatusLogTime >= CONNECTION_STATUS_LOG_INTERVAL_MS) {
    LOG_INF("WIFI", "Connection poll: elapsed=%lums status=%d/%s rssi=%d", now - connectionStartTime,
            static_cast<int>(status), wifiStatusName(status), status == WL_CONNECTED ? WiFi.RSSI() : 0);
    assertHeapIntegrity("heap corrupt during WiFi connect poll");
    lastLoggedWifiStatus = static_cast<int>(status);
    lastConnectionStatusLogTime = now;
  }

  if (status == WL_CONNECTED) {
    // Successfully connected
    IPAddress ip = WiFi.localIP();
    char ipStr[16];
    snprintf(ipStr, sizeof(ipStr), "%d.%d.%d.%d", ip[0], ip[1], ip[2], ip[3]);
    connectedIP = ipStr;
    autoConnecting = false;
#ifndef SIMULATOR
    sConnectionAttemptLoggingActive = false;
#endif
    LOG_INF("WIFI", "Connected to ssid=%s ip=%s rssi=%d", selectedSSID.c_str(), connectedIP.c_str(), WiFi.RSSI());

#if defined(ENABLE_SERIAL_LOG) && LOG_LEVEL >= 2
    uint8_t connectedBssid[6] = {};
    WiFi.BSSID(connectedBssid);
    LOG_DBG("WIFI", "Connected BSSID: %02x:%02x:%02x:%02x:%02x:%02x, channel: %d, RSSI: %d dBm",
            static_cast<unsigned>(connectedBssid[0]), static_cast<unsigned>(connectedBssid[1]),
            static_cast<unsigned>(connectedBssid[2]), static_cast<unsigned>(connectedBssid[3]),
            static_cast<unsigned>(connectedBssid[4]), static_cast<unsigned>(connectedBssid[5]), WiFi.channel(),
            WiFi.RSSI());
#endif

    // Sync RTC from NTP on the first successful WiFi connection only. Users can force a re-sync from
    // Settings > System > Device > Sync Date/Time Now.
    if (halClock.isAvailable() && (!SETTINGS.clockHasBeenSynced || !SETTINGS.clockDateHasBeenSynced)) {
      if (halClock.syncFromNTP()) {
        SETTINGS.clockHasBeenSynced = 1;
        SETTINGS.clockDateHasBeenSynced = 1;
        SETTINGS.saveToFile();
      }
    }

    // Save this as the last connected network - SD card operations need lock as
    // we use SPI for both
    {
      RenderLock lock(*this);
      WIFI_STORE.setLastConnectedSsid(selectedSSID);
    }

    // If we entered a new password, ask if user wants to save it
    // Otherwise, immediately complete so parent can start web server
    if (!usedSavedPassword && !enteredPassword.empty()) {
      state = WifiSelectionState::SAVE_PROMPT;
      savePromptSelection = 0;  // Default to "Yes"
      requestUpdate();
    } else {
      // Using saved password or open network - complete immediately
      if (allowAutoConnect) {
        LOG_DBG("WIFI",
                "Connected with saved/open credentials, "
                "completing immediately");
        onComplete(true);
      } else {
        state = WifiSelectionState::CONNECTED;
        requestUpdate();
      }
    }
    return;
  }

  if (wifiStatusIsConnectionFailure(status)) {
    connectionError = tr(STR_ERROR_GENERAL_FAILURE);
    if (status == WL_NO_SSID_AVAIL) {
      connectionError = tr(STR_ERROR_NETWORK_NOT_FOUND);
    }
    LOG_INF("WIFI", "Connection failed: ssid=%s status=%d/%s elapsed=%lums", selectedSSID.c_str(),
            static_cast<int>(status), wifiStatusName(status), now - connectionStartTime);
#ifndef SIMULATOR
    if (sLastStaDisconnectReason != 0) {
      LOG_INF("WIFI", "Last disconnect reason: %u(%s)", sLastStaDisconnectReason,
              WiFi.disconnectReasonName(static_cast<wifi_err_reason_t>(sLastStaDisconnectReason)));
    }
    sConnectionAttemptLoggingActive = false;
#endif
    if (autoConnecting) {
      handleAutoConnectFailure();
      return;
    }
    state = WifiSelectionState::CONNECTION_FAILED;
    requestUpdate();
    return;
  }

  // Check for timeout
  if (millis() - connectionStartTime > connectionTimeoutMs()) {
    WiFi.disconnect();
    connectionError = tr(STR_ERROR_CONNECTION_TIMEOUT);
    LOG_INF("WIFI", "Connection timed out: ssid=%s elapsed=%lums lastStatus=%d/%s", selectedSSID.c_str(),
            millis() - connectionStartTime, static_cast<int>(status), wifiStatusName(status));
#ifndef SIMULATOR
    if (sLastStaDisconnectReason != 0) {
      LOG_INF("WIFI", "Last disconnect reason before timeout: %u(%s)", sLastStaDisconnectReason,
              WiFi.disconnectReasonName(static_cast<wifi_err_reason_t>(sLastStaDisconnectReason)));
    }
    sConnectionAttemptLoggingActive = false;
#endif
    if (autoConnecting) {
      handleAutoConnectFailure();
      return;
    }
    state = WifiSelectionState::CONNECTION_FAILED;
    requestUpdate();
    return;
  }
}

void WifiSelectionActivity::loop() {
  if (TouchHeaderBackButton::wasTapped(mappedInput, renderer)) {
    switch (state) {
      case WifiSelectionState::SCANNING:
#ifndef SIMULATOR
        sConnectionAttemptLoggingActive = false;
#endif
        WiFi.scanDelete();
        onComplete(false);
        return;
      case WifiSelectionState::CONNECTING:
      case WifiSelectionState::AUTO_CONNECTING:
#ifndef SIMULATOR
        sConnectionAttemptLoggingActive = false;
#endif
        WiFi.disconnect();
        onComplete(false);
        return;
      case WifiSelectionState::SAVE_PROMPT:
      case WifiSelectionState::CONNECTED:
        onComplete(true);
        return;
      case WifiSelectionState::FORGET_PROMPT:
        startWifiScan();
        return;
      case WifiSelectionState::CONNECTION_FAILED:
        releaseWifiForNetworkList();
        if (autoConnecting || usedSavedPassword) {
          autoConnecting = false;
          state = WifiSelectionState::FORGET_PROMPT;
          forgetPromptSelection = 0;
        } else {
          state = WifiSelectionState::NETWORK_LIST;
        }
        requestUpdate();
        return;
      case WifiSelectionState::NETWORK_LIST:
        onComplete(false);
        return;
      default:
        break;
    }
  }

  if ((state == WifiSelectionState::SCANNING || state == WifiSelectionState::CONNECTING ||
       state == WifiSelectionState::AUTO_CONNECTING) &&
      mappedInput.wasPressed(MappedInputManager::Button::Back)) {
#ifndef SIMULATOR
    sConnectionAttemptLoggingActive = false;
#endif
    if (state == WifiSelectionState::SCANNING) {
      WiFi.scanDelete();
    } else {
      WiFi.disconnect();
    }
    mappedInput.suppressNextBackRelease();
    onComplete(false);
    return;
  }

  // Check scan progress
  if (state == WifiSelectionState::SCANNING) {
    if (autoConnecting && mappedInput.wasPressed(MappedInputManager::Button::Confirm)) {
      autoConnecting = false;
      manualNetworkListRequested = true;
      requestUpdate();
    }
    processWifiScanResults();
    return;
  }

  // Check connection progress
  if (state == WifiSelectionState::CONNECTING || state == WifiSelectionState::AUTO_CONNECTING) {
    if (state == WifiSelectionState::AUTO_CONNECTING) {
      if (mappedInput.wasPressed(MappedInputManager::Button::Confirm)) {
        showNetworkListFromAutoConnect();
        return;
      }
    }
    checkConnectionStatus();
    return;
  }

  // Reached once the hidden-network SSID has been entered (and was non-empty).
  if (state == WifiSelectionState::HIDDEN_SSID_ENTRY) {
    const auto savedCred = WIFI_STORE.findCredential(selectedSSID);
    if (savedCred && !savedCred->password.empty()) {
      // We already know this hidden network - connect with the saved password
      enteredPassword = savedCred->password;
      usedSavedPassword = true;
      attemptConnection();
    } else {
      // Prompt for the password (empty password connects to open hidden APs)
      promptPasswordEntry();
    }
    return;
  }

  if (state == WifiSelectionState::PASSWORD_ENTRY) {
    // Reach here once password entry finished in subactivity
    attemptConnection();
    return;
  }

  // Handle save prompt state
  if (state == WifiSelectionState::SAVE_PROMPT) {
    if (mappedInput.hasTouch()) {
      const Rect screen =
          messageArea(renderer, mappedInput, UITheme::getInstance().getScreenSafeArea(renderer, true, false));
      const auto actions = promptActionLayout(renderer, screen, UITheme::getInstance().getMetrics());
      int tx = 0;
      int ty = 0;
      if (mappedInput.wasScreenTouchDown(tx, ty)) {
        const int touchedOption = TouchActionButtons::indexAt(actions, tx, ty);
        if (touchedOption >= 0 && savePromptSelection != touchedOption) {
          savePromptSelection = touchedOption;
          requestUpdate();
        }
        return;
      }
      if (mappedInput.wasScreenTapped(tx, ty)) {
        const int touchedOption = TouchActionButtons::indexAt(actions, tx, ty);
        if (touchedOption < 0) return;
        savePromptSelection = touchedOption;
        if (touchedOption == 0) {
          RenderLock lock(*this);
          WIFI_STORE.addCredential(selectedSSID, enteredPassword);
        }
        onComplete(true);
        return;
      }
    }

    if (mappedInput.wasPressed(MappedInputManager::Button::Up) ||
        mappedInput.wasPressed(MappedInputManager::Button::Left)) {
      savePromptSelection = 1 - savePromptSelection;  // two choices: either key wraps to the other
      requestUpdate();
    } else if (mappedInput.wasPressed(MappedInputManager::Button::Down) ||
               mappedInput.wasPressed(MappedInputManager::Button::Right)) {
      savePromptSelection = 1 - savePromptSelection;  // two choices: either key wraps to the other
      requestUpdate();
    } else if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
      if (savePromptSelection == 0) {
        // User chose "Yes" - save the password
        RenderLock lock(*this);
        WIFI_STORE.addCredential(selectedSSID, enteredPassword);
      }
      // Complete - parent will start web server
      onComplete(true);
    } else if (mappedInput.wasPressed(MappedInputManager::Button::Back)) {
      // Skip saving, complete anyway
      mappedInput.suppressNextBackRelease();
      onComplete(true);
    }
    return;
  }

  // Handle forget prompt state (connection failed with saved credentials)
  if (state == WifiSelectionState::FORGET_PROMPT) {
    if (mappedInput.hasTouch()) {
      const Rect screen =
          messageArea(renderer, mappedInput, UITheme::getInstance().getScreenSafeArea(renderer, true, false));
      const auto actions = promptActionLayout(renderer, screen, UITheme::getInstance().getMetrics());
      int tx = 0;
      int ty = 0;
      if (mappedInput.wasScreenTouchDown(tx, ty)) {
        const int touchedOption = TouchActionButtons::indexAt(actions, tx, ty);
        const int selectedOption = touchedOption == 0 ? 1 : 0;
        if (touchedOption >= 0 && forgetPromptSelection != selectedOption) {
          forgetPromptSelection = selectedOption;
          requestUpdate();
        }
        return;
      }
      if (mappedInput.wasScreenTapped(tx, ty)) {
        const int touchedOption = TouchActionButtons::indexAt(actions, tx, ty);
        if (touchedOption < 0) return;
        forgetPromptSelection = touchedOption == 0 ? 1 : 0;
        if (touchedOption == 0) {
          RenderLock lock(*this);
          WIFI_STORE.removeCredential(selectedSSID);
          const auto network = find_if(networks.begin(), networks.end(),
                                       [this](const WifiNetworkInfo& net) { return net.ssid == selectedSSID; });
          if (network != networks.end()) {
            network->hasSavedPassword = false;
          }
        }
        startWifiScan();
        return;
      }
    }

    if (mappedInput.wasPressed(MappedInputManager::Button::Up) ||
        mappedInput.wasPressed(MappedInputManager::Button::Left)) {
      forgetPromptSelection = 1 - forgetPromptSelection;  // two choices: either key wraps to the other
      requestUpdate();
    } else if (mappedInput.wasPressed(MappedInputManager::Button::Down) ||
               mappedInput.wasPressed(MappedInputManager::Button::Right)) {
      forgetPromptSelection = 1 - forgetPromptSelection;  // two choices: either key wraps to the other
      requestUpdate();
    } else if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
      if (forgetPromptSelection == 1) {
        RenderLock lock(*this);
        // User chose "Forget network" - forget the network
        WIFI_STORE.removeCredential(selectedSSID);
        // Update the network list to reflect the change
        const auto network = std::find_if(networks.begin(), networks.end(),
                                          [this](const WifiNetworkInfo& net) { return net.ssid == selectedSSID; });
        if (network != networks.end()) {
          network->hasSavedPassword = false;
        }
      }
      // Go back to network list (whether Cancel or Forget network was selected)
      startWifiScan();
    } else if (mappedInput.wasPressed(MappedInputManager::Button::Back)) {
      // Skip forgetting, go back to network list
      startWifiScan();
    }
    return;
  }

  if (state == WifiSelectionState::CONNECTED) {
    if (mappedInput.wasPressed(MappedInputManager::Button::Back)) {
      mappedInput.suppressNextBackRelease();
      onComplete(true);
      return;
    }

    if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
      onComplete(true);
    }
    return;
  }

  // Handle connection failed state
  if (state == WifiSelectionState::CONNECTION_FAILED) {
    if (mappedInput.wasPressed(MappedInputManager::Button::Back) ||
        mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
      // If we were auto-connecting or using a saved credential, offer to forget
      // the network
      if (autoConnecting || usedSavedPassword) {
        releaseWifiForNetworkList();
        autoConnecting = false;
        state = WifiSelectionState::FORGET_PROMPT;
        forgetPromptSelection = 0;  // Default to "Cancel"
      } else {
        // Go back to network list on failure for non-saved credentials
        releaseWifiForNetworkList();
        state = WifiSelectionState::NETWORK_LIST;
      }
      requestUpdate();
      return;
    }
  }

  // Handle network list state
  if (state == WifiSelectionState::NETWORK_LIST) {
    // Check for Back button to exit (cancel)
    if (mappedInput.wasPressed(MappedInputManager::Button::Back)) {
      mappedInput.suppressNextBackRelease();
      onComplete(false);
      return;
    }

    // Check for Confirm button to select network or rescan
    if (mappedInput.wasReleased(MappedInputManager::Button::Confirm)) {
      if (!networks.empty()) {
        selectNetwork(selectedNetworkIndex);
      } else {
        startWifiScan();
      }
      return;
    }

    if (mappedInput.wasPressed(MappedInputManager::Button::Right)) {
      startWifiScan();
      return;
    }

    const bool leftPressed = mappedInput.wasPressed(MappedInputManager::Button::Left);
    if (leftPressed) {
      const bool hasSavedPassword = !networks.empty() && networks[selectedNetworkIndex].hasSavedPassword;
      if (hasSavedPassword) {
        selectedSSID = networks[selectedNetworkIndex].ssid;
        state = WifiSelectionState::FORGET_PROMPT;
        forgetPromptSelection = 0;  // Default to "Cancel"
        requestUpdate();
        return;
      }
    }

    // Touch goes through the FreeInkApp: render() registered the row hit
    // rects; route the snapshot and let onRowEvent dispatch.
    if (uiReady) {
      const fui::InputSnapshot snap = touchSnapshotFrom(mappedInput);
      if (snap.touchPressed || snap.touchReleased) {
        const auto event = app.route(snap);
        if (app.invalidated()) requestUpdate();
        if (event) return;  // dispatched to onRowEvent
      }
    }

    if (!networks.empty()) {
      // Swipes scroll the viewport; the selection stays put and button
      // navigation pulls the view back to it.
      const auto swipe = mappedInput.wasSwipe();
      if (swipe == MappedInputManager::SwipeDir::Up || swipe == MappedInputManager::SwipeDir::Down) {
        const int delta = swipe == MappedInputManager::SwipeDir::Up ? visibleRows : -visibleRows;
        const int next = scrollListBy(topIndex, delta, visibleRows, static_cast<int>(networks.size()));
        if (next != topIndex) {
          topIndex = next;
          requestUpdate();
        }
        return;
      }
    }

    const auto moveSelection = [this](const int index) {
      selectedNetworkIndex = static_cast<size_t>(index);
      topIndex = followListSelection(static_cast<int>(selectedNetworkIndex), topIndex, visibleRows,
                                     static_cast<int>(networks.size()));
      requestUpdate();
    };
    buttonNavigator.onNext(
        [this, &moveSelection] { moveSelection(ButtonNavigator::nextIndex(selectedNetworkIndex, networks.size())); });
    buttonNavigator.onPrevious([this, &moveSelection] {
      moveSelection(ButtonNavigator::previousIndex(selectedNetworkIndex, networks.size()));
    });
  }
}

std::string WifiSelectionActivity::getSignalStrengthIndicator(const int32_t rssi) const {
  // Signal as a percentage: -100 dBm and below is 0, -50 dBm and above is 100.
  const int percent = std::max(0, std::min(100, 2 * (static_cast<int>(rssi) + 100)));
  return std::to_string(percent) + "%";
}

void WifiSelectionActivity::render(RenderLock&&) {
  // Don't render if we're in a keyboard-entry state - we're just transitioning
  // from the keyboard subactivity back to the main activity
  if (state == WifiSelectionState::PASSWORD_ENTRY || state == WifiSelectionState::HIDDEN_SSID_ENTRY) {
    return;
  }

  renderer.clearScreen();

  auto& theme = UITheme::getInstance();
  auto metrics = theme.getMetrics();
  Rect screen = theme.getScreenSafeArea(renderer, true, false);

  // Draw header
  // Translated labels can exceed the English byte count in UTF-8 (Arabic is
  // currently about 37 bytes), so leave room without allocating on the heap.
  char countStr[64];
  snprintf(countStr, sizeof(countStr), tr(STR_NETWORKS_FOUND), realNetworkCount);
  const Rect header = TouchHeaderBackButton::headerRect(renderer, mappedInput, screen);
  if (mappedInput.hasTouchHardware()) {
    TouchHeaderBackButton::draw(renderer, uiTarget, header, tr(STR_WIFI_NETWORKS), false, 150, countStr);
  } else {
    GUI.drawHeader(renderer, header, tr(STR_WIFI_NETWORKS), countStr);
  }
  {
    // The station MAC under the header, as a quiet caption line.
    const auto& t = inkTheme(renderer);
    const int bandTop = TouchHeaderBackButton::contentTop(renderer, mappedInput, screen.y);
    ink::textFit(renderer, t.caption, screen.x + t.margin,
                 ink::textTopForCentre(renderer, t.caption, bandTop + metrics.tabBarHeight / 2),
                 cachedMacAddress.c_str(), screen.width - 2 * t.margin);
  }

  const Rect body = messageArea(renderer, mappedInput, screen);
  switch (state) {
    case WifiSelectionState::AUTO_CONNECTING:
      renderConnecting(&body, &metrics);
      break;
    case WifiSelectionState::SCANNING:
      renderConnecting(&body, &metrics);  // Reuse connecting screen with different message
      break;
    case WifiSelectionState::NETWORK_LIST:
      renderNetworkList(&screen, &metrics);
      break;
    case WifiSelectionState::HIDDEN_SSID_ENTRY:
      // Transitioning to/from the SSID keyboard subactivity - nothing to draw
      break;
    case WifiSelectionState::CONNECTING:
      renderConnecting(&body, &metrics);
      break;
    case WifiSelectionState::CONNECTED:
      renderConnected(&body, &metrics);
      break;
    case WifiSelectionState::SAVE_PROMPT:
      renderSavePrompt(&body, &metrics);
      break;
    case WifiSelectionState::CONNECTION_FAILED:
      renderConnectionFailed(&body, &metrics);
      break;
    case WifiSelectionState::FORGET_PROMPT:
      renderForgetPrompt(&body, &metrics);
      break;
    case WifiSelectionState::PASSWORD_ENTRY:
      break;  // Handled by early return above
  }

  // Entry gets one clean refresh; scan/list/connect changes use differential refresh.
  renderer.displayBuffer(screenTransitionRefresh.modeFor(0));
}

void WifiSelectionActivity::listScreen(UiApp::ScreenType& screen, void* user) {
  static_cast<WifiSelectionActivity*>(user)->buildListScreen(screen);
}

void WifiSelectionActivity::buildListScreen(UiApp::ScreenType& screen) {
  const auto& metrics = UITheme::getInstance().getMetrics();
  const Rect safe = UITheme::getInstance().getScreenSafeArea(renderer, true, false);
  // Content below the header + MAC sub-band, above the legend line.
  setUiContentMargin(screen, renderer,
                     fui::Insets{static_cast<int16_t>(TouchHeaderBackButton::contentTop(renderer, mappedInput, safe.y) +
                                                      metrics.tabBarHeight + metrics.verticalSpacing),
                                 static_cast<int16_t>(renderer.getScreenWidth() - (safe.x + safe.width)),
                                 static_cast<int16_t>(renderer.getScreenHeight() - (safe.y + safe.height) +
                                                      metrics.verticalSpacing * 2),
                                 static_cast<int16_t>(safe.x)});

  if (networks.empty()) {
    screen.centeredText(tr(STR_NO_NETWORKS), screen.theme().bodyText);
    return;
  }

  // networkStatuses/networkRowItems are built after scan data changes and WiFi
  // teardown, then reused for every repaint. The cached strings outlive the
  // ListItems that borrow their c_str() pointers.
  fui::ListProps props;
  props.items = networkRowItems.data();
  props.count = static_cast<uint16_t>(networkRowItems.size());
  props.selectedIndex = static_cast<int16_t>(selectedNetworkIndex);
  props.action = ACTION_ROW;
  props.inputMask = fui::InputTouch | fui::InputLongPress;
  // Names, rules and signal values end where the header and the MAC line do, as in a Settings list; the black cursor
  // row reaches past them (PLAN 134).
  const auto& t = inkTheme(renderer);
  props.sidePadding = static_cast<int16_t>(t.pad);
  props.rowInset = static_cast<int16_t>(t.margin - t.pad);
  const auto rows = configureUiList(props, screen.theme(), screen.body());
  visibleRows = rows > 0 ? rows : 1;
  topIndex = scrollListBy(topIndex, 0, visibleRows, static_cast<int>(networks.size()));  // clamp to range
  props.topIndex = static_cast<uint16_t>(topIndex);
  screen.list(props);
}

void WifiSelectionActivity::renderNetworkList(const Rect* screen, const ThemeMetrics* metrics) {
  uiReady = false;
  renderUiApp(app, uiTarget);
  uiReady = true;
  if (networks.empty()) {
    // Below the centered "no networks" line the app drew.
    const auto height = renderer.getLineHeight(UI_10_FONT_ID);
    const auto top = screen->y + (screen->height - height) / 2;
    UITheme::drawCenteredText(renderer, *screen, SMALL_FONT_ID, top + height + 10, tr(STR_PRESS_OK_SCAN));
  }


  const bool hasSavedPassword = !networks.empty() && networks[selectedNetworkIndex].hasSavedPassword;
  const char* forgetLabel = hasSavedPassword ? tr(STR_FORGET_BUTTON) : "";

  const auto labels =
      mappedInput.mapLabels(mappedInput.withBackArrow(tr(STR_BACK)), tr(STR_CONNECT), forgetLabel, tr(STR_RETRY));
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4, useReaderButtonHints);
}

void WifiSelectionActivity::renderConnecting(const Rect* screen, const ThemeMetrics* metrics) const {
  const auto height = renderer.getLineHeight(UI_10_FONT_ID);
  const auto top = screen->y + (screen->height - height) / 2;
  const Rect textArea{screen->x + metrics->contentSidePadding, screen->y,
                      screen->width - metrics->contentSidePadding * 2, screen->height};

  if (state == WifiSelectionState::SCANNING) {
    UITheme::drawCenteredText(renderer, *screen, UI_10_FONT_ID, top,
                              autoConnecting ? tr(STR_FINDING_SAVED_WIFI) : tr(STR_SCANNING));
    if (autoConnecting) {
      const auto labels = mappedInput.mapLabels(tr(STR_CANCEL), tr(STR_SHOW_NETWORKS), "", "");
      GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4, useReaderButtonHints);
    }
  } else {
    // xteink-pokemon: the title and the network lines centred as one block (was a fixed 40 px above the middle).
    const char* title = autoConnecting ? tr(STR_CONNECTING_SAVED_WIFI) : tr(STR_CONNECTING);
    const std::string ssidInfo = std::string(tr(STR_TO_PREFIX)) + selectedSSID;
    const int gap = height / 2;
    const int block =
        static_cast<int>(renderer.wrappedText(UI_12_FONT_ID, title, textArea.width, 2, EpdFontFamily::BOLD).size()) *
            renderer.getLineHeight(UI_12_FONT_ID) +
        gap + static_cast<int>(renderer.wrappedText(UI_10_FONT_ID, ssidInfo.c_str(), textArea.width, 3).size()) * height;
    const int blockTop = screen->y + std::max(0, (screen->height - block) / 2);
    const int messageHeight = UITheme::drawCenteredWrappedText(renderer, textArea, UI_12_FONT_ID, blockTop, title, 2,
                                                               true, EpdFontFamily::BOLD, 4);
    UITheme::drawCenteredWrappedText(renderer, textArea, UI_10_FONT_ID, blockTop + messageHeight + gap,
                                     ssidInfo.c_str(), 3, true, EpdFontFamily::REGULAR, 4);
    if (autoConnecting) {
      const auto labels = mappedInput.mapLabels(tr(STR_CANCEL), tr(STR_SHOW_NETWORKS), "", "");
      GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4, useReaderButtonHints);
    }
  }

  if (!autoConnecting) {
    const auto labels = mappedInput.mapLabels(mappedInput.withBackArrow(tr(STR_BACK)), "", "", "");
    GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4, useReaderButtonHints);
  }
}

void WifiSelectionActivity::renderConnected(const Rect* screen, const ThemeMetrics* metrics) const {
  // xteink-pokemon: stepped by the font heights (fixed 40/30 px steps overlapped with the Plus's fonts).
  const auto height = renderer.getLineHeight(UI_10_FONT_ID);
  const int titleHeight = renderer.getLineHeight(UI_12_FONT_ID);
  const int gap = height / 2;
  int y = screen->y + std::max(0, (screen->height - titleHeight - gap - height * 2) / 2);

  UITheme::drawCenteredText(renderer, *screen, UI_12_FONT_ID, y, tr(STR_CONNECTED), true, EpdFontFamily::BOLD);
  y += titleHeight + gap;

  const std::string ssidInfo =
      renderer.truncatedText(UI_10_FONT_ID, (std::string(tr(STR_NETWORK_PREFIX)) + selectedSSID).c_str(),
                             screen->width - metrics->contentSidePadding * 2);
  UITheme::drawCenteredText(renderer, *screen, UI_10_FONT_ID, y, ssidInfo.c_str());
  y += height;

  const std::string ipInfo = std::string(tr(STR_IP_ADDRESS_PREFIX)) + connectedIP;
  UITheme::drawCenteredText(renderer, *screen, UI_10_FONT_ID, y, ipInfo.c_str());

  // Use centralized button hints
  const auto labels = mappedInput.mapLabels("", tr(STR_DONE), "", "");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4, useReaderButtonHints);
}

void WifiSelectionActivity::renderSavePrompt(const Rect* screen, const ThemeMetrics* metrics) const {
  const int textBottom = drawPromptText(renderer, *screen, *metrics, tr(STR_CONNECTED),
                                        std::string(tr(STR_NETWORK_PREFIX)) + selectedSSID, tr(STR_SAVE_PASSWORD));

  if (mappedInput.hasTouch()) {
    const auto actions = promptActionLayout(renderer, *screen, *metrics);
    const char* labels[] = {tr(STR_YES), tr(STR_NO)};
    TouchActionButtons::draw(renderer, actions, labels, 0, savePromptSelection, UI_10_FONT_ID);
  } else {
    // Button-only readers still need visible choices for Left/Right selection.
    const int buttonY = textBottom + promptGap(renderer);
    constexpr int buttonWidth = 60;
    constexpr int buttonSpacing = 30;
    constexpr int totalWidth = buttonWidth * 2 + buttonSpacing;
    const int startX = screen->x + (screen->width - totalWidth) / 2;

    if (savePromptSelection == 0) {
      const std::string text = "[" + std::string(tr(STR_YES)) + "]";
      renderer.drawText(UI_10_FONT_ID, startX, buttonY, text.c_str());
    } else {
      renderer.drawText(UI_10_FONT_ID, startX + 4, buttonY, tr(STR_YES));
    }

    if (savePromptSelection == 1) {
      const std::string text = "[" + std::string(tr(STR_NO)) + "]";
      renderer.drawText(UI_10_FONT_ID, startX + buttonWidth + buttonSpacing, buttonY, text.c_str());
    } else {
      renderer.drawText(UI_10_FONT_ID, startX + buttonWidth + buttonSpacing + 4, buttonY, tr(STR_NO));
    }
  }

  // Use centralized button hints
  const auto labels = mappedInput.mapLabels(tr(STR_CANCEL), tr(STR_SELECT), tr(STR_DIR_LEFT), tr(STR_DIR_RIGHT));
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4, useReaderButtonHints);
}

void WifiSelectionActivity::renderConnectionFailed(const Rect* screen, const ThemeMetrics* metrics) const {
  const auto height = renderer.getLineHeight(UI_10_FONT_ID);
  const int messageWidth = screen->width - metrics->contentSidePadding * 2;
  const auto errorLines = renderer.wrappedText(UI_10_FONT_ID, connectionError.c_str(), messageWidth, 3);
  const auto top = screen->y + (screen->height - height * (1 + errorLines.size())) / 2;
  const Rect textArea{screen->x + metrics->contentSidePadding, screen->y,
                      screen->width - metrics->contentSidePadding * 2, screen->height};

  const int messageHeight = UITheme::drawCenteredWrappedText(
      renderer, textArea, UI_12_FONT_ID, top - 20, tr(STR_CONNECTION_FAILED), 2, true, EpdFontFamily::BOLD, 4);
  UITheme::drawCenteredWrappedText(renderer, textArea, UI_10_FONT_ID, top - 20 + messageHeight + 12,
                                   connectionError.c_str(), 3, true, EpdFontFamily::REGULAR, 4);

  // Use centralized button hints
  const auto labels = mappedInput.mapLabels(mappedInput.withBackArrow(tr(STR_BACK)), tr(STR_DONE), "", "");
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4, useReaderButtonHints);
}

void WifiSelectionActivity::renderForgetPrompt(const Rect* screen, const ThemeMetrics* metrics) const {
  drawPromptText(renderer, *screen, *metrics, tr(STR_FORGET_NETWORK),
                 std::string(tr(STR_NETWORK_PREFIX)) + selectedSSID, tr(STR_FORGET_AND_REMOVE));

  const auto actions = promptActionLayout(renderer, *screen, *metrics);
  const char* actionLabels[] = {tr(STR_FORGET_BUTTON), tr(STR_CANCEL)};
  const int selectedVisualIndex = 1 - forgetPromptSelection;
  TouchActionButtons::draw(renderer, actions, actionLabels, 0, selectedVisualIndex, UI_10_FONT_ID);

  // Use centralized button hints
  const auto labels = mappedInput.mapLabels(mappedInput.withBackArrow(tr(STR_BACK)), tr(STR_SELECT), tr(STR_DIR_LEFT),
                                            tr(STR_DIR_RIGHT));
  GUI.drawButtonHints(renderer, labels.btn1, labels.btn2, labels.btn3, labels.btn4, useReaderButtonHints);
}

void WifiSelectionActivity::onComplete(const bool connected) {
  tearDownWifiOnExit = !connected;
  ActivityResult result;
  result.isCancelled = !connected;
  if (connected) {
    trustedtime::startSync();
    trustedtime::note();
    result.data = WifiResult{true, selectedSSID, connectedIP};
  }
  setResult(std::move(result));
  finish();
}
