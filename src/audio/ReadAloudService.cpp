#include "ReadAloudService.h"

#if CROSSINK_TTS && !defined(SIMULATOR)  // the simulator: src/simulator/SimReadAloudService.cpp

#include <Arduino.h>
#include <HalPowerManager.h>
#include <HalStorage.h>
#include <Logging.h>
#include <PcmPipeline.h>
#include <esp_heap_caps.h>
#include <esp_timer.h>
#include <freertos/semphr.h>
#include <freertos/task.h>
#include <vtts.h>
#include <vtts_lex.h>
#include <vtts_par.h>
#include <vtts_runtime.h>
#include <vtts_text.h>

#include <algorithm>
#include <cstring>

#include "audio/SpeakerFeed.h"
#include "platform/PlusAudio.h"
#include "platform/PlusAutoOutput.h"
#include "platform/PlusHeadset.h"
#if CROSSINK_AUDIOBOOK
#include "activities/audiobook/AudiobookPower.h"
#endif

namespace readaloud {
namespace {

// --- voices (EchoPoint's release zip puts them in /voices/ on the card) ---
constexpr const char* LEXICON_FILE = "/voices/lex_en.bin";

enum class TextMode : uint8_t { En, Vi, Auto };

struct VoiceInfo {
  const char* file;
  float calibration;  // engine length scale that sounds like normal speed
  float gainDb;       // makeup gain: the voices differ in loudness
  TextMode mode;
};

constexpr VoiceInfo VOICES[VOICE_COUNT] = {
    {"/voices/vtts-en-nuen-s-v0.11.q8.vtts", 1.49f, 12.5f, TextMode::En},
    {"/voices/vtts-en-nuen-m-v0.11.q8.vtts", 1.47f, 11.0f, TextMode::En},
    {"/voices/vtts-vien-nu10-s-v0.11.q8.vtts", 1.00f, 4.8f, TextMode::Vi},
    {"/voices/vtts-vien-nu10-m-v0.11.q8.vtts", 1.00f, 4.0f, TextMode::Vi},
    {"/voices/vtts-vien-nuen-s-v0.13.q8.vtts", 1.00f, -4.0f, TextMode::Auto},
    {"/voices/vtts-vien-nuen-m-v0.13.q8.vtts", 1.00f, -4.0f, TextMode::Auto},
};

const char* textModeName(const TextMode mode) {
  switch (mode) {
    case TextMode::En:
      return "en";
    case TextMode::Vi:
      return "vi";
    case TextMode::Auto:
      break;
  }
  return "auto";
}

// The Vietnamese-only voices (token set v1) have no English words to look up.
bool needsLexicon(const VoiceId voice) { return VOICES[static_cast<uint8_t>(voice)].mode != TextMode::Vi; }

// --- engine ---
constexpr uint32_t SAMPLE_RATE = plusaudio::kRate;
constexpr int STREAM_IDS = VTTS_TEXT_MAX_IDS;
constexpr int CHUNK_FRAMES = 128;
constexpr int FIRST_CHUNK_FRAMES = 12;  // a short first chunk starts the sound sooner
constexpr uint32_t ENGINE_GAP_MS = VTTS_CHUNK_GAP_MS;
constexpr size_t SLOT_COUNT = 8;
constexpr size_t SLOT_BYTES = 1700;
// Utterance text is cut at this many bytes, on a code point boundary.
constexpr size_t SLOT_TEXT_BYTES = SLOT_BYTES - 16;
constexpr size_t SAMPLES_PER_MESSAGE = 512;
// About 6 s of 16 kHz audio plus message headers.
constexpr size_t MESSAGE_BYTES = 200 * 1024;
constexpr size_t PREBUFFER_SAMPLES = SAMPLE_RATE;  // 1 s
// Size of the arena vtts_stream_arena_bytes() asks for, per model size, reserved before the model is read; the
// exact value is known only once the model is parsed.
constexpr size_t ARENA_RESERVE_S = 1300 * 1024;
constexpr size_t ARENA_RESERVE_M = 1700 * 1024;
constexpr size_t MODEL_M_THRESHOLD = 2 * 1024 * 1024;

// --- memory gates ---
constexpr size_t MIN_INTERNAL_FREE = 32 * 1024;
constexpr size_t MIN_INTERNAL_LARGEST = 12 * 1024;
constexpr size_t PSRAM_MARGIN = 256 * 1024;
constexpr size_t FAST_SCRATCH_BYTES = 40 * 1024;
constexpr size_t FAST_SCRATCH_RESERVE = 48 * 1024;  // internal RAM left after the fast scratch

// --- speaker ---
// plusaudio's queue is kept this full (0.4 s): enough to ride over a panel refresh, short enough that a pause
// plays out quickly and the marker positions are near what is heard.
constexpr size_t SPEAKER_QUEUE_SAMPLES = SAMPLE_RATE * 2 / 5;
constexpr size_t EVENT_RING = 32;
constexpr uint32_t OUTPUT_STALL_MS = 2000;
constexpr uint32_t DRAIN_STOP_MS = 2000;  // nothing left to say: the amplifier goes off after this

// --- tasks and timing ---
constexpr uint32_t SYNTH_STACK = 20 * 1024;  // in PSRAM: it must not write flash or NVS
constexpr uint32_t OUT_STACK = 8192;         // internal RAM: plusaudio::open() runs here (UART, I2S set-up)
constexpr uint8_t MAX_SILENT_FAILURES = 3;
constexpr UBaseType_t SYNTH_PRIORITY = 5;
constexpr UBaseType_t OUT_PRIORITY = 6;
constexpr BaseType_t AUDIO_CORE = 0;
constexpr TickType_t WAIT_TICKS = pdMS_TO_TICKS(50);
constexpr uint32_t STOP_WAIT_MS = 4000;  // the output task may be inside plusaudio::open() (up to ~3 s)
constexpr size_t LOAD_CHUNK_BYTES = 64 * 1024;
constexpr size_t LOAD_IO_BYTES = 8 * 1024;

uint8_t* allocatePsram(const size_t bytes) {
  return static_cast<uint8_t*>(heap_caps_aligned_alloc(16, bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
}

uint8_t* allocateInternal(const size_t bytes) {
  return static_cast<uint8_t*>(heap_caps_aligned_alloc(16, bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
}

size_t utf8Boundary(const char* text, size_t limit) {
  // Cuts at most `limit` bytes without splitting a code point.
  size_t length = strnlen(text, limit + 1);
  if (length <= limit) return length;
  while (limit > 0 && (static_cast<uint8_t>(text[limit]) & 0xC0) == 0x80) limit--;
  return limit;
}

uint32_t codepoints(const char* text) {
  uint32_t count = 0;
  for (; *text; text++) {
    if ((static_cast<uint8_t>(*text) & 0xC0) != 0x80) count++;
  }
  return count;
}

int64_t nowUs() { return esp_timer_get_time(); }

size_t fileBytes(const char* path) {
  HalFile file;
  if (!Storage.openFileForRead("TTS", path, file)) return 0;
  const size_t bytes = static_cast<size_t>(file.fileSize64());
  file.close();
  return bytes;
}

}  // namespace

// One queued utterance. The text is read in place by the synthesis task while the slot is taken.
struct ReadAloudService::Slot {
  uint32_t generation;
  uint32_t id;
  uint16_t silenceMs;
  uint16_t textLength;
  char text[SLOT_BYTES - 12];
};

// Engine state in one PSRAM block, so the C structs never sit in internal RAM.
struct ReadAloudService::Engine {
  vtts_model model;
  vtts_lex lex;
  vtts_text_opts options;
  vtts_text_ws* workspace;
  uint8_t receive[sizeof(MessageHeader) + SAMPLES_PER_MESSAGE * sizeof(int16_t)];  // output task
  int16_t unheard[SPEAKER_QUEUE_SAMPLES];  // output task: what the speaker was given and has not played
};

// What the synthesis task tracks for one utterance, for the log and for aborting.
struct ReadAloudService::UtteranceRun {
  ReadAloudService* service;
  audiobook::PcmPipeline* pipeline;
  uint32_t generation;
  uint32_t id;
  bool aborted;  // stale or quit: stop without an End message
  bool failed;   // the engine returned an error
  int engineError;
  int chunks;
  int idCount;
  uint32_t engineSamples;
  uint32_t outSamples;
  int64_t startUs;
  int64_t blockedUs;
  int64_t firstOutUs;
  int16_t pcm[1024];
  int16_t out[SAMPLES_PER_MESSAGE];
};

ReadAloudService& ReadAloudService::instance() {
  static ReadAloudService service;
  return service;
}

void ReadAloudService::logBoot() {
  LOG_INF("TTS", "Read-aloud build: kernels %s, parallel runner %s", vtts_port_name(), vtts_par_name());
}

const char* ReadAloudService::voiceFileName(const VoiceId voice) {
  constexpr size_t FOLDER_BYTES = sizeof("/voices/") - 1;
  const uint8_t index = static_cast<uint8_t>(voice);
  return VOICES[index < VOICE_COUNT ? index : 0].file + FOLDER_BYTES;
}

// ---------------------------------------------------------------------------
// Session: start, load, stop

Error ReadAloudService::prepare(const Config& config) const {
  if (static_cast<uint8_t>(config.voice) >= VOICE_COUNT) return Error::VoiceFileMissing;
  if (!Storage.exists(VOICES[static_cast<uint8_t>(config.voice)].file)) return Error::VoiceFileMissing;
  if (needsLexicon(config.voice) && !Storage.exists(LEXICON_FILE)) return Error::LexiconFileMissing;
  return Error::None;
}

void ReadAloudService::setError(const Error error) { lastError_ = static_cast<uint8_t>(error); }

bool ReadAloudService::allocateSession() {
  static_assert(sizeof(Slot) == SLOT_BYTES, "slot layout");
  const bool large = modelBytes_ > MODEL_M_THRESHOLD;
  arenaReserve_ = large ? ARENA_RESERVE_M : ARENA_RESERVE_S;
  runtimeBytes_ = vtts_runtime_bytes();

  const size_t internalFree = heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  const size_t internalLargest = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  const size_t psramFree = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
  const size_t psramLargest = heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM);
  const size_t psramNeeded = modelBytes_ + lexBytes_ + arenaReserve_ + MESSAGE_BYTES + sizeof(vtts_text_ws) +
                             runtimeBytes_ + SLOT_COUNT * SLOT_BYTES + sizeof(Engine) + SYNTH_STACK;
  LOG_INF("TTS", "Memory before: PSRAM free %u largest %u need %u; internal free %u largest %u",
          static_cast<unsigned>(psramFree), static_cast<unsigned>(psramLargest), static_cast<unsigned>(psramNeeded),
          static_cast<unsigned>(internalFree), static_cast<unsigned>(internalLargest));
  if (psramLargest < std::max({modelBytes_, lexBytes_, arenaReserve_}) || psramFree < psramNeeded + PSRAM_MARGIN ||
      internalFree < MIN_INTERNAL_FREE + OUT_STACK || internalLargest < MIN_INTERNAL_LARGEST) {
    LOG_ERR("TTS", "Not enough memory for this voice");
    return false;
  }

  // Largest first, so a fragmented heap fails early. The model and the word list are read in place: 16-byte
  // aligned, so the vector kernels take their SIMD path.
  model_ = allocatePsram(modelBytes_);
  if (lexBytes_ > 0) lex_ = allocatePsram(lexBytes_);
  arena_ = allocatePsram(arenaReserve_);
  messageStorage_ = allocatePsram(MESSAGE_BYTES + 1);  // the buffer API needs one spare byte
  engine_ = reinterpret_cast<Engine*>(allocatePsram(sizeof(Engine)));
  slots_ = reinterpret_cast<Slot*>(allocatePsram(SLOT_COUNT * SLOT_BYTES));
  runtime_ = allocatePsram(runtimeBytes_);
  if (engine_) memset(engine_, 0, sizeof(Engine));
  if (slots_) memset(slots_, 0, SLOT_COUNT * SLOT_BYTES);
  if (engine_) engine_->workspace = reinterpret_cast<vtts_text_ws*>(allocatePsram(sizeof(vtts_text_ws)));
  slotMutex_ = xSemaphoreCreateMutex();
  if (!model_ || (lexBytes_ > 0 && !lex_) || !arena_ || !messageStorage_ || !engine_ || !slots_ || !runtime_ ||
      !engine_->workspace || !slotMutex_) {
    LOG_ERR("TTS", "OOM: session buffers");
    return false;
  }
  messages_ = xMessageBufferCreateStatic(MESSAGE_BYTES, messageStorage_, &messageControl_);
  if (!messages_) return false;
  LOG_INF("TTS", "Alloc: model %u B, word list %u B, arena %u B, runtime %u B, workspace %u B",
          static_cast<unsigned>(modelBytes_), static_cast<unsigned>(lexBytes_), static_cast<unsigned>(arenaReserve_),
          static_cast<unsigned>(runtimeBytes_), static_cast<unsigned>(sizeof(vtts_text_ws)));
  return true;
}

void ReadAloudService::freeSession() {
  // Reverse of the allocation order.
  if (fast_) heap_caps_free(fast_);
  fast_ = nullptr;
  if (slotMutex_) vSemaphoreDelete(static_cast<SemaphoreHandle_t>(slotMutex_));
  slotMutex_ = nullptr;
  if (messages_) vMessageBufferDelete(messages_);
  messages_ = nullptr;
  if (engine_ && engine_->workspace) heap_caps_free(engine_->workspace);
  if (runtime_) heap_caps_free(runtime_);
  if (slots_) heap_caps_free(slots_);
  if (engine_) heap_caps_free(engine_);
  if (messageStorage_) heap_caps_free(messageStorage_);
  if (arena_) heap_caps_free(arena_);
  if (lex_) heap_caps_free(lex_);
  if (model_) heap_caps_free(model_);
  runtime_ = nullptr;
  slots_ = nullptr;
  engine_ = nullptr;
  messageStorage_ = nullptr;
  arena_ = nullptr;
  lex_ = nullptr;
  model_ = nullptr;
  loadFile_.close();
  if (loadBuffer_) heap_caps_free(loadBuffer_);
  loadBuffer_ = nullptr;
}

Error ReadAloudService::start(const Config& requested) {
  if (state_.load() != State::Idle) stop();
  if (tasksStuck_) {
    if (!joinTasks()) return Error::EngineInitFailed;
    releaseEngine();
  }
  Config config = requested;
  if (static_cast<uint8_t>(config.voice) >= VOICE_COUNT) config.voice = VoiceId::EnS;
  if (static_cast<uint8_t>(config.method) >= METHOD_COUNT) config.method = Method::Sonic;
  if (config.speedIndex >= audiobook::PLAYBACK_SPEED_COUNT) config.speedIndex = audiobook::DEFAULT_SPEED_INDEX;
  if (config.cores != 1) config.cores = 2;

  setError(Error::None);
  silentFailures_ = 0;  // no synth task runs yet
  const Error error = prepare(config);
  if (error != Error::None) return error;
#if CROSSINK_AUDIOBOOK
  // An audiobook playing in the background gives the speaker up (paused, its place saved).
  audiobook::releaseSpeaker();
#endif
  // The AI's spoken answer or the voice assistant has the speaker.
  if (plusaudio::isOpen()) return Error::AudioBusy;

  const VoiceInfo& voice = VOICES[static_cast<uint8_t>(config.voice)];
  needsLex_ = needsLexicon(config.voice);
  lexBytes_ = needsLex_ ? fileBytes(LEXICON_FILE) : 0;
  if (needsLex_ && lexBytes_ == 0) return Error::LexiconFileMissing;
  if (!Storage.openFileForRead("TTS", voice.file, loadFile_)) return Error::VoiceFileMissing;
  modelBytes_ = static_cast<size_t>(loadFile_.fileSize64());
  loaded_ = 0;
  if (modelBytes_ == 0) {
    loadFile_.close();
    return Error::VoiceFileMissing;
  }
  config_ = config;

  loadBuffer_ = allocateInternal(LOAD_IO_BYTES);  // SD reads go through internal RAM; freed after loading
  if (!allocateSession() || !loadBuffer_) {
    freeSession();
    return Error::NotEnoughMemory;
  }

  const float label = audiobook::playbackSpeed(config.speedIndex);
  speedPlan(config.method, effectiveSpeed(label), voice.calibration, lengthScale_, pipelineSpeed_);
  gain_ = gainFromDb(voice.gainDb);
  quit_ = false;
  userPaused_ = false;
  streamOn_ = false;
  synthWorking_ = false;
  synthBlocked_ = false;
  generation_ = 0;
  pending_ = 0;
  playing_ = UINT64_MAX;
  bufferedSamples_ = 0;
  underruns_ = 0;
  sentEnds_ = 0;
  totalUtterances_ = 0;
  totalEngineMs_ = 0;
  totalSynthMs_ = 0;
  synthStackFree_ = 0;
  outStackFree_ = 0;
  slotRead_ = slotWrite_ = 0;
  slotQueued_ = 0;
  slotTaken_ = -1;
  sessionStartedMs_ = millis();
  loadStartedMs_ = sessionStartedMs_;
  state_ = State::Loading;
  LOG_INF("TTS", "Start: voice %u (%s) speed %.2f (%.3f) cores %u, length scale %.3f, pipeline speed %.3f, battery %u%%",
          static_cast<unsigned>(config.voice), voice.file, label, effectiveSpeed(label),
          static_cast<unsigned>(config.cores), lengthScale_, pipelineSpeed_,
          static_cast<unsigned>(powerManager.getBatteryPercentage()));
  return Error::None;
}

void ReadAloudService::loadStep() {
  // The model first, then the word list, into their own blocks.
  const bool inModel = loaded_ < modelBytes_;
  uint8_t* const target = inModel ? model_ + loaded_ : lex_ + (loaded_ - modelBytes_);
  const size_t end = inModel ? modelBytes_ : modelBytes_ + lexBytes_;
  const size_t chunk = std::min(LOAD_CHUNK_BYTES, end - loaded_);
  size_t done = 0;
  while (done < chunk) {
    const size_t want = std::min(LOAD_IO_BYTES, chunk - done);
    const int n = loadFile_.read(loadBuffer_, want);
    if (n <= 0) {
      LOG_ERR("TTS", "%s read failed at %u", inModel ? "Voice file" : "Word list",
              static_cast<unsigned>(loaded_ + done));
      fail(inModel ? Error::VoiceFileMissing : Error::LexiconFileMissing);
      return;
    }
    memcpy(target + done, loadBuffer_, static_cast<size_t>(n));
    done += static_cast<size_t>(n);
  }
  loaded_ += done;
  if (inModel && loaded_ >= modelBytes_ && needsLex_) {
    loadFile_.close();
    if (!Storage.openFileForRead("TTS", LEXICON_FILE, loadFile_)) {
      fail(Error::LexiconFileMissing);
      return;
    }
  }
  if (loaded_ >= modelBytes_ + lexBytes_) finishLoading();
}

uint8_t ReadAloudService::loadPercent() const {
  const State s = state_.load();
  const size_t total = modelBytes_ + lexBytes_;
  if (s != State::Loading || total == 0) return s == State::Active ? 100 : 0;
  return static_cast<uint8_t>(loaded_ * 100 / total);
}

void ReadAloudService::fail(const Error error) {
  setError(error);
  stop();
}

void ReadAloudService::finishLoading() {
  loadFile_.close();
  heap_caps_free(loadBuffer_);
  loadBuffer_ = nullptr;
  Engine& e = *engine_;
  const VoiceInfo& voice = VOICES[static_cast<uint8_t>(config_.voice)];
  const unsigned long loadMs = millis() - loadStartedMs_;

  if (vtts_init(&e.model, model_, modelBytes_) != 0 || e.model.sample_rate <= 0) {
    LOG_ERR("TTS", "Voice file is not a valid model");
    fail(Error::EngineInitFailed);
    return;
  }
  if (needsLex_ && vtts_lex_init(&e.lex, lex_, lexBytes_) != 0) {
    LOG_ERR("TTS", "Word list is not a valid VLEX file");
    fail(Error::LexiconFileMissing);
    return;
  }
  // The runtime block first: the arena dry run uses it.
  if (vtts_runtime_bind(runtime_, runtimeBytes_) != 0) {
    LOG_ERR("TTS", "Runtime block rejected");
    fail(Error::EngineInitFailed);
    return;
  }
  vtts_lang lang;
  if (vtts_text_lang_for(vtts_token_set(&e.model), textModeName(voice.mode), &lang) != 0) {
    LOG_ERR("TTS", "Voice does not support text mode %s", textModeName(voice.mode));
    fail(Error::EngineInitFailed);
    return;
  }
  e.options.lang = lang;
  e.options.lex = needsLex_ ? &e.lex : nullptr;
  const size_t arenaNeeded = vtts_stream_arena_bytes(&e.model, STREAM_IDS, CHUNK_FRAMES);
  if (arenaNeeded == 0) {
    LOG_ERR("TTS", "Arena size unavailable");
    fail(Error::EngineInitFailed);
    return;
  }
  if (arenaNeeded > arenaReserve_) {
    heap_caps_free(arena_);
    arena_ = allocatePsram(arenaNeeded);
    if (!arena_) {
      LOG_ERR("TTS", "OOM: arena %u B", static_cast<unsigned>(arenaNeeded));
      fail(Error::NotEnoughMemory);
      return;
    }
  }
  arenaBytes_ = arenaNeeded;

  // Second core and fast scratch, only while internal RAM keeps its reserve.
  parOk_ = vtts_par_init() == 0;
  if (!parOk_) LOG_ERR("TTS", "Second core worker did not start; using one core");
  const bool twoCores = config_.cores == 2 && parOk_;
  vtts_par_enable(twoCores ? 1 : 0);
  const size_t largest = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  if (largest >= FAST_SCRATCH_BYTES + FAST_SCRATCH_RESERVE + OUT_STACK) fast_ = allocateInternal(FAST_SCRATCH_BYTES);
  fastScratch_ = fast_ != nullptr;
  vtts_set_fast_scratch(fast_, fast_ ? FAST_SCRATCH_BYTES : 0);
  vtts_set_out_stage(nullptr, 0);  // upstream dropped output staging for the v0.13 kernels (EchoPoint: off)

  if (!startTasks()) {
    fail(Error::EngineInitFailed);
    return;
  }
  state_ = State::Active;
  LOG_INF("TTS", "Ready: load %lu ms, model %u B, word list %u B, arena %u B, cores %u (par %s), fast scratch %s, "
          "kernels %s",
          loadMs, static_cast<unsigned>(modelBytes_), static_cast<unsigned>(lexBytes_),
          static_cast<unsigned>(arenaBytes_), twoCores ? 2u : 1u, parOk_ ? "ok" : "failed",
          fastScratch_ ? "on" : "off", vtts_port_name());
  LOG_INF("TTS", "Memory after: PSRAM free %u largest %u; internal free %u largest %u",
          static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_SPIRAM)),
          static_cast<unsigned>(heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM)),
          static_cast<unsigned>(heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)),
          static_cast<unsigned>(heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)));
}

