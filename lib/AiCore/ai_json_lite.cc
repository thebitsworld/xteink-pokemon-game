// A small JSON reader for ArduinoJson.h (the Desk weather and PC agent
// answers, a few KB): recursive descent, strings with \uXXXX escapes as
// UTF-8 (surrogate pairs joined), numbers through strtod.

#include "ai_json_lite.h"

#include <cstdlib>
#include <cstring>

namespace json_lite {

namespace {

class Reader {
public:
    Reader(const char* p, const char* end) : p_(p), end_(end) {}

    bool Document(Node* out) {
        if (!Value(out, 0)) return false;
        Space();
        return p_ == end_;
    }

private:
    static constexpr int kMaxDepth = 32;

    void Space() {
        while (p_ < end_ && (*p_ == ' ' || *p_ == '\t' || *p_ == '\n' || *p_ == '\r')) ++p_;
    }

    bool Literal(const char* word) {
        const size_t n = std::strlen(word);
        if (static_cast<size_t>(end_ - p_) < n || std::memcmp(p_, word, n) != 0) return false;
        p_ += n;
        return true;
    }

    static void PutUtf8(std::string& s, uint32_t cp) {
        if (cp < 0x80) {
            s += static_cast<char>(cp);
        } else if (cp < 0x800) {
            s += static_cast<char>(0xC0 | (cp >> 6));
            s += static_cast<char>(0x80 | (cp & 0x3F));
        } else if (cp < 0x10000) {
            s += static_cast<char>(0xE0 | (cp >> 12));
            s += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
            s += static_cast<char>(0x80 | (cp & 0x3F));
        } else {
            s += static_cast<char>(0xF0 | (cp >> 18));
            s += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
            s += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
            s += static_cast<char>(0x80 | (cp & 0x3F));
        }
    }

    bool Hex4(uint32_t* v) {
        if (end_ - p_ < 4) return false;
        *v = 0;
        for (int i = 0; i < 4; ++i) {
            const char c = *p_++;
            *v <<= 4;
            if (c >= '0' && c <= '9') *v |= c - '0';
            else if (c >= 'a' && c <= 'f') *v |= c - 'a' + 10;
            else if (c >= 'A' && c <= 'F') *v |= c - 'A' + 10;
            else return false;
        }
        return true;
    }

    bool String(std::string* out) {
        if (p_ >= end_ || *p_ != '"') return false;
        ++p_;
        while (p_ < end_ && *p_ != '"') {
            if (*p_ != '\\') {
                *out += *p_++;
                continue;
            }
            if (++p_ >= end_) return false;
            const char e = *p_++;
            switch (e) {
            case '"': *out += '"'; break;
            case '\\': *out += '\\'; break;
            case '/': *out += '/'; break;
            case 'b': *out += '\b'; break;
            case 'f': *out += '\f'; break;
            case 'n': *out += '\n'; break;
            case 'r': *out += '\r'; break;
            case 't': *out += '\t'; break;
            case 'u': {
                uint32_t cp = 0;
                if (!Hex4(&cp)) return false;
                if (cp >= 0xD800 && cp < 0xDC00 && end_ - p_ >= 6 && p_[0] == '\\' && p_[1] == 'u') {
                    p_ += 2;
                    uint32_t low = 0;
                    if (!Hex4(&low) || low < 0xDC00 || low > 0xDFFF) return false; // else a code point past Unicode
                    cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
                }
                PutUtf8(*out, cp);
                break;
            }
            default:
                return false;
            }
        }
        if (p_ >= end_) return false;
        ++p_; // closing quote
        return true;
    }

    bool Value(Node* out, int depth) {
        if (depth > kMaxDepth) return false;
        Space();
        if (p_ >= end_) return false;
        const char c = *p_;
        if (c == '{') {
            ++p_;
            out->type = Node::Type::kObject;
            Space();
            if (p_ < end_ && *p_ == '}') {
                ++p_;
                return true;
            }
            while (true) {
                Space();
                std::string key;
                if (!String(&key)) return false;
                Space();
                if (p_ >= end_ || *p_ != ':') return false;
                ++p_;
                out->keys.push_back(std::move(key));
                out->items.emplace_back();
                if (!Value(&out->items.back(), depth + 1)) return false;
                Space();
                if (p_ < end_ && *p_ == ',') {
                    ++p_;
                    continue;
                }
                if (p_ < end_ && *p_ == '}') {
                    ++p_;
                    return true;
                }
                return false;
            }
        }
        if (c == '[') {
            ++p_;
            out->type = Node::Type::kArray;
            Space();
            if (p_ < end_ && *p_ == ']') {
                ++p_;
                return true;
            }
            while (true) {
                out->items.emplace_back();
                if (!Value(&out->items.back(), depth + 1)) return false;
                Space();
                if (p_ < end_ && *p_ == ',') {
                    ++p_;
                    continue;
                }
                if (p_ < end_ && *p_ == ']') {
                    ++p_;
                    return true;
                }
                return false;
            }
        }
        if (c == '"') {
            out->type = Node::Type::kString;
            return String(&out->text);
        }
        if (Literal("true")) {
            out->type = Node::Type::kBool;
            out->boolean = true;
            return true;
        }
        if (Literal("false")) {
            out->type = Node::Type::kBool;
            return true;
        }
        if (Literal("null")) return true;
        // A number: copy it out so strtod stops at the end of the buffer.
        char buf[40];
        size_t n = 0;
        while (p_ < end_ && n + 1 < sizeof(buf) &&
               ((*p_ >= '0' && *p_ <= '9') || *p_ == '-' || *p_ == '+' || *p_ == '.' || *p_ == 'e' || *p_ == 'E')) {
            buf[n++] = *p_++;
        }
        if (n == 0) return false;
        buf[n] = 0;
        char* stop = nullptr;
        out->number = std::strtod(buf, &stop);
        out->type = Node::Type::kNumber;
        return stop == buf + n;
    }

    const char* p_;
    const char* end_;
};

} // namespace

bool Parse(const char* json, size_t length, Node* out) {
    if (json == nullptr) return false;
    *out = {};
    return Reader(json, json + length).Document(out);
}

} // namespace json_lite
