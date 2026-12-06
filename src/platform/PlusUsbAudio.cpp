// xteink-pokemon: USB-C earbuds on the Metalio E-INK4 Plus. See PlusUsbAudio.h.
#include "PlusUsbAudio.h"

#if FREEINK_DEVICE_METALIO_PLUS && !defined(SIMULATOR) && CROSSINK_USB_AUDIO

#include <BoardMetalioPlus.h>
#include <HalStorage.h>
#include <Logging.h>
#include <UacDescriptors.h>
#include <UacResampler.h>
#include <PlusUsbRoute.h>
#include <driver/usb_serial_jtag.h>
#include <esp_heap_caps.h>
#include <esp_intr_alloc.h>
#include <esp_log.h>
#include <esp_rom_sys.h>
#include <esp_system.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/semphr.h>
#include <freertos/task.h>
#include <soc/reg_base.h>
#include <soc/soc.h>
#include <usb/usb_host.h>

#include <cstdarg>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <new>
#include <string>

#include "PlusAudio.h"
#include "PlusHeadset.h"

// enum.c built with a 1 KB control buffer (third_party/esp_usb_enum): the prebuilt one stops at 256-byte
// configuration descriptors, which a headset with a microphone and buttons exceeds. Referencing it makes the linker
// take that object instead of the prebuilt library's.
extern "C" int xpg_usb_enum_ctrl_max;

namespace plus_usb_audio {
namespace {

namespace plus = freeink::metalio_plus;

constexpr uint32_t kWaitDeviceMs = 10000;   // after the host is up: plug-in to enumerated
constexpr uint32_t kProbeWaitMs = 2500;     // probe(): earbuds already in the port enumerate in ~1.2 s
constexpr uint32_t kControlTimeoutMs = 1000;
constexpr uint32_t kPowerPollMs = 1000;
constexpr int kTransfers = 8;                // 32 ms queued at the controller: a late callback does not starve the DAC
constexpr uint32_t kTransferUs = 4000;       // audio per transfer
constexpr uint32_t kRingMs = 400;            // PSRAM ring, device-rate stereo frames
constexpr uint32_t kPrimeMs = 40;            // after an underrun, wait for this much before sending audio again
constexpr uint32_t kTargetMs = 100;          // the drift servo keeps the ring about this full
constexpr uint32_t kHighWaterMs = 220;       // above this the excess goes at once, back to kTargetMs (one click, not a
                                             // long stretch of frames dropped a packet at a time)
// The panel's feeders (epd_prep, both cores) run at configMAX_PRIORITIES - 1 for a whole refresh: below them the USB
// tasks went without CPU while the owner browsed menus, the DAC ran dry and the ring overfilled (2026-12-06). At
// their level the scheduler time-slices: a transfer callback is a few tens of microseconds every 4 ms.
constexpr int kTaskPriority = configMAX_PRIORITIES - 1;

enum class Cmd : uint8_t { Start, Probe, Stop, NewDevice, DeviceGone };
struct Msg {
  Cmd cmd;
  uint8_t address;
};

// ---- what survives a reset in the middle of a session (RTC memory; lost only when the power is cut) ----
// The session's stage and its last health figures, so a reset during a session (brownout, watchdog...) that leaves no
// panic report still says what was going on: written to /crash_report.txt at the next boot with the last log lines.
constexpr uint32_t kRtcMagic = 0x55534241;  // "USBA"
struct RtcTrail {
  uint32_t magic;
  uint8_t stage;  // State
  uint32_t sinceStartMs;
  uint32_t internalFree, internalMin, internalBlock;
  int32_t batteryMa;
  uint32_t underruns, drops, skipped;
};
RTC_NOINIT_ATTR RtcTrail s_trail;
std::string* s_resetReport = nullptr;  // from captureResetEvidence() until begin() writes it

// ---- state shared with the UI ----
std::atomic<State> s_state{State::Off};
std::atomic<Error> s_error{Error::None};
std::atomic<uint32_t> s_generation{1};
std::mutex s_infoLock;
Info s_info;
std::atomic<bool> s_routing{false};
std::atomic<bool> s_blocked{false};  // USB Drive took the port until the restart

// ---- control task ----
QueueHandle_t s_queue = nullptr;
TaskHandle_t s_ctlTask = nullptr;

// ---- session (owned by the control task) ----
plus::ChargerOtgSaved s_saved;
bool s_boost = false, s_routed = false, s_hostInstalled = false;
TaskHandle_t s_libTask = nullptr, s_clientTask = nullptr;
std::atomic<bool> s_libStop{false}, s_clientStop{false};
SemaphoreHandle_t s_libDone = nullptr, s_clientDone = nullptr, s_ctrlDone = nullptr;
usb_host_client_handle_t s_client = nullptr;
usb_device_handle_t s_dev = nullptr;
bool s_claimed = false;
uac::Selection s_sel;
usb_transfer_t* s_ctrl = nullptr;
usb_transfer_t* s_xfers[kTransfers] = {};
std::atomic<int> s_inflight{0};
std::atomic<bool> s_streaming{false};
uint32_t s_rate = 0;
int s_frameBytes = 0, s_packets = 0;
uac::PacketClock s_clock;
int64_t s_lastPowerPoll = 0;
uint32_t s_healthTick = 0;

// ---- PCM path: producer = PlusAudio's I/O task, consumer = the client task (transfer callbacks) ----
int16_t* s_ring = nullptr;  // stereo frames
size_t s_ringFrames = 0;
std::atomic<size_t> s_head{0}, s_tail{0};
std::atomic<bool> s_primed{false};
uac::Resampler s_resampler;
uac::DriftServo s_servo;      // producer side: trims s_resampler to the DAC's clock
uint32_t s_servoUnderruns = 0;  // underruns the servo has seen (a new one: hold)
int16_t* s_scratch = nullptr;  // resampler output (mono)
size_t s_scratchCap = 0;
int16_t* s_packScratch = nullptr;  // stereo frames for one packet
std::atomic<uint32_t> s_underruns{0}, s_drops{0}, s_skipped{0}, s_cuts{0};
// Longest wait between two transfer callbacks and between two producer blocks since the last health line (us).
std::atomic<int64_t> s_lastCb{0}, s_lastPush{0};
std::atomic<uint32_t> s_maxCbGapUs{0}, s_maxPushGapUs{0};
void noteGap(std::atomic<int64_t>& last, std::atomic<uint32_t>& maxGap) {
  const int64_t now = esp_timer_get_time();
  const int64_t prev = last.exchange(now, std::memory_order_relaxed);
  if (prev == 0) return;
  const uint32_t gap = static_cast<uint32_t>(std::min<int64_t>(now - prev, UINT32_MAX));
  uint32_t old = maxGap.load(std::memory_order_relaxed);
  while (gap > old && !maxGap.compare_exchange_weak(old, gap, std::memory_order_relaxed)) {
  }
}
std::atomic<int> s_pushers{0};  // PlusAudio's I/O task inside pushMono: the buffers stay until it leaves

void bump() { s_generation.fetch_add(1, std::memory_order_relaxed); }

// ---- session log: the serial console is gone while the port is on the earbuds, so what the USB host library says
// (its ESP_LOG lines), our own lines and the controller's port registers go to a PSRAM buffer, written to
// /.crosspoint/usb-audio-log.txt when the session ends (appended, cut at 64 KB). ----
constexpr size_t kSessionLogBytes = 24 * 1024;
constexpr const char* kSessionLogPath = "/.crosspoint/usb-audio-log.txt";
char* s_slog = nullptr;
size_t s_slogLen = 0;
std::mutex s_slogLock;
vprintf_like_t s_prevVprintf = nullptr;

void slogAppend(const char* text, size_t n) {
  if (xPortInIsrContext()) return;  // a mutex is no place for an interrupt handler
  std::unique_lock<std::mutex> lock(s_slogLock, std::try_to_lock);
  if (!lock.owns_lock() || !s_slog) return;
  n = std::min(n, kSessionLogBytes - 1 - s_slogLen);
  memcpy(s_slog + s_slogLen, text, n);
  s_slogLen += n;
}

void slogf(const char* fmt, ...);
}  // namespace
void slogLine(const char* text) { slogf("%s", text); }
namespace {

void slogf(const char* fmt, ...) {
  char line[256];
  int n = snprintf(line, sizeof(line), "[%lu] ", static_cast<unsigned long>(esp_timer_get_time() / 1000));
  va_list ap;
  va_start(ap, fmt);
  const int m = vsnprintf(line + n, sizeof(line) - n - 1, fmt, ap);
  va_end(ap);
  n = std::min<int>(n + std::max(m, 0), sizeof(line) - 2);
  line[n++] = '\n';
  slogAppend(line, n);
}

int slogVprintf(const char* fmt, va_list ap) {
  char line[256];
  va_list copy;
  va_copy(copy, ap);
  const int m = vsnprintf(line, sizeof(line), fmt, copy);
  va_end(copy);
  if (m > 0) slogAppend(line, std::min<size_t>(m, sizeof(line) - 1));
  return s_prevVprintf ? s_prevVprintf(fmt, ap) : m;
}

}  // namespace
}  // namespace plus_usb_audio

