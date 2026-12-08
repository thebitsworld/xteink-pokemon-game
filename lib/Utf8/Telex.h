#pragma once
// xteink-pokemon: Vietnamese Telex typing for the on-screen keyboard (KeyboardEntryActivity).
//
// telexType() takes one typed ASCII letter and edits the word that ends at the cursor:
//   aa ee oo -> â ê ô      aw ow uw -> ă ơ ư (uow -> ươ; w alone -> ư)      dd -> đ
//   s f r x j -> sắc huyền hỏi ngã nặng on the right vowel      z -> no tone
// Typing the same key again undoes it and keeps the letter (ass -> as, aaa -> aa, ww -> w). The tone follows the
// word as it grows (hoas -> hóa, then n -> hoán), on the classic rule: a vowel with a mark (ơ in ươ), else the only
// vowel, else the second of two when a consonant follows and the first otherwise, else the middle of three; the u of
// qu and the i of gi before another vowel are part of the consonant. Precomposed (NFC) output, case kept.
// No I/O, no allocation beyond the string; host-testable.

#include <cstddef>
#include <string>

namespace telex {

// Applies `key` (an ASCII letter; anything else returns false and changes nothing) at `cursor` in UTF-8 `text`,
// inserting it or folding it into the word before the cursor. Returns true when it handled the key (the caller must
// not insert it); `cursor` moves past the edited word. `maxLength` (bytes, 0 = none) is respected: an edit that would
// overflow is dropped and the key still counts as handled.
bool type(std::string& text, size_t& cursor, char key, size_t maxLength = 0);

}  // namespace telex
