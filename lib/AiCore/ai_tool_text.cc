#include "ai_tool_text.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace {

std::vector<std::string> Words(const std::string& s) {
    std::vector<std::string> out;
    std::string w;
    for (const char c : s) {
        if (c == ' ') {
            if (!w.empty()) out.push_back(w);
            w.clear();
        } else {
            w += c;
        }
    }
    if (!w.empty()) out.push_back(w);
    return out;
}

std::string Joined(const std::vector<std::string>& words) {
    std::string s;
    for (const std::string& w : words) {
        if (!s.empty()) s += ' ';
        s += w;
    }
    return s;
}

void AppendUtf8(std::string* out, uint32_t cp) {
    if (cp < 0x80) {
        *out += static_cast<char>(cp);
    } else if (cp < 0x800) {
        *out += static_cast<char>(0xC0 | (cp >> 6));
        *out += static_cast<char>(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
        *out += static_cast<char>(0xE0 | (cp >> 12));
        *out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        *out += static_cast<char>(0x80 | (cp & 0x3F));
    } else if (cp < 0x110000) {
        *out += static_cast<char>(0xF0 | (cp >> 18));
        *out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
        *out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        *out += static_cast<char>(0x80 | (cp & 0x3F));
    }
}

// An entity at s[i] ('&'): its text into *out and the index after it; false when it is not one.
bool Entity(const std::string& s, size_t i, std::string* out, size_t* next) {
    const size_t semi = s.find(';', i);
    if (semi == std::string::npos || semi - i > 10) return false;
    const std::string name = s.substr(i + 1, semi - i - 1);
    static const struct {
        const char* name;
        const char* text;
    } kNamed[] = {{"amp", "&"}, {"lt", "<"}, {"gt", ">"}, {"quot", "\""}, {"apos", "'"}, {"nbsp", " "}};
    for (const auto& e : kNamed) {
        if (name == e.name) {
            *out = e.text;
            *next = semi + 1;
            return true;
        }
    }
    if (name.size() >= 2 && name[0] == '#') {
        const bool hex = name[1] == 'x' || name[1] == 'X';
        char* end = nullptr;
        const unsigned long cp = strtoul(name.c_str() + (hex ? 2 : 1), &end, hex ? 16 : 10);
        if (end == nullptr || *end != '\0' || cp == 0) return false;
        out->clear();
        AppendUtf8(out, static_cast<uint32_t>(cp));
        *next = semi + 1;
        return true;
    }
    return false;
}

// Tags that end a line of text.
bool BreakTag(const std::string& tag) {
    static const char* const kBreaks[] = {"br", "p", "div", "li", "tr", "hr", "dd", "dt", "h1", "h2", "h3", "h4"};
    std::string name;
    size_t i = tag[0] == '/' ? 1 : 0;
    while (i < tag.size() && std::isalnum(static_cast<unsigned char>(tag[i]))) {
        name += static_cast<char>(std::tolower(static_cast<unsigned char>(tag[i])));
        ++i;
    }
    for (const char* b : kBreaks) {
        if (name == b) return true;
    }
    return false;
}

}  // namespace

int AiTitleScore(const std::string& folded_title, const std::string& folded_query) {
    const std::vector<std::string> tw = Words(folded_title), qw = Words(folded_query);
    if (tw.empty() || qw.empty()) return -1;
    const std::string t = Joined(tw), q = Joined(qw);
    if (t == q) return 1000;
    const size_t pos = (" " + t + " ").find(" " + q + " ");
    if (pos != std::string::npos) return 900 - static_cast<int>(std::min<size_t>(t.size() - q.size(), 300));
    if (t.find(q) != std::string::npos) return 500 - static_cast<int>(std::min<size_t>(t.size() - q.size(), 100));
    int present = 0;
    for (const std::string& w : qw) {
        if (std::find(tw.begin(), tw.end(), w) != tw.end()) ++present;
    }
    const int total = static_cast<int>(qw.size());
    if (present == total) return 300 - std::min(static_cast<int>(tw.size() - qw.size()) * 10, 90);
    if (total >= 2 && present * 2 >= total) return 100 * present / total;
    return -1;
}