// enum.c's log lines (third_party/esp_usb_enum): to the session log.
extern "C" void xpg_usb_enum_log(const char* fmt, ...) {
  char line[200];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(line, sizeof(line), fmt, ap);
  va_end(ap);
  plus_usb_audio::slogLine(line);
}

namespace plus_usb_audio {
namespace {

void slogBegin() {
  if (!s_slog) s_slog = static_cast<char*>(heap_caps_malloc(kSessionLogBytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  s_slogLen = 0;
  if (!s_prevVprintf) s_prevVprintf = esp_log_set_vprintf(slogVprintf);
  for (const char* tag : {"USBH", "HUB", "ENUM", "HCD DWC", "USB HOST", "USB PHY", "usb_phy", "EXT_HUB"}) {
    esp_log_level_set(tag, ESP_LOG_DEBUG);
  }
}

// The DWC OTG controller's view of the port: GOTGCTL (session/ID bits), GUSBCFG (forced mode), GINTSTS, HPRT
// (bit 0 connected, 1 connect detected, 2 enabled, 12 powered, 17-18 speed).
void slogRegisters(const char* when) {
  slogf("regs %s: GOTGCTL %08lx GUSBCFG %08lx GINTSTS %08lx HPRT %08lx", when,
        static_cast<unsigned long>(REG_READ(DR_REG_USB_OTGHS_BASE + 0x000)),
        static_cast<unsigned long>(REG_READ(DR_REG_USB_OTGHS_BASE + 0x00C)),
        static_cast<unsigned long>(REG_READ(DR_REG_USB_OTGHS_BASE + 0x014)),
        static_cast<unsigned long>(REG_READ(DR_REG_USB_OTGHS_BASE + 0x440)));
}

void slogEnd() {
  if (s_prevVprintf) {
    esp_log_set_vprintf(s_prevVprintf);
    s_prevVprintf = nullptr;
  }
  if (!s_slog || s_slogLen == 0) return;
  std::lock_guard<std::mutex> lock(s_slogLock);
  HalFile probe = Storage.open(kSessionLogPath, O_RDONLY);
  const bool tooBig = probe && probe.fileSize() > 64 * 1024;
  if (probe) probe.close();
  auto file = Storage.open(kSessionLogPath, O_WRONLY | O_CREAT | (tooBig ? O_TRUNC : O_APPEND));
  if (file) {
    static const char kHead[] = "\n==== USB-C earbuds session ====\n";
    file.write(reinterpret_cast<const uint8_t*>(kHead), sizeof(kHead) - 1);
    file.write(reinterpret_cast<const uint8_t*>(s_slog), s_slogLen);
    file.close();
  }
  s_slogLen = 0;
}

int64_t s_sessionStartUs = 0;

void trail(State st, int32_t batteryMa = 0) {
  s_trail.magic = kRtcMagic;
  s_trail.stage = static_cast<uint8_t>(st);
  s_trail.sinceStartMs = static_cast<uint32_t>((esp_timer_get_time() - s_sessionStartUs) / 1000);
  s_trail.internalFree = heap_caps_get_free_size(MALLOC_CAP_INTERNAL);
  s_trail.internalMin = heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL);
  s_trail.internalBlock = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL);
  if (batteryMa) s_trail.batteryMa = batteryMa;
  s_trail.underruns = s_underruns.load();
  s_trail.drops = s_drops.load();
  s_trail.skipped = s_skipped.load();
}

void setState(State st, Error e = Error::None) {
  if (st == State::Off || st == State::Failed) {
    s_trail.magic = 0;  // the session ended cleanly
  } else {
    trail(st);
  }
  s_state.store(st);
  if (st == State::Failed || st == State::Off) s_error.store(e);
  bump();
}

size_t ringUsed() { return s_head.load(std::memory_order_acquire) - s_tail.load(std::memory_order_acquire); }
size_t msFrames(uint32_t ms) { return static_cast<size_t>(s_rate) * ms / 1000; }

// ---- USB host tasks ----

void libTask(void*) {
  bool freeing = false;
  while (true) {
    uint32_t flags = 0;
    usb_host_lib_handle_events(pdMS_TO_TICKS(50), &flags);
    if (!s_libStop.load()) continue;
    if (flags & USB_HOST_LIB_EVENT_FLAGS_ALL_FREE) break;
    if (!freeing) {
      freeing = true;  // the client is gone by now; ESP_OK = no device left to free
      if (usb_host_device_free_all() == ESP_OK) break;
    }
  }
  xSemaphoreGive(s_libDone);
  vTaskSuspend(nullptr);
}

// The framework is built with CONFIG_USB_HOST_ENABLE_ENUM_FILTER_CALLBACK, and with no filter set, enum.c cancels
// every device at SELECT_CONFIG ("Canceled enumeration of the device ..., configuration value=1": the owner's dongle,
// session log 2026-12-06). Every device is taken, in its first configuration.
bool enumFilter(const usb_device_desc_t* desc, uint8_t* bConfigurationValue) {
  slogf("enumerating %04x:%04x, %u configuration(s)", desc->idVendor, desc->idProduct, desc->bNumConfigurations);
  *bConfigurationValue = 1;
  return true;
}

void clientEvent(const usb_host_client_event_msg_t* ev, void*) {
  slogf("client event %d", static_cast<int>(ev->event));
  Msg m{};
  if (ev->event == USB_HOST_CLIENT_EVENT_NEW_DEV) {
    m.cmd = Cmd::NewDevice;
    m.address = ev->new_dev.address;
  } else if (ev->event == USB_HOST_CLIENT_EVENT_DEV_GONE) {
    m.cmd = Cmd::DeviceGone;
  } else {
    return;
  }
  xQueueSend(s_queue, &m, 0);
}

void clientTask(void*) {
  while (!s_clientStop.load()) usb_host_client_handle_events(s_client, pdMS_TO_TICKS(20));
  xSemaphoreGive(s_clientDone);
  vTaskSuspend(nullptr);
}

// ---- control requests (synchronous; the callback runs in the client task) ----

void ctrlDone(usb_transfer_t*) { xSemaphoreGive(s_ctrlDone); }

// One control request; `data` is wLength bytes in (dirIn) or out. True on a completed transfer.
bool control(uint8_t bmRequestType, uint8_t bRequest, uint16_t wValue, uint16_t wIndex, uint8_t* data, uint16_t wLength) {
  if (!s_ctrl || !s_dev) return false;
  auto* setup = reinterpret_cast<usb_setup_packet_t*>(s_ctrl->data_buffer);
  setup->bmRequestType = bmRequestType;
  setup->bRequest = bRequest;
  setup->wValue = wValue;
  setup->wIndex = wIndex;
  setup->wLength = wLength;
  const bool in = bmRequestType & USB_BM_REQUEST_TYPE_DIR_IN;
  if (!in && wLength) memcpy(s_ctrl->data_buffer + sizeof(usb_setup_packet_t), data, wLength);
  s_ctrl->num_bytes = sizeof(usb_setup_packet_t) + wLength;
  s_ctrl->device_handle = s_dev;
  s_ctrl->bEndpointAddress = 0;
  s_ctrl->callback = ctrlDone;
  s_ctrl->timeout_ms = kControlTimeoutMs;
  xSemaphoreTake(s_ctrlDone, 0);
  if (usb_host_transfer_submit_control(s_client, s_ctrl) != ESP_OK) return false;
  if (xSemaphoreTake(s_ctrlDone, pdMS_TO_TICKS(kControlTimeoutMs + 200)) != pdTRUE) return false;
  if (s_ctrl->status != USB_TRANSFER_STATUS_COMPLETED) return false;
  if (in && wLength) {
    const int got = s_ctrl->actual_num_bytes - static_cast<int>(sizeof(usb_setup_packet_t));
    if (got <= 0) return false;
    memcpy(data, s_ctrl->data_buffer + sizeof(usb_setup_packet_t), std::min<int>(got, wLength));
  }
  return true;
}

bool setInterface(uint8_t iface, uint8_t alt) {
  return control(USB_BM_REQUEST_TYPE_DIR_OUT | USB_BM_REQUEST_TYPE_TYPE_STANDARD | USB_BM_REQUEST_TYPE_RECIP_INTERFACE,
                 USB_B_REQUEST_SET_INTERFACE, alt, iface, nullptr, 0);
}

// UAC1: SET_CUR sampling frequency on the endpoint (3 bytes).
bool setRateUac1(uint8_t ep, uint32_t rate) {
  uint8_t b[3] = {static_cast<uint8_t>(rate), static_cast<uint8_t>(rate >> 8), static_cast<uint8_t>(rate >> 16)};
  return control(USB_BM_REQUEST_TYPE_DIR_OUT | USB_BM_REQUEST_TYPE_TYPE_CLASS | USB_BM_REQUEST_TYPE_RECIP_ENDPOINT, 0x01,
                 0x0100, ep, b, 3);
}

// UAC2: CUR of the clock source's sampling frequency control (4 bytes), read back.
bool setRateUac2(uint8_t clock, uint8_t acIface, uint32_t rate, uint32_t& actual) {
  uint8_t b[4] = {static_cast<uint8_t>(rate), static_cast<uint8_t>(rate >> 8), static_cast<uint8_t>(rate >> 16),
                  static_cast<uint8_t>(rate >> 24)};
  const uint16_t index = static_cast<uint16_t>(clock << 8 | acIface);
  const bool set = control(USB_BM_REQUEST_TYPE_DIR_OUT | USB_BM_REQUEST_TYPE_TYPE_CLASS | USB_BM_REQUEST_TYPE_RECIP_INTERFACE,
                           0x01, 0x0100, index, b, 4);
  uint8_t r[4] = {};
  if (control(USB_BM_REQUEST_TYPE_DIR_IN | USB_BM_REQUEST_TYPE_TYPE_CLASS | USB_BM_REQUEST_TYPE_RECIP_INTERFACE, 0x01,
              0x0100, index, r, 4)) {
    actual = uac::readLe(r, 4);
  } else {
    actual = set ? rate : 0;
  }
  return set || actual == rate;
}

// ---- isochronous OUT ----

void fillTransfer(usb_transfer_t* t) {
  const size_t used = ringUsed();
  if (!s_primed.load(std::memory_order_relaxed) && used >= msFrames(kPrimeMs)) s_primed.store(true);
  int total = 0;
  for (int p = 0; p < s_packets; ++p) {
    const uint32_t frames = s_clock.next();
    size_t have = s_primed.load(std::memory_order_relaxed) ? ringUsed() : 0;
    // Drift is the servo's (pushMono); what is left: too full after a stall (the producer kept going while these
    // callbacks were late): cut back to the target at once; empty: silence and wait for the next prime.
    if (have > msFrames(kHighWaterMs)) {
      const size_t cut = have - msFrames(kTargetMs);
      s_tail.fetch_add(cut, std::memory_order_acq_rel);
      s_drops.fetch_add(static_cast<uint32_t>(cut), std::memory_order_relaxed);
      s_cuts.fetch_add(1, std::memory_order_relaxed);
      have -= cut;
    }
    const size_t take = std::min<size_t>(frames, have);
    const size_t tail = s_tail.load(std::memory_order_relaxed);
    for (size_t f = 0; f < take; ++f) {
      const size_t at = (tail + f) % s_ringFrames;
      s_packScratch[2 * f] = s_ring[2 * at];
      s_packScratch[2 * f + 1] = s_ring[2 * at + 1];
    }
    if (take) s_tail.store(tail + take, std::memory_order_release);
    if (take < frames) {
      memset(s_packScratch + 2 * take, 0, (frames - take) * 2 * sizeof(int16_t));
      if (s_primed.load(std::memory_order_relaxed)) {
        s_primed.store(false);
        s_underruns.fetch_add(1, std::memory_order_relaxed);
      }
    }
    const size_t bytes = uac::packFrames(s_packScratch, frames, s_sel.format.channels, s_sel.format.subslotBytes,
                                         t->data_buffer + total);
    t->isoc_packet_desc[p].num_bytes = static_cast<int>(bytes);
    total += static_cast<int>(bytes);
  }
  t->num_bytes = total;
}

void isoDone(usb_transfer_t* t) {
  noteGap(s_lastCb, s_maxCbGapUs);
  for (int p = 0; p < t->num_isoc_packets; ++p) {
    if (t->isoc_packet_desc[p].status == USB_TRANSFER_STATUS_SKIPPED) s_skipped.fetch_add(1, std::memory_order_relaxed);
  }
  if (s_streaming.load() && t->status != USB_TRANSFER_STATUS_NO_DEVICE && t->status != USB_TRANSFER_STATUS_CANCELED) {
    fillTransfer(t);
    if (usb_host_transfer_submit(t) == ESP_OK) return;
  }
  s_inflight.fetch_sub(1);
}

void stopStreaming() {
  s_routing.store(false);
  if (!s_streaming.exchange(false) && s_inflight.load() == 0) return;
  if (s_dev && s_sel.found) {
    usb_host_endpoint_halt(s_dev, s_sel.format.endpoint);
    usb_host_endpoint_flush(s_dev, s_sel.format.endpoint);
  }
  for (int i = 0; i < 50 && s_inflight.load() > 0; ++i) vTaskDelay(pdMS_TO_TICKS(10));
  if (s_dev && s_sel.found) usb_host_endpoint_clear(s_dev, s_sel.format.endpoint);
  if (s_inflight.load() > 0) LOG_ERR("USBA", "%d transfers still in flight", s_inflight.load());
}

void freeBuffers() {
  for (int i = 0; i < 100 && s_pushers.load() > 0; ++i) vTaskDelay(1);  // s_routing is already false
  for (auto*& t : s_xfers) {
    if (t && s_inflight.load() == 0) usb_host_transfer_free(t);
    t = nullptr;
  }
  heap_caps_free(s_ring);
  heap_caps_free(s_scratch);
  heap_caps_free(s_packScratch);
  s_ring = s_scratch = s_packScratch = nullptr;
  s_ringFrames = s_scratchCap = 0;
}

bool startStreaming(bool highSpeed) {
  const uac::StreamFormat& f = s_sel.format;
  s_frameBytes = f.channels * f.subslotBytes;
  const uint32_t interval = uac::intervalUs(f.bInterval, highSpeed);
  const int descsPerPacket = highSpeed ? (1 << std::min<int>(std::max<int>(f.bInterval, 1) - 1, 15)) : std::max<int>(f.bInterval, 1);
  s_packets = std::clamp<int>(static_cast<int>(kTransferUs / interval), 1, std::max(1, 56 / descsPerPacket));
  s_clock.configure(s_rate, 1000000u / interval);
  const size_t maxFrames = s_clock.maxFrames() + 1;
  const size_t packetBytes = std::min<size_t>(maxFrames * s_frameBytes, f.maxPacket);
  if (maxFrames * s_frameBytes > f.maxPacket) {
    LOG_ERR("USBA", "packet %u B over wMaxPacketSize %u", static_cast<unsigned>(maxFrames * s_frameBytes), f.maxPacket);
    return false;
  }
  s_ringFrames = msFrames(kRingMs);
  s_ring = static_cast<int16_t*>(heap_caps_malloc(s_ringFrames * 2 * sizeof(int16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  s_packScratch = static_cast<int16_t*>(heap_caps_malloc(maxFrames * 2 * sizeof(int16_t), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
  if (!s_resampler.configure(plusaudio::kRate, s_rate)) return false;
  s_servo.configure(s_rate, kTargetMs);
  s_servoUnderruns = 0;
  s_scratchCap = s_resampler.maxOutput(512);
  s_scratch = static_cast<int16_t*>(heap_caps_malloc(s_scratchCap * sizeof(int16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  if (!s_ring || !s_packScratch || !s_scratch) return false;
  s_head.store(0);
  s_tail.store(0);
  s_primed.store(false);
  s_underruns.store(0);
  s_drops.store(0);
  s_skipped.store(0);
  s_cuts.store(0);
  s_lastCb.store(0);
  s_lastPush.store(0);
  s_maxCbGapUs.store(0);
  s_maxPushGapUs.store(0);
  for (auto*& t : s_xfers) {
    if (usb_host_transfer_alloc(packetBytes * s_packets, s_packets, &t) != ESP_OK) return false;
    t->device_handle = s_dev;
    t->bEndpointAddress = f.endpoint;
    t->callback = isoDone;
    t->timeout_ms = 0;
  }
  s_streaming.store(true);
  for (auto* t : s_xfers) {
    fillTransfer(t);
    s_inflight.fetch_add(1);
    if (usb_host_transfer_submit(t) != ESP_OK) {
      s_inflight.fetch_sub(1);
      LOG_ERR("USBA", "isochronous submit failed");
      return false;
    }
  }
  slogf("streaming: %u packets of %u us, %u B max a packet", static_cast<unsigned>(s_packets), static_cast<unsigned>(interval),
        static_cast<unsigned>(packetBytes));
  LOG_INF("USBA", "streaming: %u packets of %u us a transfer, %u B max a packet, internal free %u (block %u)",
          static_cast<unsigned>(s_packets), static_cast<unsigned>(interval), static_cast<unsigned>(packetBytes),
          static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL)),
          static_cast<unsigned>(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL)));
  return true;
}

// ---- device ----

void productName(const usb_device_info_t& di, char* out, size_t size) {
  snprintf(out, size, "USB audio");
  const usb_str_desc_t* s = di.str_desc_product;
  if (!s || s->bLength < 4) return;
  size_t n = 0;
  for (int i = 0; i < (s->bLength - 2) / 2 && n + 4 < size; ++i) {
    const uint16_t c = s->wData[i];
    if (c < 0x80) {
      out[n++] = static_cast<char>(c >= 32 ? c : ' ');
    } else if (c < 0x800) {
      out[n++] = static_cast<char>(0xC0 | (c >> 6));
      out[n++] = static_cast<char>(0x80 | (c & 0x3F));
    } else {
      out[n++] = static_cast<char>(0xE0 | (c >> 12));
      out[n++] = static_cast<char>(0x80 | ((c >> 6) & 0x3F));
      out[n++] = static_cast<char>(0x80 | (c & 0x3F));
    }
  }
  while (n > 0 && out[n - 1] == ' ') --n;
  out[n] = 0;
  if (n == 0) snprintf(out, size, "USB audio");
}

void closeDevice() {
  stopStreaming();
  if (s_dev && s_claimed) {
    setInterface(s_sel.format.interfaceNumber, 0);  // fails harmlessly when the device is gone
    usb_host_interface_release(s_client, s_dev, s_sel.format.interfaceNumber);
  }
  s_claimed = false;
  freeBuffers();
  if (s_dev) usb_host_device_close(s_client, s_dev);
  s_dev = nullptr;
  s_sel = uac::Selection{};
}

// Opens the new device and starts streaming to it; an Error when it cannot.
Error openDevice(uint8_t address) {
  if (usb_host_device_open(s_client, address, &s_dev) != ESP_OK) {
    s_dev = nullptr;
    return Error::DeviceError;
  }
  usb_device_info_t di{};
  usb_host_device_info(s_dev, &di);
  const bool highSpeed = di.speed == USB_SPEED_HIGH;
  const usb_config_desc_t* cfg = nullptr;
  if (usb_host_get_active_config_descriptor(s_dev, &cfg) != ESP_OK || !cfg) return Error::DeviceError;
  s_sel = uac::selectPlayback(reinterpret_cast<const uint8_t*>(cfg), cfg->wTotalLength);
  char name[sizeof(Info::name)];
  productName(di, name, sizeof(name));
  slogf("device %u: \"%s\" speed %d, config %u B, audio %d, playback alternates %d", address, name, static_cast<int>(di.speed),
        static_cast<unsigned>(cfg->wTotalLength), s_sel.audioFunction ? 1 : 0, s_sel.candidates);
  LOG_INF("USBA", "device %u: \"%s\" %s speed, config %u B, audio %d, playback alternates %d", address, name,
          highSpeed ? "high" : di.speed == USB_SPEED_FULL ? "full" : "low", static_cast<unsigned>(cfg->wTotalLength),
          s_sel.audioFunction ? 1 : 0, s_sel.candidates);
  if (!s_sel.audioFunction) return Error::NotAudio;
  if (!s_sel.found) return Error::Unsupported;
  const uac::StreamFormat& f = s_sel.format;
  slogf("UAC%u: interface %u alt %u ep 0x%02x %u ch %u-bit mps %u interval %u sync %u rate %u", f.uacVersion,
        f.interfaceNumber, f.altSetting, f.endpoint, f.channels, f.bitResolution, f.maxPacket, f.bInterval,
        static_cast<unsigned>(f.sync), static_cast<unsigned>(s_sel.rate));
  LOG_INF("USBA", "UAC%u: interface %u alt %u ep 0x%02x %u ch %u-bit (%u B) mps %u interval %u sync %u", f.uacVersion,
          f.interfaceNumber, f.altSetting, f.endpoint, f.channels, f.bitResolution, f.subslotBytes, f.maxPacket,
          f.bInterval, static_cast<unsigned>(f.sync));
  if (usb_host_interface_claim(s_client, s_dev, f.interfaceNumber, f.altSetting) != ESP_OK) return Error::DeviceError;
  s_claimed = true;

  s_rate = s_sel.rate;
  if (f.uacVersion == 2) {
    uint32_t actual = 0;
    bool ok = false;
    for (uint32_t r : {48000u, 44100u, 96000u, 32000u, 16000u}) {
      if (s_sel.clockId && setRateUac2(s_sel.clockId, s_sel.controlInterface, r, actual) && actual >= 8000) {
        ok = true;
        break;
      }
    }
    s_rate = ok ? actual : 48000;  // no clock entity to ask: the usual rate
    if (!ok) LOG_ERR("USBA", "UAC2 clock %u: no rate accepted, sending 48 kHz", s_sel.clockId);
  }
  if (!setInterface(f.interfaceNumber, f.altSetting)) return Error::DeviceError;
  if (f.uacVersion == 1 && (f.freqControl || f.rateCount > 1 || f.rateContinuous)) {
    if (!setRateUac1(f.endpoint, s_rate)) LOG_ERR("USBA", "UAC1 rate %u not set (kept the device's)", static_cast<unsigned>(s_rate));
  }
  if (f.sync == uac::SyncType::Async) LOG_INF("USBA", "asynchronous endpoint: its feedback is not read (nominal rate)");
  if (!startStreaming(highSpeed)) return Error::Unsupported;
  {
    std::lock_guard<std::mutex> lock(s_infoLock);
    s_info = Info{};
    snprintf(s_info.name, sizeof(s_info.name), "%s", name);
    s_info.rate = s_rate;
    s_info.channels = f.channels;
    s_info.bits = f.bitResolution;
    s_info.uacVersion = f.uacVersion;
    s_info.highSpeed = highSpeed;
  }
  return Error::None;
}

// ---- session ----

void teardown() {
  s_routing.store(false);
  if (s_hostInstalled) {
    closeDevice();
    s_clientStop.store(true);
    if (s_clientTask) {
      xSemaphoreTake(s_clientDone, pdMS_TO_TICKS(1000));
      vTaskDelete(s_clientTask);
      s_clientTask = nullptr;
    }
    if (s_ctrl) usb_host_transfer_free(s_ctrl);
    s_ctrl = nullptr;
    if (s_client) usb_host_client_deregister(s_client);
    s_client = nullptr;
    // The root port off while usb_lib still handles events. usb_host_uninstall() would otherwise power it off itself
    // and clear the library object right after: the port's own interrupt then reached proc_req_callback with that
    // object gone (crash_report 2026-12-06: load fault at address 0 in IDLE0, proc_req_callback usb_host.c:347,
    // from hcd_dwc's intr_hdlr_main, as a session ended after "No earbuds found").
    const esp_err_t offErr = usb_host_lib_set_root_port_power(false);
    if (offErr != ESP_OK) slogf("root port off: %s", esp_err_to_name(offErr));
    vTaskDelay(pdMS_TO_TICKS(200));
    slogRegisters("port off");
    s_libStop.store(true);
    if (s_libTask) {
      xSemaphoreTake(s_libDone, pdMS_TO_TICKS(1500));
      vTaskDelete(s_libTask);
      s_libTask = nullptr;
    }
    const esp_err_t err = usb_host_uninstall();
    if (err != ESP_OK) LOG_ERR("USBA", "usb_host_uninstall: %s", esp_err_to_name(err));
    s_hostInstalled = false;
  }
  if (s_boost) {
    plus::chargerOtgOff(s_saved);  // boost off before the lines go back: nothing powers a device on the serial side
    s_boost = false;
  }
  if (s_routed) {
    plusUsbRouteHostBackToSerial();
    s_routed = false;
    esp_rom_printf("[USBA] USB-C back on the serial port; earbuds off\n");
  }
  slogf("session over: underruns %u, frames dropped %u, packets skipped %u", static_cast<unsigned>(s_underruns.load()),
        static_cast<unsigned>(s_drops.load()), static_cast<unsigned>(s_skipped.load()));
  slogEnd();
  if (s_underruns.load() || s_drops.load() || s_skipped.load()) {
    LOG_INF("USBA", "session: underruns %u, frames dropped %u, packets skipped %u", static_cast<unsigned>(s_underruns.load()),
            static_cast<unsigned>(s_drops.load()), static_cast<unsigned>(s_skipped.load()));
  }
}

Error startSession() {
  if (s_blocked.load()) return Error::UsbDriveBusy;
  if (plus_headset::available() && plus_headset::link() != plus_headset::Link::Speaker) plus_headset::useSpeaker();
  const bool hostLink = usb_serial_jtag_is_connected();
  plus::OtgDiag diag;
  const plus::OtgResult r = plus::chargerOtgOn(hostLink, s_saved, diag);
  LOG_INF("USBA", "boost: result %u, STATUS1 0x%02x CTRL1 0x%02x CTRL3 0x%02x, battery %ld mA, PC link %d",
          static_cast<unsigned>(r), diag.status1, diag.ctrl1, diag.ctrl3, static_cast<long>(diag.currentMa), hostLink ? 1 : 0);
  switch (r) {
    case plus::OtgResult::On: break;
    case plus::OtgResult::ExternalPower:
    case plus::OtgResult::Charging:
      return Error::ExternalPower;
    default:
      return Error::ChargerRefused;
  }
  s_boost = true;
  slogBegin();
  slogf("boost on: STATUS1 0x%02x CTRL1 0x%02x CTRL3 0x%02x, battery %ld mA", diag.status1, diag.ctrl1, diag.ctrl3,
        static_cast<long>(diag.currentMa));
  // The last line the serial console carries until the earbuds come out.
  LOG_INF("USBA", "USB-C to the earbuds now: the serial console stops here (internal free %u, block %u)",
          static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL)),
          static_cast<unsigned>(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL)));
  vTaskDelay(pdMS_TO_TICKS(50));
  s_routed = true;
  if (!plusUsbRouteToOtgHost()) return Error::HostFailed;

  usb_host_config_t cfg{};
  cfg.skip_phy_setup = false;
  cfg.intr_flags = ESP_INTR_FLAG_LEVEL1;  // not IRAM: the host library's handler is in flash (MyPaperS31's finding)
  cfg.peripheral_map = 0;                 // the high-speed OTG controller
  cfg.enum_filter_cb = enumFilter;
  esp_err_t err = usb_host_install(&cfg);
  if (err != ESP_OK) {
    LOG_ERR("USBA", "usb_host_install: %s", esp_err_to_name(err));
    return Error::HostFailed;
  }
  s_hostInstalled = true;
  s_libStop.store(false);
  s_clientStop.store(false);
  if (xTaskCreate(libTask, "usb_lib", 4096, nullptr, kTaskPriority, &s_libTask) != pdPASS) {
    s_libTask = nullptr;
    return Error::HostFailed;
  }
  usb_host_client_config_t cc{};
  cc.is_synchronous = false;
  cc.max_num_event_msg = 5;
  cc.async.client_event_callback = clientEvent;
  cc.async.callback_arg = nullptr;
  if (usb_host_client_register(&cc, &s_client) != ESP_OK) return Error::HostFailed;
  if (usb_host_transfer_alloc(sizeof(usb_setup_packet_t) + 64, 0, &s_ctrl) != ESP_OK) return Error::HostFailed;
  if (xTaskCreate(clientTask, "usb_audio", 4096, nullptr, kTaskPriority, &s_clientTask) != pdPASS) {
    s_clientTask = nullptr;
    return Error::HostFailed;
  }
  slogf("host up; internal free %u (block %u)", static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL)),
        static_cast<unsigned>(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL)));
  slogRegisters("host up");
  LOG_INF("USBA", "host up (control buffer %d B); internal free %u (block %u)", xpg_usb_enum_ctrl_max,
          static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL)),
          static_cast<unsigned>(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL)));
  return Error::None;
}

