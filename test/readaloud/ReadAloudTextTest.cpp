#include <gtest/gtest.h>

#include <sstream>
#include <string>
#include <vector>

#include "ReadAloudText.h"

using namespace readaloud;

namespace {

// Words from a space-separated string. Offsets count bytes (ASCII tests), one
// space between words, so neighbours are never glued.
std::vector<Word> words(const std::string& text) {
  std::vector<Word> out;
  std::istringstream in(text);
  std::string token;
  uint32_t pos = 0;
  while (in >> token) {
    Word w;
    w.text = token;
    w.start = pos;
    w.end = pos + static_cast<uint32_t>(token.size());
    pos = w.end + 1;
    out.push_back(w);
  }
  return out;
}

struct Result {
  std::vector<Utterance> utterances;
  size_t consumed = 0;
  uint32_t nextId = 0;
  std::vector<std::string> texts() const {
    std::vector<std::string> t;
    for (const auto& u : utterances) t.push_back(u.text);
    return t;
  }
};

Result split(const std::vector<Word>& w, bool ends = true, uint16_t cap = 400, uint32_t firstId = 0) {
  Result r;
  r.nextId = firstId;
  r.consumed = splitUtterances(w.data(), w.size(), ends, cap, 7, r.nextId, r.utterances);
  return r;
}

using Texts = std::vector<std::string>;

}  // namespace

TEST(SplitUtterances, EndsAtTerminalPunctuation) {
  const auto r = split(words("One. Two! Three? Four; five"));
  EXPECT_EQ(r.texts(), (Texts{"One.", "Two!", "Three?", "Four;", "five"}));
}

// xteink-pokemon: the reader keeps its place by the index of each sentence's last word.
TEST(SplitUtterances, LastWordIndexesTheInput) {
  auto w = words("One two. Three four five. six");
  w[2].flags |= SKIP;  // "Three" is not spoken
  const auto r = split(w);
  ASSERT_EQ(r.texts(), (Texts{"One two.", "four five.", "six"}));
  EXPECT_EQ(r.utterances[0].lastWord, 1u);
  EXPECT_EQ(r.utterances[1].lastWord, 4u);
  EXPECT_EQ(r.utterances[2].lastWord, 5u);
}

TEST(SplitUtterances, NoSentenceEndMeansOneUtterance) {
  const auto r = split(words("a long run, with commas: and no end"));
  EXPECT_EQ(r.texts(), (Texts{"a long run, with commas: and no end"}));
}

TEST(SplitUtterances, IdsSpineAndOffsets) {
  const auto w = words("Hello there. Bye now.");
  const auto r = split(w, true, 400, 40);
  ASSERT_EQ(r.utterances.size(), 2u);
  EXPECT_EQ(r.utterances[0].id, 40u);
  EXPECT_EQ(r.utterances[1].id, 41u);
  EXPECT_EQ(r.nextId, 42u);
  EXPECT_EQ(r.utterances[0].spine, 7);
  EXPECT_EQ(r.utterances[0].start, w[0].start);
  EXPECT_EQ(r.utterances[0].end, w[1].end);
  EXPECT_EQ(r.utterances[1].start, w[2].start);
  EXPECT_EQ(r.utterances[1].end, w[3].end);
}

TEST(SplitUtterances, ClosingQuotesAndBracketsStayWithSentence) {
  const auto r = split(words("He said \"go.\" Then left.) Next” ok? » Done"));
  EXPECT_EQ(r.texts(), (Texts{"He said \"go.\"", "Then left.)", "Next” ok?", "» Done"}));
}

TEST(SplitUtterances, CurlyAndCornerClosersEndSentence) {
  const auto r = split(words("“Stop.” ‘No!’ 「あ?」 tail"));
  EXPECT_EQ(r.texts(), (Texts{"“Stop.”", "‘No!’", "「あ?」", "tail"}));
}