std::string AiBookLine(const int number, const std::string& title, const std::string& author, const float percent,
                       const char* state) {
    std::string line = std::to_string(number) + ". " + title;
    if (!author.empty()) line += " - " + author;
    std::string extra;
    if (percent >= 0.0f) {
        char buf[16];
        snprintf(buf, sizeof(buf), "%d%%", static_cast<int>(percent + 0.5f));
        extra = buf;
    }
    if (state != nullptr && state[0] != '\0') extra += (extra.empty() ? "" : ", ") + std::string(state);
    if (!extra.empty()) line += " (" + extra + ")";
    return line;
}

std::string AiPlainDefinition(const std::string& raw, const bool markup, const size_t max_bytes) {
    std::string out;
    bool space = false, brk = false;
    const size_t stop = max_bytes + 64;  // enough past the cut to find a word end
    auto emit = [&](const std::string& text) {
        if (out.empty()) {
            space = brk = false;
        } else if (brk) {
            if (out.back() != ';' && out.back() != ':') out += ';';
            out += ' ';
        } else if (space) {
            out += ' ';
        }
        space = brk = false;
        out += text;
    };
    for (size_t i = 0; i < raw.size() && out.size() < stop;) {
        const char c = raw[i];
        if (markup && c == '<') {
            const size_t end = raw.find('>', i);
            if (end == std::string::npos) break;
            if (end > i + 1 && BreakTag(raw.substr(i + 1, end - i - 1))) brk = true;
            i = end + 1;
            continue;
        }
        if (c == '&') {
            std::string text;
            size_t next = 0;
            if (Entity(raw, i, &text, &next)) {
                if (text == " ") {
                    space = true;
                } else {
                    emit(text);
                }
                i = next;
                continue;
            }
        }
        if (c == '\n' || c == '\r') {
            brk = true;
        } else if (c == ' ' || c == '\t' || c == '\0') {
            space = true;
        } else {
            emit(std::string(1, c));
        }
        ++i;
    }
    if (out.size() <= max_bytes) return out;
    size_t cut = max_bytes;
    while (cut > 0 && (static_cast<unsigned char>(out[cut]) & 0xC0) == 0x80) --cut;
    const size_t sp = out.rfind(' ', cut);
    if (sp != std::string::npos && sp + 80 > cut && sp > 0) cut = sp;
    out.resize(cut);
    while (!out.empty() && (out.back() == ' ' || out.back() == ';' || out.back() == ',')) out.pop_back();
    return out + "...";
}

std::string AiPomodoroText(const AiPomodoroState& s) {
    char buf[256];
    const unsigned left_min = s.remaining_sec / 60, left_sec = s.remaining_sec % 60;
    if (s.idle) {
        snprintf(buf, sizeof(buf), "The Pomodoro timer is not running (a focus round lasts %u minutes).",
                 static_cast<unsigned>(s.phase_minutes));
    } else {
        snprintf(buf, sizeof(buf), "Pomodoro: %s, round %d of %d, %u min %u s left%s.", s.phase, s.round, s.rounds,
                 left_min, left_sec, s.paused ? ", paused" : "");
    }
    std::string text = buf;
    if (s.rounds_today > 0) {
        snprintf(buf, sizeof(buf), " Today: %d focus round(s), %u minutes.", s.rounds_today,
                 static_cast<unsigned>(s.minutes_today));
        text += buf;
    }
    return text;
}

std::string AiVoiceNotesHeader() { return "# Voice notes\n\nNotes said to the assistant with no book open.\n\n"; }

std::string AiVoiceNoteEntry(int year, int month, int day, int hour, int minute, const std::string& text,
                             const std::string& book) {
    char head[48];
    if (year > 0) {
        snprintf(head, sizeof(head), "## %04d-%02d-%02d %02d:%02d\n\n", year, month, day, hour, minute);
    } else {
        snprintf(head, sizeof(head), "## -\n\n");
    }
    // The text with its line breaks, spaces and blank lines around it dropped.
    const auto blank = [](char c) { return c == ' ' || c == '\n' || c == '\r' || c == '\t'; };
    size_t end = text.size();
    while (end > 0 && blank(text[end - 1])) --end;
    size_t start = 0;
    while (start < end && blank(text[start])) ++start;
    std::string body;
    for (size_t i = start; i < end; ++i) {
        if (text[i] != '\r') body += text[i];
    }
    std::string out = head;
    if (!book.empty()) out += "About: " + book + "\n\n";
    return out + body + "\n\n";
}