void finishFailed(Error e) {
  teardown();
  setState(State::Failed, e);
}

void ctlTask(void*) {
  int64_t waitUntil = 0;
  bool probing = false;  // a probe() session: nothing found ends quietly in Off
  while (true) {
    Msg m{};
    const bool got = xQueueReceive(s_queue, &m, pdMS_TO_TICKS(200)) == pdTRUE;
    const State st = s_state.load();
    const int64_t now = esp_timer_get_time();
    if (got) {
      switch (m.cmd) {
        case Cmd::Start:
        case Cmd::Probe:
          if (st != State::Off && st != State::Failed) break;
          probing = m.cmd == Cmd::Probe;
          s_sessionStartUs = esp_timer_get_time();
          s_trail.batteryMa = 0;
          setState(State::Starting);
          if (const Error e = startSession(); e != Error::None) {
            if (probing && (e == Error::ExternalPower || e == Error::UsbDriveBusy)) {
              teardown();  // a charger or a PC on the port: no earbuds there
              setState(State::Off);
            } else {
              finishFailed(e);
            }
            break;
          }
          s_lastPowerPoll = now;
          waitUntil = esp_timer_get_time() + static_cast<int64_t>(probing ? kProbeWaitMs : kWaitDeviceMs) * 1000;
          setState(State::Waiting);
          break;
        case Cmd::Stop:
          if (st == State::Off || st == State::Failed) break;
          setState(State::Stopping);
          teardown();
          setState(State::Off);
          break;
        case Cmd::NewDevice:
          if (st != State::Waiting || s_dev) break;  // one device at a time
          if (const Error e = openDevice(m.address); e != Error::None) {
            slogf("device refused: error %u", static_cast<unsigned>(e));
            LOG_ERR("USBA", "device refused: error %u", static_cast<unsigned>(e));
            finishFailed(e);
            break;
          }
          s_routing.store(true);
          probing = false;
          setState(State::Playing);
          break;
        case Cmd::DeviceGone:
          if (st != State::Playing && st != State::Waiting) break;
          LOG_INF("USBA", "device unplugged: back to the speaker");
          finishFailed(Error::Unplugged);
          break;
      }
      continue;
    }
    if (st == State::Waiting && now > waitUntil) {
      slogRegisters("no device in time");
      if (probing) {
        slogf("probe: nothing in the port");
        setState(State::Stopping);
        teardown();
        setState(State::Off);
      } else {
        finishFailed(Error::NoDevice);
      }
    } else if ((st == State::Waiting || st == State::Playing) && now - s_lastPowerPoll > kPowerPollMs * 1000LL) {
      s_lastPowerPoll = now;
      plus::OtgDiag diag;
      if (!plus::chargerOtgStillAlone(diag)) {
        LOG_ERR("USBA", "boost stopped or a cable appeared (STATUS1 0x%02x, battery %ld mA): off", diag.status1,
                static_cast<long>(diag.currentMa));
        finishFailed(Error::PowerLost);
      } else {
        trail(st, diag.currentMa);
        if (st == State::Waiting) slogRegisters("waiting");
        // Every 5 s while it plays: one line for the log ring (the reset report shows the last 16 lines) and the
        // session log, the port registers every 10 s.
        if (st == State::Playing && ++s_healthTick % 5 == 0) {
          if (s_healthTick % 10 == 0) slogRegisters("playing");
          slogf("playing: ring %u ms, queue %u ms, trim %ld ppm, underruns %u, cuts %u (%u frames), skipped %u, "
                "longest wait: callback %u ms, producer %u ms; internal %u (min %u), battery %ld mA",
                static_cast<unsigned>(s_rate ? ringUsed() * 1000 / s_rate : 0),
                static_cast<unsigned>(plusaudio::playPending() * 1000 / plusaudio::kRate),
                static_cast<long>(s_resampler.trimPpm()),
                static_cast<unsigned>(s_underruns.load()), static_cast<unsigned>(s_cuts.load()),
                static_cast<unsigned>(s_drops.load()), static_cast<unsigned>(s_skipped.load()),
                static_cast<unsigned>(s_maxCbGapUs.exchange(0) / 1000), static_cast<unsigned>(s_maxPushGapUs.exchange(0) / 1000),
                static_cast<unsigned>(s_trail.internalFree), static_cast<unsigned>(s_trail.internalMin),
                static_cast<long>(diag.currentMa));
          LOG_INF("USBA", "playing: ring %u ms, underruns %u, dropped %u, skipped %u, internal %u (min %u, block %u), "
                  "battery %ld mA",
                  static_cast<unsigned>(s_rate ? ringUsed() * 1000 / s_rate : 0), static_cast<unsigned>(s_underruns.load()),
                  static_cast<unsigned>(s_drops.load()), static_cast<unsigned>(s_skipped.load()),
                  static_cast<unsigned>(s_trail.internalFree), static_cast<unsigned>(s_trail.internalMin),
                  static_cast<unsigned>(s_trail.internalBlock), static_cast<long>(diag.currentMa));
        }
      }
    }
  }
}