bool ReadAloudService::startTasks() {
  synthAlive_ = true;
  outAlive_ = true;
  if (xTaskCreatePinnedToCore(outputEntry, "tts_out", OUT_STACK, this, OUT_PRIORITY, &outTask_, AUDIO_CORE) != pdPASS) {
    outAlive_ = false;
    synthAlive_ = false;
  } else if (xTaskCreatePinnedToCoreWithCaps(synthEntry, "tts_syn", SYNTH_STACK, this, SYNTH_PRIORITY, &synthTask_,
                                             AUDIO_CORE, MALLOC_CAP_SPIRAM) != pdPASS) {
    synthAlive_ = false;
  }
  if (!synthAlive_ || !outAlive_) {
    LOG_ERR("TTS", "Could not start the tasks");
    quit_ = true;  // an output task that did start ends itself
    return false;
  }
  return true;
}

bool ReadAloudService::joinTasks() {
  // No notify: the synth task may have deleted itself already, and it wakes every WAIT_TICKS.
  quit_ = true;
  if (outAlive_) plusaudio::cancelOpen();  // the output task may be in open(), waiting for the headphones' retries
  const unsigned long start = millis();
  while ((synthAlive_ || outAlive_) && millis() - start < STOP_WAIT_MS) vTaskDelay(pdMS_TO_TICKS(10));
  if (synthAlive_ || outAlive_) {
    LOG_ERR("TTS", "A task did not stop; keeping its buffers");
    tasksStuck_ = true;
    return false;
  }
  tasksStuck_ = false;
  synthTask_ = nullptr;
  outTask_ = nullptr;
  return true;
}

