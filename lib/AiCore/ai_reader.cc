#include "ai_reader.h"

#include <algorithm>
#include <cstring>

#include "ai_proto.h"

namespace {

constexpr size_t kContentsBytes = 1500;  // table of contents titles in a question
constexpr size_t kSelectionBytes = 400;  // a selection quoted in a question
constexpr size_t kPageBytes = 5000;      // one page's text (a page is ~1-3 KB)
constexpr size_t kAskChapterBytes = 6000; // the chapter before the page, for a question about the page
constexpr size_t kWordSnap = 160;        // a cut moves at most this far to land between words

bool IsSpace(const char c) { return c == ' ' || c == '\n' || c == '\r' || c == '\t'; }
bool IsCont(const char c) { return (static_cast<unsigned char>(c) & 0xC0) == 0x80; }

std::string Trim(const std::string& s) {
    size_t b = 0, e = s.size();
    while (b < e && IsSpace(s[b])) ++b;
    while (e > b && IsSpace(s[e - 1])) --e;
    return s.substr(b, e - b);
}

std::string Quoted(const std::string& text) { return "\"\"\"\n" + text + "\n\"\"\""; }

// Lines "- title" for the contents up to here, the last ones kept when they do not all fit.
std::string ContentsText(const AiReadingPlace& place) {
    std::vector<const std::string*> kept;
    size_t used = 0;
    bool cut = false;
    for (size_t i = place.contents.size(); i-- > 0;) {
        const std::string& title = place.contents[i];
        if (title.empty()) continue;
        if (used + title.size() + 3 > kContentsBytes) {
            cut = true;
            break;
        }
        used += title.size() + 3;
        kept.push_back(&title);
    }
    if (kept.empty()) return {};
    std::string out = "Table of contents up to the current chapter:\n";
    if (cut) out += "- ...\n";
    for (size_t i = kept.size(); i-- > 0;) out += "- " + *kept[i] + "\n";
    return out;
}

const char* kNoSpoilers =
    "Never reveal, hint at or foreshadow anything the book has not shown yet at the reader's position (no spoilers): "
    "if you know this book, use what you know of it only up to this point, and if you are not sure whether something "
    "comes later, leave it out.";

// An end mark (. ! ? …) ending at byte `p` of `t`, after any closing quotes or brackets.
bool EndsSentence(const std::string& t, size_t p) {
    for (;;) {
        if (p >= 1 && std::strchr("\"')]", t[p - 1]) != nullptr) {
            --p;
        } else if (p >= 3 && (t.compare(p - 3, 3, "\xE2\x80\x9D") == 0 || t.compare(p - 3, 3, "\xE2\x80\x99") == 0)) {
            p -= 3;
        } else if (p >= 2 && t.compare(p - 2, 2, "\xC2\xBB") == 0) {
            p -= 2;
        } else {
            break;
        }
    }
    if (p >= 1 && (t[p - 1] == '.' || t[p - 1] == '!' || t[p - 1] == '?')) return true;
    return p >= 3 && t.compare(p - 3, 3, "\xE2\x80\xA6") == 0;
}

// A sentence ends at the white space at byte `space`: an end mark before it, and the next word does not start in lower
// case ("Who is it?" asked the fox. - the question mark ends no sentence there).
bool Boundary(const std::string& t, const size_t space) {
    if (!EndsSentence(t, space)) return false;
    size_t next = space;
    while (next < t.size() && IsSpace(t[next])) ++next;
    return next >= t.size() || !(t[next] >= 'a' && t[next] <= 'z');
}

// The selection's first word without punctuation around it.
std::string FirstWord(const std::string& s) {
    size_t b = 0;
    while (b < s.size() && (IsSpace(s[b]) || std::strchr("\"'([{-", s[b]) != nullptr)) ++b;
    size_t e = b;
    while (e < s.size() && !IsSpace(s[e])) ++e;
    while (e > b && std::strchr("\"'.,;:!?)]}", s[e - 1]) != nullptr) --e;
    return s.substr(b, e - b);
}

} // namespace