void shutdownHandler() {
  // esp_restart(): best effort, the boost must not outlive the firmware that owns it. No tasks run any more here, so
  // only the charger and the cable switch; the USB host goes with the reset.
  if (s_boost) {
    plus::chargerOtgOff(s_saved);
    s_boost = false;
  }
  if (s_routed) {
    plusUsbRouteHostBackToSerial();
    s_routed = false;
  }
}

bool ensureTask() {
  if (s_ctlTask) return true;
  s_queue = xQueueCreate(8, sizeof(Msg));
  s_libDone = xSemaphoreCreateBinary();
  s_clientDone = xSemaphoreCreateBinary();
  s_ctrlDone = xSemaphoreCreateBinary();
  if (!s_queue || !s_libDone || !s_clientDone || !s_ctrlDone) return false;
  esp_register_shutdown_handler(shutdownHandler);
  return xTaskCreate(ctlTask, "usb_audio_ctl", 6144, nullptr, 5, &s_ctlTask) == pdPASS;
}

void post(Cmd c) {
  if (!ensureTask()) return;
  Msg m{c, 0};
  xQueueSend(s_queue, &m, pdMS_TO_TICKS(100));
}

}  // namespace

bool available() { return true; }
State state() { return s_state.load(); }
Error error() { return s_error.load(); }
Info info() {
  std::lock_guard<std::mutex> lock(s_infoLock);
  return s_info;
}
uint32_t generation() { return s_generation.load(); }