void ReadAloudService::stop() {
  if (state_.load() == State::Idle && !tasksStuck_) return;
  const bool wasActive = state_.load() == State::Active;
  quit_ = true;
  userPaused_ = true;  // nothing else starts while stopping
  const bool joined = joinTasks();
  state_ = State::Idle;
  streamOn_ = false;
  if (!joined) return;  // a stuck task still uses the buffers; tick() or start() frees them once it is gone
  if (wasActive) logSessionEnd();
  releaseEngine();
}

void ReadAloudService::releaseEngine() {
  vtts_set_fast_scratch(nullptr, 0);
  if (parOk_) vtts_par_deinit();
  parOk_ = false;
  vtts_runtime_bind(nullptr, 0);
  freeSession();
  playing_ = UINT64_MAX;
}

void ReadAloudService::logSessionEnd() {
  LOG_INF("TTS", "Stop: %lu s, %u utterances, engine %u ms, synth %u ms, underruns %u, stack free min synth %u out %u B",
          (millis() - sessionStartedMs_) / 1000, static_cast<unsigned>(totalUtterances_.load()),
          static_cast<unsigned>(totalEngineMs_.load()), static_cast<unsigned>(totalSynthMs_.load()),
          static_cast<unsigned>(underruns_.load()), static_cast<unsigned>(synthStackFree_.load()),
          static_cast<unsigned>(outStackFree_.load()));
}

