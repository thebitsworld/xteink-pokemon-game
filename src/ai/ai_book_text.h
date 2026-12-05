#pragma once

#if CROSSINK_AI

#include <cstddef>
#include <string>

class Epub;

// xteink-pokemon: a book's text taken from the EPUB itself (not the reader's layout), for the AI: the voice assistant's
// device tools (AiAssistantTools) and the reader's "Recap the story so far" (the chapters before the one being read).
namespace aibook {

// XHTML to plain text: tags dropped (block ends become line breaks), <head>/<script>/<style> skipped, entities
// decoded, runs of white space folded.
std::string htmlText(const char* html, size_t len);

// The spine item `spine` as plain text into `out`; false when it cannot be read or its file is over 2 MB.
bool spineText(const Epub& epub, int spine, std::string* out);

}  // namespace aibook

#endif  // CROSSINK_AI
