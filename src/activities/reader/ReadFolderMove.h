#pragma once

// Whether a book whose move to the Read folder is armed really goes there as the reader closes it. The End of Book
// screen arms the move, so a book not marked finished yet is marked now (CrossInk #1042); paging back into the book,
// or a mark that cannot be saved, leaves it where it is.
template <typename MarkFinished>
bool confirmReadFolderMove(const bool armed, const bool finished, const bool atEndOfBook,
                           MarkFinished&& markFinished) {
  return armed && (finished || (atEndOfBook && markFinished()));
}
