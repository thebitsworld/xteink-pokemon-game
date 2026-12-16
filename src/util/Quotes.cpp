#include "Quotes.h"

#include <HalStorage.h>
#include <I18n.h>
#include <Logging.h>

#include <algorithm>
#include <cstring>

#include "CrossPointSettings.h"
#include "CrossPointState.h"
#include "activities/reader/ReadingStatsUtils.h"
#include "util/QuoteLine.h"

namespace quotes {
namespace {

struct BuiltIn {
  const char* text;
  const char* author;
};

// Public-domain quotes and proverbs (the translations are ours).
constexpr BuiltIn BUILT_IN_VI[] = {
    {"Một căn phòng không có sách giống như một cơ thể không có linh hồn.", "Cicero"},
    {"Học mà không nghĩ thì mờ mịt, nghĩ mà không học thì nguy hại.", "Khổng Tử"},
    {"Hành trình ngàn dặm bắt đầu từ một bước chân.", "Lão Tử"},
    {"Có công mài sắt, có ngày nên kim.", "Tục ngữ"},
    {"Đi một ngày đàng, học một sàng khôn.", "Tục ngữ"},
    {"Học thầy không tày học bạn.", "Tục ngữ"},
    {"Muốn biết phải hỏi, muốn giỏi phải học.", "Tục ngữ"},
    {"Ăn quả nhớ kẻ trồng cây.", "Tục ngữ"},
    {"Tốt gỗ hơn tốt nước sơn.", "Tục ngữ"},
    {"Gần mực thì đen, gần đèn thì rạng.", "Tục ngữ"},
    {"Một cây làm chẳng nên non, ba cây chụm lại nên hòn núi cao.", "Ca dao"},
    {"Thiện căn ở tại lòng ta, chữ tâm kia mới bằng ba chữ tài.", "Nguyễn Du"},
    {"Việc nhân nghĩa cốt ở yên dân.", "Nguyễn Trãi"},
    {"Biết thì nói là biết, không biết thì nói là không biết, thế mới thật là biết.", "Khổng Tử"},
    {"Sự học như con thuyền đi ngược nước, không tiến ắt sẽ lùi.", "Cổ ngữ"},
    {"Không phải đời ta ngắn, mà ta đã phí phạm quá nhiều.", "Seneca"},
    {"Đọc sách đối với trí óc cũng như tập luyện đối với cơ thể.", "Richard Steele"},
    {"Có sách chỉ để nếm, có sách để nuốt, và vài cuốn phải nhai kỹ mà tiêu hoá.", "Francis Bacon"},
    {"Tri thức là sức mạnh.", "Francis Bacon"},
    {"Tôi tư duy, vậy tôi tồn tại.", "René Descartes"},
    {"Một đời sống không được suy xét thì không đáng sống.", "Socrates"},
    {"Không ai tắm hai lần trên cùng một dòng sông.", "Heraclitus"},
    {"Nếu bạn có một khu vườn và một thư viện, bạn đã có mọi thứ mình cần.", "Cicero"},
    {"Thời gian đã mất thì không bao giờ tìm lại được.", "Benjamin Franklin"},
    {"Làm tốt hơn nói hay.", "Benjamin Franklin"},
    {"Ai có lý do để sống thì chịu được hầu như mọi cảnh sống.", "Friedrich Nietzsche"},
    {"Sách là những người bạn lặng lẽ và bền bỉ nhất.", "Charles W. Eliot"},
    {"Đọc sách chỉ cho trí óc nguyên liệu; chính suy nghĩ mới biến điều đã đọc thành của ta.", "John Locke"},
    {"Thiên nhiên không vội vã, vậy mà mọi việc đều hoàn tất.", "Lão Tử"},
    {"Gốc của học vấn thì đắng, nhưng quả của nó thì ngọt.", "Aristotle"},
    {"Sự thông thái bắt đầu từ điều ngạc nhiên.", "Socrates"},
};

constexpr BuiltIn BUILT_IN_EN[] = {
    {"A room without books is like a body without a soul.", "Cicero"},
    {"Learning without thought is labour lost; thought without learning is perilous.", "Confucius"},
    {"A journey of a thousand miles begins with a single step.", "Lao Tzu"},
    {"It is not that we have a short time to live, but that we waste a lot of it.", "Seneca"},
    {"Reading is to the mind what exercise is to the body.", "Richard Steele"},
    {"Some books are to be tasted, others to be swallowed, and some few to be chewed and digested.",
     "Francis Bacon"},
    {"Knowledge is power.", "Francis Bacon"},
    {"I cannot live without books.", "Thomas Jefferson"},
    {"Well done is better than well said.", "Benjamin Franklin"},
    {"Lost time is never found again.", "Benjamin Franklin"},
    {"Books are the quietest and most constant of friends.", "Charles W. Eliot"},
    {"We are all in the gutter, but some of us are looking at the stars.", "Oscar Wilde"},
    {"Rather than love, than money, than fame, give me truth.", "Henry David Thoreau"},
    {"Our life is frittered away by detail. Simplify, simplify.", "Henry David Thoreau"},
    {"To be great is to be misunderstood.", "Ralph Waldo Emerson"},
    {"Nothing great was ever achieved without enthusiasm.", "Ralph Waldo Emerson"},
    {"Courage is resistance to fear, mastery of fear, not absence of fear.", "Mark Twain"},
    {"He who has a why to live can bear almost any how.", "Friedrich Nietzsche"},
    {"I think, therefore I am.", "René Descartes"},
    {"The unexamined life is not worth living.", "Socrates"},
    {"Wisdom begins in wonder.", "Socrates"},
    {"The roots of education are bitter, but the fruit is sweet.", "Aristotle"},
    {"If you have a garden and a library, you have everything you need.", "Cicero"},
    {"No man ever steps in the same river twice.", "Heraclitus"},
    {"To know what you know and what you do not know, that is true knowledge.", "Confucius"},
    {"Reading furnishes the mind only with materials of knowledge; it is thinking makes what we read ours.",
     "John Locke"},
    {"Nature does not hurry, yet everything is accomplished.", "Lao Tzu"},
    {"The pen is mightier than the sword.", "Edward Bulwer-Lytton"},
    {"Little strokes fell great oaks.", "Benjamin Franklin"},
    {"Where there is love there is life.", "Leo Tolstoy"},
};

bool vietnamese() {
  const char* code = I18N.getCode();  // "VI"
  return code && (code[0] == 'v' || code[0] == 'V') && (code[1] == 'i' || code[1] == 'I') && code[2] == '\0';
}

const BuiltIn* builtIn(size_t& count) {
  if (vietnamese()) {
    count = sizeof(BUILT_IN_VI) / sizeof(BUILT_IN_VI[0]);
    return BUILT_IN_VI;
  }
  count = sizeof(BUILT_IN_EN) / sizeof(BUILT_IN_EN[0]);
  return BUILT_IN_EN;
}

// Reads a text file line by line; a line longer than the buffer comes back cut, flagged `tooLong`.
class LineReader {
 public:
  explicit LineReader(HalFile& file) : file_(file) {}
  bool next(std::string& line, bool& tooLong) {
    line.clear();
    tooLong = false;
    bool any = false;
    for (;;) {
      if (pos_ == len_) {
        const int n = file_.read(buf_, sizeof(buf_));
        if (n <= 0) return any;
        len_ = static_cast<size_t>(n);
        pos_ = 0;
      }
      any = true;
      const char c = buf_[pos_++];
      if (c == '\n') return true;
      if (line.size() < LINE_BYTES) {
        line.push_back(c);
      } else {
        tooLong = true;
      }
    }
  }