std::string AiHead(const std::string& text, const size_t max) {
    if (text.size() <= max) return text;
    size_t n = max;
    while (n > 0 && IsCont(text[n])) --n;
    for (size_t i = n; i > 0 && n - i < kWordSnap; --i) {
        if (IsSpace(text[i])) {
            n = i;
            break;
        }
    }
    return text.substr(0, n);
}

std::string AiTail(const std::string& text, const size_t max) {
    if (text.size() <= max) return text;
    size_t from = text.size() - max;
    while (from < text.size() && IsCont(text[from])) ++from;
    for (size_t i = from; i < text.size() && i - from < kWordSnap; ++i) {
        if (IsSpace(text[i])) {
            from = i + 1;
            break;
        }
    }
    return text.substr(from);
}

size_t AiRecapEarlierRoom(const size_t chapter_bytes) {
    return kAiRecapTextBytes - std::min(chapter_bytes, kAiRecapChapterBytes);
}

std::string AiPlaceText(const AiReadingPlace& place) {
    std::string out;
    if (!place.title.empty()) {
        out += "Book: \"" + place.title + "\"";
        if (!place.author.empty()) out += " by " + place.author;
        if (!place.language.empty()) out += " (language: " + place.language + ")";
        out += ".\n";
    }
    std::string where;
    if (!place.chapter.empty()) where += "chapter \"" + place.chapter + "\"";
    if (place.page > 0) {
        if (!where.empty()) where += ", ";
        where += "page " + std::to_string(place.page);
        if (place.pages >= place.page) where += " of " + std::to_string(place.pages);
        where += " of the chapter";
    }
    if (place.percent >= 0) {
        if (!where.empty()) where += ", ";
        where += "about " + std::to_string(std::min(place.percent, 100)) + "% into the book";
    }
    if (!where.empty()) out += "Reading position: " + where + ".\n";
    return out;
}

std::string AiRecapPrompt(const AiReadingPlace& place, const std::string& chapter_so_far,
                          const std::vector<std::string>& earlier) {
    const std::string chapter = AiTail(Trim(chapter_so_far), kAiRecapChapterBytes);
    size_t room = AiRecapEarlierRoom(chapter.size());
    std::vector<std::string> pieces;  // nearest first
    for (const std::string& text : earlier) {
        if (room < 200) break;
        std::string piece = AiTail(Trim(text), room);
        if (piece.empty()) continue;
        room -= std::min(room, piece.size());
        pieces.push_back(std::move(piece));
    }
    std::string out =
        "Recap the book so far for a reader who is at the position below and wants to remember what has happened: "
        "the main characters and how they stand to each other, the main events in order, and where things stand now, "
        "with the most detail on the recent part. If the book is not a story, recap the ideas and arguments covered so "
        "far instead. Use the text given below; for what came before it, use what you know of the book if it is a "
        "well-known one, only up to this position, and otherwise say that the recap covers the text given. ";
    out += kNoSpoilers;
    out += " Answer in " + AiLanguageName() + ".\n\n";
    out += AiPlaceText(place);
    const std::string contents = ContentsText(place);
    if (!contents.empty()) out += "\n" + contents;
    if (!pieces.empty()) {
        out += "\nText from earlier in the book (the end of the chapters before this one):\n";
        std::string joined;
        for (size_t i = pieces.size(); i-- > 0;) {
            if (!joined.empty()) joined += "\n[...]\n";
            joined += pieces[i];
        }
        out += Quoted(joined) + "\n";
    }
    if (!chapter.empty()) {
        out += "\nThe current chapter";
        if (chapter.size() < Trim(chapter_so_far).size()) out += " (its last part)";
        out += " up to the end of the page the reader is on:\n" + Quoted(chapter) + "\n";
    }
    return out;
}