TEST(SplitUtterances, EllipsisEndsSentence) {
  const auto r = split(words("Wait... what… yes"));
  EXPECT_EQ(r.texts(), (Texts{"Wait...", "what…", "yes"}));
}

TEST(SplitUtterances, EnglishAbbreviationsDoNotEnd) {
  const auto r =
      split(words("Dr. Smith met Mr. Jones and Mrs. Lee vs. Ms. Kay, Prof. X, etc. Then St. Paul e.g. this "
                  "i.e. that Jr. and Sr. left."));
  ASSERT_EQ(r.utterances.size(), 1u);
}

TEST(SplitUtterances, AbbreviationMatchIsCaseInsensitiveAndIgnoresOpeners) {
  const auto r = split(words("See (e.g. this) and DR. Who came. Done."));
  EXPECT_EQ(r.texts(), (Texts{"See (e.g. this) and DR. Who came.", "Done."}));
}

TEST(SplitUtterances, SingleCapitalInitialDoesNotEnd) {
  const auto r = split(words("J. Smith arrived. Then Q. left."));
  EXPECT_EQ(r.texts(), (Texts{"J. Smith arrived.", "Then Q. left."}));
}

TEST(SplitUtterances, TwoLetterWordWithDotStillEnds) {
  const auto r = split(words("It is so. Go on."));
  EXPECT_EQ(r.texts(), (Texts{"It is so.", "Go on."}));
}

TEST(SplitUtterances, LowercaseInitialEnds) {
  const auto r = split(words("plan b. next"));
  EXPECT_EQ(r.texts(), (Texts{"plan b.", "next"}));
}

TEST(SplitUtterances, VietnameseAbbreviationsDoNotEnd) {
  const auto r = split(words("Tôi ở TP. Hồ Chí Minh v.v. nhưng Q. 1 xa. Xong."));
  EXPECT_EQ(r.texts(), (Texts{"Tôi ở TP. Hồ Chí Minh v.v. nhưng Q. 1 xa.", "Xong."}));
}

TEST(SplitUtterances, VietnameseEtcEndsAtParagraphEnd) {
  auto w = words("đồ v.v. Mới");
  w[2].flags = PARAGRAPH_START;
  const auto r = split(w);
  EXPECT_EQ(r.texts(), (Texts{"đồ v.v.", "Mới"}));
}

TEST(SplitUtterances, ParagraphStartBeginsNewUtterance) {
  auto w = words("no end here Second para also no end");
  w[3].flags = PARAGRAPH_START;
  const auto r = split(w);
  EXPECT_EQ(r.texts(), (Texts{"no end here", "Second para also no end"}));
}

TEST(SplitUtterances, ParagraphStartOnFirstWordMakesNoEmptyUtterance) {
  auto w = words("Hello. World.");
  w[0].flags = PARAGRAPH_START;
  const auto r = split(w);
  EXPECT_EQ(r.texts(), (Texts{"Hello.", "World."}));
}

TEST(SplitUtterances, ParagraphCutUsesWordsBeforeIt) {
  auto w = words("alpha beta gamma delta");
  w[2].flags = PARAGRAPH_START;
  const auto r = split(w, false);
  ASSERT_EQ(r.utterances.size(), 1u);
  EXPECT_EQ(r.utterances[0].text, "alpha beta");
  EXPECT_EQ(r.consumed, 2u);
}

TEST(SplitUtterances, CapCutsAfterLastClauseMark) {
  // "aaaa, bbbb cccc dddd eeee" with cap 20: the 5th word would overflow.
  const auto r = split(words("aaaa, bbbb cccc: dddd eeee ffff"), true, 20);
  EXPECT_EQ(r.texts(), (Texts{"aaaa, bbbb cccc:", "dddd eeee ffff"}));
}

