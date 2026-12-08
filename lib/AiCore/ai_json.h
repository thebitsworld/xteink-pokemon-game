#pragma once

// Small JSON and Base64 helpers for the AI assistant: quoting and writing
// JSON (json_lite only reads), null-safe lookups into a json_lite::Node, and
// Base64 for the audio the voice APIs carry inside JSON. No ESP-IDF here
// (host-tested by tools/host-render/test_ai.sh).

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "ai_json_lite.h" // json_lite::Node, json_lite::Parse

namespace aijson {

using Node = json_lite::Node;

/** `s` as a JSON string with its quotes (UTF-8 kept, control characters escaped). */
std::string Quote(const std::string& s);
/** A parsed value written back as compact JSON. */
std::string Dump(const Node& n);
bool Parse(const std::string& text, Node* out);

/** The member `key` of an object, or nullptr (also when `n` is nullptr). */
const Node* At(const Node* n, const char* key);
/** Element `i` of an array, or nullptr. */
const Node* At(const Node* n, int i);
/** A string's text ("" for anything else). */
std::string Str(const Node* n);
/** A number (or a numeric string) as an int, `fallback` otherwise. */
int Int(const Node* n, int fallback = 0);
bool IsTrue(const Node* n);

std::string Base64Encode(const uint8_t* data, size_t len);
/** Decode into `out` (appended); whitespace skipped; false on a bad character. */
bool Base64Decode(const char* text, size_t len, std::vector<uint8_t>* out);

} // namespace aijson