// ---------------------------------------------------------------------------
// Transport

void ReadAloudService::pause() {
  if (state_.load() == State::Idle) return;
  userPaused_ = true;
}

void ReadAloudService::resume() {
  if (state_.load() == State::Idle) return;
  userPaused_ = false;
}

Playing ReadAloudService::playing() const {
  const uint64_t packed = playing_.load();
  if (packed == UINT64_MAX) return {};
  return {static_cast<uint32_t>(packed >> 32), static_cast<uint32_t>(packed & 0xFFFFFFFFu), true};
}

bool ReadAloudService::isSynthesizingOrPlaying() const {
  const State s = state_.load();
  if (s == State::Idle) return false;
  if (s == State::Loading) return true;
  if (userPaused_.load()) return false;
  return streamOn_.load() || synthWorking_.load() || pending_.load() > 0 || bufferedSamples_.load() > 0;
}

bool ReadAloudService::speechBufferBelow(const uint32_t ms) const {
  const bool moreComing = synthWorking_.load() || slotQueued_.load() > 0;
  const int32_t ready = bufferedSamples_.load() + static_cast<int32_t>(plusaudio::playPending());
  return moreComing && ready < static_cast<int32_t>(ms * (SAMPLE_RATE / 1000));
}

void ReadAloudService::tick() {
  const State s = state_.load();
  if (s == State::Idle) {
    // A task that did not stop in time has gone since: free what it was using. No blocking join here, so a task
    // that never exits cannot stall every loop.
    if (tasksStuck_ && !synthAlive_.load() && !outAlive_.load()) {
      tasksStuck_ = false;
      synthTask_ = nullptr;
      outTask_ = nullptr;
      releaseEngine();
    }
    return;
  }
  if (s == State::Loading) {
    loadStep();
    return;
  }
  // A task failed (the engine, or the speaker did not open or stopped clocking): the reader shows why.
  if (lastError() != Error::None) stop();
}

