#pragma once

#include <string>

// xteink-pokemon (PLAN 166, from CrossPoint #4294): Settings > Reader > Save looked-up words. Each word the dictionary
// knew is appended to /Vocabulary.txt as one JSON line (word, short definition, local time, book, author, chapter,
// page), for flashcards or an Anki import. Off by default.
namespace vocabulary_log {

constexpr const char* PATH = "/Vocabulary.txt";

// The reader says where the lookup comes from before it opens the dictionary.
void setPlace(const std::string& book, const std::string& author, const std::string& chapter, int page);

// Appends `word` when the setting is on. `bookCachePath` picks the book's dictionary for the short definition.
void append(const std::string& bookCachePath, const std::string& word);

}  // namespace vocabulary_log
