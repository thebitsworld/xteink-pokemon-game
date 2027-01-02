#include "ai_local_voice.h"

#if CROSSINK_AI && CROSSINK_TTS

#include <Logging.h>
#include <ReadAloudText.h>

#include "CrossPointSettings.h"
#include "activities/reader/ReadAloudReader.h"
#include "audio/ReadAloudService.h"

namespace {

using readaloud::Error;
using readaloud::ReadAloudReader;
using readaloud::Voice;

// The language answers are asked in (AiSetLanguage): the voice when the text says nothing clearer.
Voice askedLanguage() { return AiLanguageName() == "Vietnamese" ? Voice::Vi : Voice::En; }

readaloud::Config configFor(const Voice language) {
  readaloud::Config config;
  config.voice = ReadAloudReader::voiceFor(language);
  config.method = readaloud::Method::Sonic;
  config.speedIndex = SETTINGS.readAloudSpeed;
  config.cores = 2;
  return config;
}

}  // namespace

bool AiLocalVoice::voicesPresent() { return READ_ALOUD.prepare(configFor(askedLanguage())) == Error::None; }

std::string AiLocalVoice::missingText() {
  const readaloud::Config config = configFor(askedLanguage());
  const Error error = READ_ALOUD.prepare(config);
  return error == Error::None ? std::string() : ReadAloudReader::errorText(error, config.voice);
}

void AiLocalVoice::start(const std::string& sample) {
  started_ = true;
  Voice language = readaloud::detectFromText(sample);
  if (language == Voice::Unknown) language = askedLanguage();
  const readaloud::Config config = configFor(language);
  const Error error = READ_ALOUD.start(config);
  if (error != Error::None) {
    failed_ = true;
    error_ = ReadAloudReader::errorText(error, config.voice);
    queue_.clear();
    LOG_ERR("AIVOICE", "the reader's voice did not start: error %u", static_cast<unsigned>(error));
    return;
  }
  LOG_INF("AIVOICE", "answer read by voice %u", static_cast<unsigned>(config.voice));
}

void AiLocalVoice::feed(const std::string& text, const bool complete) {
  if (failed_) return;
  if (text.size() > fed_) {
    splitter_.Push(text.substr(fed_));
    fed_ = text.size();
  }
  std::string s;
  while (splitter_.Pop(&s)) {
    if (s.find_first_not_of(" \n\r\t") != std::string::npos) queue_.push_back(s);
  }
  if (complete) {
    const std::string rest = splitter_.Flush();
    if (rest.find_first_not_of(" \n\r\t") != std::string::npos) queue_.push_back(rest);
  }
  if (!started_ && !queue_.empty()) {
    // The first sentences tell the language (up to ~300 bytes of them).
    std::string sample;
    for (const std::string& q : queue_) {
      if (sample.size() > 300) break;
      sample += q + " ";
    }
    start(sample);
  }
  tick();
}

void AiLocalVoice::tick() {
  if (!started_ || failed_) return;
  if (READ_ALOUD.state() == readaloud::State::Idle) {
    // Stopped from elsewhere, or failed while loading.
    if (READ_ALOUD.lastError() != Error::None && error_.empty()) {
      error_ = ReadAloudReader::errorText(READ_ALOUD.lastError(), ReadAloudReader::voiceFor(askedLanguage()));
    }
    failed_ = true;
    queue_.clear();
    return;
  }
  while (!queue_.empty()) {
    readaloud::SpeechItem item;
    item.id = nextId_;
    item.text = queue_.front().c_str();
    if (!READ_ALOUD.enqueue(item)) break;  // its queue is full: again next pass
    ++nextId_;
    queue_.pop_front();
  }
}

void AiLocalVoice::stop() {
  if (started_ && !failed_) READ_ALOUD.stop();
  queue_.clear();
  failed_ = true;  // a stopped voice does not start again for this answer
}

bool AiLocalVoice::speaking() const {
  if (!started_ || failed_ || READ_ALOUD.isPaused()) return false;
  return !queue_.empty() || READ_ALOUD.isSynthesizingOrPlaying();
}

bool AiLocalVoice::paused() const { return started_ && !failed_ && READ_ALOUD.isActive() && READ_ALOUD.isPaused(); }

void AiLocalVoice::resume() { READ_ALOUD.resume(); }

bool AiLocalVoice::bufferBelow(const uint32_t ms) const { return speaking() && READ_ALOUD.speechBufferBelow(ms); }

#endif  // CROSSINK_AI && CROSSINK_TTS