// ---------------------------------------------------------------------------
// Queue

bool ReadAloudService::enqueue(const SpeechItem& utterance) {
  if (state_.load() == State::Idle || !slotMutex_) return false;
  const char* text = utterance.text ? utterance.text : "";
  bool queued = false;
  const SemaphoreHandle_t mutex = static_cast<SemaphoreHandle_t>(slotMutex_);
  xSemaphoreTake(mutex, portMAX_DELAY);
  // After a flush the write index can catch up with the slot the synth task still reads in place.
  const bool full = slotQueued_.load() + (slotTaken_ >= 0 ? 1 : 0) >= static_cast<int>(SLOT_COUNT) ||
                    (slotTaken_ >= 0 && slotWrite_ == static_cast<uint8_t>(slotTaken_));
  if (!full) {
    Slot& slot = slots_[slotWrite_];
    const size_t length = utf8Boundary(text, SLOT_TEXT_BYTES - 1);
    slot.generation = generation_.load();
    slot.id = utterance.id;
    slot.silenceMs = utterance.silenceMs;
    slot.textLength = static_cast<uint16_t>(length);
    memcpy(slot.text, text, length);
    slot.text[length] = '\0';
    slotWrite_ = static_cast<uint8_t>((slotWrite_ + 1) % SLOT_COUNT);
    slotQueued_++;
    pending_++;
    queued = true;
  }
  // Under the mutex: the synth task clears synthAlive_ under it before deleting itself.
  if (queued && synthAlive_.load() && synthTask_) xTaskNotifyGive(synthTask_);
  xSemaphoreGive(mutex);
  return queued;
}

uint32_t ReadAloudService::flush() {
  if (!slotMutex_) return generation_.load();
  const SemaphoreHandle_t mutex = static_cast<SemaphoreHandle_t>(slotMutex_);
  xSemaphoreTake(mutex, portMAX_DELAY);
  // Bumping the generation makes the running synthesis abort and the output task drop what is buffered (and what
  // the speaker still has). The message buffer is not reset: a task may be blocked on it.
  const uint32_t generation = ++generation_;
  pending_ -= slotQueued_.load();
  slotRead_ = slotWrite_;
  slotQueued_ = 0;
  xSemaphoreGive(mutex);
  return generation;
}

bool ReadAloudService::takeSlot(Slot*& slot) {
  bool found = false;
  const SemaphoreHandle_t mutex = static_cast<SemaphoreHandle_t>(slotMutex_);
  xSemaphoreTake(mutex, portMAX_DELAY);
  while (slotQueued_.load() > 0) {
    const uint8_t index = slotRead_;
    slotRead_ = static_cast<uint8_t>((slotRead_ + 1) % SLOT_COUNT);
    slotQueued_--;
    if (slots_[index].generation != generation_.load()) {
      pending_--;
      continue;
    }
    slotTaken_ = static_cast<int8_t>(index);
    synthWorking_ = true;  // under the mutex, so the queue never looks empty and idle at once
    slot = &slots_[index];
    found = true;
    break;
  }
  xSemaphoreGive(mutex);
  return found;
}

void ReadAloudService::releaseSlot() {
  const SemaphoreHandle_t mutex = static_cast<SemaphoreHandle_t>(slotMutex_);
  xSemaphoreTake(mutex, portMAX_DELAY);
  slotTaken_ = -1;
  synthWorking_ = false;
  xSemaphoreGive(mutex);
}

// ---------------------------------------------------------------------------
// Synthesis task