TEST(SplitUtterances, CapPrefersClauseOverLaterSpace) {
  const auto r = split(words("aa, bbbbbb cccccc dddddd eeeeee"), true, 24);
  EXPECT_EQ(r.texts(), (Texts{"aa,", "bbbbbb cccccc dddddd", "eeeeee"}));
}

TEST(SplitUtterances, CapAcceptsDashes) {
  const auto r = split(words("aaaa — bbbb cccc– dddd eeee ffff"), true, 22);
  ASSERT_GE(r.utterances.size(), 2u);
  EXPECT_EQ(r.utterances[0].text, "aaaa — bbbb cccc–");
}

TEST(SplitUtterances, CapFallsBackToLastWordBoundary) {
  const auto r = split(words("aaaa bbbb cccc dddd eeee"), true, 12);
  EXPECT_EQ(r.texts(), (Texts{"aaaa bbbb", "cccc dddd", "eeee"}));
}

TEST(SplitUtterances, CapCountsCodepointsNotBytes) {
  // Each word is 4 codepoints (8 bytes). Cap 14 fits 3 words (14 cp), not by bytes.
  const auto r = split(words("đđđđ đđđđ đđđđ đđđđ"), true, 14);
  ASSERT_EQ(r.utterances.size(), 2u);
  EXPECT_EQ(r.utterances[0].text, "đđđđ đđđđ đđđđ");
}

TEST(SplitUtterances, CapExactFitIsNotCut) {
  const auto r = split(words("aaaa bbbb"), true, 9);
  EXPECT_EQ(r.texts(), (Texts{"aaaa bbbb"}));
}

TEST(SplitUtterances, CapOneOverIsCut) {
  const auto r = split(words("aaaa bbbb"), true, 8);
  EXPECT_EQ(r.texts(), (Texts{"aaaa", "bbbb"}));
}

TEST(SplitUtterances, SingleWordLongerThanCapStaysWhole) {
  const auto r = split(words("abcdefghijklmnop q"), true, 5);
  EXPECT_EQ(r.texts(), (Texts{"abcdefghijklmnop", "q"}));
}

TEST(SplitUtterances, CapZeroMeansNoLimit) {
  std::string text;
  for (int i = 0; i < 200; ++i) text += "word ";
  const auto r = split(words(text), true, 0);
  EXPECT_EQ(r.utterances.size(), 1u);
}

TEST(SplitUtterances, GluedWordsAreNeverCut) {
  // "un" "believ" "able" are one word split by layout (no gap between offsets).
  std::vector<Word> w = {
      {"aaaa", 0, 4, 0}, {"un", 5, 7, 0}, {"believ", 7, 13, 0}, {"able", 13, 17, 0}, {"zzzz", 18, 22, 0},
  };
  // Cap 13 overflows while adding "able"; the cut moves back before the glued group.
  const auto r = split(w, true, 13);
  EXPECT_EQ(r.texts(), (Texts{"aaaa", "unbelievable", "zzzz"}));
}

TEST(SplitUtterances, GluedGroupWithNoEarlierBoundaryStaysWhole) {
  std::vector<Word> w = {{"ab", 0, 2, 0}, {"cd", 2, 4, 0}, {"ef", 4, 6, 0}, {"gh", 7, 9, 0}};
  const auto r = split(w, true, 3);
  EXPECT_EQ(r.texts(), (Texts{"abcdef", "gh"}));
}

TEST(SplitUtterances, GluedClauseMarkInsideGroupIsNotACut) {
  std::vector<Word> w = {{"a,", 0, 2, 0}, {"bbbb", 2, 6, 0}, {"cccc", 7, 11, 0}};
  const auto r = split(w, true, 6);
  EXPECT_EQ(r.texts(), (Texts{"a,bbbb", "cccc"}));
}

TEST(SplitUtterances, SentenceEndInsideGluedGroupDoesNotEnd) {
  std::vector<Word> w = {{"a.", 0, 2, 0}, {"b", 2, 3, 0}, {"c", 4, 5, 0}};
  const auto r = split(w);
  EXPECT_EQ(r.texts(), (Texts{"a.b c"}));
}