std::string AiWhoWhatPrompt(const AiReadingPlace& place, const std::string& selection, const std::string& page_text) {
    std::string out = "In the book below, who or what is \"" + AiHead(Trim(selection), kSelectionBytes) +
                      "\"? Say who or what it is as far as the book has shown up to the reader's position: what it "
                      "is (a character, a place, a thing, a term...), its role and how it relates to the other people "
                      "or things so far, and what has been said about it up to here. If the book has not said much "
                      "yet, say what can be told and that the book has not told more so far. ";
    out += kNoSpoilers;
    out += " Answer in " + AiLanguageName() + ".\n\n";
    out += AiPlaceText(place);
    const std::string contents = ContentsText(place);
    if (!contents.empty()) out += "\n" + contents;
    const std::string page = Trim(page_text);
    if (!page.empty()) out += "\nThe page where the reader found it:\n" + Quoted(AiHead(page, kPageBytes)) + "\n";
    return out;
}

std::string AiSentenceAround(const std::string& text, const std::string& selection) {
    const std::string sel = Trim(selection);
    if (sel.empty() || text.empty()) return {};
    size_t pos = text.find(sel);
    size_t len = sel.size();
    if (pos == std::string::npos) {
        const std::string word = FirstWord(sel);
        if (word.empty()) return {};
        pos = text.find(word);
        len = word.size();
        if (pos == std::string::npos) return {};
    }
    size_t start = pos;
    while (start > 0) {
        const char c = text[start - 1];
        if (c == '\n' || c == '\r') break;
        if (IsSpace(c) && Boundary(text, start - 1)) break;
        --start;
    }
    size_t end = pos + len;
    while (end < text.size()) {
        const char c = text[end];
        if (c == '\n' || c == '\r') break;
        if (IsSpace(c) && Boundary(text, end)) break;
        ++end;
    }
    // A sentence without end marks nearby (verse, a list): a window around the selection.
    constexpr size_t kWindow = 500;
    if (pos - start > kWindow) {
        start = pos - kWindow;
        while (start < pos && IsCont(text[start])) ++start;
    }
    if (end - (pos + len) > kWindow) {
        end = pos + len + kWindow;
        while (end > pos + len && end < text.size() && IsCont(text[end])) --end;
    }
    return Trim(text.substr(start, end - start));
}

std::string AiMeaningPrompt(const AiReadingPlace& place, const std::string& selection, const std::string& sentence) {
    const std::string sel = AiHead(Trim(selection), kSelectionBytes);
    const std::string& lang = AiLanguageName();
    std::string out = "Explain the word or expression \"" + sel +
                      "\" as it is used in the sentence below (from a book). Give, concisely and in this order: "
                      "its meaning in this exact sentence (only the sense used here, not every sense it has); "
                      "its pronunciation in IPA, and when the word is not in " + lang +
                      ", also a simple respelling a " + lang + " speaker can read; its part of speech (or the kind "
                      "of expression: idiom, phrasal verb...), with its base form if it is inflected here; one short "
                      "example sentence using it in the same sense, in the word's own language, followed by its "
                      "translation into " + lang + " when that language is not " + lang +
                      ". No introduction, no other senses, no long notes. Answer in " + lang + ".\n\n";
    out += AiPlaceText(place);
    const std::string s = Trim(sentence);
    if (!s.empty()) out += "\nThe sentence:\n" + Quoted(AiHead(s, kPageBytes)) + "\n";
    return out;
}

std::string AiAskPagePrompt(const AiReadingPlace& place, const std::string& question, const std::string& page_text,
                            const std::string& chapter_before) {
    std::string out = "The reader of the book below asks a question about the page they are reading. Answer it from "
                      "the page and the chapter so far given below; you may add what you know of the book if it is a "
                      "well-known one. If the answer is not in the text given, say so. ";
    out += kNoSpoilers;
    out += " Answer in " + AiLanguageName() + ".\n\n";
    out += AiPlaceText(place);
    const std::string before = AiTail(Trim(chapter_before), kAskChapterBytes);
    if (!before.empty()) out += "\nThe chapter before this page:\n" + Quoted(before) + "\n";
    const std::string page = Trim(page_text);
    if (!page.empty()) out += "\nThe page the reader is on:\n" + Quoted(AiHead(page, kPageBytes)) + "\n";
    out += "\nThe reader's question: " + Trim(question) + "\n";
    return out;
}