void ReadAloudService::synthEntry(void* self) { static_cast<ReadAloudService*>(self)->synthLoop(); }

bool ReadAloudService::stale(const uint32_t generation) const {
  return quit_.load() || generation != generation_.load();
}

bool ReadAloudService::sendMessage(const MessageType type, const uint32_t generation, const uint32_t id,
                                   const int16_t* samples, const size_t count, UtteranceRun* run) {
  alignas(4) uint8_t buffer[sizeof(MessageHeader) + SAMPLES_PER_MESSAGE * sizeof(int16_t)];
  const MessageHeader header{type, 0, static_cast<uint16_t>(count), generation, id};
  memcpy(buffer, &header, sizeof(header));
  if (count) memcpy(buffer + sizeof(header), samples, count * sizeof(int16_t));
  const size_t length = sizeof(header) + count * sizeof(int16_t);
  int64_t blockedAt = 0;
  for (;;) {
    if (stale(generation)) {
      synthBlocked_ = false;
      if (blockedAt && run) run->blockedUs += nowUs() - blockedAt;
      return false;
    }
    if (xMessageBufferSend(messages_, buffer, length, WAIT_TICKS) == length) break;
    if (!blockedAt) {
      blockedAt = nowUs();
      synthBlocked_ = true;  // the buffer is full: not working until the output task takes some
    }
  }
  const int64_t now = nowUs();
  if (blockedAt) {
    synthBlocked_ = false;
    if (run) run->blockedUs += now - blockedAt;
  }
  if (type == MessageType::Pcm) {
    bufferedSamples_ += static_cast<int32_t>(count);
    if (run) {
      run->outSamples += static_cast<uint32_t>(count);
      if (run->firstOutUs == 0) run->firstOutUs = now;
    }
  }
  return true;
}

bool ReadAloudService::sendSamples(const int16_t* samples, size_t count, UtteranceRun& run) {
  while (count > 0) {
    const size_t n = std::min(count, SAMPLES_PER_MESSAGE);
    if (!sendMessage(MessageType::Pcm, run.generation, run.id, samples, n, &run)) return false;
    samples += n;
    count -= n;
  }
  return true;
}

bool ReadAloudService::drainPipeline(UtteranceRun& run) {
  for (;;) {
    const size_t n = run.pipeline->read(run.out, SAMPLES_PER_MESSAGE);
    if (n == 0) return true;
    if (!sendSamples(run.out, n, run)) return false;
  }
}

bool ReadAloudService::feedEngine(const float* pcm, size_t count, UtteranceRun& run) {
  while (count > 0) {
    const size_t n = std::min<size_t>(count, sizeof(run.pcm) / sizeof(run.pcm[0]));
    toPcm16(pcm, run.pcm, n, gain_);
    run.pipeline->write(run.pcm, n, 1);
    if (!drainPipeline(run)) return false;
    pcm += n;
    count -= n;
  }
  return true;
}

bool ReadAloudService::feedSilence(uint32_t engineSamples, UtteranceRun& run) {
  while (engineSamples > 0) {
    const size_t n = std::min<size_t>(engineSamples, sizeof(run.pcm) / sizeof(run.pcm[0]));
    memset(run.pcm, 0, n * sizeof(run.pcm[0]));  // write() filters in place
    run.pipeline->write(run.pcm, n, 1);
    if (!drainPipeline(run)) return false;
    engineSamples -= static_cast<uint32_t>(n);
  }
  return true;
}

int ReadAloudService::onPcm(const float* pcm, const long count, void* user) {
  auto* run = static_cast<UtteranceRun*>(user);
  ReadAloudService& self = *run->service;
  if (self.stale(run->generation)) {
    run->aborted = true;
    return 1;
  }
  run->engineSamples += static_cast<uint32_t>(count);
  if (!self.feedEngine(pcm, static_cast<size_t>(count), *run)) {
    run->aborted = true;
    return 1;
  }
  vTaskDelay(1);  // keeps core 0's idle task running when synthesis is slower than real time
  return 0;
}

int ReadAloudService::onIds(const int32_t* ids, const int count, void* user) {
  auto* run = static_cast<UtteranceRun*>(user);
  ReadAloudService& self = *run->service;
  if (self.stale(run->generation)) {
    run->aborted = true;
    return 1;
  }
  const uint32_t rate = static_cast<uint32_t>(self.engine_->model.sample_rate);
  if (run->chunks++ > 0 && !self.feedSilence(ENGINE_GAP_MS * rate / 1000, *run)) {
    run->aborted = true;
    return 1;
  }
  run->idCount += count;
  // A short first chunk starts the sound sooner, but only when nothing is buffered to cover it.
  const int first = self.bufferedSamples_.load() <= 0 ? FIRST_CHUNK_FRAMES : CHUNK_FRAMES;
  const long result = vtts_synthesize_stream_ex(&self.engine_->model, ids, count, self.lengthScale_, first,
                                                CHUNK_FRAMES, onPcm, run, self.arena_, self.arenaBytes_);
  if (result < 0 && !run->aborted) {
    run->failed = true;
    run->engineError = static_cast<int>(result);
    return 1;
  }
  return run->aborted ? 1 : 0;
}

bool ReadAloudService::speakText(const Slot& slot, UtteranceRun& run) {
  const int chunks = vtts_text_to_ids_ex(slot.text, engine_->workspace, &engine_->options, onIds, &run);
  if (chunks < 0 && !run.aborted && !run.failed) {
    run.failed = true;
    run.engineError = chunks;
  }
  // An engine that keeps failing without a sound would race the highlight through the book in silence: end the
  // session so the reader shows why. One odd sentence is only skipped.
  if (run.failed && run.engineSamples == 0) {
    if (++silentFailures_ >= MAX_SILENT_FAILURES) setError(Error::EngineInitFailed);
  } else if (!run.aborted) {
    silentFailures_ = 0;
  }
  return !run.aborted;
}

