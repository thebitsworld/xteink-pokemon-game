#pragma once

// xteink-pokemon: from inkdesk-metalio (main/ai_audio.*), on src/platform/PlusAudio (the Metalio Plus; elsewhere the
// speaker fails at once and the answer stays text only).
//
// Audio helpers for the assistant: a PCM queue in PSRAM between whoever
// fetches the voice (network tasks) and whoever plays it, and a speaker task
// that opens the audio path, plays the queue and closes it again (the
// PlusAudio rule: open, write and close from one task).

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <mutex>

/** A queue of 16 kHz samples (PSRAM); push and pop from any task. */
class PcmRing {
public:
    explicit PcmRing(size_t capacity_samples);
    ~PcmRing();
    PcmRing(const PcmRing&) = delete;
    PcmRing& operator=(const PcmRing&) = delete;
    bool Ok() const { return buf_ != nullptr; }
    /** Queue what fits; returns how many were queued. */
    size_t Push(const int16_t* pcm, size_t n);
    size_t Pop(int16_t* out, size_t max);
    size_t Size() const;
    size_t Room() const;
    void Clear();

private:
    mutable std::mutex mu_;
    int16_t* buf_ = nullptr;
    size_t cap_ = 0, head_ = 0, size_ = 0;
};

/**
 * Plays a PcmRing on the speaker from a task of its own: Start() opens the
 * audio path (in that task), the ring is played as it fills; Finish() plays
 * what is left then closes, Stop() drops it and closes. Not for screens that
 * also capture (the voice sessions own the audio in their own task).
 * When the output is changed or lost it pauses (never on through the speaker by itself), and Resume() goes on with
 * what was not heard, on the output set then.
 */
class AiSpeaker {
public:
    ~AiSpeaker();
    bool Start(PcmRing* ring);
    /** The speaker task was started and has not ended. */
    bool Running() const { return running_.load(); }
    /** All queued sound played (or none queued) and the producer said Finish. */
    bool Idle() const { return !running_.load(); }
    /** Something is being played now (for the screen). */
    bool Playing() const { return playing_.load(); }
    /** The output closed: waiting for Resume(). */
    bool Paused() const { return paused_.load(); }
    void Resume() { paused_ = false; }
    /** No more will come: play out, then close (returns at once). */
    void Finish() { finish_ = true; }
    /** Stop now and wait for the task to end. */
    void Stop();
    /** The audio path could not be opened. */
    bool Failed() const { return failed_.load(); }

private:
    static void Task(void* arg);
    PcmRing* ring_ = nullptr;
    void* task_ = nullptr;
    std::atomic<bool> running_{false}, finish_{false}, stop_{false}, playing_{false}, paused_{false}, failed_{false};
};