TEST(SplitUtterances, UnknownOffsetsAreNeverGlued) {
  std::vector<Word> w = {{"one", UNKNOWN_OFFSET, UNKNOWN_OFFSET, 0}, {"two.", UNKNOWN_OFFSET, UNKNOWN_OFFSET, 0}};
  const auto r = split(w);
  EXPECT_EQ(r.texts(), (Texts{"one two."}));
}

TEST(SplitUtterances, DiscretionaryHyphenIsDroppedWhenGlued) {
  std::vector<Word> w = {{"hy-", 0, 2, DISC_HYPHEN}, {"phen.", 2, 7, 0}};
  const auto r = split(w);
  EXPECT_EQ(r.texts(), (Texts{"hyphen."}));
  EXPECT_EQ(r.utterances[0].end, 7u);
}

TEST(SplitUtterances, RealHyphenWithoutFlagIsKept) {
  std::vector<Word> w = {{"well-", 0, 5, 0}, {"known.", 5, 11, 0}};
  const auto r = split(w);
  EXPECT_EQ(r.texts(), (Texts{"well-known."}));
}

TEST(SplitUtterances, DiscretionaryHyphenKeptWhenNotGluedToNext) {
  std::vector<Word> w = {{"odd-", 0, 3, DISC_HYPHEN}, {"next.", 9, 14, 0}};
  const auto r = split(w);
  EXPECT_EQ(r.texts(), (Texts{"odd- next."}));
}

TEST(SplitUtterances, SoftHyphenIsRemoved) {
  std::vector<Word> w = {
      {"co\xC2\xAD"
       "op.",
       0, 5, 0}};
  const auto r = split(w);
  EXPECT_EQ(r.texts(), (Texts{"coop."}));
}

TEST(SplitUtterances, SkipWordsAreNotSpokenAndDoNotSplit) {
  std::vector<Word> w = {{"Hello", 0, 5, 0}, {"[12]", 6, 10, SKIP}, {"world.", 11, 17, 0}};
  const auto r = split(w);
  EXPECT_EQ(r.texts(), (Texts{"Hello world."}));
  EXPECT_EQ(r.utterances[0].end, 17u);
}

TEST(SplitUtterances, SkippedWordBetweenDoesNotGlueAcrossGap) {
  // Hello ends at 5; world starts at 5 only because the skipped word sat between them.
  std::vector<Word> w = {{"Hello", 0, 5, 0}, {"x", 5, 5, SKIP}, {"world.", 5, 11, 0}};
  const auto r = split(w);
  EXPECT_EQ(r.texts(), (Texts{"Helloworld."}));
}

TEST(SplitUtterances, SkippedSentenceEndIsIgnored) {
  std::vector<Word> w = {{"Page.", 0, 5, SKIP}, {"text", 6, 10, 0}};
  const auto r = split(w, true);
  EXPECT_EQ(r.texts(), (Texts{"text"}));
}

TEST(SplitUtterances, SkippedWordParagraphStartIsIgnored) {
  std::vector<Word> w = {{"a", 0, 1, 0}, {"b", 2, 3, PARAGRAPH_START | SKIP}, {"c", 4, 5, 0}};
  const auto r = split(w);
  EXPECT_EQ(r.texts(), (Texts{"a c"}));
}

TEST(SplitUtterances, LeadingEmSpaceIsStripped) {
  std::vector<Word> w = {{"\xE2\x80\x83Indented", 0, 9, PARAGRAPH_START}, {"text.", 10, 15, 0}};
  const auto r = split(w);
  EXPECT_EQ(r.texts(), (Texts{"Indented text."}));
}

