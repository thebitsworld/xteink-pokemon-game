#include <gtest/gtest.h>

#include "ContentPacks.h"

using content::Kind;
using content::Pack;

namespace {

const std::string SHA(64, 'a');

std::string file(const std::string& name, const std::string& bytes = "10", const std::string& sha = SHA) {
  return R"({"name":")" + name + R"(","asset":"d.)" + name + R"(","bytes":)" + bytes + R"(,"sha256":")" + sha + R"("})";
}

std::string pack(const std::string& id, const std::string& files) {
  return R"({"id":")" + id + R"(","name":"Anh - Việt","license":"CC BY-SA 4.0","source":"w","files":[)" + files + "]}";
}

std::string list(const std::string& packs, const std::string& version = "1") {
  return R"({"version":)" + version + R"(,"packs":[)" + packs + "]}";
}

const std::string GOOD = file("dict.idx") + "," + file("dict.dict");

size_t count(const std::string& packs, const Kind kind = Kind::Dictionary) {
  std::vector<Pack> found;
  EXPECT_TRUE(content::parseManifest(list(packs), kind, found));
  return found.size();
}

}  // namespace

TEST(ContentPacks, ReadsAPack) {
  std::vector<Pack> packs;
  ASSERT_TRUE(content::parseManifest(list(pack("Anh-Viet", GOOD)), Kind::Dictionary, packs));
  ASSERT_EQ(packs.size(), 1u);
  EXPECT_EQ(packs[0].name, "Anh - Việt");
  EXPECT_EQ(packs[0].totalBytes(), 20u);
  EXPECT_EQ(packs[0].files[1].asset, "d.dict.dict");
}

TEST(ContentPacks, RefusesOtherListsAndClearsOldPacks) {
  std::vector<Pack> packs(3);
  EXPECT_FALSE(content::parseManifest(list("", "2"), Kind::Dictionary, packs));
  EXPECT_TRUE(packs.empty());
  EXPECT_FALSE(content::parseManifest("<html>", Kind::Dictionary, packs));
  EXPECT_FALSE(content::parseManifest(R"({"version":1})", Kind::Dictionary, packs));
  EXPECT_FALSE(content::parseManifest(std::string(content::MAX_MANIFEST_BYTES + 1, ' '), Kind::Dictionary, packs));
  EXPECT_TRUE(content::parseManifest(list(""), Kind::Dictionary, packs));
}

TEST(ContentPacks, LeavesOutPacksThatNameOtherPlaces) {
  for (const char* id : {"", "..", ".hidden", "a/b", "a b", "a\\\\b", "a."}) EXPECT_EQ(count(pack(id, GOOD)), 0u) << id;
  for (const char* name : {"../x.idx", "/x.idx", ".idx", "x.lua", "x.bin", "pack.txt"}) {
    EXPECT_EQ(count(pack("d", GOOD + "," + file(name))), 0u) << name;
  }
}

TEST(ContentPacks, NeedsSizeChecksumAndTheMainFiles) {
  EXPECT_EQ(count(pack("d", GOOD + "," + file("a.txt", "0"))), 0u);
  EXPECT_EQ(count(pack("d", GOOD + "," + file("a.txt", "-5"))), 0u);
  EXPECT_EQ(count(pack("d", GOOD + "," + file("a.txt", "99999999999"))), 0u);
  EXPECT_EQ(count(pack("d", GOOD + "," + file("a.txt", "1", "abc"))), 0u);
  EXPECT_EQ(count(pack("d", GOOD + "," + file("a.txt", "1", std::string(64, 'A')))), 0u);
  EXPECT_EQ(count(pack("d", file("dict.idx"))), 0u);
  EXPECT_EQ(count(pack("d", GOOD + "," + file("dict.idx"))), 0u);  // twice
  EXPECT_EQ(count(pack("d", file("dict.idx") + "," + file("dict.dict.dz"))), 1u);
  EXPECT_EQ(count(pack("d", GOOD) + "," + pack("d", GOOD)), 1u);
}

TEST(ContentPacks, VoicesHaveTheirOwnFileTypes) {
  EXPECT_EQ(count(pack("vi-s", file("a.vtts") + "," + file("lex_en.bin")), Kind::Voice), 1u);
  EXPECT_EQ(count(pack("vi-s", file("lex_en.bin")), Kind::Voice), 0u);
  EXPECT_EQ(count(pack("vi-s", GOOD), Kind::Voice), 0u);
}

TEST(ContentPacks, SignatureFollowsTheFiles) {
  std::vector<Pack> packs;
  ASSERT_TRUE(content::parseManifest(list(pack("d", GOOD)), Kind::Dictionary, packs));
  Pack changed = packs[0];
  EXPECT_EQ(content::signature(changed), content::signature(packs[0]));
  changed.files[0].sha256[0] = 'b';
  EXPECT_NE(content::signature(changed), content::signature(packs[0]));
}
