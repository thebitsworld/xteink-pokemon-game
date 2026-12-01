#include "ai_json.h"

#include <cmath>
#include <cstdio>
#include <cstring>

namespace aijson {

std::string Quote(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 2);
    out += '"';
    for (const char ch : s) {
        const unsigned char c = static_cast<unsigned char>(ch);
        switch (c) {
        case '"': out += "\\\""; break;
        case '\\': out += "\\\\"; break;
        case '\n': out += "\\n"; break;
        case '\r': out += "\\r"; break;
        case '\t': out += "\\t"; break;
        default:
            if (c < 0x20) {
                char buf[8];
                snprintf(buf, sizeof(buf), "\\u%04x", c);
                out += buf;
            } else {
                out += ch;
            }
        }
    }
    out += '"';
    return out;
}

namespace {

void DumpTo(const Node& n, std::string* out) {
    switch (n.type) {
    case Node::Type::kNull: *out += "null"; break;
    case Node::Type::kBool: *out += n.boolean ? "true" : "false"; break;
    case Node::Type::kNumber: {
        char buf[32];
        if (std::isfinite(n.number) && n.number == std::floor(n.number) && std::fabs(n.number) < 1e15) {
            snprintf(buf, sizeof(buf), "%lld", static_cast<long long>(n.number));
        } else if (std::isfinite(n.number)) {
            snprintf(buf, sizeof(buf), "%.17g", n.number);
        } else {
            snprintf(buf, sizeof(buf), "null");
        }
        *out += buf;
        break;
    }
    case Node::Type::kString: *out += Quote(n.text); break;
    case Node::Type::kArray:
        *out += '[';
        for (size_t i = 0; i < n.items.size(); ++i) {
            if (i) *out += ',';
            DumpTo(n.items[i], out);
        }
        *out += ']';
        break;
    case Node::Type::kObject:
        *out += '{';
        for (size_t i = 0; i < n.items.size(); ++i) {
            if (i) *out += ',';
            *out += Quote(i < n.keys.size() ? n.keys[i] : std::string());
            *out += ':';
            DumpTo(n.items[i], out);
        }
        *out += '}';
        break;
    }
}

} // namespace

std::string Dump(const Node& n) {
    std::string out;
    DumpTo(n, &out);
    return out;
}

bool Parse(const std::string& text, Node* out) {
    *out = Node();
    return json_lite::Parse(text.data(), text.size(), out);
}

const Node* At(const Node* n, const char* key) {
    if (n == nullptr || n->type != Node::Type::kObject) return nullptr;
    for (size_t i = 0; i < n->keys.size() && i < n->items.size(); ++i) {
        if (n->keys[i] == key) return &n->items[i];
    }
    return nullptr;
}

const Node* At(const Node* n, int i) {
    if (n == nullptr || n->type != Node::Type::kArray || i < 0 || static_cast<size_t>(i) >= n->items.size()) return nullptr;
    return &n->items[i];
}

std::string Str(const Node* n) { return n != nullptr && n->type == Node::Type::kString ? n->text : std::string(); }

int Int(const Node* n, int fallback) {
    if (n == nullptr) return fallback;
    if (n->type == Node::Type::kNumber) return json_lite::ToInteger<int>(n->number);
    if (n->type == Node::Type::kString && !n->text.empty()) {
        char* end = nullptr;
        const long v = strtol(n->text.c_str(), &end, 10);
        if (end != nullptr && *end == '\0') return static_cast<int>(v);
    }
    return fallback;
}

bool IsTrue(const Node* n) { return n != nullptr && n->type == Node::Type::kBool && n->boolean; }

std::string Base64Encode(const uint8_t* data, size_t len) {
    static const char kAlphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve((len + 2) / 3 * 4);
    size_t i = 0;
    for (; i + 2 < len; i += 3) {
        const uint32_t v = (data[i] << 16) | (data[i + 1] << 8) | data[i + 2];
        out += kAlphabet[(v >> 18) & 63];
        out += kAlphabet[(v >> 12) & 63];
        out += kAlphabet[(v >> 6) & 63];
        out += kAlphabet[v & 63];
    }
    if (i < len) {
        uint32_t v = data[i] << 16;
        if (i + 1 < len) v |= data[i + 1] << 8;
        out += kAlphabet[(v >> 18) & 63];
        out += kAlphabet[(v >> 12) & 63];
        out += i + 1 < len ? kAlphabet[(v >> 6) & 63] : '=';
        out += '=';
    }
    return out;
}

bool Base64Decode(const char* text, size_t len, std::vector<uint8_t>* out) {
    uint32_t acc = 0;
    int bits = 0;
    for (size_t i = 0; i < len; ++i) {
        const char c = text[i];
        int v;
        if (c >= 'A' && c <= 'Z') v = c - 'A';
        else if (c >= 'a' && c <= 'z') v = c - 'a' + 26;
        else if (c >= '0' && c <= '9') v = c - '0' + 52;
        else if (c == '+' || c == '-') v = 62; // "-" and "_": the URL-safe alphabet
        else if (c == '/' || c == '_') v = 63;
        else if (c == '=') break;
        else if (c == ' ' || c == '\n' || c == '\r' || c == '\t') continue;
        else return false;
        acc = (acc << 6) | static_cast<uint32_t>(v);
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            out->push_back(static_cast<uint8_t>((acc >> bits) & 0xFF));
        }
    }
    return true;
}

} // namespace aijson