TEST(SplitUtterances, EmSpaceOnlyWordPassesParagraphStartOn) {
  std::vector<Word> w = {{"one", 0, 3, 0}, {"\xE2\x80\x83", 4, 5, PARAGRAPH_START}, {"two", 6, 9, 0}};
  const auto r = split(w);
  EXPECT_EQ(r.texts(), (Texts{"one", "two"}));
}

TEST(SplitUtterances, EmSpaceInsideWordIsKept) {
  std::vector<Word> w = {
      {"a\xE2\x80\x83"
       "b.",
       0, 3, 0}};
  const auto r = split(w);
  EXPECT_EQ(r.texts(), (Texts{"a\xE2\x80\x83"
                              "b."}));
}

TEST(SplitUtterances, PartialInputLeavesTailUnconsumed) {
  const auto w = words("One. Two. Three and");
  const auto r = split(w, false);
  EXPECT_EQ(r.texts(), (Texts{"One.", "Two."}));
  EXPECT_EQ(r.consumed, 2u);
}

TEST(SplitUtterances, InputEndingChapterEmitsTail) {
  const auto w = words("One. Two. Three and");
  const auto r = split(w, true);
  EXPECT_EQ(r.texts(), (Texts{"One.", "Two.", "Three and"}));
  EXPECT_EQ(r.consumed, 4u);
}

TEST(SplitUtterances, PartialInputWithoutAnySentenceConsumesNothing) {
  const auto r = split(words("no sentence yet"), false);
  EXPECT_TRUE(r.utterances.empty());
  EXPECT_EQ(r.consumed, 0u);
  EXPECT_EQ(r.nextId, 0u);
}

TEST(SplitUtterances, PartialInputExactlyAtSentenceEndConsumesAll) {
  const auto r = split(words("One. Two."), false);
  EXPECT_EQ(r.texts(), (Texts{"One.", "Two."}));
  EXPECT_EQ(r.consumed, 2u);
}

TEST(SplitUtterances, GluedTailWordIsNotConsumedEarly) {
  // The last word is cut mid-word (glued continuation not yet supplied): wait for more input.
  std::vector<Word> w = {{"Hi.", 0, 3, 0}, {"un-", 4, 6, DISC_HYPHEN}};
  const auto r = split(w, false);
  EXPECT_EQ(r.texts(), (Texts{"Hi."}));
  EXPECT_EQ(r.consumed, 1u);
}

TEST(SplitUtterances, EmptyInput) {
  std::vector<Word> w;
  Result r;
  r.consumed = splitUtterances(w.data(), 0, true, 400, 0, r.nextId, r.utterances);
  EXPECT_EQ(r.consumed, 0u);
  EXPECT_TRUE(r.utterances.empty());
}

TEST(SplitUtterances, AppendsToExistingOutput) {
  Result r;
  r.utterances.push_back(Utterance{});
  const auto w = words("Hi.");
  splitUtterances(w.data(), w.size(), true, 400, 1, r.nextId, r.utterances);
  EXPECT_EQ(r.utterances.size(), 2u);
}

TEST(SplitUtterances, VietnameseOffsetsInCodepoints) {
  std::vector<Word> w = {{"Xin", 10, 13, 0}, {"chào.", 14, 19, 0}};
  const auto r = split(w);
  ASSERT_EQ(r.utterances.size(), 1u);
  EXPECT_EQ(r.utterances[0].text, "Xin chào.");
  EXPECT_EQ(r.utterances[0].start, 10u);
  EXPECT_EQ(r.utterances[0].end, 19u);
}

TEST(SplitUtterances, InvalidUtf8DoesNotCrashAndStillCounts) {
  std::vector<Word> w = {{"\xFF\xC3", 0, 2, 0}, {"ok.", 3, 6, 0}};
  const auto r = split(w, true, 4);
  EXPECT_EQ(r.utterances.size(), 2u);
}

