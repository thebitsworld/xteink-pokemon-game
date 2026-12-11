#pragma once

#include <string>

// Mobipocket HTML (KF7) made well-formed XHTML for the EPUB reader's XML parser.
namespace mobi {
namespace html {

// Lenient HTML (UTF-8) -> well-formed XHTML body markup: tags closed, attributes quoted, Mobipocket and
// namespaced tags dropped (their text kept), HTML entities turned into characters.
std::string tidy(const std::string& in);

// Invalid UTF-8 replaced by U+FFFD and characters XML forbids (C0 controls but tab / LF / CR) dropped.
std::string sanitizeUtf8(const std::string& in);

// Text for an XML document: & < > (and " in an attribute) escaped.
void appendEscaped(std::string& out, const std::string& text, bool attribute);

}  // namespace html
}  // namespace mobi