void ReadAloudService::speakUtterance(const Slot& slot, audiobook::PcmPipeline& pipeline) {
  UtteranceRun run{};
  run.service = this;
  run.pipeline = &pipeline;
  run.generation = slot.generation;
  run.id = slot.id;
  run.startUs = nowUs();
  if (stale(run.generation)) {
    pending_--;
    return;
  }
  if (!sendMessage(MessageType::Marker, run.generation, run.id, nullptr, 0, &run)) {
    pending_--;
    return;
  }

  bool completed = false;
  if (slot.textLength == 0) {
    // A page with nothing to read: silence, so the reader's position keeps moving.
    memset(run.out, 0, sizeof(run.out));
    // At least a few samples, so the utterance still reaches the output and retires.
    constexpr uint16_t MIN_SILENCE_MS = 20;
    uint32_t remaining = static_cast<uint32_t>(std::max(slot.silenceMs, MIN_SILENCE_MS)) * (SAMPLE_RATE / 1000);
    completed = true;
    while (remaining > 0 && completed) {
      const size_t n = std::min<size_t>(remaining, SAMPLES_PER_MESSAGE);
      completed = sendMessage(MessageType::Pcm, run.generation, run.id, run.out, n, &run);
      remaining -= static_cast<uint32_t>(n);
    }
  } else if (speakText(slot, run)) {
    // vtts joins its text chunks with a gap; the same gap ends the utterance.
    const uint32_t rate = static_cast<uint32_t>(engine_->model.sample_rate);
    completed = feedSilence(ENGINE_GAP_MS * rate / 1000, run);
    if (completed) {
      pipeline.finish();
      completed = drainPipeline(run);
    }
  }
  if (completed && sendMessage(MessageType::End, run.generation, run.id, nullptr, 0, &run)) {
    sentEnds_++;
  } else {
    completed = false;
    pipeline.reset();  // audio of a stale or stopped utterance must not leak into the next
    pending_--;
  }
  logUtterance(run, completed, slot);
}

void ReadAloudService::logUtterance(const UtteranceRun& run, const bool completed, const Slot& slot) {
  const int64_t endUs = nowUs();
  const uint32_t rate = static_cast<uint32_t>(engine_->model.sample_rate);
  const uint32_t engineMs = static_cast<uint32_t>(static_cast<uint64_t>(run.engineSamples) * 1000 / rate);
  const uint32_t outMs = run.outSamples / (SAMPLE_RATE / 1000);
  // Time spent waiting for room in the message buffer is not synthesis time.
  const int64_t synthUs = std::max<int64_t>(endUs - run.startUs - run.blockedUs, 0);
  const uint32_t synthMs = static_cast<uint32_t>(synthUs / 1000);
  const float rtf = engineMs > 0 ? static_cast<float>(synthMs) / static_cast<float>(engineMs) : 0.0f;
  const uint32_t firstMs = run.firstOutUs ? static_cast<uint32_t>((run.firstOutUs - run.startUs) / 1000) : 0;
  vtts_par_stats_t par{};
  vtts_par_get_stats(&par, 1);
  totalUtterances_++;
  totalEngineMs_ += engineMs;
  totalSynthMs_ += synthMs;
  LOG_INF("TTS", "u%u %s cp=%u ids=%d eng=%ums out=%ums syn=%ums rtf=%.2f req=%.2f first=%ums und=%u wait=%ums",
          static_cast<unsigned>(run.id),
          run.failed  ? "err"
          : completed ? "ok"
                      : "abort",
          codepoints(slot.text), run.idCount, static_cast<unsigned>(engineMs), static_cast<unsigned>(outMs),
          static_cast<unsigned>(synthMs), rtf, rtf * pipelineSpeed_, static_cast<unsigned>(firstMs),
          static_cast<unsigned>(underruns_.load()), static_cast<unsigned>(par.wait_us / 1000));
  if (run.failed) LOG_ERR("TTS", "u%u engine error %d", static_cast<unsigned>(run.id), run.engineError);
}

void ReadAloudService::synthLoop() {
  {
    // Scoped so the destructor runs before vTaskDeleteWithCaps, which never returns.
    audiobook::PcmPipeline pipeline;
    if (!pipeline.configure(static_cast<uint32_t>(engine_->model.sample_rate), pipelineSpeed_)) {
      LOG_ERR("TTS", "OOM: speed pipeline");
      setError(Error::NotEnoughMemory);  // tick() stops the session
    } else {
      while (!quit_.load()) {
        Slot* slot = nullptr;
        if (!takeSlot(slot)) {
          ulTaskNotifyTake(pdTRUE, WAIT_TICKS);
          continue;
        }
        speakUtterance(*slot, pipeline);
        releaseSlot();
      }
    }
    synthStackFree_ = uxTaskGetStackHighWaterMark(nullptr);
  }
  synthBlocked_ = false;
  {
    // Under the slot mutex, so a notify from the main loop never reaches a deleted task.
    const SemaphoreHandle_t mutex = static_cast<SemaphoreHandle_t>(slotMutex_);
    xSemaphoreTake(mutex, portMAX_DELAY);
    synthAlive_ = false;
    xSemaphoreGive(mutex);
  }
  // A short-lived ESP-IDF helper task deletes this one and frees its stack.
  vTaskDeleteWithCaps(nullptr);
}

// ---------------------------------------------------------------------------
// Output task: message buffer -> plusaudio

void ReadAloudService::outputEntry(void* self) { static_cast<ReadAloudService*>(self)->outputLoop(); }

