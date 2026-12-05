// xteink-pokemon: see PlusAudio.h. Ported from inkdesk-metalio's components/metalio_bsp/src/metalio_audio.cc and
// metalio_bt_uart.cc (style kept), with the board's pins inlined and the amplifier switched through
// freeink::metalio_plus::setOutput (TCA9555 P0.4).
#include "PlusAudio.h"

#if FREEINK_DEVICE_METALIO_PLUS && !defined(SIMULATOR)

#include <MetalioPlusBoard.h>
#include <esp_rom_sys.h>

#include "CrossPointSettings.h"
#include "PlusBtUart.h"
#include "PlusHeadset.h"
#include "PlusUsbAudio.h"
#include <driver/i2s_std.h>
#include <driver/uart.h>
#include <esp_heap_caps.h>
#include <esp_log.h>
#include <esp_timer.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>

extern "C" {
void epd_scan_lock(void);  // EpdiyLcd lcd_driver.c (see PlusFlashScanGuard.cpp)
void epd_scan_unlock(void);
}

#define TAG "PlusBtUart"

// ---- UART1: the Bluetooth audio chip's AT port (inkdesk metalio_bt_uart.cc) ----

namespace bt_uart {
namespace {

constexpr uart_port_t kUart = UART_NUM_1;
constexpr int64_t kBootSettleUs = 700000; // vendor: settle time after the chip powers up
constexpr int kAckTimeoutMs = 1000;       // vendor: wait for "SET MODE 1"

StaticSemaphore_t s_lock_storage;
SemaphoreHandle_t s_lock = nullptr;
portMUX_TYPE s_lock_init = portMUX_INITIALIZER_UNLOCKED;
std::atomic<int> s_mode{0}; // 0 unknown, 1 local audio, 2 Bluetooth headset

SemaphoreHandle_t Lock() {
    portENTER_CRITICAL(&s_lock_init);
    if (s_lock == nullptr) s_lock = xSemaphoreCreateMutexStatic(&s_lock_storage);
    portEXIT_CRITICAL(&s_lock_init);
    return s_lock;
}

bool Install() {
    uart_config_t cfg = {};
    cfg.baud_rate = 115200;
    cfg.data_bits = UART_DATA_8_BITS;
    cfg.parity = UART_PARITY_DISABLE;
    cfg.stop_bits = UART_STOP_BITS_1;
    cfg.flow_ctrl = UART_HW_FLOWCTRL_DISABLE;
    cfg.source_clk = UART_SCLK_DEFAULT;
    if (uart_driver_install(kUart, 1024, 0, 0, nullptr, 0) != ESP_OK) {
        ESP_LOGW(TAG, "UART install failed");
        return false;
    }
    if (uart_param_config(kUart, &cfg) != ESP_OK ||
        uart_set_pin(kUart, GPIO_NUM_39, GPIO_NUM_38, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE) != ESP_OK) {
        ESP_LOGW(TAG, "UART setup failed");
        uart_driver_delete(kUart);
        return false;
    }
    return true;
}

} // namespace

Session::Session(int timeout_ms) {
    locked_ = xSemaphoreTake(Lock(), pdMS_TO_TICKS(timeout_ms)) == pdTRUE;
    if (!locked_) {
        ESP_LOGW(TAG, "port busy");
        return;
    }
    ok_ = Install();
}

Session::~Session() {
    if (ok_) {
        uart_wait_tx_done(kUart, pdMS_TO_TICKS(50));
        uart_driver_delete(kUart);
    }
    if (locked_) xSemaphoreGive(s_lock);
}

bool Session::Send(const char* line, bool keepInput) {
    if (!ok_) return false;
    // xteink-pokemon: read-only link. A line off the list (above all AT+WDATA / AT+FLUSHDATA, which overwrite the
    // factory panel record) never reaches the chip.
    if (!freeink::metalio_plus::bleChipCommandAllowed(line)) {
        ESP_LOGE(TAG, "refused to send: %s", line);
        return false;
    }
    if (!keepInput) {
        uart_flush_input(kUart);
        partialLen_ = 0;
    }
    const int n = static_cast<int>(strlen(line));
    return uart_write_bytes(kUart, line, n) == n;
}

bool Session::WaitLine(const char* prefix, char* out, size_t size, int timeout_ms) {
    if (!ok_) return false;
    char line[256];
    size_t len = 0;
    const int64_t deadline = esp_timer_get_time() + static_cast<int64_t>(timeout_ms) * 1000;
    while (esp_timer_get_time() < deadline) {
        uint8_t c;
        if (uart_read_bytes(kUart, &c, 1, pdMS_TO_TICKS(20)) != 1) continue;
        if (c == '\r' || c == '\n') {
            line[len] = 0;
            const char* p = line;
            while (*p == ' ') ++p;
            if (len > 0) ESP_LOGD(TAG, "bt: %s", p);
            if (len > 0 && (strstr(p, prefix) != nullptr || strstr(p, "ERROR") || strstr(p, "FAIL"))) {
                if (out && size) snprintf(out, size, "%s", p);
                return strstr(p, prefix) != nullptr;
            }
            len = 0;
        } else if (c >= 32 && c < 127 && len + 1 < sizeof(line)) {
            line[len++] = static_cast<char>(c);
        }
    }
    return false;
}

bool Session::ReadLine(char* out, size_t size, int timeout_ms) {
    if (!ok_ || !out || size == 0) return false;
    const int64_t deadline = esp_timer_get_time() + static_cast<int64_t>(timeout_ms) * 1000;
    do {
        uint8_t c;
        while (uart_read_bytes(kUart, &c, 1, pdMS_TO_TICKS(timeout_ms > 0 ? 10 : 0)) == 1) {
            if (c == '\r' || c == '\n') {
                if (partialLen_ == 0) continue;
                partial_[partialLen_] = 0;
                const char* p = partial_;
                while (*p == ' ') ++p;
                snprintf(out, size, "%s", p);
                partialLen_ = 0;
                if (*out) return true;
            } else if (c >= 32 && partialLen_ + 1 < sizeof(partial_)) {
                partial_[partialLen_++] = static_cast<char>(c); // UTF-8 names pass through
            }
        }
    } while (esp_timer_get_time() < deadline);
    return false;
}

bool Session::EnterMode1(int attempts) {
    if (!ok_) return false;
    const int64_t now = esp_timer_get_time();
    if (now < kBootSettleUs) vTaskDelay(pdMS_TO_TICKS((kBootSettleUs - now) / 1000 + 1));
    char reply[128];
    for (int attempt = 0; attempt < attempts; ++attempt) {
        if (attempt) vTaskDelay(pdMS_TO_TICKS(1000));
        if (!Send("AT+RX=2\r\n")) break;
        vTaskDelay(pdMS_TO_TICKS(700));
        if (!Send("AT+MODE=1\r\n")) break;
        if (WaitLine("SET MODE 1", reply, sizeof(reply), kAckTimeoutMs)) {
            s_mode.store(1);
            ESP_LOGI(TAG, "mode 1 (local audio) set");
            return true;
        }
        ESP_LOGW(TAG, "mode 1 not confirmed (attempt %d/%d)", attempt + 1, attempts);
    }
    s_mode.store(0);
    return false;
}

int CurrentMode() {
    return s_mode.load();
}

void SetMode(int mode) {
    s_mode.store(mode);
}

bool Mode1Confirmed() {
    return s_mode.load() == 1;
}

void ForgetMode() {
    s_mode.store(0);
}

} // namespace bt_uart


