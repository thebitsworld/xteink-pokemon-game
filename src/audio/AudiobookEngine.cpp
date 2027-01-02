#include "AudiobookEngine.h"

#if CROSSINK_AUDIOBOOK

#include <Arduino.h>
#include <HalStorage.h>
#include <Logging.h>
#include <Mp3Reader.h>

#include <algorithm>
#include <memory>
#include <new>

#include "audio/AudiobookFileSource.h"

#if FREEINK_DEVICE_METALIO_PLUS && !defined(SIMULATOR)
#include <PcmPipeline.h>
#include <esp_heap_caps.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <freertos/task.h>
#include <minimp3.h>

#include "audio/SpeakerFeed.h"
#include "platform/PlusAudio.h"
#include "platform/PlusAutoOutput.h"
#if CROSSINK_TTS
#include "audio/ReadAloudService.h"
#endif
#endif

namespace audiobook {

uint32_t probeMp3LengthMs(const std::string& path) {
  FileSource source;
  if (!source.open(path)) return 0;
  CachedReader cache;
  if (!cache.init(&source, 4096)) return 0;
  Mp3Reader reader;
  if (!reader.open(cache)) return 0;
  const uint64_t ms = reader.durationMs();
  return ms > UINT32_MAX ? UINT32_MAX : static_cast<uint32_t>(ms);
}

AudiobookEngine::~AudiobookEngine() {
  end();
#if FREEINK_DEVICE_METALIO_PLUS && !defined(SIMULATOR)
  // A task that did not stop still uses the mutex (and this object): leave them.
  if (commandMutex_ && !taskAlive_.load()) vSemaphoreDelete(static_cast<SemaphoreHandle_t>(commandMutex_));
#endif
}

void AudiobookEngine::fail(const EngineError error) {
  error_ = error;
  state_ = EngineState::Error;
}

#if FREEINK_DEVICE_METALIO_PLUS && !defined(SIMULATOR)

// ============================================================================ the Plus: real playback
namespace {
constexpr uint32_t TASK_STACK = 24 * 1024;  // in PSRAM: minimp3 keeps ~16 KB of scratch on the stack
constexpr uint32_t OPENER_STACK = 6 * 1024;  // internal RAM: plusaudio::open() (UART, I2S set-up)
constexpr UBaseType_t TASK_PRIORITY = 5;
constexpr BaseType_t AUDIO_CORE = 0;
constexpr size_t READ_WINDOW = 16 * 1024;
constexpr size_t OUT_CHUNK = 1024;
// The speaker's queue is kept about this full (plusaudio holds 4 s): it rides over card stalls and a decoder held up
// by the UI (menus and panel refreshes while it plays at x2 left the output dry for up to ~750 ms with 1 s here).
constexpr size_t QUEUE_TARGET = plusaudio::kRate * 3;
constexpr size_t MARKS = 1024;  // ~26 s of MP3 frames: more than the queue (at up to x3) plus Sonic's buffer
constexpr unsigned long STOP_WAIT_MS = 3000;
constexpr unsigned long OPENER_WAIT_MS = 4000;

// Where an MP3 frame's sound starts in the stream of samples sent to the speaker.
struct Mark {
  uint32_t byte;
  uint32_t ms;
  uint64_t outAt;
};

template <typename T>
T* psramAlloc(const size_t count) {
  return static_cast<T*>(heap_caps_malloc(count * sizeof(T), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
}
}  // namespace

void AudiobookEngine::begin(std::vector<std::string> chapterPaths, const uint16_t chapter, const uint32_t positionMs,
                            const uint64_t positionByte) {
  end();
  paths_ = std::move(chapterPaths);
  const uint16_t c = paths_.empty() ? 0 : std::min<uint16_t>(chapter, static_cast<uint16_t>(paths_.size() - 1));
  chapter_ = c;
  positionMs_ = positionMs;
  positionByte_ = positionByte > UINT32_MAX ? 0 : static_cast<uint32_t>(positionByte);
  chapterMs_ = 0;
  error_ = EngineError::None;
  state_ = EngineState::Idle;
  chapterStopped_ = false;
  wantPlaying_ = false;
  if (paths_.empty()) return;
  if (!commandMutex_) commandMutex_ = xSemaphoreCreateMutex();
  if (!commandMutex_ || !startTask()) {
    fail(EngineError::Memory);
    return;
  }
  postCommand(c, positionMs, positionByte_.load());
}

bool AudiobookEngine::startTask() {
  quit_ = false;
  taskAlive_ = true;
  TaskHandle_t handle = nullptr;
  if (xTaskCreatePinnedToCoreWithCaps(taskEntry, "abook_dec", TASK_STACK, this, TASK_PRIORITY, &handle, AUDIO_CORE,
                                      MALLOC_CAP_SPIRAM) != pdPASS) {
    taskAlive_ = false;
    LOG_ERR("ABK", "Could not start the decode task");
    return false;
  }
  task_ = handle;
  return true;
}

void AudiobookEngine::postCommand(const uint16_t chapter, const uint32_t ms, const uint32_t byte) {
  auto mutex = static_cast<SemaphoreHandle_t>(commandMutex_);
  if (!mutex) return;
  xSemaphoreTake(mutex, portMAX_DELAY);
  command_ = Command{chapter, ms, byte};
  commandGen_++;
  xSemaphoreGive(mutex);
  chapter_ = chapter;
  positionMs_ = ms;
  positionByte_ = byte;
}

void AudiobookEngine::end() {
  wantPlaying_ = false;
  quit_ = true;
  unsigned long start = millis();
  while (taskAlive_.load() && millis() - start < STOP_WAIT_MS) delay(10);
  if (taskAlive_.load()) LOG_ERR("ABK", "The decode task did not stop");
  start = millis();
  if (openerAlive_.load()) plusaudio::cancelOpen();  // it may be waiting for the headphones' retry rounds
  while (openerAlive_.load() && millis() - start < OPENER_WAIT_MS) delay(10);
  if (speakerReady_.load() && speakerOpened_) {
    plusaudio::playFlush();
    plusaudio::playFinish(100);
    plusaudio::close();
  }
  speakerReady_ = false;
  speakerFailed_ = false;
  speakerOpened_ = false;
  keepOutput_ = false;
  task_ = nullptr;
  if (state_.load() == EngineState::Playing || state_.load() == EngineState::Starting) state_ = EngineState::Paused;
}

void AudiobookEngine::openerEntry(void* self) {
  auto* engine = static_cast<AudiobookEngine*>(self);
  // USB-C earbuds or the saved Bluetooth headphones when they are there (owner, 2026-12-06), else the speaker.
  if (plus_auto_output::open(!engine->keepOutput_.load(), engine->quit_)) {
    engine->speakerReady_ = true;
  } else {
    engine->speakerFailed_ = true;
  }
  engine->openerAlive_ = false;
  vTaskDelete(nullptr);
}

void AudiobookEngine::play() {
  if (paths_.empty() || !taskAlive_.load()) return;
  const EngineState s = state_.load();
  if (s == EngineState::Playing || s == EngineState::Starting) return;
  if (s == EngineState::Finished) seekTo(0, 0);  // a finished book starts again
  error_ = EngineError::None;
  if (!speakerReady_.load()) {
    // Read aloud and the AI use the same speaker; they close it when they are done.
    bool busy = plusaudio::isOpen();
#if CROSSINK_TTS
    busy = busy || READ_ALOUD.isActive();
#endif
    if (busy) {
      fail(EngineError::Busy);
      return;
    }
    if (!openerAlive_.load()) {
      speakerFailed_ = false;
      openerAlive_ = true;
      speakerOpened_ = true;
      if (xTaskCreatePinnedToCore(openerEntry, "abook_open", OPENER_STACK, this, TASK_PRIORITY, nullptr,
                                  AUDIO_CORE) != pdPASS) {
        openerAlive_ = false;
        speakerOpened_ = false;
        fail(EngineError::Memory);
        return;
      }
    }
    state_ = EngineState::Starting;
    return;
  }
  wantPlaying_ = true;
  state_ = EngineState::Playing;
}

void AudiobookEngine::pause() {
  wantPlaying_ = false;
  const EngineState s = state_.load();
  if (s == EngineState::Playing || s == EngineState::Starting) state_ = EngineState::Paused;
}

void AudiobookEngine::seekTo(const uint16_t chapter, uint32_t positionMs) {
  if (paths_.empty()) return;
  const uint16_t c = std::min<uint16_t>(chapter, static_cast<uint16_t>(paths_.size() - 1));
  if (c == chapter_.load() && chapterMs_.load() > 0 && positionMs >= chapterMs_.load()) {
    positionMs = chapterMs_.load() > 1000 ? chapterMs_.load() - 1000 : 0;
  }
  if (state_.load() == EngineState::Finished) state_ = EngineState::Paused;
  postCommand(c, positionMs, 0);
}

void AudiobookEngine::setSpeed(const float speed) { speed_ = speed; }

void AudiobookEngine::tick() {
  if (state_.load() == EngineState::Starting) {
    const bool opening = openerAlive_.load();  // read first: the opener clears it last
    if (speakerReady_.load()) {
      wantPlaying_ = true;
      state_ = EngineState::Playing;
    } else if (speakerFailed_.load()) {
      speakerOpened_ = false;
      fail(EngineError::Output);
    } else if (!opening) {
      pause();  // opened, and closed again before this look
    }
  } else if (state_.load() == EngineState::Playing && !speakerReady_.load()) {
    pause();  // the output closed under the task
  }
}

void AudiobookEngine::taskEntry(void* self) {
  auto* engine = static_cast<AudiobookEngine*>(self);
  engine->taskLoop();
  engine->taskAlive_ = false;
  // A short-lived ESP-IDF helper task deletes this one and frees its PSRAM stack.
  vTaskDeleteWithCaps(nullptr);
}

void AudiobookEngine::taskLoop() {
  // Scoped so every destructor runs before the task deletes itself.
  mp3dec_t* dec = psramAlloc<mp3dec_t>(1);
  uint8_t* frame = psramAlloc<uint8_t>(MAX_MP3_FRAME_BYTES);
  int16_t* pcm = psramAlloc<int16_t>(MINIMP3_MAX_SAMPLES_PER_FRAME);
  int16_t* out = psramAlloc<int16_t>(OUT_CHUNK);
  Mark* marks = psramAlloc<Mark>(MARKS);
  std::unique_ptr<PcmPipeline> pipeline(new (std::nothrow) PcmPipeline());
  std::unique_ptr<FileSource> source(new (std::nothrow) FileSource());
  std::unique_ptr<CachedReader> cache(new (std::nothrow) CachedReader());
  std::unique_ptr<Mp3Reader> reader(new (std::nothrow) Mp3Reader());
  const bool allocated = dec && frame && pcm && out && marks && pipeline && source && cache && reader &&
                         cache->init(source.get(), READ_WINDOW);
  if (!allocated) {
    LOG_ERR("ABK", "OOM: decoder buffers");
    fail(EngineError::Memory);
  }

  bool trackOpen = false;
  uint16_t ch = 0;
  uint32_t appliedGen = 0;
  bool outputting = false;  // samples sent since the last flush
  uint64_t outCount = 0;    // samples taken out of the pipeline since the last seek
  size_t markHead = 0, markCount = 0;
  bool trackEnded = false;
  bool pipelineFinished = false;
  float appliedSpeed = speed_.load();
  int badFrames = 0;
  Mark last{};  // the frame heard at the last look
  bool lastKnown = false;

  const auto resetStream = [&] {
    markHead = markCount = 0;
    lastKnown = false;
    outCount = 0;
    trackEnded = false;
    pipelineFinished = false;
    badFrames = 0;
    mp3dec_init(dec);
    if (pipeline->sourceRate() != 0) pipeline->reset();
  };
  const auto openChapter = [&](const uint16_t c) -> bool {
    trackOpen = false;
    source->close();
    cache->invalidate();
    if (c >= paths_.size() || !source->open(paths_[c]) || !reader->open(*cache)) {
      LOG_ERR("ABK", "Cannot read chapter %u", static_cast<unsigned>(c));
      return false;
    }
    trackOpen = true;
    ch = c;
    chapter_ = c;
    const uint64_t length = reader->durationMs();
    chapterMs_ = length > UINT32_MAX ? UINT32_MAX : static_cast<uint32_t>(length);
    return true;
  };
  // What the listener hears now: the newest frame whose sound has reached the speaker, which has `pending` to play.
  const auto look = [&](const size_t pending) {
    if (markCount == 0) return;
    const uint64_t heardOut = outCount > pending ? outCount - pending : 0;
    const Mark* best = &marks[markHead];
    for (size_t i = markCount; i-- > 0;) {
      const Mark& m = marks[(markHead + i) % MARKS];
      if (m.outAt <= heardOut) {
        best = &m;
        break;
      }
    }
    const uint64_t extraOut = heardOut > best->outAt ? heardOut - best->outAt : 0;
    positionMs_ =
        best->ms + static_cast<uint32_t>(static_cast<float>(extraOut) * appliedSpeed * 1000.0f / plusaudio::kRate);
    positionByte_ = best->byte;
    last = *best;
    lastKnown = true;
  };
  // Back to the frame heard last (none yet: the first one on its way), from which the sound goes on.
  const auto rewindToHeard = [&] {
    if (markCount > 0) {
      const Mark at = lastKnown ? last : marks[markHead];
      positionMs_ = at.ms;
      positionByte_ = at.byte;
      reader->seekToByte(at.byte, at.ms);
    }
    resetStream();
    outputting = false;
  };

  speaker::StallWatch stall;
  while (allocated && !quit_.load()) {
    // Read before the look at isOpen(): a stream still open then had this much to play, a closed one tells 0.
    const size_t pending = plusaudio::playPending();
    if (speakerReady_.load() && !plusaudio::isOpen()) {
      // The output was changed or lost (PlusAudio's releaseForModeSwitch). tick() says Paused.
      LOG_INF("ABK", "The output closed under the book: paused");
      if (outputting && commandGen_.load() == appliedGen) rewindToHeard();  // else a seek says where
      keepOutput_ = true;
      speakerReady_ = false;
      continue;
    }
    if (stall.stalled(pending, millis())) {
      LOG_ERR("ABK", "The output plays nothing any more");
      plusaudio::close();
      continue;
    }

    // --- a seek or a chapter jump
    const uint32_t gen = commandGen_.load();
    if (gen != appliedGen) {
      Command cmd;
      xSemaphoreTake(static_cast<SemaphoreHandle_t>(commandMutex_), portMAX_DELAY);
      cmd = command_;
      appliedGen = commandGen_.load();
      xSemaphoreGive(static_cast<SemaphoreHandle_t>(commandMutex_));
      if (outputting) {
        plusaudio::playFlush();
        outputting = false;
      }
      if ((!trackOpen || cmd.chapter != ch) && !openChapter(cmd.chapter)) {
        wantPlaying_ = false;
        fail(EngineError::File);
        continue;
      }
      uint64_t actual = cmd.ms;
      bool ok = cmd.byte != 0 ? reader->seekToByte(cmd.byte, cmd.ms) : reader->seekMs(cmd.ms, actual);
      if (!ok) {
        actual = 0;
        reader->seekMs(0, actual);
      }
      resetStream();
      positionMs_ = static_cast<uint32_t>(actual);
      positionByte_ = cmd.byte;
      continue;
    }

    // --- paused (or the speaker not open yet)
    if (!wantPlaying_.load() || !speakerReady_.load() || !trackOpen) {
      if (outputting) {
        // Stop at what was heard and restart from that frame on resume.
        look(pending);
        plusaudio::playFlush();
        plusaudio::playFinish(50);
        rewindToHeard();
      }
      vTaskDelay(pdMS_TO_TICKS(20));
      continue;
    }

    look(pending);
    if (pending >= QUEUE_TARGET) {
      vTaskDelay(pdMS_TO_TICKS(20));
      continue;
    }

    // --- speed change
    const float speed = speed_.load();
    if (speed != appliedSpeed) {
      appliedSpeed = speed;
      pipeline->setSpeed(speed);
    }

    // --- what the pipeline has ready goes to the speaker
    const size_t ready = pipeline->sourceRate() != 0 ? pipeline->read(out, OUT_CHUNK) : 0;
    if (ready > 0) {
      outCount += speaker::writeAll(
          out, ready, [](const int16_t* samples, const size_t n) { return plusaudio::write(samples, n, 50); },
          plusaudio::isOpen,
          [&] { return !quit_.load() && commandGen_.load() == appliedGen && wantPlaying_.load(); });
      outputting = true;  // also when none went in: they are out of the pipeline
      continue;
    }

    // --- end of the chapter: play out, then the next one
    if (trackEnded) {
      if (!pipelineFinished && pipeline->sourceRate() != 0) {
        pipeline->finish();
        pipelineFinished = true;
        continue;
      }
      if (pending > 0) {
        vTaskDelay(pdMS_TO_TICKS(10));
        continue;
      }
      if (static_cast<size_t>(ch) + 1 >= paths_.size()) {
        positionMs_ = chapterMs_.load();
        wantPlaying_ = false;
        plusaudio::playFinish(50);
        outputting = false;
        state_ = EngineState::Finished;
        LOG_INF("ABK", "Book finished");
        // Stay here until a command moves the place.
        while (!quit_.load() && commandGen_.load() == appliedGen && plusaudio::isOpen()) vTaskDelay(pdMS_TO_TICKS(50));
        continue;
      }
      if (!openChapter(static_cast<uint16_t>(ch + 1))) {
        wantPlaying_ = false;
        fail(EngineError::File);
        continue;
      }
      resetStream();
      positionMs_ = 0;
      positionByte_ = 0;
      if (stopAtChapterEnd_.load()) {
        wantPlaying_ = false;
        plusaudio::playFinish(50);
        outputting = false;
        state_ = EngineState::Paused;
        chapterStopped_ = true;
      }
      continue;
    }

    // --- one frame: read, decode, into the pipeline
    uint64_t startMs = 0, frameByte = 0;
    const int len = reader->nextFrame(frame, MAX_MP3_FRAME_BYTES, startMs, frameByte);
    if (len <= 0) {
      if (len < 0) LOG_ERR("ABK", "Chapter %u: read error or lost sync, skipping to its end", static_cast<unsigned>(ch));
      trackEnded = true;
      continue;
    }
    mp3dec_frame_info_t info = {};
    const int samples = mp3dec_decode_frame(dec, frame, len, pcm, &info);
    if (samples <= 0 || info.channels <= 0) {
      // The first frames after a seek may lack bit-reservoir data.
      if (++badFrames > 200) trackEnded = true;
      continue;
    }
    badFrames = 0;
    if (static_cast<uint32_t>(info.hz) != pipeline->sourceRate()) {
      if (!pipeline->configure(static_cast<uint32_t>(info.hz), appliedSpeed)) {
        LOG_ERR("ABK", "OOM: speed pipeline");
        wantPlaying_ = false;
        fail(EngineError::Memory);
        continue;
      }
    }
    Mark& mark = marks[(markHead + markCount) % MARKS];
    mark = Mark{static_cast<uint32_t>(frameByte), static_cast<uint32_t>(startMs), outCount + pipeline->available()};
    if (markCount < MARKS) {
      markCount++;
    } else {
      markHead = (markHead + 1) % MARKS;
    }
    pipeline->write(pcm, static_cast<size_t>(samples), static_cast<uint8_t>(info.channels));
  }

  if (outputting) {
    plusaudio::playFlush();
    plusaudio::playFinish(50);
  }
  reader.reset();
  cache.reset();
  source.reset();
  pipeline.reset();
  heap_caps_free(dec);
  heap_caps_free(frame);
  heap_caps_free(pcm);
  heap_caps_free(out);
  heap_caps_free(marks);
}

#else

// ============================================================================ elsewhere: a silent clock
void AudiobookEngine::begin(std::vector<std::string> chapterPaths, const uint16_t chapter, const uint32_t positionMs,
                            const uint64_t positionByte) {
  paths_ = std::move(chapterPaths);
  chapter_ = paths_.empty() ? 0 : std::min<uint16_t>(chapter, static_cast<uint16_t>(paths_.size() - 1));
  positionMs_ = positionMs;
  positionByte_ = positionByte > UINT32_MAX ? 0 : static_cast<uint32_t>(positionByte);
  error_ = EngineError::None;
  state_ = EngineState::Idle;
  loadChapterLength();
}

void AudiobookEngine::end() {
  if (state_.load() == EngineState::Playing) state_ = EngineState::Paused;
}

void AudiobookEngine::loadChapterLength() {
  const uint16_t c = chapter_.load();
  chapterMs_ = c < paths_.size() ? probeMp3LengthMs(paths_[c]) : 0;
  if (chapterMs_.load() == 0) LOG_ERR("ABK", "Cannot read the length of chapter %u", static_cast<unsigned>(c));
}

void AudiobookEngine::play() {
  if (paths_.empty()) return;
  if (state_.load() == EngineState::Finished) seekTo(0, 0);
  error_ = EngineError::None;
  lastTickMs_ = millis();
  subMs_ = 0;
  state_ = EngineState::Playing;
}

void AudiobookEngine::pause() {
  if (state_.load() == EngineState::Playing) state_ = EngineState::Paused;
}

void AudiobookEngine::seekTo(const uint16_t chapter, uint32_t positionMs) {
  if (paths_.empty()) return;
  const uint16_t c = std::min<uint16_t>(chapter, static_cast<uint16_t>(paths_.size() - 1));
  if (c != chapter_.load()) {
    chapter_ = c;
    loadChapterLength();
  }
  if (chapterMs_.load() > 0 && positionMs >= chapterMs_.load()) {
    positionMs = chapterMs_.load() > 1000 ? chapterMs_.load() - 1000 : 0;
  }
  positionMs_ = positionMs;
  positionByte_ = 0;
  if (state_.load() == EngineState::Finished) state_ = EngineState::Paused;
}

void AudiobookEngine::setSpeed(const float speed) { speed_ = speed; }

void AudiobookEngine::tick() {
  if (state_.load() != EngineState::Playing) return;
  const unsigned long now = millis();
  const unsigned long elapsed = now - lastTickMs_;
  lastTickMs_ = now;
  const uint64_t advance = static_cast<uint64_t>(elapsed) * static_cast<uint64_t>(speed_.load() * 1000.0f) + subMs_;
  subMs_ = static_cast<uint32_t>(advance % 1000);
  uint64_t position = positionMs_.load() + advance / 1000;
  const uint32_t length = chapterMs_.load();
  if (length == 0 || position < length) {
    positionMs_ = static_cast<uint32_t>(position);
    return;
  }
  if (static_cast<size_t>(chapter_.load()) + 1 >= paths_.size()) {
    positionMs_ = length;
    state_ = EngineState::Finished;
    return;
  }
  chapter_ = static_cast<uint16_t>(chapter_.load() + 1);
  loadChapterLength();
  positionMs_ = 0;
  positionByte_ = 0;
  if (stopAtChapterEnd_.load()) {
    state_ = EngineState::Paused;
    chapterStopped_ = true;
  }
}

#endif

}  // namespace audiobook

#endif  // CROSSINK_AUDIOBOOK