void start() {
  if (s_blocked.load()) {
    setState(State::Failed, Error::UsbDriveBusy);
    return;
  }
  post(Cmd::Start);
}

void probe() {
  if (s_blocked.load()) return;
  post(Cmd::Probe);
}

void stop() { post(Cmd::Stop); }

void stopNow() {
  if (!s_ctlTask) return;
  s_routing.store(false);
  post(Cmd::Stop);
  // Done once the control task has nothing queued and the session is down (a Start still queued runs first).
  for (int i = 0; i < 200; ++i) {
    const State st = s_state.load();
    if (uxQueueMessagesWaiting(s_queue) == 0 && (st == State::Off || st == State::Failed)) return;
    vTaskDelay(pdMS_TO_TICKS(20));
  }
  LOG_ERR("USBA", "stop did not finish in 4 s");
}

void stopForUsbDrive() {
  s_blocked.store(true);
  stopNow();
}

const char* stageName(uint8_t st) {
  switch (static_cast<State>(st)) {
    case State::Starting: return "starting (boost, cable switch, USB host)";
    case State::Waiting: return "waiting for the earbuds";
    case State::Playing: return "playing";
    case State::Stopping: return "stopping";
    case State::Off: return "no USB-C session";
    default: return "?";
  }
}

void captureResetEvidence(int resetReason, const char* resetName) {
  // A brownout says so even outside a session (the battery sagging under the panel, the radio or read aloud).
  const bool session = s_trail.magic == kRtcMagic;
  s_trail.magic = 0;
  if (!session && resetReason != ESP_RST_BROWNOUT) return;
  if (resetReason == ESP_RST_POWERON) return;  // RTC memory is not kept through a power cut anyway
  if (!session) {
    s_trail = RtcTrail{};
    s_trail.stage = static_cast<uint8_t>(State::Off);
  }
  char head[512];
  snprintf(head, sizeof(head),
           "Unexpected reset (USB-C earbuds diagnostics).\n"
           "Reset reason: %d (%s)\nStage: %s, %u ms after the start\n"
           "Internal RAM: free %u, lowest %u, largest block %u\nBattery current: %ld mA\n"
           "Underruns %u, frames dropped %u, packets skipped %u\n\nLast logs:\n",
           resetReason, resetName ? resetName : "?", stageName(s_trail.stage), static_cast<unsigned>(s_trail.sinceStartMs),
           static_cast<unsigned>(s_trail.internalFree), static_cast<unsigned>(s_trail.internalMin),
           static_cast<unsigned>(s_trail.internalBlock), static_cast<long>(s_trail.batteryMa),
           static_cast<unsigned>(s_trail.underruns), static_cast<unsigned>(s_trail.drops),
           static_cast<unsigned>(s_trail.skipped));
  s_resetReport = new (std::nothrow) std::string(head);
  if (s_resetReport) s_resetReport->append(getLastLogs());
}

