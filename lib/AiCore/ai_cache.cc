#include "ai_cache.h"

#include <cstdio>
#include <cstdlib>

namespace {

constexpr const char* kMagic = "AIC1";

void Fnv(uint64_t* h, const std::string& s) {
    for (const char c : s) {
        *h ^= static_cast<unsigned char>(c);
        *h *= 1099511628211ULL;
    }
    // A separator, so ("ab", "c") and ("a", "bc") differ.
    *h ^= 0xFF;
    *h *= 1099511628211ULL;
}

bool Hex(char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); }

} // namespace

std::string AiCacheKey(AiVendor v, const std::string& model, const std::string& system, const std::string& question) {
    uint64_t h = 14695981039346656037ULL;
    Fnv(&h, AiVendorId(v));
    Fnv(&h, model);
    Fnv(&h, system);
    Fnv(&h, question);
    char buf[17];
    snprintf(buf, sizeof(buf), "%016llx", static_cast<unsigned long long>(h));
    return buf;
}

bool AiCacheKeyValid(const std::string& key) {
    if (key.size() != 16) return false;
    for (const char c : key) {
        if (!Hex(c)) return false;
    }
    return true;
}

std::string AiCacheEncode(const AiCachedAnswer& a) {
    // "AIC1\n<vendor>\n<model>\n<answer>": the names never hold a line break (cleaned below).
    auto line = [](const std::string& s) {
        std::string out;
        for (const char c : s) out += (c == '\n' || c == '\r') ? ' ' : c;
        return out;
    };
    return std::string(kMagic) + "\n" + line(a.vendor) + "\n" + line(a.model) + "\n" + a.text;
}

bool AiCacheDecode(const std::string& file, AiCachedAnswer* out) {
    const size_t a = file.find('\n');
    if (a == std::string::npos || file.compare(0, a, kMagic) != 0) return false;
    const size_t b = file.find('\n', a + 1);
    if (b == std::string::npos) return false;
    const size_t c = file.find('\n', b + 1);
    if (c == std::string::npos) return false;
    out->vendor = file.substr(a + 1, b - a - 1);
    out->model = file.substr(b + 1, c - b - 1);
    out->text = file.substr(c + 1);
    return !out->text.empty();
}

void AiCacheIndex::Parse(const std::string& text) {
    entries_.clear();
    size_t at = 0;
    while (at < text.size()) {
        size_t nl = text.find('\n', at);
        if (nl == std::string::npos) nl = text.size();
        std::string line = text.substr(at, nl - at);
        at = nl + 1;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const size_t sp = line.find(' ');
        if (sp == std::string::npos) continue;
        const std::string key = line.substr(0, sp);
        const std::string num = line.substr(sp + 1);
        if (!AiCacheKeyValid(key) || num.empty() || num.size() > 9) continue;
        bool digits = true;
        for (const char c : num) digits = digits && c >= '0' && c <= '9';
        if (!digits) continue;
        Remove(key); // a key twice: the later line wins
        entries_.push_back({key, static_cast<size_t>(strtoul(num.c_str(), nullptr, 10))});
    }
}

std::string AiCacheIndex::Serialize() const {
    std::string out;
    out.reserve(entries_.size() * 24);
    for (const Entry& e : entries_) out += e.key + " " + std::to_string(e.bytes) + "\n";
    return out;
}

bool AiCacheIndex::Has(const std::string& key) const {
    for (const Entry& e : entries_) {
        if (e.key == key) return true;
    }
    return false;
}

bool AiCacheIndex::Touch(const std::string& key) {
    for (size_t i = 0; i < entries_.size(); ++i) {
        if (entries_[i].key == key) {
            const Entry e = entries_[i];
            entries_.erase(entries_.begin() + static_cast<long>(i));
            entries_.push_back(e);
            return true;
        }
    }
    return false;
}

void AiCacheIndex::Remove(const std::string& key) {
    for (size_t i = 0; i < entries_.size(); ++i) {
        if (entries_[i].key == key) {
            entries_.erase(entries_.begin() + static_cast<long>(i));
            return;
        }
    }
}

size_t AiCacheIndex::Bytes() const {
    size_t n = 0;
    for (const Entry& e : entries_) n += e.bytes;
    return n;
}

std::vector<std::string> AiCacheIndex::Add(const std::string& key, size_t bytes) {
    std::vector<std::string> dropped;
    if (!AiCacheKeyValid(key)) return dropped;
    Remove(key);
    entries_.push_back({key, bytes});
    // The oldest go first; the new one stays even when it alone is over the size.
    while (entries_.size() > 1 && (entries_.size() > max_entries_ || Bytes() > max_bytes_)) {
        dropped.push_back(entries_.front().key);
        entries_.erase(entries_.begin());
    }
    return dropped;
}
