#include "ai_audio.h"

#if CROSSINK_AI
#include "ai_provider.h"  // CROSSINK_AI_SPEAK
#endif

#if CROSSINK_AI && CROSSINK_AI_SPEAK

#include <algorithm>
#include <cstring>

#include <esp_heap_caps.h>
#include <esp_log.h>
#include <freertos/FreeRTOS.h>
#include <freertos/idf_additions.h>
#include <freertos/task.h>

#include "audio/SpeakerFeed.h"
#include "platform/PlusAudio.h"
#include "platform/PlusAutoOutput.h"
#if CROSSINK_AUDIOBOOK
#include "activities/audiobook/AudiobookPower.h"
#endif

#define TAG "AiAudio"

PcmRing::PcmRing(size_t capacity_samples) : cap_(capacity_samples) {
    buf_ = static_cast<int16_t*>(heap_caps_malloc(cap_ * sizeof(int16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (buf_ == nullptr) cap_ = 0;
}

PcmRing::~PcmRing() { heap_caps_free(buf_); }

size_t PcmRing::Push(const int16_t* pcm, size_t n) {
    std::lock_guard<std::mutex> lock(mu_);
    n = std::min(n, cap_ - size_);
    for (size_t done = 0; done < n;) {
        const size_t tail = (head_ + size_) % cap_;
        const size_t run = std::min(n - done, cap_ - tail);
        memcpy(buf_ + tail, pcm + done, run * sizeof(int16_t));
        size_ += run;
        done += run;
    }
    return n;
}

size_t PcmRing::Pop(int16_t* out, size_t max) {
    std::lock_guard<std::mutex> lock(mu_);
    const size_t n = std::min(max, size_);
    for (size_t done = 0; done < n;) {
        const size_t run = std::min(n - done, cap_ - head_);
        memcpy(out + done, buf_ + head_, run * sizeof(int16_t));
        head_ = (head_ + run) % cap_;
        size_ -= run;
        done += run;
    }
    return n;
}

size_t PcmRing::Size() const {
    std::lock_guard<std::mutex> lock(mu_);
    return size_;
}

size_t PcmRing::Room() const {
    std::lock_guard<std::mutex> lock(mu_);
    return cap_ - size_;
}

void PcmRing::Clear() {
    std::lock_guard<std::mutex> lock(mu_);
    head_ = size_ = 0;
}

AiSpeaker::~AiSpeaker() { Stop(); }

bool AiSpeaker::Start(PcmRing* ring) {
    Stop();
#if CROSSINK_AUDIOBOOK
    audiobook::releaseSpeaker();  // runs on the app's task: an audiobook playing in the background pauses first
#endif
    ring_ = ring;
    finish_ = false;
    stop_ = false;
    paused_ = false;
    failed_ = false;
    running_ = true;
    TaskHandle_t t = nullptr;
    if (xTaskCreateWithCaps(&AiSpeaker::Task, "ai_speaker", 6144, this, 6, &t, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) != pdPASS) {
        running_ = false;
        failed_ = true;
        return false;
    }
    task_ = t;
    return true;
}

void AiSpeaker::Stop() {
    if (task_ == nullptr) return;
    stop_ = true;
    while (running_.load()) vTaskDelay(pdMS_TO_TICKS(10));
    vTaskDeleteWithCaps(static_cast<TaskHandle_t>(task_));
    task_ = nullptr;
}

void AiSpeaker::Task(void* arg) {
    auto* self = static_cast<AiSpeaker*>(arg);
    constexpr size_t kQueueTarget = plusaudio::kRate * 2;  // the answer screen redraws only with a second queued
    auto* kept = static_cast<int16_t*>(
        heap_caps_malloc((kQueueTarget + 480) * sizeof(int16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    speaker::Feed feed;  // what the ring gave and was not heard yet
    feed.begin(kept, kQueueTarget + 480);
    // xteink-pokemon: USB-C earbuds or the saved Bluetooth headphones when they are there, else the speaker; at the
    // start, while the first sentence is still being fetched (the ring holds 90 s). Not in this task: its stack is in
    // PSRAM, and the saved headphones are in NVS.
    bool open = kept != nullptr && plus_auto_output::openFromTask(true, self->stop_);
    if (!open) self->failed_ = true;
    int16_t frame[480];
    speaker::StallWatch stall;
    while (open && !self->stop_.load()) {
        const size_t pending = plusaudio::playPending();
        if (!plusaudio::isOpen()) {
            ESP_LOGW(TAG, "the output closed under the answer: paused");
            feed.lost();
            self->playing_ = false;
            self->paused_ = true;
            while (self->paused_.load() && !self->stop_.load()) vTaskDelay(pdMS_TO_TICKS(20));
            open = plus_auto_output::openFromTask(false, self->stop_);
            if (!open) self->failed_ = true;
            continue;
        }
        if (stall.stalled(pending, static_cast<uint32_t>(esp_timer_get_time() / 1000))) {
            ESP_LOGW(TAG, "the output plays nothing any more");
            plusaudio::close();
            continue;
        }
        feed.heard(pending);
        self->playing_ = pending > 0;
        if (feed.waiting() == 0) feed.push(frame, self->ring_->Pop(frame, std::min<size_t>(480, feed.room())));
        const int16_t* pcm = nullptr;
        const size_t n = pending < kQueueTarget ? feed.next(pcm) : 0;
        if (n > 0) {
            const size_t sent = plusaudio::write(pcm, n, 100);
            feed.sent(sent);
            if (sent > 0) continue;
        } else if (self->finish_.load() && pending == 0 && feed.waiting() == 0 && self->ring_->Size() == 0) {
            break;
        }
        vTaskDelay(pdMS_TO_TICKS(20));
    }
    if (open) {
        if (self->stop_.load()) plusaudio::playFlush();
        plusaudio::playFinish(200);
        plusaudio::close();
    }
    heap_caps_free(kept);
    self->playing_ = false;
    self->running_ = false;
    vTaskSuspend(nullptr); // deleted by Stop()
}

#endif  // CROSSINK_AI && CROSSINK_AI_SPEAK