void begin() {
  (void)xpg_usb_enum_ctrl_max;
  if (plus::chargerOtgOffAtBoot()) LOG_INF("USBA", "a boost left on by the last session: switched off");
  if (s_resetReport) {
    // A panic's own report (HalSystem::checkPanic) has the backtrace: keep it and add ours after it.
    auto file = Storage.open("/crash_report.txt", O_WRONLY | O_CREAT | O_APPEND);
    if (file) {
      file.write(reinterpret_cast<const uint8_t*>(s_resetReport->data()), s_resetReport->size());
      file.close();
    }
    LOG_ERR("USBA", "reset during a USB-C earbuds session: report in /crash_report.txt");
    delete s_resetReport;
    s_resetReport = nullptr;
  }
}

bool routing() { return s_routing.load(std::memory_order_relaxed); }

void pushMono(const int16_t* samples, size_t count) {
  s_pushers.fetch_add(1);
  struct Leave {
    ~Leave() { s_pushers.fetch_sub(1); }
  } leave;
  if (!s_routing.load() || !s_scratch || !s_ring) return;
  noteGap(s_lastPush, s_maxPushGapUs);
  while (count > 0) {
    const size_t n = std::min<size_t>(count, 512);
    const size_t out = s_resampler.process(samples, n, s_scratch, s_scratchCap);
    samples += n;
    count -= n;
    const size_t head = s_head.load(std::memory_order_relaxed);
    const size_t room = s_ringFrames - (head - s_tail.load(std::memory_order_acquire));
    const size_t put = std::min(out, room);
    for (size_t i = 0; i < put; ++i) {
      const size_t at = (head + i) % s_ringFrames;
      s_ring[2 * at] = s_scratch[i];
      s_ring[2 * at + 1] = s_scratch[i];
    }
    s_head.store(head + put, std::memory_order_release);
    if (put < out) s_drops.fetch_add(static_cast<uint32_t>(out - put), std::memory_order_relaxed);
    // Clock drift: PlusAudio's I2S clock and the DAC's differ by a few parts per thousand; the servo trims the
    // resampler so the ring stays near kTargetMs instead of draining into an underrun (a click) every few seconds.
    const uint32_t underruns = s_underruns.load(std::memory_order_relaxed);
    if (underruns != s_servoUnderruns) {
      s_servoUnderruns = underruns;
      s_servo.hold();
    }
    s_resampler.setTrimPpm(s_servo.update(static_cast<uint32_t>(ringUsed()),
                                          static_cast<uint32_t>(n * 1000 / plusaudio::kRate)));
  }
}

