#include <expat.h>
#include <gtest/gtest.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <string>
#include <vector>

#include "Mobi.h"
#include "MobiFormat.h"
#include "MobiHtml.h"

namespace {

using mobi::format::Bytes;

class MemorySource : public mobi::Source {
 public:
  explicit MemorySource(Bytes data) : data_(std::move(data)) {}
  size_t size() const override { return data_.size(); }
  bool read(size_t offset, uint8_t* out, size_t length) override {
    if (offset > data_.size() || length > data_.size() - offset) return false;
    std::memcpy(out, data_.data() + offset, length);
    return true;
  }

 private:
  Bytes data_;
};

class MemorySink : public mobi::Sink {
 public:
  bool write(const uint8_t* data, size_t length) override {
    bytes.insert(bytes.end(), data, data + length);
    return true;
  }
  Bytes bytes;
};

uint32_t le32(const Bytes& b, size_t o) {
  return static_cast<uint32_t>(b[o]) | static_cast<uint32_t>(b[o + 1]) << 8 | static_cast<uint32_t>(b[o + 2]) << 16 |
         static_cast<uint32_t>(b[o + 3]) << 24;
}
uint16_t le16(const Bytes& b, size_t o) { return static_cast<uint16_t>(b[o] | b[o + 1] << 8); }

// The stored ZIP read back through its central directory.
std::map<std::string, std::string> unzip(const Bytes& zip) {
  std::map<std::string, std::string> files;
  if (zip.size() < 22) return files;
  const size_t end = zip.size() - 22;
  EXPECT_EQ(le32(zip, end), 0x06054b50u);
  const uint16_t count = le16(zip, end + 10);
  size_t p = le32(zip, end + 16);
  for (uint16_t i = 0; i < count; ++i) {
    EXPECT_EQ(le32(zip, p), 0x02014b50u);
    const uint32_t size = le32(zip, p + 24);
    const uint16_t nameLength = le16(zip, p + 28);
    const uint32_t local = le32(zip, p + 42);
    const std::string name(zip.begin() + static_cast<long>(p + 46), zip.begin() + static_cast<long>(p + 46 + nameLength));
    EXPECT_EQ(le32(zip, local), 0x04034b50u);
    const size_t data = local + 30 + le16(zip, local + 26) + le16(zip, local + 28);
    files[name] = std::string(zip.begin() + static_cast<long>(data), zip.begin() + static_cast<long>(data + size));
    p += 46 + nameLength + le16(zip, p + 30) + le16(zip, p + 32);
  }
  return files;
}

bool wellFormed(const std::string& xml, std::string& error) {
  XML_Parser parser = XML_ParserCreate(nullptr);
  const bool ok = XML_Parse(parser, xml.data(), static_cast<int>(xml.size()), 1) == XML_STATUS_OK;
  if (!ok) {
    error = std::string(XML_ErrorString(XML_GetErrorCode(parser))) + " at line " +
            std::to_string(XML_GetCurrentLineNumber(parser));
  }
  XML_ParserFree(parser);
  return ok;
}

std::vector<std::string> attributeValues(const std::string& doc, const std::string& name) {
  std::vector<std::string> values;
  const std::string key = " " + name + "=\"";
  for (size_t at = doc.find(key); at != std::string::npos; at = doc.find(key, at + 1)) {
    const size_t start = at + key.size();
    const size_t end = doc.find('"', start);
    // A page icon (Kindle's <link rel="icon"> to a file the book never carried) is not a link to follow.
    const size_t tagStart = doc.rfind('<', at);
    const size_t tagEnd = doc.find('>', at);
    if (tagStart != std::string::npos && tagEnd != std::string::npos &&
        doc.substr(tagStart, tagEnd - tagStart).find("rel=\"icon\"") != std::string::npos) {
      continue;
    }
    if (end != std::string::npos) values.push_back(doc.substr(start, end - start));
  }
  return values;
}

struct Check {
  size_t parts = 0;
  size_t images = 0;
  size_t brokenLinks = 0;
  std::vector<std::string> notWellFormed;
};

// Every XHTML / OPF / NCX parsed with expat, every local link checked against the files and their ids.
Check checkEpub(const std::map<std::string, std::string>& files) {
  Check c;
  const auto it = files.find("mimetype");
  EXPECT_TRUE(it != files.end() && it->second == "application/epub+zip");
  for (const auto& [name, body] : files) {
    const bool xhtml = name.size() > 6 && name.compare(name.size() - 6, 6, ".xhtml") == 0;
    if (xhtml) ++c.parts;
    if (name.rfind("OEBPS/images/", 0) == 0) ++c.images;
    if (xhtml || name.rfind(".opf") != std::string::npos || name.rfind(".ncx") != std::string::npos ||
        name == "META-INF/container.xml") {
      std::string error;
      if (!wellFormed(body, error)) c.notWellFormed.push_back(name + ": " + error);
    }
    if (!xhtml && name != "OEBPS/toc.ncx") continue;
    std::vector<std::string> links = attributeValues(body, "href");
    for (const auto& s : attributeValues(body, "src")) links.push_back(s);
    for (const std::string& link : links) {
      if (link.find("://") != std::string::npos || link.rfind("mailto:", 0) == 0) continue;
      const size_t hash = link.find('#');
      const std::string file = link.substr(0, hash);
      const std::string target = file.empty() ? name : "OEBPS/" + file;
      const auto t = files.find(target);
      bool ok = t != files.end();
      if (ok && hash != std::string::npos) {
        const std::string id = link.substr(hash + 1);
        ok = t->second.find(" id=\"" + id + "\"") != std::string::npos ||
             t->second.find(" name=\"" + id + "\"") != std::string::npos;
      }
      if (!ok) {
        if (c.brokenLinks < 8) std::printf("broken: %s -> %s\n", name.c_str(), link.c_str());
        ++c.brokenLinks;
      }
    }
  }
  return c;
}

// --- a synthetic book ---

void be16(Bytes& b, uint16_t v) {
  b.push_back(static_cast<uint8_t>(v >> 8));
  b.push_back(static_cast<uint8_t>(v));
}
void be32(Bytes& b, uint32_t v) {
  for (int s = 24; s >= 0; s -= 8) b.push_back(static_cast<uint8_t>(v >> s));
}
void put32(Bytes& b, size_t at, uint32_t v) {
  for (int k = 0; k < 4; ++k) b[at + k] = static_cast<uint8_t>(v >> (24 - 8 * k));
}

Bytes pdb(const std::vector<Bytes>& records) {
  Bytes out(78, 0);
  std::memcpy(out.data() + 60, "BOOKMOBI", 8);
  out[76] = static_cast<uint8_t>(records.size() >> 8);
  out[77] = static_cast<uint8_t>(records.size());
  uint32_t offset = static_cast<uint32_t>(78 + 8 * records.size() + 2);
  for (size_t i = 0; i < records.size(); ++i) {
    be32(out, offset);
    be32(out, static_cast<uint32_t>(i * 2));
    offset += static_cast<uint32_t>(records[i].size());
  }
  out.push_back(0);
  out.push_back(0);
  for (const Bytes& r : records) out.insert(out.end(), r.begin(), r.end());
  return out;
}

// Record 0 of an uncompressed KF7 book with one text record and a title / author in EXTH.
Bytes record0(uint32_t textLength, uint32_t encoding, uint32_t firstImage, uint16_t encryption = 0) {
  Bytes r;
  be16(r, 1);  // no compression
  be16(r, 0);
  be32(r, textLength);
  be16(r, 1);  // one text record
  be16(r, 4096);
  be16(r, encryption);
  be16(r, 0);
  r.insert(r.end(), {'M', 'O', 'B', 'I'});
  const uint32_t length = 0xE8;
  be32(r, length);
  r.resize(16 + length, 0);
  put32(r, 16 + 12, encoding);
  put32(r, 0x24, 6);
  put32(r, 0x50, firstImage);
  put32(r, 0x6C, firstImage);
  put32(r, 0x70, 0xFFFFFFFF);
  put32(r, 0x80, 0x40);
  r[0xF2] = 0;
  r[0xF3] = 0;
  put32(r, 0xF4, 0xFFFFFFFF);
  Bytes exth = {'E', 'X', 'T', 'H'};
  const std::string title = "Synthetic & Book";
  const std::string author = "A. Writer";
  be32(exth, static_cast<uint32_t>(12 + 8 + title.size() + 8 + author.size()));
  be32(exth, 2);
  be32(exth, 503);
  be32(exth, static_cast<uint32_t>(8 + title.size()));
  exth.insert(exth.end(), title.begin(), title.end());
  be32(exth, 100);
  be32(exth, static_cast<uint32_t>(8 + author.size()));
  exth.insert(exth.end(), author.begin(), author.end());
  r.insert(r.end(), exth.begin(), exth.end());
  put32(r, 0x54, static_cast<uint32_t>(r.size()));
  put32(r, 0x58, 4);
  r.insert(r.end(), {'N', 'a', 'm', 'e', 0, 0});
  return r;
}

Bytes syntheticKf7(const std::string& html, uint32_t encoding = 65001, uint16_t encryption = 0) {
  Bytes jpeg = {0xFF, 0xD8, 0xFF, 0xE0, 1, 2, 3, 4};
  Bytes text(html.begin(), html.end());
  return pdb({record0(static_cast<uint32_t>(text.size()), encoding, 2, encryption), text, jpeg});
}

// --- unit tests ---

TEST(MobiFormat, PalmdocLiteralsSpacesAndBackReferences) {
  // "ab", 2 raw bytes 0x01 0x02, " c" as one byte, then a back reference of 3 bytes at distance 3.
  const uint8_t data[] = {'a', 'b', 2, 0x01, 0x02, 0xC0 | ('c' ^ 0x80) | 0x80, 0x80, (3 << 3) | 0};
  Bytes out;
  ASSERT_TRUE(mobi::format::palmdoc(data, sizeof(data), out));
  EXPECT_EQ(std::string(out.begin(), out.end()), std::string("ab\x01\x02 c\x02 c", 9));
}

TEST(MobiFormat, PalmdocRejectsAReferenceBeforeTheStart) {
  const uint8_t data[] = {'a', 0x80, (5 << 3) | 0};
  Bytes out;
  EXPECT_FALSE(mobi::format::palmdoc(data, sizeof(data), out));
}

TEST(MobiFormat, TrailingEntriesAreCut) {
  // text "hello", a multibyte byte (2 extra bytes + the size byte), then one trailing entry of 3 bytes.
  const uint8_t rec[] = {'h', 'e', 'l', 'l', 'o', 'x', 'y', 0x02, 'z', 'z', 0x83};
  EXPECT_EQ(mobi::format::trailingSize(rec, sizeof(rec), 0x3), 5u);
  EXPECT_EQ(mobi::format::trailingSize(rec, sizeof(rec), 0x0), sizeof(rec));
}

TEST(MobiFormat, Decint) {
  const uint8_t two[] = {0x01, 0x82};
  size_t used = 0;
  EXPECT_EQ(mobi::format::decint(two, sizeof(two), used), 130u);
  EXPECT_EQ(used, 2u);
  const uint8_t open[] = {0x01, 0x02};
  EXPECT_EQ(mobi::format::decint(open, sizeof(open), used), 0u);
  EXPECT_EQ(used, 0u);
}

TEST(MobiFormat, Cp1252ToUtf8) {
  const uint8_t text[] = {'a', 0x93, 'b', 0x94, 0xE9};
  EXPECT_EQ(mobi::format::toUtf8(text, sizeof(text), false), "a\xE2\x80\x9C" "b\xE2\x80\x9D\xC3\xA9");
}

TEST(MobiHtml, TidyClosesQuotesAndDrops) {
  EXPECT_EQ(mobi::html::tidy("<P align=center>one<p>two"), "<p align=\"center\">one</p><p>two</p>");
  EXPECT_EQ(mobi::html::tidy("<ul><li>a<li>b</ul>"), "<ul><li>a</li><li>b</li></ul>");
  EXPECT_EQ(mobi::html::tidy("<mbp:section>x<br>y</mbp:section>"), "x<br/>y");
  EXPECT_EQ(mobi::html::tidy("<head><title>T</title><style>p{}</style></head><b>a</b>"), "<b>a</b>");
  EXPECT_EQ(mobi::html::tidy("a &nbsp;&mdash;&#233;&#x41;&bogus; < b"),
            "a \xC2\xA0\xE2\x80\x94\xC3\xA9" "A&amp;bogus; &lt; b");
  EXPECT_EQ(mobi::html::tidy("<img src=a.jpg recindex=1 src=b>"), "<img src=\"a.jpg\" recindex=\"1\"/>");
  EXPECT_EQ(mobi::html::tidy("<i>open <b>both</i> after"), "<i>open <b>both</b></i> after");
  EXPECT_EQ(mobi::html::tidy("<a href=\"x?a=1&b=2\" xml:lang=en>t</a>"), "<a href=\"x?a=1&amp;b=2\">t</a>");
}

TEST(MobiHtml, SanitizeUtf8) {
  EXPECT_EQ(mobi::html::sanitizeUtf8(std::string("a\x01" "b\xFF" "c\xC3\xA9", 7)), "ab\xEF\xBF\xBD" "c\xC3\xA9");
  EXPECT_EQ(mobi::html::sanitizeUtf8("\xC0\xAF"), "\xEF\xBF\xBD\xEF\xBF\xBD");  // overlong
}

TEST(Mobi, Extensions) {
  EXPECT_TRUE(mobi::hasMobiExtension("/books/a.mobi"));
  EXPECT_TRUE(mobi::hasMobiExtension("/books/a.AZW3"));
  EXPECT_TRUE(mobi::hasMobiExtension("x.azw"));
  EXPECT_TRUE(mobi::hasMobiExtension("x.prc"));
  EXPECT_FALSE(mobi::hasMobiExtension("x.epub"));
  EXPECT_FALSE(mobi::hasMobiExtension("mobi"));
}

TEST(Mobi, NotAMobiFile) {
  MemorySource source(Bytes(200, 'x'));
  MemorySink sink;
  EXPECT_EQ(mobi::convertToEpub(source, sink), mobi::Result::NotMobi);
}

TEST(Mobi, EncryptedBooksAreRefused) {
  MemorySource source(syntheticKf7("<p>secret</p>", 65001, 2));
  MemorySink sink;
  mobi::Info info;
  EXPECT_EQ(mobi::readInfo(source, info), mobi::Result::Drm);
  EXPECT_EQ(info.title, "Synthetic & Book");
  EXPECT_EQ(mobi::convertToEpub(source, sink), mobi::Result::Drm);
  EXPECT_TRUE(sink.bytes.empty());
}

TEST(Mobi, SyntheticKf7BookConverts) {
  // The link points 2 bytes into the second page's <h2> (the anchor moves to the tag's start).
  std::string html =
      "<html><head><guide><reference type=\"toc\" filepos=0000000090 /></guide></head><body>"
      "<p>Intro <a filepos=@@@@@@@@@@>next</a><img recindex=\"00001\">";
  html += "<mbp:pagebreak/>";
  const size_t h2 = html.size();
  html += "<h2 class=c>Chapter</h2><p>caf\xC3\xA9 &amp; more</body></html>";
  char number[24];
  std::snprintf(number, sizeof(number), "%010zu", h2 + 2);
  html.replace(html.find("@@@@@@@@@@"), 10, number);
  const std::string anchor = "filepos" + std::to_string(h2 + 2);
  MemorySource source(syntheticKf7(html));
  MemorySink sink;
  mobi::Info info;
  ASSERT_EQ(mobi::convertToEpub(source, sink, &info), mobi::Result::Ok);
  EXPECT_EQ(info.title, "Synthetic & Book");
  EXPECT_EQ(info.author, "A. Writer");
  EXPECT_FALSE(info.kf8);
  EXPECT_EQ(info.parts, 2u);
  EXPECT_EQ(info.images, 1u);

  const auto files = unzip(sink.bytes);
  const Check c = checkEpub(files);
  EXPECT_TRUE(c.notWellFormed.empty()) << c.notWellFormed[0];
  EXPECT_EQ(c.parts, 2u);
  EXPECT_EQ(c.images, 1u);
  EXPECT_EQ(c.brokenLinks, 0u);
  const std::string& p0 = files.at("OEBPS/part0000.xhtml");
  EXPECT_NE(p0.find("href=\"part0001.xhtml#" + anchor + "\""), std::string::npos) << p0;
  EXPECT_NE(p0.find("<img src=\"images/img00001.jpg\"/>"), std::string::npos) << p0;
  const std::string& p1 = files.at("OEBPS/part0001.xhtml");
  EXPECT_NE(p1.find("<a id=\"" + anchor + "\"></a><h2 class=\"c\">Chapter</h2>"), std::string::npos) << p1;
  EXPECT_NE(p1.find("caf\xC3\xA9 &amp; more"), std::string::npos);
  EXPECT_NE(files.at("OEBPS/content.opf").find("<dc:title>Synthetic &amp; Book</dc:title>"), std::string::npos);
}

TEST(Mobi, Cp1252BookIsAnchoredOnItsOwnBytes) {
  // Two cp1252 bytes before the target: filepos counts them as one byte each.
  std::string html = "<p>\x93q\x94 <a filepos=40>go</a></p>";
  while (html.size() < 40) html += ' ';
  html += "<p>there</p>";
  MemorySource source(syntheticKf7(html, 1252));
  MemorySink sink;
  ASSERT_EQ(mobi::convertToEpub(source, sink), mobi::Result::Ok);
  const auto files = unzip(sink.bytes);
  const std::string& p0 = files.at("OEBPS/part0000.xhtml");
  EXPECT_NE(p0.find("\xE2\x80\x9Cq\xE2\x80\x9D"), std::string::npos);
  EXPECT_NE(p0.find("<a id=\"filepos40\"></a><p>there</p>"), std::string::npos) << p0;
  EXPECT_EQ(checkEpub(files).brokenLinks, 0u);
}

// --- the local samples (scripts/dev/mobi2epub.py gives the same counts) ---

Bytes readFile(const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  return Bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

std::string sampleDir() {
  if (const char* dir = std::getenv("MOBI_SAMPLES")) return dir;
  if (const char* home = std::getenv("HOME")) return std::string(home) + "/mobi-samples";
  return {};
}

void convertSample(const char* file, bool kf8, size_t parts, size_t images, size_t toc) {
  const Bytes data = readFile(sampleDir() + "/" + file);
  if (data.empty()) GTEST_SKIP() << "no " << file << " in " << sampleDir();
  MemorySource source(data);
  MemorySink sink;
  mobi::Info info;
  ASSERT_EQ(mobi::convertToEpub(source, sink, &info), mobi::Result::Ok);
  EXPECT_EQ(info.kf8, kf8);
  EXPECT_EQ(info.parts, parts);
  EXPECT_EQ(info.images, images);
  EXPECT_EQ(info.tocEntries, toc);
  const Check c = checkEpub(unzip(sink.bytes));
  EXPECT_TRUE(c.notWellFormed.empty()) << c.notWellFormed.size() << " bad, first: " << c.notWellFormed[0];
  EXPECT_EQ(c.parts, parts);
  EXPECT_EQ(c.images, images);
  EXPECT_EQ(c.brokenLinks, 0u);
}

TEST(MobiSamples, AliceKf7) { convertSample("pg11-kindle.mobi", false, 19, 2, 16); }
TEST(MobiSamples, PrideKf8) { convertSample("pg1342-kf8.mobi", true, 77, 165, 63); }

}  // namespace