TEST(VoiceForTag, Vietnamese) {
  EXPECT_EQ(voiceForTag("vi"), Voice::Vi);
  EXPECT_EQ(voiceForTag("vi-VN"), Voice::Vi);
  EXPECT_EQ(voiceForTag("vie"), Voice::Vi);
  EXPECT_EQ(voiceForTag("VI_vn"), Voice::Vi);
  EXPECT_EQ(voiceForTag("  vi"), Voice::Vi);
}

TEST(VoiceForTag, English) {
  EXPECT_EQ(voiceForTag("en"), Voice::En);
  EXPECT_EQ(voiceForTag("en-US"), Voice::En);
  EXPECT_EQ(voiceForTag("EN-gb"), Voice::En);
  EXPECT_EQ(voiceForTag("eng"), Voice::En);
}

TEST(VoiceForTag, Unknown) {
  EXPECT_EQ(voiceForTag(""), Voice::Unknown);
  EXPECT_EQ(voiceForTag("fr"), Voice::Unknown);
  EXPECT_EQ(voiceForTag("ven"), Voice::Unknown);  // not a prefix match
  EXPECT_EQ(voiceForTag("english"), Voice::Unknown);
  EXPECT_EQ(voiceForTag("zh-vi"), Voice::Unknown);
}

TEST(DetectFromText, Vietnamese) {
  EXPECT_EQ(detectFromText("Tôi yêu Việt Nam, đất nước của những con người hiền hòa."), Voice::Vi);
}

TEST(DetectFromText, VietnameseWithMostlyPlainLetters) {
  // "Anh ấy đi" is mostly plain ASCII but has tone letters well over 5%.
  EXPECT_EQ(detectFromText("Anh ay di den truong. Anh ấy đi."), Voice::Vi);
}

TEST(DetectFromText, EnglishAndAccentedLatinStayEnglish) {
  EXPECT_EQ(detectFromText("The quick brown fox jumps over the lazy dog."), Voice::En);
  EXPECT_EQ(detectFromText("A café à la carte, naïve façade, über, niño."), Voice::En);
}

TEST(DetectFromText, ThresholdIsFivePercent) {
  // 1 Vietnamese letter among 20 letters is exactly 5%; among 21 it is below.
  EXPECT_EQ(detectFromText("đbcdefghijklmnopqrst"), Voice::Vi);
  EXPECT_EQ(detectFromText("đbcdefghijklmnopqrstu"), Voice::En);
}

TEST(DetectFromText, NoLettersIsUnknown) {
  EXPECT_EQ(detectFromText(""), Voice::Unknown);
  EXPECT_EQ(detectFromText("123 456 ... !?"), Voice::Unknown);
}

TEST(DetectFromText, DigitsAndPunctuationDoNotCountAsLetters) {
  // One Vietnamese letter among many digits: letters = 1 -> Vi.
  EXPECT_EQ(detectFromText("1234567890 đ !!!"), Voice::Vi);
}

// --- Paragraph starts and the paragraph skip ---

namespace {

// `words(text)` with PARAGRAPH_START on the words at `starts`.
std::vector<Word> paragraphs(const std::string& text, const std::vector<size_t>& starts) {
  auto w = words(text);
  for (const size_t i : starts) w[i].flags |= PARAGRAPH_START;
  return w;
}

std::vector<bool> paragraphFlags(const Result& r) {
  std::vector<bool> flags;
  for (const auto& u : r.utterances) flags.push_back(u.paragraphStart);
  return flags;
}

Utterance sentenceAt(const uint32_t start, const bool paragraphStart) {
  Utterance u;
  u.start = start;
  u.end = start + 5;
  u.paragraphStart = paragraphStart;
  return u;
}

// Paragraphs start at 0, 30 and 50; the other sentences are inside them.
std::vector<Utterance> threeParagraphs() {
  return {sentenceAt(0, true),  sentenceAt(10, false), sentenceAt(20, false),
          sentenceAt(30, true), sentenceAt(40, false), sentenceAt(50, true)};
}

}  // namespace