uint32_t bufferedMs() {
  if (!s_routing.load() || s_rate == 0) return 0;
  return static_cast<uint32_t>(ringUsed() * 1000 / s_rate) + kTransfers * kTransferUs / 1000;
}

}  // namespace plus_usb_audio

#else  // not a USB-audio build of the Plus

#include <cstdio>

namespace plus_usb_audio {
#if defined(SIMULATOR) && defined(SIMULATOR_DEVICE_METALIO_PLUS) && CROSSINK_USB_AUDIO
// The Plus simulator: the screen's states without hardware (start -> a pretend dongle, stop -> speaker).
namespace {
State s_state = State::Off;
uint32_t s_gen = 1;
}  // namespace
bool available() { return true; }
State state() { return s_state; }
Error error() { return Error::None; }
Info info() {
  Info i;
  if (s_state == State::Playing) {
    snprintf(i.name, sizeof(i.name), "Simulated USB-C DAC");
    i.rate = 48000;
    i.channels = 2;
    i.bits = 16;
    i.uacVersion = 1;
  }
  return i;
}
uint32_t generation() { return s_gen; }
void start() {
  s_state = State::Playing;
  ++s_gen;
}
void probe() {}
void stop() {
  s_state = State::Off;
  ++s_gen;
}
void stopNow() { stop(); }
void stopForUsbDrive() { stop(); }
#else
bool available() { return false; }
State state() { return State::Off; }
Error error() { return Error::None; }
Info info() { return Info{}; }
uint32_t generation() { return 0; }
void start() {}
void probe() {}
void stop() {}
void stopNow() {}
void stopForUsbDrive() {}
#endif
void begin() {}
void captureResetEvidence(int, const char*) {}
bool routing() { return false; }
void pushMono(const int16_t*, size_t) {}
uint32_t bufferedMs() { return 0; }
}  // namespace plus_usb_audio

#endif
