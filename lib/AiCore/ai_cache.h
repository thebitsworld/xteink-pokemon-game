#pragma once

// xteink-pokemon (PLAN 106c): answers kept on the card so asking the same thing again costs no quota. The pure part:
// the key of a question, the index of what is kept (oldest first, dropped past a count or a size), and the file each
// answer is kept in. The device side (src/ai/ai_answer_cache.*) reads and writes them under /.crosspoint/ai-cache/.
// No I/O: test/ai_core tests it on the PC.

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "ai_proto.h"

/**
 * The key of a question: 16 hex digits (FNV-1a 64) over who answers (vendor and model), the system prompt (it names
 * the answer's language) and the question itself, which holds the book's title, the page or passage text and the
 * task. The same page asked the same way of the same AI gets the same key; a typed question only when its words are
 * the same.
 */
std::string AiCacheKey(AiVendor v, const std::string& model, const std::string& system, const std::string& question);
/** True for a string AiCacheKey could have made (a file name is built from it). */
bool AiCacheKeyValid(const std::string& key);

/** What one kept answer's file holds: who answered and the answer. */
struct AiCachedAnswer {
    std::string vendor;  // AiVendorName when it was asked
    std::string model;
    std::string text;
};
std::string AiCacheEncode(const AiCachedAnswer& a);
bool AiCacheDecode(const std::string& file, AiCachedAnswer* out);

/** The index: one "key bytes" line per answer, oldest first; a hit moves to the end. */
class AiCacheIndex {
public:
    static constexpr size_t kMaxEntries = 200;
    static constexpr size_t kMaxBytes = 1024 * 1024;

    explicit AiCacheIndex(size_t max_entries = kMaxEntries, size_t max_bytes = kMaxBytes)
        : max_entries_(max_entries), max_bytes_(max_bytes) {}
    /** Lines that do not parse are skipped (a damaged index loses those answers only). */
    void Parse(const std::string& text);
    std::string Serialize() const;
    bool Has(const std::string& key) const;
    /** Marks `key` as just used (newest); false if it is not kept. */
    bool Touch(const std::string& key);
    /** Adds (or replaces) `key` with a file of `bytes`; returns the keys dropped to stay within the limits. */
    std::vector<std::string> Add(const std::string& key, size_t bytes);
    void Remove(const std::string& key);
    size_t Count() const { return entries_.size(); }
    size_t Bytes() const;

private:
    struct Entry {
        std::string key;
        size_t bytes;
    };
    std::vector<Entry> entries_;
    size_t max_entries_, max_bytes_;
};