// Markers and ends wait here, at the sample count where their audio starts or ends, until the speaker has played
// that far: playing() then follows what is heard, not what was handed to the speaker.
void ReadAloudService::outputLoop() {
  struct Event {
    uint64_t at;
    uint32_t gen;
    uint32_t id;
    bool end;
  };
  Event events[EVENT_RING];
  size_t eventHead = 0;
  size_t eventCount = 0;
  uint64_t written = 0;  // samples handed to the speaker since it opened
  uint64_t lastPlayed = 0;
  int64_t lastProgressUs = nowUs();
  uint32_t writtenGen = generation_.load();
  uint32_t endsAtStreamOff = 0;
  bool ampOn = false;
  int64_t drainedSinceUs = 0;
  uint8_t* const receive = engine_->receive;
  MessageHeader header{};
  bool havePending = false;
  size_t offset = 0;  // samples of the pending Pcm message already taken
  speaker::Feed feed;
  feed.begin(engine_->unheard, SPEAKER_QUEUE_SAMPLES);

  const auto retireEvents = [&](const uint64_t played, const bool all) {
    while (eventCount > 0 && (all || events[eventHead].at <= played)) {
      const Event& e = events[eventHead];
      if (!all && e.gen == generation_.load() && !e.end) playing_ = (static_cast<uint64_t>(e.gen) << 32) | e.id;
      if (e.end) pending_--;
      eventHead = (eventHead + 1) % EVENT_RING;
      eventCount--;
    }
  };

  // USB-C earbuds or the saved Bluetooth headphones when they are there (owner, 2026-12-06), else the speaker.
  // The speaker: mode 1 on the audio chip, I2S, the amplifier. Up to ~3 s the first time after boot.
  bool opened = plus_auto_output::open(true, quit_);
  bool closedUnderUs = false;  // the output was changed or lost
  if (!opened && !quit_.load()) {
    LOG_ERR("TTS", "Speaker did not open");
    setError(Error::OutputFailed);  // tick() stops the session
  }

  while (!quit_.load()) {
    if (!opened && !closedUnderUs) {
      vTaskDelay(WAIT_TICKS);
      continue;
    }
    // Read before the look at isOpen(): a stream still open then had this much to play, a closed one tells 0.
    size_t queued = plusaudio::playPending();
    if (opened && !plusaudio::isOpen()) {
      LOG_INF("TTS", "The output closed under the voice: paused");
      queued = 0;
      written -= feed.lost();
      opened = ampOn = false;
      closedUnderUs = true;
      userPaused_ = true;
    }
    feed.heard(queued);
    const uint64_t played = written - queued;
    retireEvents(played, false);
    const int64_t now = nowUs();
    if (queued == 0 || played != lastPlayed) {
      lastPlayed = played;
      lastProgressUs = now;
    } else if (now - lastProgressUs > static_cast<int64_t>(OUTPUT_STALL_MS) * 1000) {
      // The audio chip stopped clocking I2S. With headphones that is how they go out of range: lost, as above.
      if (plus_headset::connected() || plus_headset::waitingForSound()) {
        plusaudio::close();
      } else {
        setError(Error::OutputFailed);
      }
      lastProgressUs = now;
      continue;
    }

    const uint32_t gen = generation_.load();
    if (gen != writtenGen) {
      // A flush: what the speaker still has belongs to the old position.
      if (queued > 0) {
        plusaudio::playFlush();
        const int64_t until = nowUs() + 300 * 1000;
        while (plusaudio::playPending() > 0 && nowUs() < until) vTaskDelay(pdMS_TO_TICKS(5));
      }
      feed.clear();
      retireEvents(0, true);
      writtenGen = gen;
      streamOn_ = false;
      endsAtStreamOff = sentEnds_.load();
    }

    if (userPaused_.load()) {
      // The short queue plays out; then the amplifier goes off.
      streamOn_ = false;
      endsAtStreamOff = sentEnds_.load();
      if (ampOn && queued == 0) {
        plusaudio::playFinish(50);
        ampOn = false;
      }
      vTaskDelay(pdMS_TO_TICKS(10));
      continue;
    }

    if (closedUnderUs) {  // and resumed since
      opened = plus_auto_output::open(false, quit_);
      closedUnderUs = false;
      if (!opened && !quit_.load()) setError(Error::OutputFailed);
      continue;
    }

    if (feed.waiting() > 0) {
      const int16_t* samples = nullptr;
      const size_t n = feed.next(samples);
      const size_t wrote = plusaudio::write(samples, n, 0);  // the volume is plusaudio's (Settings)
      feed.sent(wrote);
      written += wrote;
      ampOn = ampOn || wrote > 0;
      if (wrote == 0) vTaskDelay(pdMS_TO_TICKS(10));
      continue;
    }

    if (!havePending) {
      const size_t n = xMessageBufferReceive(messages_, receive, sizeof(Engine::receive),
                                             queued > 0 ? pdMS_TO_TICKS(10) : WAIT_TICKS);
      if (n < sizeof(MessageHeader)) {
        if (streamOn_.load() && queued == 0) {
          // Ran dry: prebuffer again before the next sound, rather than stutter.
          streamOn_ = false;
          endsAtStreamOff = sentEnds_.load();
          if (pending_.load() > 0) underruns_++;
        }
        if (ampOn && queued == 0 && pending_.load() <= 0) {
          if (drainedSinceUs == 0) drainedSinceUs = nowUs();
          if (nowUs() - drainedSinceUs > static_cast<int64_t>(DRAIN_STOP_MS) * 1000) {
            plusaudio::playFinish(50);
            ampOn = false;
          }
        }
        continue;
      }
      memcpy(&header, receive, sizeof(header));
      havePending = true;
      offset = 0;
    }
    drainedSinceUs = 0;
    if (header.generation != generation_.load()) {
      // Left over from before a flush. An End still retires its utterance; only the unwritten part of a Pcm
      // message counts as buffered.
      if (header.type == MessageType::Pcm) bufferedSamples_ -= static_cast<int32_t>(header.samples - offset);
      if (header.type == MessageType::End) pending_--;
      havePending = false;
      continue;
    }
    if (header.type != MessageType::Pcm) {
      if (eventCount == EVENT_RING) {
        vTaskDelay(pdMS_TO_TICKS(10));  // the speaker is behind on many short utterances
        continue;
      }
      events[(eventHead + eventCount) % EVENT_RING] = {written, header.generation, header.id,
                                                       header.type == MessageType::End};
      eventCount++;
      havePending = false;
      continue;
    }

    if (!streamOn_.load()) {
      // Start with about a second buffered, or when an utterance is complete, or when nothing more is coming.
      const bool moreComing = synthWorking_.load() || slotQueued_.load() > 0;
      const bool prebuffered = bufferedSamples_.load() >= static_cast<int32_t>(PREBUFFER_SAMPLES) ||
                               sentEnds_.load() != endsAtStreamOff || !moreComing;
      if (!prebuffered) {
        vTaskDelay(pdMS_TO_TICKS(10));
        continue;
      }
      streamOn_ = true;
    }
    const size_t taken = feed.push(reinterpret_cast<const int16_t*>(receive + sizeof(MessageHeader)) + offset,
                                   header.samples - offset);
    if (taken == 0) {
      vTaskDelay(pdMS_TO_TICKS(10));
      continue;
    }
    offset += taken;
    bufferedSamples_ -= static_cast<int32_t>(taken);
    if (offset >= header.samples) havePending = false;
  }

  if (opened) {
    plusaudio::playFlush();
    plusaudio::playFinish(100);
    plusaudio::close();
  }
  retireEvents(0, true);
  streamOn_ = false;
  outStackFree_ = uxTaskGetStackHighWaterMark(nullptr);
  outAlive_ = false;
  vTaskDelete(nullptr);
}

}  // namespace readaloud

#endif
