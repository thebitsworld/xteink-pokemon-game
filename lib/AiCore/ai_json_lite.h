#pragma once

// xteink-pokemon: inkdesk-metalio's small JSON reader (components/desk/json_lite.cc), without its ArduinoJson.h
// shim: the firmware has the real ArduinoJson, the AI code reads json_lite::Node directly.

#include <cstddef>
#include <cstdint>
#include <limits>
#include <string>
#include <vector>

namespace json_lite {

struct Node {
    enum class Type : uint8_t { kNull, kBool, kNumber, kString, kArray, kObject };
    Type type = Type::kNull;
    bool boolean = false;
    double number = 0;
    std::string text;
    std::vector<std::string> keys; // objects: keys[i] names items[i]
    std::vector<Node> items;       // array elements or object values
};

/** Parse `length` bytes of JSON into `out`; false on a syntax error. */
bool Parse(const char* json, size_t length, Node* out);

// A number out of the integer's range (1e99 from a server) is clamped: the plain conversion is undefined behaviour.
template <typename T>
T ToInteger(double v) {
    if (v != v) return 0; // NaN
    if (v <= static_cast<double>(std::numeric_limits<T>::min())) return std::numeric_limits<T>::min();
    if (v >= static_cast<double>(std::numeric_limits<T>::max())) return std::numeric_limits<T>::max();
    return static_cast<T>(v);
}

} // namespace json_lite
