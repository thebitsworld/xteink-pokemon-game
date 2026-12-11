#include "MobiHtml.h"

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstring>
#include <vector>

namespace mobi {
namespace html {
namespace {

void appendUtf8(std::string& out, const uint32_t cp) {
  if (cp < 0x80) {
    out += static_cast<char>(cp);
  } else if (cp < 0x800) {
    out += static_cast<char>(0xC0 | cp >> 6);
    out += static_cast<char>(0x80 | (cp & 0x3F));
  } else if (cp < 0x10000) {
    out += static_cast<char>(0xE0 | cp >> 12);
    out += static_cast<char>(0x80 | (cp >> 6 & 0x3F));
    out += static_cast<char>(0x80 | (cp & 0x3F));
  } else {
    out += static_cast<char>(0xF0 | cp >> 18);
    out += static_cast<char>(0x80 | (cp >> 12 & 0x3F));
    out += static_cast<char>(0x80 | (cp >> 6 & 0x3F));
    out += static_cast<char>(0x80 | (cp & 0x3F));
  }
}

bool xmlChar(const uint32_t cp) {
  return cp == 0x9 || cp == 0xA || cp == 0xD || (cp >= 0x20 && cp <= 0xD7FF) || (cp >= 0xE000 && cp <= 0xFFFD) ||
         (cp >= 0x10000 && cp <= 0x10FFFF);
}

// Latin-1 160..255, in order.
constexpr const char* LATIN1[96] = {
    "nbsp",   "iexcl",  "cent",   "pound",  "curren", "yen",    "brvbar", "sect",   "uml",    "copy",   "ordf",
    "laquo",  "not",    "shy",    "reg",    "macr",   "deg",    "plusmn", "sup2",   "sup3",   "acute",  "micro",
    "para",   "middot", "cedil",  "sup1",   "ordm",   "raquo",  "frac14", "frac12", "frac34", "iquest", "Agrave",
    "Aacute", "Acirc",  "Atilde", "Auml",   "Aring",  "AElig",  "Ccedil", "Egrave", "Eacute", "Ecirc",  "Euml",
    "Igrave", "Iacute", "Icirc",  "Iuml",   "ETH",    "Ntilde", "Ograve", "Oacute", "Ocirc",  "Otilde", "Ouml",
    "times",  "Oslash", "Ugrave", "Uacute", "Ucirc",  "Uuml",   "Yacute", "THORN",  "szlig",  "agrave", "aacute",
    "acirc",  "atilde", "auml",   "aring",  "aelig",  "ccedil", "egrave", "eacute", "ecirc",  "euml",   "igrave",
    "iacute", "icirc",  "iuml",   "eth",    "ntilde", "ograve", "oacute", "ocirc",  "otilde", "ouml",   "divide",
    "oslash", "ugrave", "uacute", "ucirc",  "uuml",   "yacute", "thorn",  "yuml"};

struct Named {
  const char* name;
  uint32_t cp;
};
constexpr Named OTHER[] = {
    {"quot", 0x22},     {"amp", 0x26},      {"apos", 0x27},     {"lt", 0x3C},       {"gt", 0x3E},
    {"OElig", 0x152},   {"oelig", 0x153},   {"Scaron", 0x160},  {"scaron", 0x161},  {"Yuml", 0x178},
    {"fnof", 0x192},    {"circ", 0x2C6},    {"tilde", 0x2DC},   {"ensp", 0x2002},   {"emsp", 0x2003},
    {"thinsp", 0x2009}, {"zwnj", 0x200C},   {"zwj", 0x200D},    {"lrm", 0x200E},    {"rlm", 0x200F},
    {"ndash", 0x2013},  {"mdash", 0x2014},  {"lsquo", 0x2018},  {"rsquo", 0x2019},  {"sbquo", 0x201A},
    {"ldquo", 0x201C},  {"rdquo", 0x201D},  {"bdquo", 0x201E},  {"dagger", 0x2020}, {"Dagger", 0x2021},
    {"bull", 0x2022},   {"hellip", 0x2026}, {"permil", 0x2030}, {"prime", 0x2032},  {"Prime", 0x2033},
    {"lsaquo", 0x2039}, {"rsaquo", 0x203A}, {"oline", 0x203E},  {"frasl", 0x2044},  {"euro", 0x20AC},
    {"trade", 0x2122},  {"larr", 0x2190},   {"uarr", 0x2191},   {"rarr", 0x2192},   {"darr", 0x2193},
    {"harr", 0x2194},   {"minus", 0x2212},  {"infin", 0x221E},  {"ne", 0x2260},     {"le", 0x2264},
    {"ge", 0x2265},     {"loz", 0x25CA},    {"spades", 0x2660}, {"clubs", 0x2663},  {"hearts", 0x2665},
    {"diams", 0x2666},  {"Alpha", 0x391},   {"Beta", 0x392},    {"Gamma", 0x393},   {"Delta", 0x394},
    {"Omega", 0x3A9},   {"alpha", 0x3B1},   {"beta", 0x3B2},    {"gamma", 0x3B3},   {"delta", 0x3B4},
    {"pi", 0x3C0},      {"sigma", 0x3C3},   {"mu", 0x3BC},      {"omega", 0x3C9},
};

// An entity at in[pos] == '&': its character appended to `out`, the bytes consumed returned (0 = not one).
size_t decodeEntity(const std::string& in, const size_t pos, std::string& out) {
  const size_t semi = in.find(';', pos + 1);
  if (semi == std::string::npos || semi - pos > 12 || semi == pos + 1) return 0;
  const std::string name = in.substr(pos + 1, semi - pos - 1);
  uint32_t cp = 0;
  if (name[0] == '#') {
    const bool hex = name.size() > 1 && (name[1] == 'x' || name[1] == 'X');
    const size_t start = hex ? 2 : 1;
    if (start >= name.size()) return 0;
    for (size_t i = start; i < name.size(); ++i) {
      const char c = name[i];
      uint32_t digit;
      if (c >= '0' && c <= '9') {
        digit = static_cast<uint32_t>(c - '0');
      } else if (hex && std::isxdigit(static_cast<unsigned char>(c))) {
        digit = static_cast<uint32_t>(std::tolower(static_cast<unsigned char>(c)) - 'a' + 10);
      } else {
        return 0;
      }
      cp = cp * (hex ? 16u : 10u) + digit;
      if (cp > 0x10FFFF) return 0;
    }
  } else {
    bool found = false;
    for (int i = 0; i < 96 && !found; ++i) {
      if (name == LATIN1[i]) {
        cp = static_cast<uint32_t>(160 + i);
        found = true;
      }
    }
    for (const Named& n : OTHER) {
      if (!found && name == n.name) {
        cp = n.cp;
        found = true;
      }
    }
    if (!found) return 0;
  }
  if (!xmlChar(cp)) return semi - pos + 1;  // dropped
  appendUtf8(out, cp);
  return semi - pos + 1;
}

// Text with its entities decoded, then escaped for XML.
void appendDecoded(std::string& out, const std::string& in, size_t from, const size_t to, const bool attribute) {
  std::string decoded;
  while (from < to) {
    if (in[from] == '&') {
      const size_t used = decodeEntity(in, from, decoded);
      if (used > 0 && from + used <= to) {
        from += used;
        continue;
      }
    }
    decoded += in[from++];
  }
  appendEscaped(out, decoded, attribute);
}

bool nameChar(const char c) {
  return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == ':' || c == '-' || c == '_' || c == '.';
}

bool validAttribute(const std::string& name) {
  if (name.empty() || name.find(':') != std::string::npos) return false;
  if (!std::isalpha(static_cast<unsigned char>(name[0])) && name[0] != '_') return false;
  return std::all_of(name.begin(), name.end(), [](const char c) {
    return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '-' || c == '_' || c == '.';
  });
}

std::string lower(std::string s) {
  for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return s;
}

bool isOneOf(const std::string& name, std::initializer_list<const char*> set) {
  for (const char* s : set) {
    if (name == s) return true;
  }
  return false;
}

bool isVoid(const std::string& t) {
  return isOneOf(t, {"br", "img", "hr", "meta", "link", "input", "col", "area", "base", "param", "wbr"});
}
// Not written (their text is): page structure the EPUB wrapper provides, Mobipocket's own tags.
bool isDropped(const std::string& t) {
  return t.find(':') != std::string::npos ||
         isOneOf(t, {"guide", "reference", "head", "title", "meta", "style", "script", "html", "body"});
}
bool closesP(const std::string& t) {
  return isOneOf(t, {"p", "div", "h1", "h2", "h3", "h4", "h5", "h6", "ul", "ol", "table", "blockquote", "pre", "hr",
                     "dl"});
}

}  // namespace

void appendEscaped(std::string& out, const std::string& text, const bool attribute) {
  for (const char c : text) {
    switch (c) {
      case '&':
        out += "&amp;";
        break;
      case '<':
        out += "&lt;";
        break;
      case '>':
        out += "&gt;";
        break;
      case '"':
        if (attribute) {
          out += "&quot;";
          break;
        }
        out += c;
        break;
      default:
        out += c;
    }
  }
}

std::string sanitizeUtf8(const std::string& in) {
  std::string out;
  out.reserve(in.size());
  size_t i = 0;
  const size_t n = in.size();
  while (i < n) {
    const auto c = static_cast<uint8_t>(in[i]);
    if (c < 0x80) {
      if (c >= 0x20 || c == 0x9 || c == 0xA || c == 0xD) out += static_cast<char>(c);
      ++i;
      continue;
    }
    size_t len = 0;
    uint32_t cp = 0;
    if ((c & 0xE0) == 0xC0) {
      len = 2;
      cp = c & 0x1Fu;
    } else if ((c & 0xF0) == 0xE0) {
      len = 3;
      cp = c & 0x0Fu;
    } else if ((c & 0xF8) == 0xF0) {
      len = 4;
      cp = c & 0x07u;
    }
    bool ok = len > 0 && i + len <= n;
    for (size_t k = 1; ok && k < len; ++k) {
      const auto cc = static_cast<uint8_t>(in[i + k]);
      if ((cc & 0xC0) != 0x80) {
        ok = false;
      } else {
        cp = cp << 6 | (cc & 0x3Fu);
      }
    }
    // Overlong forms, surrogates and non-characters are not text.
    if (ok && ((len == 2 && cp < 0x80) || (len == 3 && cp < 0x800) || (len == 4 && cp < 0x10000) || !xmlChar(cp))) {
      ok = false;
    }
    if (ok) {
      out.append(in, i, len);
      i += len;
    } else {
      out += "\xEF\xBF\xBD";
      ++i;
    }
  }
  return out;
}

std::string tidy(const std::string& in) {
  std::string out;
  out.reserve(in.size() + in.size() / 8);
  std::vector<std::string> stack;
  const auto inStack = [&](const char* t) { return std::find(stack.begin(), stack.end(), t) != stack.end(); };
  const auto closeTo = [&](const std::string& tag) {
    while (!stack.empty()) {
      const std::string t = stack.back();
      stack.pop_back();
      out += "</" + t + ">";
      if (t == tag) return;
    }
  };
  size_t i = 0;
  const size_t n = in.size();
  while (i < n) {
    if (in[i] != '<') {
      size_t e = in.find('<', i);
      if (e == std::string::npos) e = n;
      appendDecoded(out, in, i, e, false);
      i = e;
      continue;
    }
    if (in.compare(i, 4, "<!--") == 0) {
      const size_t e = in.find("-->", i + 4);
      i = e == std::string::npos ? n : e + 3;
      continue;
    }
    if (i + 1 < n && (in[i + 1] == '!' || in[i + 1] == '?')) {
      const size_t e = in.find('>', i);
      i = e == std::string::npos ? n : e + 1;
      continue;
    }
    const bool end = i + 1 < n && in[i + 1] == '/';
    size_t p = i + (end ? 2 : 1);
    const size_t nameStart = p;
    while (p < n && nameChar(in[p])) ++p;
    if (p == nameStart) {  // a lone '<' in text
      out += "&lt;";
      ++i;
      continue;
    }
    const std::string name = lower(in.substr(nameStart, p - nameStart));
    std::vector<std::pair<std::string, std::string>> attrs;
    bool selfClose = false;
    while (p < n && in[p] != '>') {
      const char c = in[p];
      if (std::isspace(static_cast<unsigned char>(c))) {
        ++p;
        continue;
      }
      if (c == '/') {
        selfClose = true;
        ++p;
        continue;
      }
      const size_t attrStart = p;
      while (p < n && !std::isspace(static_cast<unsigned char>(in[p])) && in[p] != '=' && in[p] != '>' &&
             !(in[p] == '/' && p + 1 < n && in[p + 1] == '>')) {
        ++p;
      }
      const std::string attrName = lower(in.substr(attrStart, p - attrStart));
      while (p < n && std::isspace(static_cast<unsigned char>(in[p]))) ++p;
      std::string value;
      bool hasValue = false;
      if (p < n && in[p] == '=') {
        ++p;
        while (p < n && std::isspace(static_cast<unsigned char>(in[p]))) ++p;
        hasValue = true;
        if (p < n && (in[p] == '"' || in[p] == '\'')) {
          const char q = in[p++];
          const size_t vs = p;
          while (p < n && in[p] != q) ++p;
          value = in.substr(vs, p - vs);
          if (p < n) ++p;
        } else {
          const size_t vs = p;
          while (p < n && !std::isspace(static_cast<unsigned char>(in[p])) && in[p] != '>') ++p;
          value = in.substr(vs, p - vs);
        }
      }
      if (attrName.empty()) {
        if (p == attrStart) ++p;  // a stray '=' or the like: step over it
        continue;
      }
      attrs.emplace_back(attrName, hasValue ? value : attrName);
    }
    i = p < n ? p + 1 : n;

    if (end) {
      if (!isDropped(name) && !isVoid(name) && inStack(name.c_str())) closeTo(name);
      continue;
    }
    if (!selfClose && isOneOf(name, {"style", "script", "title"})) {
      // Their text is not book text: skip to the closing tag.
      size_t close = i;
      while ((close = in.find("</", close)) != std::string::npos &&
             lower(in.substr(close + 2, name.size())) != name) {
        close += 2;
      }
      i = close == std::string::npos ? n : close;
      continue;
    }
    if (isDropped(name)) continue;
    if (closesP(name) && inStack("p")) closeTo("p");
    if (name == "li" && inStack("li")) closeTo("li");
    std::string tag = "<" + name;
    std::vector<std::string> seen;
    for (const auto& [attrName, value] : attrs) {
      if (!validAttribute(attrName) || std::find(seen.begin(), seen.end(), attrName) != seen.end()) continue;
      seen.push_back(attrName);
      tag += " " + attrName + "=\"";
      appendDecoded(tag, value, 0, value.size(), true);
      tag += "\"";
    }
    if (isVoid(name)) {
      out += tag + "/>";
    } else if (selfClose) {
      out += tag + "></" + name + ">";
    } else {
      out += tag + ">";
      stack.push_back(name);
    }
  }
  while (!stack.empty()) {
    out += "</" + stack.back() + ">";
    stack.pop_back();
  }
  return out;
}

}  // namespace html
}  // namespace mobi