 private:
  static constexpr size_t LINE_BYTES = MAX_LINE_CHARS * 4 + 8;
  HalFile& file_;
  char buf_[256];
  size_t pos_ = 0;
  size_t len_ = 0;
};

// Goes through a quote file's good quotes, the index-th first; visit() returns true to stop. Returns the count of good
// quotes and bad lines (when visit is null, of the whole file).
bool scanFile(const char* path, uint16_t& count, uint16_t& skipped,
              const std::function<bool(uint32_t, std::string_view, std::string_view)>& visit = nullptr) {
  count = 0;
  skipped = 0;
  HalFile file;
  if (!Storage.exists(path) || !Storage.openFileForRead("QUOTE", path, file)) return false;
  LineReader reader(file);
  std::string line;
  bool tooLong = false;
  while (reader.next(line, tooLong)) {
    std::string_view text, author;
    const LineKind kind = tooLong ? LineKind::Bad : parseLine(line, text, author);
    if (kind == LineKind::Bad) {
      if (skipped < UINT16_MAX) ++skipped;
      continue;
    }
    if (kind != LineKind::Quote) continue;
    if (visit && visit(count, text, author)) break;
    if (count == UINT16_MAX) break;
    ++count;
  }
  file.close();
  return true;
}

const char* activePath(const Source source) {
  static std::string downloaded;
  if (source == Source::CardFile) return CARD_FILE;
  downloaded = downloadedPath();
  return downloaded.c_str();
}

SetInfo cached;
bool haveCache = false;

uint32_t dayPick(const uint32_t day) { return (day * 2654435761u) >> 8; }

// The local day as the reading statistics count it, 0 while the clock is unknown.
uint32_t todayNumber() {
  ReadingStatsDateTime now;
  return getCurrentLocalDailyReadingDateTime(now) ? readingStatsDayIndex(now.date) + 1 : 0;
}

}  // namespace

std::string downloadedPath() {
  return std::string(DOWNLOAD_DIR) + "/quotes-" + (vietnamese() ? "vi" : "en") + ".txt";
}

std::string downloadUrl() {
  return std::string("https://github.com/thebitsworld/xteink-pokemon-fonts/releases/download/quotes-1/quotes-") +
         (vietnamese() ? "vi" : "en") + ".txt";
}

const SetInfo& info(const bool refresh) {
  if (haveCache && !refresh) return cached;
  haveCache = true;
  SetInfo found;
  uint16_t count = 0, skipped = 0;
  if (scanFile(CARD_FILE, count, skipped) && count > 0) {
    found = {Source::CardFile, count, skipped};
  } else {
    const uint16_t cardSkipped = skipped;
    if (scanFile(downloadedPath().c_str(), count, skipped) && count > 0) {
      found = {Source::Downloaded, count, skipped};
    } else {
      size_t n = 0;
      builtIn(n);
      found = {Source::BuiltIn, static_cast<uint16_t>(n), cardSkipped};
    }
  }
  cached = found;
  LOG_INF("QUOTE", "Set %u: %u quotes, %u lines skipped", static_cast<unsigned>(found.source),
          static_cast<unsigned>(found.count), static_cast<unsigned>(found.skipped));
  return cached;
}

void forEach(const uint32_t start, uint32_t limit,
             const std::function<bool(std::string_view, std::string_view)>& visit) {
  const SetInfo& set = info();
  if (set.count == 0) return;
  limit = std::min<uint32_t>(limit, set.count);
  const uint32_t first = start % set.count;
  if (set.source == Source::BuiltIn) {
    size_t n = 0;
    const BuiltIn* list = builtIn(n);
    for (uint32_t i = 0; i < limit; ++i) {
      const BuiltIn& q = list[(first + i) % n];
      if (visit(q.text, q.author)) return;
    }
    return;
  }
  // From the first-th quote to the end, then (if not stopped) from the start up to it.
  uint32_t visited = 0;
  bool stop = false;
  uint16_t count = 0, skipped = 0;
  const char* path = activePath(set.source);
  scanFile(path, count, skipped, [&](const uint32_t i, std::string_view text, std::string_view author) {
    if (i < first) return false;
    stop = visit(text, author) || ++visited >= limit;
    return stop;
  });
  if (stop || first == 0) return;
  scanFile(path, count, skipped, [&](const uint32_t i, std::string_view text, std::string_view author) {
    if (i >= first) return true;
    stop = visit(text, author) || ++visited >= limit;
    return stop;
  });
}

uint32_t currentIndex() {
  const uint32_t today = todayNumber();
  if (SETTINGS.quoteChange == 0 && today != 0 && APP_STATE.quoteDay != today) {
    APP_STATE.quoteDay = today;
    APP_STATE.quoteIndex = dayPick(today);
    APP_STATE.saveToFile();
  }
  return APP_STATE.quoteIndex;
}

void nextQuote() {
  const uint32_t today = todayNumber();
  const uint16_t count = std::max<uint16_t>(1, info().count);
  // A step of at least one, so the next quote is never the same one.
  APP_STATE.quoteIndex = APP_STATE.quoteIndex % count + 1 + dayPick(APP_STATE.quoteIndex + today) % std::max(1, count - 1);
  if (today != 0) APP_STATE.quoteDay = today;
  APP_STATE.saveToFile();
}

}  // namespace quotes
