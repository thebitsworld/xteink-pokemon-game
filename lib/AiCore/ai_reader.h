#pragma once

// xteink-pokemon: the questions the book reader's Ask AI list sends (reader drawer > More > Ask AI and the selection
// toolbar's Ask AI), beside AiTaskPrompt (explain / translate a passage, translate this page). These take the
// reading position: the book, the contents up to the chapter being read, how far in the reader is. Every one of them
// keeps to what the book has shown up to there (no spoilers). In English, asking for the answer in the UI language
// (AiSetLanguage), like the rest of ai_proto. No I/O: test/ai_core tests it on the PC.

#include <cstddef>
#include <string>
#include <vector>

/** Where the reader is. Fields left empty / at -1 or 0 are left out of the question. */
struct AiReadingPlace {
    std::string title, author;
    std::string language;              // the book's language as its metadata says ("fr", "en-GB"), "" unknown
    std::string chapter;               // the chapter being read
    std::vector<std::string> contents; // titles from the table of contents up to and including the chapter
    int percent = -1;                  // how far into the book, 0-100
    int page = 0, pages = 0;           // the page shown (1-based) and the chapter's page count
};

/** Book text sent with a recap at most (bytes): the chapter so far takes up to kAiRecapChapterBytes of it. */
constexpr size_t kAiRecapTextBytes = 12000;
constexpr size_t kAiRecapChapterBytes = 8000;

/** The book and the reading position as lines for a question ("Book: ...", "Reading position: ..."). */
std::string AiPlaceText(const AiReadingPlace& place);
/** The end of `text` in at most `max` bytes, starting at a word (UTF-8 safe). */
std::string AiTail(const std::string& text, size_t max);
/** The start of `text` in at most `max` bytes, ending at a word (UTF-8 safe). */
std::string AiHead(const std::string& text, size_t max);
/** Room left for earlier chapters' text once the current chapter has `chapter_bytes` (its tail is kept first). */
size_t AiRecapEarlierRoom(size_t chapter_bytes);

/**
 * "Recap the story so far": `chapter_so_far` is the chapter's text up to the end of the page shown (its end is kept),
 * `earlier` the text of the chapters before it, the nearest first, each cut to its end within the room left
 * (AiRecapEarlierRoom).
 */
std::string AiRecapPrompt(const AiReadingPlace& place, const std::string& chapter_so_far,
                          const std::vector<std::string>& earlier);
/** "Who or what is this?" for a selected name, place or term, with the page around it. */
std::string AiWhoWhatPrompt(const AiReadingPlace& place, const std::string& selection, const std::string& page_text);
/**
 * The sentence of `text` that holds `selection` (from the end mark before it to the one after), "" if the selection
 * is not found. A very long sentence is cut to a window around the selection.
 */
std::string AiSentenceAround(const std::string& text, const std::string& selection);
/** "Meaning in this sentence": the selected word or phrase in `sentence` (AiSentenceAround, else the page). */
std::string AiMeaningPrompt(const AiReadingPlace& place, const std::string& selection, const std::string& sentence);
/** "Ask about this page": the reader's own `question`, with the page and the chapter before it. */
std::string AiAskPagePrompt(const AiReadingPlace& place, const std::string& question, const std::string& page_text,
                            const std::string& chapter_before);
/** "Vocabulary on this page": the page's harder words, one "word - meaning" line each. */
std::string AiVocabularyPrompt(const AiReadingPlace& place, const std::string& page_text);