std::string AiVocabularyPrompt(const AiReadingPlace& place, const std::string& page_text) {
    const std::string& lang = AiLanguageName();
    std::string out = "List the harder words and expressions on this page of a book: those a reader learning the "
                      "book's language would likely not know (rare or literary words, idioms, phrasal verbs, slang, "
                      "old-fashioned words). Leave out names and everyday words. If the page is in " + lang +
                      " itself, pick its rare or difficult words instead. Write one line per entry, in the order they "
                      "appear: the word or expression as on the page, then \" - \", then a short meaning in " + lang +
                      " as it is used here. Only these lines: no heading, no introduction, no numbering, no table, "
                      "no Markdown. At most 20 lines.\n\n";
    out += AiPlaceText(place);
    out += "\nThe page:\n" + Quoted(AiHead(Trim(page_text), kPageBytes * 2)) + "\n";
    return out;
}

// ---- Ask AI through xiaozhi ---------------------------------------------------------------

bool AiXiaozhiTaskSupported(const int task) { return static_cast<AiTask>(task) != AiTask::kRecap; }

std::string AiXiaozhiTaskText(const AiXiaozhiAsk& ask) {
    const std::string& lang = AiLanguageName();
    const std::string book = ask.title.empty() ? std::string("the book I am reading") : "the book \"" + ask.title + "\"";
    const std::string sel = Trim(ask.selection);
    const bool inline_sel = !sel.empty() && sel.size() <= kAiXiaozhiInlineBytes;
    const std::string passage = inline_sel ? "this passage from " + book + ": \"" + sel + "\""
                                           : "the passage I selected in " + book +
                                                 " (read it with the tool self.reader.get_selection)";
    const char* kPage = " (read it with the tool self.reader.get_current_page; use only that page's text)";
    std::string out;
    switch (static_cast<AiTask>(ask.task)) {
    case AiTask::kExplain:
        out = "Explain " + passage + ": its meaning, the difficult words or ideas, and context where it helps.";
        break;
    case AiTask::kTranslate:
        if (sel.empty()) {
            out = "Translate the page I am reading into " + lang + std::string(kPage) +
                  ". Give only the translation, all of it, keeping the meaning and the tone.";
        } else {
            out = "Translate " + passage + " into " + lang + ". Give only the translation, keeping the meaning and "
                  "the tone.";
        }
        break;
    case AiTask::kWhoWhat:
        out = "In " + book + ", who or what is \"" + AiHead(sel, kSelectionBytes) +
              "\"? Say what it is and its role as far as the book has shown up to my page" + std::string(kPage) +
              ". No spoilers: nothing from later in the book.";
        break;
    case AiTask::kMeaning: {
        const std::string s = AiHead(Trim(ask.sentence), kAiXiaozhiInlineBytes);
        out = "What does \"" + AiHead(sel, kSelectionBytes) + "\" mean" +
              (s.empty() ? std::string(" here") : " in this sentence: \"" + s + "\"") +
              "? Give its meaning in this sentence only, its pronunciation, its part of speech and one short example.";
        break;
    }
    case AiTask::kAskPage:
        out = "About the page I am reading in " + book + std::string(kPage) + ": " + AiHead(Trim(ask.question), 600) +
              " Keep to what the book has shown up to this page (no spoilers).";
        break;
    case AiTask::kVocabulary:
        out = "List the harder words on the page I am reading in " + book + std::string(kPage) +
              ", one line each: the word, a dash, its short meaning in " + lang + ". At most 15 words.";
        break;
    default:
        out = AiHead(Trim(ask.question.empty() ? sel : ask.question), 600);
        break;
    }
    out += " Answer in " + lang + ". This answer is read on a screen: no greeting, do not introduce yourself, start "
           "with the answer, no emoji, and do not ask me anything back.";
    return out;
}