TEST(SplitUtterances, MarksTheFirstSentenceOfEachParagraph) {
  const auto r = split(paragraphs("One. Two. Three. Four.", {0, 2}));
  EXPECT_EQ(r.texts(), (Texts{"One.", "Two.", "Three.", "Four."}));
  EXPECT_EQ(paragraphFlags(r), (std::vector<bool>{true, false, true, false}));
}

TEST(SplitUtterances, ParagraphWithoutSentenceEndIsStillMarked) {
  // The paragraph start ends the sentence before it, even with no full stop.
  const auto r = split(paragraphs("no stop here then a new one.", {3}));
  EXPECT_EQ(r.texts(), (Texts{"no stop here", "then a new one."}));
  EXPECT_EQ(paragraphFlags(r), (std::vector<bool>{false, true}));
}

TEST(SplitUtterances, LongSentenceCutKeepsTheMarkOnTheFirstPiece) {
  const auto r = split(paragraphs("aaaa bbbb, cccc dddd", {0}), true, 10);
  ASSERT_EQ(r.utterances.size(), 2u);
  EXPECT_EQ(paragraphFlags(r), (std::vector<bool>{true, false}));
}

TEST(SplitUtterances, WindowStartingInsideAParagraphIsNotMarked) {
  const auto r = split(words("rest of it. Next."));
  EXPECT_EQ(paragraphFlags(r), (std::vector<bool>{false, false}));
}

TEST(ParagraphSkipTarget, BackFromInsideAParagraphGoesToItsStart) {
  EXPECT_EQ(paragraphSkipTarget(threeParagraphs(), 20, false), 0u);
  EXPECT_EQ(paragraphSkipTarget(threeParagraphs(), 40, false), 30u);
}

TEST(ParagraphSkipTarget, BackFromAParagraphStartGoesToThePreviousOne) {
  EXPECT_EQ(paragraphSkipTarget(threeParagraphs(), 30, false), 0u);
  EXPECT_EQ(paragraphSkipTarget(threeParagraphs(), 50, false), 30u);
}

TEST(ParagraphSkipTarget, BackFromTheFirstParagraphFindsNothing) {
  EXPECT_EQ(paragraphSkipTarget(threeParagraphs(), 0, false), UNKNOWN_OFFSET);
}

TEST(ParagraphSkipTarget, BackFromBetweenSentences) {
  // A position that is no sentence start (a silent page) still finds its paragraph.
  EXPECT_EQ(paragraphSkipTarget(threeParagraphs(), 35, false), 30u);
}

TEST(ParagraphSkipTarget, ForwardGoesToTheNextParagraphStart) {
  EXPECT_EQ(paragraphSkipTarget(threeParagraphs(), 0, true), 30u);
  EXPECT_EQ(paragraphSkipTarget(threeParagraphs(), 20, true), 30u);
  EXPECT_EQ(paragraphSkipTarget(threeParagraphs(), 30, true), 50u);
}

TEST(ParagraphSkipTarget, ForwardFromTheLastParagraphFindsNothing) {
  EXPECT_EQ(paragraphSkipTarget(threeParagraphs(), 50, true), UNKNOWN_OFFSET);
}

TEST(ParagraphSkipTarget, UnknownStartsAreIgnored) {
  std::vector<Utterance> s = threeParagraphs();
  s[3].start = UNKNOWN_OFFSET;  // the paragraph at 30
  EXPECT_EQ(paragraphSkipTarget(s, 20, true), 50u);
  EXPECT_EQ(paragraphSkipTarget(s, 40, false), 0u);
}

TEST(ParagraphSkipTarget, NoSentencesFindsNothing) {
  EXPECT_EQ(paragraphSkipTarget({}, 10, true), UNKNOWN_OFFSET);
  EXPECT_EQ(paragraphSkipTarget({}, 10, false), UNKNOWN_OFFSET);
}