// ---- I2S audio (inkdesk metalio_audio.cc) ----

#undef TAG
#define TAG "PlusAudio"

namespace plusaudio {

bool available() { return true; }


namespace {

constexpr int kFrames = 240;               // per DMA block: 15 ms
constexpr int kDmaBlocks = 4;              // 60 ms each way (xteink-pokemon: 8 in inkdesk; internal DMA RAM is short
                                           // beside Wi-Fi and TLS; the 2 s PSRAM queues carry the rest)
// xteink-pokemon: mode 2 (the ESP clocks the headphones' I2S at 32-48 kHz). 4 x 240 frames were 20 ms of DMA there,
// and the read-aloud engine or a panel refresh holding the CPU longer emptied it: the chip got silence, heard as gaps
// that grew with the rate (owner, 2026-12-05). TX only (nothing is captured at that rate), 10 ms a block, 100 ms.
constexpr int kMasterBlockMs = 10;
constexpr int kMasterDmaBlocks = 10;
constexpr int kMaxBlockFrames = 511;        // the driver's limit at 8 bytes a frame (4092 B a descriptor)
constexpr size_t kQueueSamples = kRate * 2; // 2 s each way, in PSRAM
// xteink-pokemon: the mic's queue holds 6 s: the assistant reconnects when it is talked over (~2-3 s, Gemini Live)
// and the question waits here meanwhile.
constexpr size_t kCaptureQueueSamples = kRate * 6;
constexpr int kTaskPriority = configMAX_PRIORITIES - 2; // under the panel feeders only
constexpr int kNoClockMs = 400;            // first DMA block expected by then
// xteink-pokemon: mode 2. Bounded so that ReadAloudService's stop (STOP_WAIT_MS 4 s) still finds open() done.
constexpr int kHeadsetClockMs = 1000;      // mode 2: the ESP's own clock; a block is in within ~60 ms
constexpr int kMusicDueWaitMs = 1600;     // connected, the music commands not sent yet: wait this long for them
constexpr int kMusicSettleMs = 300;        // after AT+PP=1 before the clock is judged (EchoPoint MUSIC_SETTLE_MS)
// xteink-pokemon: USB-C earbuds / DACs (PlusUsbAudio) get the speaker's volume curve x 0.2 (-14 dB): a DAC's full
// scale is far louder in the ear than the board's speaker.
constexpr int32_t kUsbGainDivisor = 5;

// Single producer, single consumer queue of samples; counters only grow.
class Queue {
public:
    bool Alloc(size_t n) {
        buf_ = static_cast<int16_t*>(heap_caps_malloc(n * sizeof(int16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
        size_ = buf_ ? n : 0;
        head_.store(0);
        tail_.store(0);
        return buf_ != nullptr;
    }
    void Release() {
        heap_caps_free(buf_);
        buf_ = nullptr;
        size_ = 0;
    }
    size_t Used() const { return head_.load(std::memory_order_acquire) - tail_.load(std::memory_order_acquire); }
    size_t Room() const { return size_ - Used(); }
    // Producer.
    size_t Push(const int16_t* src, size_t n) {
        const size_t h = head_.load(std::memory_order_relaxed);
        n = std::min(n, size_ - (h - tail_.load(std::memory_order_acquire)));
        const size_t at = h % size_, first = std::min(n, size_ - at);
        memcpy(buf_ + at, src, first * sizeof(int16_t));
        memcpy(buf_, src + first, (n - first) * sizeof(int16_t));
        head_.store(h + n, std::memory_order_release);
        return n;
    }
    // Consumer.
    size_t Pop(int16_t* dst, size_t n) {
        const size_t t = tail_.load(std::memory_order_relaxed);
        n = std::min(n, head_.load(std::memory_order_acquire) - t);
        const size_t at = t % size_, first = std::min(n, size_ - at);
        memcpy(dst, buf_ + at, first * sizeof(int16_t));
        memcpy(dst + first, buf_, (n - first) * sizeof(int16_t));
        tail_.store(t + n, std::memory_order_release);
        return n;
    }
    void Drop() { tail_.store(head_.load(std::memory_order_acquire), std::memory_order_release); } // consumer

private:
    int16_t* buf_ = nullptr;
    size_t size_ = 0;
    std::atomic<size_t> head_{0}, tail_{0};
};

std::mutex s_api; // open / close
i2s_chan_handle_t s_tx = nullptr, s_rx = nullptr;
int32_t* s_rx_buf = nullptr; // one DMA block, internal RAM
int32_t* s_tx_buf = nullptr;
int16_t* s_mono = nullptr;
TaskHandle_t s_task = nullptr;
StaticSemaphore_t s_done_storage;
SemaphoreHandle_t s_done = nullptr;
Queue s_capture, s_play;

std::atomic<bool> s_open{false}, s_stop{false}, s_capturing{false}, s_pa_on{false}, s_pa_known{false}, s_flush{false};
std::atomic<uint32_t> s_blocks{0};          // DMA blocks through since open (read, or written when TX-paced)
std::atomic<uint32_t> s_rx_blocks{0};       // blocks read since open (diagnostics)
std::atomic<uint32_t> s_tx_frames{0};       // frames the TX DMA took since open (diagnostics)
std::atomic<bool> s_tx_paced{false};        // this open runs in mode 2: TX paces the loop
std::atomic<bool> s_master{false};          // this open drives BCLK/WS itself (mode 2, see StartI2s)
std::atomic<int> s_headset_rate{44100};     // the I2S rate the ESP clocks in mode 2 (FillTxResampled)
int s_block_frames = kFrames;               // this open's DMA block, frames (set before StartI2s)
int s_dma_blocks = kDmaBlocks;              // this open's DMA blocks a direction
std::atomic<uint32_t> s_tx_underruns{0};    // TX DMA ran out of data since open (on_send_q_ovf)
std::atomic<int> s_headset_bits{32};        // mode 2 slot width (CMD:AUDIO BITS); 16 sounded no better (2026-12-05)
bool s_tx16 = false;                        // this open's TX frames are two int16 (mode 2, 16-bit slots)
std::atomic<size_t> s_dropped{0};
std::atomic<int> s_peak_play{0}, s_peak_cap{0}; // since the last level()
std::atomic<int> s_peak_left{0}, s_peak_right{0}; // of this capture, for the log
std::atomic<int64_t> s_played_until{0};      // when the last queued sample leaves the DMA
std::atomic<int> s_volume{70};

void Max(std::atomic<int>& a, int v) {
    int old = a.load(std::memory_order_relaxed);
    while (v > old && !a.compare_exchange_weak(old, v, std::memory_order_relaxed)) {
    }
}

int Clip16(int32_t v) {
    return v > INT16_MAX ? INT16_MAX : v < -INT16_MAX ? -INT16_MAX : v;
}

// One received block into the capture queue (when capturing).
void TakeCapture(int frames) {
    if (!s_capturing.load(std::memory_order_relaxed)) return;
    int peak = 0, peak_r = 0;
    for (int i = 0; i < frames; ++i) {
        const int v = Clip16(s_rx_buf[2 * i] >> 12);
        s_mono[i] = static_cast<int16_t>(v);
        peak = std::max(peak, std::abs(v));
        peak_r = std::max(peak_r, std::abs(Clip16(s_rx_buf[2 * i + 1] >> 12)));
    }
    Max(s_peak_cap, peak);
    Max(s_peak_left, peak);
    Max(s_peak_right, peak_r);
    const size_t pushed = s_capture.Push(s_mono, frames);
    if (pushed < static_cast<size_t>(frames)) s_dropped.fetch_add(frames - pushed, std::memory_order_relaxed);
}

// The next `frames` of the play queue into s_tx_buf (silence where it runs short); returns the samples taken.
size_t FillTx(int frames) {
    if (s_flush.exchange(false)) s_play.Drop();
    const size_t n = s_play.Pop(s_mono, frames);
    const int32_t gain = static_cast<int32_t>(std::lround(std::pow(s_volume.load() / 100.0, 2) * 65536.0));
    // xteink-pokemon: with USB-C earbuds in use the speaker gets silence and the samples go to USB, the I2S clock
    // still pacing this loop (and the microphone).
    const bool usb = plus_usb_audio::routing();
    const int32_t usbGain = gain / kUsbGainDivisor;
    int peak = 0;
    for (int i = 0; i < frames; ++i) {
        const int32_t s = i < static_cast<int>(n) ? s_mono[i] : 0;
        peak = std::max(peak, std::abs(static_cast<int>(s)));
        const int32_t v = usb ? 0 : s * gain; // at most 32767 * 65536: fits
        if (usb && i < static_cast<int>(n)) s_mono[i] = static_cast<int16_t>((s * usbGain) >> 16);
        s_tx_buf[2 * i] = v;
        s_tx_buf[2 * i + 1] = v;
    }
    if (usb && n > 0) plus_usb_audio::pushMono(s_mono, n);
    if (n > 0) {
        Max(s_peak_play, peak);
        s_played_until.store(esp_timer_get_time() + int64_t(s_dma_blocks + 1) * s_block_frames * 1000000 / kRate);
    }
    return n;
}

// xteink-pokemon: mode 2. The ESP clocks I2S at s_headset_rate (the chip sends the stream to the headset as A2DP and
// played our 16 kHz garbled, "fast-forwarded", 2026-12-05), so the 16 kHz queue is stretched to that rate by linear
// interpolation into s_tx_buf. Returns the queue samples taken.
int32_t s_rs_prev = 0, s_rs_next = 0; // the two queue samples the output phase sits between
uint32_t s_rs_phase = 0;              // Q16 position between them
size_t FillTxResampled(int frames, int rate) {
    if (s_flush.exchange(false)) s_play.Drop();
    const uint32_t step = static_cast<uint32_t>((static_cast<uint64_t>(kRate) << 16) / rate);
    const int32_t gain = static_cast<int32_t>(std::lround(std::pow(s_volume.load() / 100.0, 2) * 65536.0));
    size_t taken = 0;
    int peak = 0;
    for (int i = 0; i < frames; ++i) {
        while (s_rs_phase >= 0x10000) {
            s_rs_phase -= 0x10000;
            s_rs_prev = s_rs_next;
            int16_t next = 0;
            if (s_play.Pop(&next, 1) == 1) ++taken;
            s_rs_next = next; // an empty queue fades into silence
        }
        const int32_t s = s_rs_prev + static_cast<int32_t>((static_cast<int64_t>(s_rs_next - s_rs_prev) * s_rs_phase) >> 16);
        s_rs_phase += step;
        peak = std::max(peak, std::abs(static_cast<int>(s)));
        const int32_t v = s * gain; // at most 32767 * 65536: fits
        if (s_tx16) {
            int16_t* out = reinterpret_cast<int16_t*>(s_tx_buf);
            out[2 * i] = out[2 * i + 1] = static_cast<int16_t>(v >> 16);
        } else {
            s_tx_buf[2 * i] = v;
            s_tx_buf[2 * i + 1] = v;
        }
    }
    if (taken > 0) {
        Max(s_peak_play, peak);
        s_played_until.store(esp_timer_get_time() + int64_t(s_dma_blocks + 1) * s_block_frames * 1000000 / rate);
    }
    return taken;
}

void IoTask(void*) {
#if CROSSINK_SERIAL_INPUT
    int64_t lastBlock = 0;
    int silentWhilePlaying = 0;
#endif
    const int blockFrames = s_block_frames;
    const size_t frameBytes = s_tx16 ? 2 * sizeof(int16_t) : 2 * sizeof(int32_t);
    const size_t blockBytes = blockFrames * frameBytes;
    // xteink-pokemon: in mode 2 (Bluetooth headphones) the ESP clocks I2S itself (StartI2s) and the loop is paced by
    // what TX takes, as EchoPoint's HalAudio does; RX is drained without waiting for it.
    const bool txPaced = s_tx_paced.load();
    const bool master = s_master.load();
    const int masterRate = s_headset_rate.load();
    s_rs_prev = s_rs_next = 0;
    s_rs_phase = 0x10000; // the first output takes the first queue sample
    size_t txLeft = 0; // bytes of s_tx_buf not yet taken by the DMA (TX-paced only)
    while (!s_stop.load()) {
        int frames = 0;
        if (txPaced) {
            // Refill only once the last block is in: without a clock the queue keeps its samples, so the reader
            // sees no progress and reports the stall instead of playing into nothing.
            if (txLeft == 0) {
                if (master) {
                    FillTxResampled(blockFrames, masterRate);
                } else {
                    FillTx(blockFrames);
                }
                txLeft = blockBytes;
            }
            size_t written = 0;
            i2s_channel_write(s_tx, reinterpret_cast<uint8_t*>(s_tx_buf) + (blockBytes - txLeft), txLeft, &written,
                              pdMS_TO_TICKS(100));
            txLeft -= std::min(written, txLeft);
            if (written == 0) continue; // no clock (yet)
            s_tx_frames.fetch_add(written / frameBytes, std::memory_order_relaxed);
            if (txLeft == 0) s_blocks.fetch_add(1, std::memory_order_relaxed);
            // Whatever RX has, without waiting for it.
            size_t got = 0;
            while (s_rx && i2s_channel_read(s_rx, s_rx_buf, blockBytes, &got, 0) == ESP_OK && got > 0) {
                s_rx_blocks.fetch_add(1, std::memory_order_relaxed);
                // At the headset rate the RX samples are not 16 kHz (and the chip's mode-2 microphone is unknown):
                // drained, not captured.
                if (!master || masterRate == kRate) TakeCapture(static_cast<int>(got / (2 * sizeof(int32_t))));
                got = 0;
            }
        } else {
            size_t got = 0;
            const esp_err_t err = i2s_channel_read(s_rx, s_rx_buf, blockBytes, &got, pdMS_TO_TICKS(100));
            if (err != ESP_OK || got == 0) continue; // no clock (yet): nothing to write either
            frames = static_cast<int>(got / (2 * sizeof(int32_t)));
            s_blocks.fetch_add(1, std::memory_order_relaxed);
            s_rx_blocks.fetch_add(1, std::memory_order_relaxed);
            TakeCapture(frames);
            // One block out per block in.
            const size_t n = FillTx(frames);
#if CROSSINK_SERIAL_INPUT
            if (s_pa_on.load() && n < static_cast<size_t>(frames)) {
                if (++silentWhilePlaying % 20 == 1) {
                    esp_rom_printf("[VDIAG %lu] i2s underrun (%d blocks so far)\n",
                                   (unsigned long)(esp_timer_get_time() / 1000), silentWhilePlaying);
                }
            }
#else
            (void)n;
#endif
            size_t written = 0;
            i2s_channel_write(s_tx, s_tx_buf, frames * 2 * sizeof(int32_t), &written, pdMS_TO_TICKS(100));
            s_tx_frames.fetch_add(written / (2 * sizeof(int32_t)), std::memory_order_relaxed);
        }
#if CROSSINK_SERIAL_INPUT
        {
            const int64_t now = esp_timer_get_time();
            if (lastBlock && now - lastBlock > 40000 && s_pa_on.load()) {
                esp_rom_printf("[VDIAG %lu] i2s block late: %d ms\n", (unsigned long)(now / 1000),
                               (int)((now - lastBlock) / 1000));
            }
            lastBlock = now;
        }
#endif
    }
    xSemaphoreGive(s_done);
    vTaskSuspend(nullptr); // deleted by Teardown once it has seen s_done
}

void SetPa(bool on) {
    if (s_pa_known.load() && s_pa_on.load() == on) return;
    const esp_err_t err = freeink::metalio_plus::setOutput(freeink::metalio_plus::PIN_AMP_ENABLE, on) ? ESP_OK : ESP_FAIL;
    // A failed write leaves the pin unknown (the expander keeps the wanted
    // level and applies it with its next write), so the next call of either
    // kind goes to the expander again instead of trusting s_pa_on.
    s_pa_on.store(on);
    s_pa_known.store(err == ESP_OK);
    if (err != ESP_OK) ESP_LOGW(TAG, "amplifier %s failed: %s", on ? "on" : "off", esp_err_to_name(err));
}

// Everything open() may have made, in reverse; s_api held.
void Teardown() {
    s_open.store(false);
    if (s_task) {
        s_stop.store(true);
        xSemaphoreTake(s_done, portMAX_DELAY);
        vTaskDelete(s_task);
        s_task = nullptr;
    }
    s_capturing.store(false);
    SetPa(false);
    for (i2s_chan_handle_t* h : {&s_tx, &s_rx}) {
        if (!*h) continue;
        i2s_channel_disable(*h); // ESP_ERR_INVALID_STATE when never enabled: fine
        i2s_del_channel(*h);
        *h = nullptr;
    }
    if (s_master.exchange(false)) {
        // We drove BCLK/WS (mode 2): hand them back as inputs before the chip drives them again in mode 1.
        gpio_reset_pin(GPIO_NUM_42);
        gpio_reset_pin(GPIO_NUM_43);
    }
    heap_caps_free(s_rx_buf);
    heap_caps_free(s_tx_buf);
    heap_caps_free(s_mono);
    s_rx_buf = s_tx_buf = nullptr;
    s_mono = nullptr;
    s_capture.Release();
    s_play.Release();
    s_open.store(false);
}

bool OnTxUnderrun(i2s_chan_handle_t, i2s_event_data_t*, void*) {
    s_tx_underruns.fetch_add(1, std::memory_order_relaxed);
    return false;
}

esp_err_t StartI2s() {
    // xteink-pokemon: in mode 2 (Bluetooth headphones) the chip's V1.00 firmware drives no I2S clock: BCLK/WS float
    // (an ESP pull-down takes them low) and a slave channel never moves. The ESP is the master there (TX only, stereo
    // 32-bit slots, s_headset_rate). Measured by ear (2026-12-05): the chip reads at its own fixed rate, near 44.1 kHz
    // (a 16 kHz stream plays fast and high, 48 kHz drops a piece every so often), and with the two clocks not locked
    // the sound stays hissy at any rate or slot width - the chip firmware's mode 2 expects to clock I2S itself. In
    // mode 1 the chip drives the clock and the ESP stays the slave. PlusHeadset closes this before any mode command
    // (releaseForModeSwitch), so the two never drive the pins together.
    const bool master = s_master.load();
    i2s_chan_config_t chan = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, master ? I2S_ROLE_MASTER : I2S_ROLE_SLAVE);
    chan.dma_desc_num = s_dma_blocks;
    chan.dma_frame_num = s_block_frames;
    chan.auto_clear_after_cb = true; // an underrun plays silence
    // Mode 2: TX only (the mic is not captured there), so the longer DMA costs no RX buffers.
    esp_err_t err = i2s_new_channel(&chan, &s_tx, master ? nullptr : &s_rx);
    if (err != ESP_OK) return err;
    i2s_event_callbacks_t cbs = {};
    cbs.on_send_q_ovf = OnTxUnderrun;
    i2s_channel_register_event_callback(s_tx, &cbs, nullptr);

    i2s_std_config_t std = {};
    std.clk_cfg.sample_rate_hz = master ? static_cast<uint32_t>(s_headset_rate.load()) : kRate;
    std.clk_cfg.clk_src = I2S_CLK_SRC_DEFAULT;
#if SOC_I2S_HW_VERSION_2
    std.clk_cfg.ext_clk_freq_hz = 0;
#endif
    std.clk_cfg.mclk_multiple = I2S_MCLK_MULTIPLE_256;
#if SOC_I2S_HW_VERSION_2
    if (!master) std.clk_cfg.bclk_div = 8; // slave: the driver's minimum (it sets 8 itself, with a warning)
#endif
    std.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(s_tx16 ? I2S_DATA_BIT_WIDTH_16BIT : I2S_DATA_BIT_WIDTH_32BIT,
                                                       I2S_SLOT_MODE_STEREO);
    std.gpio_cfg.mclk = I2S_GPIO_UNUSED;
    std.gpio_cfg.bclk = GPIO_NUM_42;
    std.gpio_cfg.ws = GPIO_NUM_43;
    std.gpio_cfg.dout = GPIO_NUM_44;
    std.gpio_cfg.din = GPIO_NUM_45;
    if ((err = i2s_channel_init_std_mode(s_tx, &std)) != ESP_OK) return err;
    if (s_rx && (err = i2s_channel_init_std_mode(s_rx, &std)) != ESP_OK) return err;
    // Silence queued before the clock starts, so TX never runs dry at the start.
    const size_t txBlockBytes = s_block_frames * (s_tx16 ? 2 * sizeof(int16_t) : 2 * sizeof(int32_t));
    memset(s_tx_buf, 0, txBlockBytes);
    for (int i = 0; i < s_dma_blocks; ++i) {
        size_t loaded = 0;
        i2s_channel_preload_data(s_tx, s_tx_buf, txBlockBytes, &loaded);
        if (loaded == 0) break;
    }
    if ((err = i2s_channel_enable(s_tx)) != ESP_OK) return err;
    return s_rx ? i2s_channel_enable(s_rx) : ESP_OK;
}

esp_err_t OpenOnce() {
    // xteink-pokemon: in mode 2 (PlusHeadset) the chip sends this I2S to the headset; only PlusHeadset changes modes.
    if (bt_uart::CurrentMode() != 2 && !bt_uart::Mode1Confirmed()) {
        bt_uart::Session uart(3000);
        if (!uart.ok()) return ESP_ERR_TIMEOUT;
        if (!uart.EnterMode1(2)) return ESP_ERR_NOT_FOUND;
    }
    const bool headset = bt_uart::CurrentMode() == 2;
    s_master.store(headset); // StartI2s reads it
    s_tx_paced.store(headset);
    s_block_frames = headset ? std::min(kMaxBlockFrames, s_headset_rate.load() * kMasterBlockMs / 1000) : kFrames;
    s_dma_blocks = headset ? kMasterDmaBlocks : kDmaBlocks;
    s_tx_underruns.store(0);
    s_tx16 = headset && s_headset_bits.load() == 16;
    const size_t block = s_block_frames * 2 * sizeof(int32_t);
    if (!headset) s_rx_buf = static_cast<int32_t*>(heap_caps_malloc(block, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    s_tx_buf = static_cast<int32_t*>(heap_caps_malloc(block, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    // FillTx pops a block of 16 kHz samples into it (a mode-2 block at 16 kHz is shorter than kFrames).
    s_mono = static_cast<int16_t*>(heap_caps_malloc(kFrames * sizeof(int16_t), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
    if ((!headset && !s_rx_buf) || !s_tx_buf || !s_mono || !s_capture.Alloc(kCaptureQueueSamples) || !s_play.Alloc(kQueueSamples))
        return ESP_ERR_NO_MEM;
    esp_err_t err = StartI2s();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "I2S start failed: %s", esp_err_to_name(err));
        return err;
    }
    if (s_done == nullptr) s_done = xSemaphoreCreateBinaryStatic(&s_done_storage);
    xSemaphoreTake(s_done, 0);
    s_stop.store(false);
    s_flush.store(false);
    s_blocks.store(0);
    s_rx_blocks.store(0);
    s_tx_frames.store(0);
    if (xTaskCreate(IoTask, "audio_io", 4096, nullptr, kTaskPriority, &s_task) != pdPASS) {
        s_task = nullptr;
        return ESP_ERR_NO_MEM;
    }
    // Mode 2: the preloaded silence (kDmaBlocks) goes first, then one more block proves the clock; the chip may need a
    // moment after AT+PP=1 (EchoPoint waits, then checks again before it reconnects).
    const int64_t deadline = esp_timer_get_time() + (headset ? kHeadsetClockMs : kNoClockMs) * 1000;
    while (s_blocks.load() == 0 && esp_timer_get_time() < deadline) vTaskDelay(pdMS_TO_TICKS(10));
#if CROSSINK_SERIAL_INPUT
    esp_rom_printf("[AUDIO] clock check (%s): %u blocks, rx %u, tx frames %u, music %d ms ago\n",
                   headset ? "headphones" : "speaker", static_cast<unsigned>(s_blocks.load()),
                   static_cast<unsigned>(s_rx_blocks.load()), static_cast<unsigned>(s_tx_frames.load()),
                   static_cast<int>(plus_headset::musicStartedMsAgo()));
#endif
    return s_blocks.load() > 0 ? ESP_OK : ESP_ERR_TIMEOUT;
}

} // namespace


bool open() {
    std::lock_guard<std::mutex> lock(s_api);
    s_volume.store(std::clamp<int>(SETTINGS.plusSpeakerVolume, 0, 100));
    if (s_open.load()) return true;
    const int64_t t0 = esp_timer_get_time();
    if (bt_uart::CurrentMode() == 2) {
        // The headset was just told to play (AT+PP=1): give the chip its moment before judging the clock.
        const int64_t dueUntil = esp_timer_get_time() + int64_t(kMusicDueWaitMs) * 1000;
        while (plus_headset::musicStartedMsAgo() == -2 && esp_timer_get_time() < dueUntil) vTaskDelay(pdMS_TO_TICKS(20));
        const int64_t sinceMs = plus_headset::musicStartedMsAgo();
        if (sinceMs >= 0 && sinceMs < kMusicSettleMs) vTaskDelay(pdMS_TO_TICKS(kMusicSettleMs - sinceMs));
    }
    esp_err_t err = OpenOnce();
    if (err == ESP_ERR_TIMEOUT && bt_uart::Mode1Confirmed() && bt_uart::CurrentMode() != 2) {
        // No I2S clock although mode 1 was set at boot: the chip may have
        // reset. Set the mode again once.
        ESP_LOGW(TAG, "no I2S clock: setting mode 1 again");
        Teardown();
        bt_uart::ForgetMode();
        err = OpenOnce();
    }
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "open failed: %s", esp_err_to_name(err));
        Teardown();
        return false;
    }
    s_open.store(true);
    ESP_LOGI(TAG, "open in %d ms (internal free %u)", static_cast<int>((esp_timer_get_time() - t0) / 1000),
             static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL)));
    return true;
}

void close() {
    std::lock_guard<std::mutex> lock(s_api);
    if (!s_open.load() && !s_task && !s_tx && !s_rx) return;
    const uint32_t underruns = s_tx_underruns.load();
    const bool master = s_master.load();
    Teardown();
    ESP_LOGI(TAG, "closed (TX underruns %u)", static_cast<unsigned>(underruns));
#if CROSSINK_SERIAL_INPUT
    if (master) esp_rom_printf("[AUDIO] headset stream closed: TX underruns %u\n", static_cast<unsigned>(underruns));
#else
    (void)master;
#endif
}

bool isOpen() {
    return s_open.load();
}

bool captureStart() {
    if (!s_open.load()) return false;
    s_capturing.store(false);
    s_capture.Drop();
    s_dropped.store(0);
    s_peak_left.store(0);
    s_peak_right.store(0);
    s_capturing.store(true);
    return true;
}

void captureStop() {
    if (!s_capturing.exchange(false)) return;
    // Which slot carries the microphone is the vendor's word; the log lets a
    // device test confirm it (speak: the left peak should be far higher).
    ESP_LOGI(TAG, "capture stopped: peak left %d right %d, dropped %u", s_peak_left.load(), s_peak_right.load(),
             static_cast<unsigned>(s_dropped.load()));
}

bool capturing() {
    return s_capturing.load();
}

size_t read(int16_t* dst, size_t samples, uint32_t timeout_ms) {
    if (!s_open.load() || !dst || samples == 0) return 0;
    const int64_t deadline = esp_timer_get_time() + int64_t(timeout_ms) * 1000;
    while (s_capture.Used() == 0) {
        if (!s_capturing.load() || esp_timer_get_time() >= deadline) return 0;
        vTaskDelay(pdMS_TO_TICKS(5));
    }
    return s_capture.Pop(dst, samples);
}

size_t captureDropped() {
    return s_dropped.load();
}

size_t write(const int16_t* src, size_t samples, uint32_t timeout_ms) {
    if (!s_open.load() || !src) return 0;
    // headphones or USB-C earbuds: the board's amplifier stays off
    SetPa(bt_uart::CurrentMode() != 2 && !plus_usb_audio::routing());
    const int64_t deadline = esp_timer_get_time() + int64_t(timeout_ms) * 1000;
    size_t done = 0;
    while (done < samples) {
        done += s_play.Push(src + done, samples - done);
        if (done == samples || esp_timer_get_time() >= deadline) break;
        vTaskDelay(pdMS_TO_TICKS(5));
    }
    return done;
}

size_t playPending() {
    return s_open.load() ? s_play.Used() : 0;
}

void playFlush() {
    if (s_open.load()) s_flush.store(true);
}

bool playFinish(uint32_t timeout_ms) {
    const int64_t deadline = esp_timer_get_time() + int64_t(timeout_ms) * 1000;
    bool drained = !s_open.load();
    while (!drained && esp_timer_get_time() < deadline) {
        drained = s_play.Used() == 0 && !s_flush.load() && esp_timer_get_time() >= s_played_until.load() &&
                  plus_usb_audio::bufferedMs() <= 20; // xteink-pokemon: USB-C earbuds' queue played out too
        if (!drained) vTaskDelay(pdMS_TO_TICKS(10));
    }
    SetPa(false);
    return drained;
}

int level() {
    int peak = s_peak_play.exchange(0);
    const int cap = s_peak_cap.exchange(0);
    if (peak == 0) peak = cap;
    if (peak <= 0) return 0;
    const float db = 20.0f * std::log10(static_cast<float>(peak) / 32767.0f); // -90 .. 0
    return std::clamp(static_cast<int>(std::lround((db + 60.0f) * 100.0f / 60.0f)), 0, 100);
}

void setVolume(int percent) {
    s_volume.store(std::clamp(percent, 0, 100));
}

int volume() {
    return s_volume.load();
}

void setHeadsetRate(int hz) {
    s_headset_rate.store(std::clamp(hz, 8000, 96000));
}

int headsetRate() {
    return s_headset_rate.load();
}

uint32_t txUnderruns() {
    return s_tx_underruns.load();
}

void setHeadsetBits(int bits) {
    s_headset_bits.store(bits == 16 ? 16 : 32);
}

int headsetBits() {
    return s_headset_bits.load();
}

void releaseForModeSwitch() {
    // open() may be waiting for the chip's UART, which the caller holds: never wait long for it.
    for (int i = 0; i < 50; ++i) {
        if (s_api.try_lock()) {
            if (s_open.load() || s_task || s_tx || s_rx) {
                Teardown();
                ESP_LOGI(TAG, "closed for a mode switch");
            }
            s_api.unlock();
            return;
        }
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    ESP_LOGW(TAG, "mode switch: audio busy, not closed");
}

void debugCounts(uint32_t& rxBlocks, uint32_t& txFrames, bool& txPaced) {
    rxBlocks = s_rx_blocks.load();
    txFrames = s_tx_frames.load();
    txPaced = s_tx_paced.load();
}

int stepVolume(int steps) {
    const int next = std::clamp(static_cast<int>(SETTINGS.plusSpeakerVolume) + steps * 10, 0, 100);
    SETTINGS.plusSpeakerVolume = static_cast<uint8_t>(next);
    SETTINGS.saveToFile();
    s_volume.store(next);
    return next;
}

// xteink-pokemon: the read path of CloudZao/Metalio-E-INK4-Plus panel_vcom.cc and bluetooth_audio.cc (MIT,
// Copyright (c) 2025 Shenzhen Xinzhi Future Technology Co., Ltd.), as inkdesk-metalio's metalio_vcom.cc ported it.
bool readPanelCalibration(PanelCalibration& out) {
    out = PanelCalibration{};
    bt_uart::Session uart(10000);
    if (!uart.ok()) {
        out.error = "uart busy";
        return false;
    }
    if (bt_uart::CurrentMode() == 2) {
        out.error = "headphones in use";
        return false;
    }
    // Vendor: up to 12 s for "SET MODE 1" (4 tries of ~2.7 s); once confirmed since boot it stays.
    if (!bt_uart::Mode1Confirmed() && !uart.EnterMode1(4)) {
        out.error = "no mode-1 reply";
        return false;
    }
    char reply[256] = {};
    // The chip firmware version, for the report only. "AT+GVER=V..." (an echo of the command carries no V).
    if (uart.Send("AT+GVER=1\r\n") && uart.WaitLine("AT+GVER=V", reply, sizeof(reply), 1000)) {
        snprintf(out.chipVersion, sizeof(out.chipVersion), "%s", reply + 8);
    }
    // The prefix with its comma: an echo of the command line never matches it.
    if (!uart.Send("AT+RDATA=470\r\n")) {
        out.error = "uart write";
        return false;
    }
    reply[0] = 0; // WaitLine fills it only with the matching or the ERROR / FAIL line
    if (!uart.WaitLine("AT+RDATA=470,", reply, sizeof(reply), 1800)) {
        out.error = reply[0] ? "chip said ERROR" : "no RDATA reply";
        ESP_LOGW(TAG, "panel record: %s%s%s", out.error, reply[0] ? ": " : "", reply);
        return false;
    }
    uint16_t mv = 0;
    if (!freeink::metalio_plus::parseBleChipVcomRecord(reply, mv, out.panel, sizeof(out.panel))) {
        out.error = "record invalid";
        ESP_LOGW(TAG, "panel record invalid: %s", reply);
        return false;
    }
    out.mv = mv;
    ESP_LOGI(TAG, "panel record: VCOM -%u mV, panel %s, chip %s", static_cast<unsigned>(mv), out.panel,
             out.chipVersion[0] ? out.chipVersion : "?");
    return true;
}

bool resetChipPower() {
    // The vendor's BT reset (epd_board_adapter_bt_power_reset, config.h POWER_BT_RESET_LOW_MS 3000,
    // POWER_DISCHARGE_MOTOR_PULSE_MS 3000, POWER_RAIL_SETTLE_MS 80): amplifier and motor off, the shared rail (P1.4)
    // low with the motor on to drain it, the rail back, a settle. The rail also feeds the 4G module and the panel's
    // TPS start, so no scan may run meanwhile.
    namespace mp = freeink::metalio_plus;
    close();
    bt_uart::Session uart(5000);
    if (!uart.ok()) return false;
    epd_scan_lock();
    bool ok = mp::setOutput(mp::PIN_AMP_ENABLE, false) && mp::setOutput(mp::PIN_RADIO_POWER, false);
    if (ok) {
        mp::setOutput(mp::PIN_MOTOR, true);
        vTaskDelay(pdMS_TO_TICKS(3000));
        mp::setOutput(mp::PIN_MOTOR, false);
    }
    ok = mp::setOutput(mp::PIN_RADIO_POWER, true) && ok;
    vTaskDelay(pdMS_TO_TICKS(80));
    epd_scan_unlock();
    bt_uart::ForgetMode();
    ESP_LOGW(TAG, "chip power reset %s", ok ? "done" : "failed");
    return ok;
}

} // namespace plusaudio

#else  // not the Plus

namespace plusaudio {
bool available() { return false; }
bool open() { return false; }
void close() {}
bool isOpen() { return false; }
bool captureStart() { return false; }
void captureStop() {}
size_t read(int16_t*, size_t, uint32_t) { return 0; }
size_t write(const int16_t*, size_t, uint32_t) { return 0; }
size_t playPending() { return 0; }
void playFlush() {}
bool playFinish(uint32_t) { return true; }
int level() { return 0; }
void setVolume(int) {}
int volume() { return 0; }
void releaseForModeSwitch() {}
void setHeadsetRate(int) {}
uint32_t txUnderruns() { return 0; }
void setHeadsetBits(int) {}
int headsetBits() { return 0; }
int headsetRate() { return 0; }
void debugCounts(uint32_t& rxBlocks, uint32_t& txFrames, bool& txPaced) {
  rxBlocks = txFrames = 0;
  txPaced = false;
}
int stepVolume(int) { return 0; }
bool resetChipPower() { return false; }
bool readPanelCalibration(PanelCalibration& out) {
  out = PanelCalibration{};
  out.error = "not a Metalio Plus";
  return false;
}
}  // namespace plusaudio

#endif
