#include <ZipFile.h>
#include <esp_heap_caps.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

namespace {

struct TestEntry {
  std::string name;
  std::string data;
  uint16_t extraLen;
  uint16_t commentLen;
  uint32_t crc;
};

void putLe16(std::vector<uint8_t>& out, const uint16_t value) {
  out.push_back(static_cast<uint8_t>(value));
  out.push_back(static_cast<uint8_t>(value >> 8));
}

void putLe32(std::vector<uint8_t>& out, const uint32_t value) {
  for (int shift = 0; shift < 32; shift += 8) out.push_back(static_cast<uint8_t>(value >> shift));
}

// Builds a STORED zip. CRCs are arbitrary markers: ZipFile reports them as-is.
std::vector<uint8_t> buildZip(const std::vector<TestEntry>& entries) {
  std::vector<uint8_t> out;
  std::vector<uint32_t> localOffsets;
  for (const auto& entry : entries) {
    localOffsets.push_back(static_cast<uint32_t>(out.size()));
    putLe32(out, 0x04034b50);
    putLe16(out, 10);  // version needed
    putLe16(out, 0);   // flags
    putLe16(out, 0);   // stored
    putLe16(out, 0);   // time
    putLe16(out, 0);   // date
    putLe32(out, entry.crc);
    putLe32(out, static_cast<uint32_t>(entry.data.size()));
    putLe32(out, static_cast<uint32_t>(entry.data.size()));
    putLe16(out, static_cast<uint16_t>(entry.name.size()));
    putLe16(out, 0);  // no local extra
    out.insert(out.end(), entry.name.begin(), entry.name.end());
    out.insert(out.end(), entry.data.begin(), entry.data.end());
  }

  const auto centralOffset = static_cast<uint32_t>(out.size());
  for (size_t i = 0; i < entries.size(); ++i) {
    const auto& entry = entries[i];
    putLe32(out, 0x02014b50);
    putLe16(out, 20);  // version made by
    putLe16(out, 10);  // version needed
    putLe16(out, 0);   // flags
    putLe16(out, 0);   // stored
    putLe16(out, 0);   // time
    putLe16(out, 0);   // date
    putLe32(out, entry.crc);
    putLe32(out, static_cast<uint32_t>(entry.data.size()));
    putLe32(out, static_cast<uint32_t>(entry.data.size()));
    putLe16(out, static_cast<uint16_t>(entry.name.size()));
    putLe16(out, entry.extraLen);
    putLe16(out, entry.commentLen);
    putLe16(out, 0);  // disk
    putLe16(out, 0);  // internal attributes
    putLe32(out, 0);  // external attributes
    putLe32(out, localOffsets[i]);
    out.insert(out.end(), entry.name.begin(), entry.name.end());
    out.insert(out.end(), entry.extraLen, static_cast<uint8_t>('x'));
    out.insert(out.end(), entry.commentLen, static_cast<uint8_t>('c'));
  }
  const auto centralSize = static_cast<uint32_t>(out.size()) - centralOffset;

  putLe32(out, 0x06054b50);
  putLe16(out, 0);
  putLe16(out, 0);
  putLe16(out, static_cast<uint16_t>(entries.size()));
  putLe16(out, static_cast<uint16_t>(entries.size()));
  putLe32(out, centralSize);
  putLe32(out, centralOffset);
  putLe16(out, 0);
  return out;
}

std::vector<TestEntry> makeEntries() {
  std::vector<TestEntry> entries;
  for (int i = 0; i < 600; ++i) {
    TestEntry entry;
    entry.name = "OEBPS/Text/chapter-" + std::to_string(i) + ".xhtml";
    entry.data = std::string(static_cast<size_t>(i % 37 + 1), static_cast<char>('a' + i % 26));
    // Vary trailing field sizes so entries straddle the cursor's chunks.
    entry.extraLen = static_cast<uint16_t>((i * 7) % 61);
    entry.commentLen = static_cast<uint16_t>(i % 5 == 0 ? 900 + i % 300 : 0);
    entry.crc = 0x10000000u + static_cast<uint32_t>(i);
    entries.push_back(std::move(entry));
  }
  entries.insert(entries.begin() + 250, TestEntry{std::string(255, 'n'), "max-name", 3, 2000, 0xABCDEF01u});
  entries.insert(entries.begin() + 400, TestEntry{std::string(300, 'o'), "oversized-name", 0, 0, 0x0BADF00Du});
  return entries;
}

struct CountingOutput : Print {
  std::string bytes;
  size_t write(uint8_t value) override {
    bytes.push_back(static_cast<char>(value));
    return 1;
  }
};

class ZipCentralDirectory : public testing::Test {
 protected:
  void SetUp() override {
    fakeheap::reset(true);
    Storage.reset();
    entries = makeEntries();
    Storage.put(path, buildZip(entries));
  }

  const std::string path = "book.epub";
  std::vector<TestEntry> entries;
};

}  // namespace

TEST_F(ZipCentralDirectory, FreshLookupsFindEveryStoredName) {
  for (const auto& entry : entries) {
    size_t size = 0;
    const bool found = ZipFile(path).getInflatedFileSize(entry.name.c_str(), &size);
    if (entry.name.size() > 255) {
      EXPECT_FALSE(found) << "oversized names are not addressable";
      continue;
    }
    ASSERT_TRUE(found) << entry.name;
    EXPECT_EQ(size, entry.data.size()) << entry.name;
  }
  size_t size = 0;
  EXPECT_FALSE(ZipFile(path).getInflatedFileSize("OEBPS/missing.xhtml", &size));
}

TEST_F(ZipCentralDirectory, ReusedZipWrapsFromItsCursorAndReadsData) {
  ZipFile zip(path);
  ASSERT_TRUE(zip.open());
  // Out-of-order lookups exercise the resume-from-cursor and wrap-around scan.
  for (const size_t index : {500U, 10U, 599U, 251U, 0U, 401U, 250U}) {
    const auto& entry = entries[index];
    CountingOutput output;
    ASSERT_TRUE(zip.readStoredFileToStream(entry.name.c_str(), output)) << entry.name;
    EXPECT_EQ(output.bytes, entry.data) << entry.name;
  }
  size_t size = 0;
  EXPECT_FALSE(zip.getInflatedFileSize("OEBPS/missing.xhtml", &size));
  EXPECT_TRUE(zip.getInflatedFileSize(entries[3].name.c_str(), &size));
  EXPECT_EQ(size, entries[3].data.size());
  zip.close();
}

TEST_F(ZipCentralDirectory, LoadAllStatsMatchesIndividualLookups) {
  ZipFile zip(path);
  ASSERT_TRUE(zip.loadAllFileStatSlims());
  for (const auto& entry : entries) {
    size_t size = 0;
    if (entry.name.size() > 255) {
      EXPECT_FALSE(zip.getInflatedFileSize(entry.name.c_str(), &size));
      continue;
    }
    ASSERT_TRUE(zip.getInflatedFileSize(entry.name.c_str(), &size)) << entry.name;
    EXPECT_EQ(size, entry.data.size());
  }
}

TEST_F(ZipCentralDirectory, BatchSizeAndIdentityLookupsMatchEveryAddressableEntry) {
  std::vector<ZipFile::SizeTarget> sizeTargets;
  std::vector<ZipFile::EntryTarget> identityTargets;
  for (size_t i = 0; i < entries.size(); ++i) {
    const auto& name = entries[i].name;
    if (name.size() > 255) continue;
    const uint64_t hash = ZipFile::fnvHash64(name.c_str(), name.size());
    sizeTargets.push_back({hash, static_cast<uint16_t>(name.size()), static_cast<uint16_t>(i)});
    identityTargets.push_back({hash, static_cast<uint16_t>(name.size()), static_cast<uint16_t>(i), name.c_str()});
  }
  const auto byHash = [](const auto& a, const auto& b) {
    return a.hash < b.hash || (a.hash == b.hash && a.len < b.len);
  };
  std::sort(sizeTargets.begin(), sizeTargets.end(), byHash);
  std::sort(identityTargets.begin(), identityTargets.end(), byHash);

  std::vector<uint32_t> sizes(entries.size(), UINT32_MAX);
  EXPECT_EQ(ZipFile(path).fillUncompressedSizes(sizeTargets.data(), sizeTargets.size(), sizes.data(), sizes.size()),
            static_cast<int>(sizeTargets.size()));
  std::vector<ZipFile::EntryIdentity> identities(entries.size());
  EXPECT_EQ(ZipFile(path).fillEntryIdentities(identityTargets.data(), identityTargets.size(), identities.data(),
                                              identities.size()),
            static_cast<int>(identityTargets.size()));

  for (size_t i = 0; i < entries.size(); ++i) {
    if (entries[i].name.size() > 255) {
      EXPECT_EQ(sizes[i], UINT32_MAX);
      EXPECT_FALSE(identities[i].found);
      continue;
    }
    EXPECT_EQ(sizes[i], entries[i].data.size()) << entries[i].name;
    EXPECT_TRUE(identities[i].found) << entries[i].name;
    EXPECT_EQ(identities[i].crc32, entries[i].crc);
    EXPECT_EQ(identities[i].compressedSize, entries[i].data.size());
    EXPECT_EQ(identities[i].uncompressedSize, entries[i].data.size());
  }
}

TEST_F(ZipCentralDirectory, TruncatedCentralDirectoryIsRebuilt) {
  auto bytes = buildZip(entries);
  // Keep the EOCD but cut the directory short: the entry list is rebuilt from
  // the local headers, so even entries past the cut are found.
  const std::vector<uint8_t> eocd(bytes.end() - 22, bytes.end());
  uint32_t centralOffset = 0;
  memcpy(&centralOffset, eocd.data() + 16, 4);
  bytes.resize(centralOffset + 500);
  bytes.insert(bytes.end(), eocd.begin(), eocd.end());
  Storage.put(path, bytes);
  size_t size = 0;
  EXPECT_TRUE(ZipFile(path).getInflatedFileSize(entries[0].name.c_str(), &size));
  EXPECT_TRUE(ZipFile(path).getInflatedFileSize(entries[599].name.c_str(), &size));
  EXPECT_EQ(size, entries[599].data.size());
}

TEST_F(ZipCentralDirectory, EnumerationUsesChunksAndPreservesNamesAndOwnership) {
  ZipFile zip(path);
  std::vector<std::string> names;
  const auto collect = [&](std::string_view name) { names.emplace_back(name); };
  ASSERT_TRUE(zip.enumerateFilePaths(collect));
  EXPECT_FALSE(zip.isOpen());
  size_t index = 0;
  for (const auto& entry : entries) {
    if (entry.name.size() > 255) continue;
    ASSERT_LT(index, names.size());
    EXPECT_EQ(names[index++], entry.name);
  }
  EXPECT_EQ(index, names.size());
  // The old loop needed about four reads and four seeks per entry.
  EXPECT_LT(Storage.readCalls(path), entries.size());
  EXPECT_LT(Storage.seekCalls(path), entries.size());
  ASSERT_TRUE(zip.open());
  names.clear();
  ASSERT_TRUE(zip.enumerateFilePaths(collect));
  EXPECT_TRUE(zip.isOpen());
  zip.close();
}

TEST_F(ZipCentralDirectory, EnumerationRejectsUnrepairableDirectory) {
  auto bytes = buildZip(entries);
  // Preserve the EOCD and its declared count but replace a central signature,
  // and break the first local header so the list cannot be rebuilt either.
  const size_t eocd = bytes.size() - 22;
  uint32_t centralOffset = 0;
  for (int i = 0; i < 4; ++i) centralOffset |= uint32_t(bytes[eocd + 16 + i]) << (8 * i);
  bytes[centralOffset] = 0;
  bytes[0] = 0;
  Storage.put(path, std::move(bytes));
  ZipFile zip(path);
  EXPECT_FALSE(zip.enumerateFilePaths([](std::string_view) { ADD_FAILURE(); }));
  EXPECT_FALSE(zip.isOpen());
}

TEST_F(ZipCentralDirectory, IdentityLookupDistinguishesAbsentFromUnreadable) {
  Storage.reset();
  const std::string path = "/identity.epub";
  constexpr char name[] = "META-INF/crossink/optimizer-v1.json";
  const ZipFile::EntryTarget target{ZipFile::fnvHash64(name, sizeof(name) - 1), sizeof(name) - 1, 0, name};
  ZipFile::EntryIdentity identity;
  EXPECT_LT(ZipFile(path).fillEntryIdentities(&target, 1, &identity, 1), 0);
  Storage.put(path, {1, 2, 3});
  EXPECT_LT(ZipFile(path).fillEntryIdentities(&target, 1, &identity, 1), 0);
  const auto ordinary = buildZip({{"chapter.html", "text", 0, 0, 42}});
  Storage.put(path, ordinary);
  Storage.failReadsAt(path, ordinary.size() - 1);
  EXPECT_LT(ZipFile(path).fillEntryIdentities(&target, 1, &identity, 1), 0);
  Storage.put(path, ordinary);
  EXPECT_EQ(ZipFile(path).fillEntryIdentities(&target, 1, &identity, 1), 0);
  EXPECT_FALSE(identity.found);
  auto corrupt = ordinary;
  // Keep the EOCD intact so loading the ZIP succeeds, but break its directory.
  const size_t directory = 30 + std::string("chapter.html").size() + 4;
  corrupt[directory] = 0;
  corrupt[0] = 0;  // and its local header, so nothing can be rebuilt
  Storage.put(path, corrupt);
  EXPECT_LT(ZipFile(path).fillEntryIdentities(&target, 1, &identity, 1), 0);
  Storage.put(path, buildZip({{name, "manifest", 0, 0, 123}}));
  EXPECT_EQ(ZipFile(path).fillEntryIdentities(&target, 1, &identity, 1), 1);
  EXPECT_TRUE(identity.found);
  EXPECT_EQ(identity.crc32, 123u);
}

TEST_F(ZipCentralDirectory, RetainedDirectoryAvoidsFurtherSdReadsAndChecksExactNames) {
  ZipDirectoryCache cache;
  size_t size = 0;
  ASSERT_TRUE(ZipFile(path, &cache).getInflatedFileSize(entries[0].name.c_str(), &size));
  ASSERT_NE(cache.bytes.get(), nullptr);
  const auto reads = Storage.readCalls(path);
  for (const auto& entry : entries) {
    ASSERT_TRUE(ZipFile(path, &cache).getInflatedFileSize(entry.name.c_str(), &size));
    EXPECT_EQ(size, entry.data.size());
  }
  EXPECT_FALSE(ZipFile(path, &cache).getInflatedFileSize("OEBPS/Text/chapter-600.xhtml", &size));
  EXPECT_EQ(Storage.readCalls(path), reads);
}

TEST_F(ZipCentralDirectory, ReplacementInvalidatesEvenWhenFileSizeIsUnchanged) {
  ZipDirectoryCache cache;
  size_t size = 0;
  ASSERT_TRUE(ZipFile(path, &cache).getInflatedFileSize(entries[0].name.c_str(), &size));
  const auto oldName = entries[0].name;
  entries[0].name[0] = 'X';
  const auto originalSize = Storage.bytes(path).size();
  Storage.put(path, buildZip(entries));
  ASSERT_EQ(Storage.bytes(path).size(), originalSize);
  EXPECT_FALSE(ZipFile(path, &cache).getInflatedFileSize(oldName.c_str(), &size));
  EXPECT_TRUE(ZipFile(path, &cache).getInflatedFileSize(entries[0].name.c_str(), &size));
}

TEST_F(ZipCentralDirectory, AllocationFailureAndC3FallBackToBufferedScan) {
  for (const bool psram : {true, false}) {
    fakeheap::reset(psram);
    fakeheap::external.failOnAttempt = 1;
    ZipDirectoryCache cache;
    size_t size = 0;
    ASSERT_TRUE(ZipFile(path, &cache).getInflatedFileSize(entries[0].name.c_str(), &size));
    EXPECT_EQ(cache.bytes.get(), nullptr);
    EXPECT_EQ(size, entries[0].data.size());
  }
}

TEST_F(ZipCentralDirectory, InvalidLastEntryNeverInstallsPartialCache) {
  auto zip = buildZip(entries);
  const size_t end = zip.size() - 22;
  zip[end + 10]++;  // EOCD claims one more entry than the complete directory.
  Storage.put(path, std::move(zip));
  ZipDirectoryCache cache;
  size_t size = 0;
  ZipFile(path, &cache).getInflatedFileSize(entries[0].name.c_str(), &size);
  EXPECT_EQ(cache.bytes.get(), nullptr);
}

namespace {

// Cuts a ZIP at the start of its central directory (EOCD and directory gone),
// as an interrupted download leaves it.
std::vector<uint8_t> cutAtDirectory(std::vector<uint8_t> bytes) {
  const size_t eocd = bytes.size() - 22;
  uint32_t centralOffset = 0;
  for (int i = 0; i < 4; ++i) centralOffset |= uint32_t(bytes[eocd + 16 + i]) << (8 * i);
  bytes.resize(centralOffset);
  return bytes;
}

// Local entries written with flag bit 3: zero sizes in the header, a data
// descriptor (signed or not) after the data. No directory, no EOCD.
std::vector<uint8_t> buildStreamedLocals(const std::vector<TestEntry>& entries, const bool signedDescriptor) {
  std::vector<uint8_t> out;
  for (const auto& entry : entries) {
    putLe32(out, 0x04034b50);
    putLe16(out, 20);
    putLe16(out, 0x08);
    putLe16(out, 0);  // stored
    putLe16(out, 0);
    putLe16(out, 0);
    putLe32(out, 0);
    putLe32(out, 0);
    putLe32(out, 0);
    putLe16(out, static_cast<uint16_t>(entry.name.size()));
    putLe16(out, 0);
    out.insert(out.end(), entry.name.begin(), entry.name.end());
    out.insert(out.end(), entry.data.begin(), entry.data.end());
    if (signedDescriptor) putLe32(out, 0x08074b50);
    putLe32(out, entry.crc);
    putLe32(out, static_cast<uint32_t>(entry.data.size()));
    putLe32(out, static_cast<uint32_t>(entry.data.size()));
  }
  return out;
}

std::vector<TestEntry> smallEntries() {
  std::vector<TestEntry> entries;
  entries.push_back({"mimetype", "application/epub+zip", 0, 0, 1});
  entries.push_back({"META-INF/container.xml", std::string(700, 'c'), 0, 0, 2});
  // Data that looks like a descriptor signature must not end the entry early.
  entries.push_back({"OEBPS/a.xhtml", std::string("PK\x07\x08", 4) + std::string(1500, 'a'), 0, 0, 3});
  entries.push_back({"OEBPS/b.xhtml", "", 0, 0, 4});
  entries.push_back({"OEBPS/c.xhtml", std::string(2000, 'z'), 0, 0, 5});
  return entries;
}

}  // namespace

TEST_F(ZipCentralDirectory, MissingDirectoryIsRebuiltFromLocalHeaders) {
  Storage.put(path, cutAtDirectory(buildZip(entries)));
  for (const auto& entry : entries) {
    size_t size = 0;
    const bool found = ZipFile(path).getInflatedFileSize(entry.name.c_str(), &size);
    if (entry.name.size() > 255) {
      EXPECT_FALSE(found);
      continue;
    }
    ASSERT_TRUE(found) << entry.name;
    EXPECT_EQ(size, entry.data.size());
  }
  ZipFile zip(path);
  ASSERT_TRUE(zip.open());
  for (const size_t index : {599U, 0U, 250U, 401U}) {
    CountingOutput output;
    ASSERT_TRUE(zip.readStoredFileToStream(entries[index].name.c_str(), output)) << entries[index].name;
    EXPECT_EQ(output.bytes, entries[index].data);
  }
  zip.close();
  EXPECT_TRUE(Storage.exists(ZipFile::repairPathFor(path).c_str()));
}

TEST_F(ZipCentralDirectory, RebuiltDirectoryIsReusedUntilTheBookChanges) {
  auto cut = cutAtDirectory(buildZip(entries));
  Storage.put(path, cut);
  size_t size = 0;
  ASSERT_TRUE(ZipFile(path).getInflatedFileSize(entries[10].name.c_str(), &size));
  const auto sidecar = ZipFile::repairPathFor(path);
  const auto sidecarBytes = Storage.bytes(sidecar);
  // A second open reads the sidecar, not every local header of the book.
  const auto before = Storage.readCalls(path);
  ASSERT_TRUE(ZipFile(path).getInflatedFileSize(entries[20].name.c_str(), &size));
  EXPECT_LT(Storage.readCalls(path) - before, 5u);
  // A replaced book (new time) gets a new list.
  cut.resize(cut.size() / 2);
  Storage.put(path, cut);
  ZipFile(path).getInflatedFileSize(entries[0].name.c_str(), &size);
  EXPECT_NE(Storage.bytes(sidecar), sidecarBytes);
}

TEST_F(ZipCentralDirectory, EntryCutInsideItsDataIsDropped) {
  auto bytes = cutAtDirectory(buildZip(entries));
  bytes.resize(bytes.size() - 3);  // the last entry's data is incomplete
  Storage.put(path, bytes);
  size_t size = 0;
  EXPECT_TRUE(ZipFile(path).getInflatedFileSize(entries[entries.size() - 2].name.c_str(), &size));
  EXPECT_FALSE(ZipFile(path).getInflatedFileSize(entries.back().name.c_str(), &size));
}

TEST_F(ZipCentralDirectory, DataDescriptorsGiveTheSizes) {
  for (const bool signedDescriptor : {true, false}) {
    Storage.reset();
    const auto small = smallEntries();
    Storage.put(path, buildStreamedLocals(small, signedDescriptor));
    std::vector<std::string> names;
    ASSERT_TRUE(ZipFile(path).enumerateFilePaths([&](std::string_view name) { names.emplace_back(name); }));
    if (!signedDescriptor) {
      // The last unsigned descriptor has no following header to confirm it.
      ASSERT_EQ(names.size(), small.size() - 1);
    } else {
      ASSERT_EQ(names.size(), small.size());
    }
    for (size_t i = 0; i < names.size(); ++i) {
      EXPECT_EQ(names[i], small[i].name);
      CountingOutput output;
      ASSERT_TRUE(ZipFile(path).readStoredFileToStream(small[i].name.c_str(), output)) << small[i].name;
      EXPECT_EQ(output.bytes, small[i].data);
    }
    const ZipFile::EntryTarget target{ZipFile::fnvHash64("OEBPS/a.xhtml", 13), 13, 0, "OEBPS/a.xhtml"};
    ZipFile::EntryIdentity identity;
    EXPECT_EQ(ZipFile(path).fillEntryIdentities(&target, 1, &identity, 1, 16), 1);
    EXPECT_EQ(identity.crc32, 3u);
  }
}

TEST_F(ZipCentralDirectory, RebuiltDirectoryFillsThePsramCache) {
  Storage.put(path, cutAtDirectory(buildZip(entries)));
  ZipDirectoryCache cache;
  size_t size = 0;
  ASSERT_TRUE(ZipFile(path, &cache).getInflatedFileSize(entries[0].name.c_str(), &size));
  ASSERT_NE(cache.bytes.get(), nullptr);
  for (const size_t index : {1U, 300U, 599U}) {
    ASSERT_TRUE(ZipFile(path, &cache).getInflatedFileSize(entries[index].name.c_str(), &size));
    EXPECT_EQ(size, entries[index].data.size());
  }
}

TEST_F(ZipCentralDirectory, NotAZipStillFails) {
  Storage.put(path, std::vector<uint8_t>(4096, 0x20));
  size_t size = 0;
  EXPECT_FALSE(ZipFile(path).getInflatedFileSize("mimetype", &size));
}

TEST_F(ZipCentralDirectory, ScanEndsItsReadsOnSectorBoundaries) {
  fakeheap::reset(false);  // no PSRAM: every lookup scans the card
  size_t size = 0;
  EXPECT_FALSE(ZipFile(path).getInflatedFileSize("OEBPS/missing.xhtml", &size));
  EXPECT_TRUE(ZipFile(path).getInflatedFileSize(entries[599].name.c_str(), &size));
  RecordProperty("read_calls", static_cast<int>(Storage.readCalls(path)));
  EXPECT_EQ(Storage.splitSectorReads(path), 0u);
}

TEST_F(ZipCentralDirectory, BatchLookupsWalkTheDirectoryInRamWithTheSameResults) {
  entries.push_back({entries[5].name, "a duplicate", 0, 0, 7});
  Storage.put(path, buildZip(entries));
  std::vector<ZipFile::SizeTarget> sizeTargets;
  std::vector<ZipFile::EntryTarget> identityTargets;
  for (size_t i = 0; i < entries.size() - 1; ++i) {
    const auto& name = entries[i].name;
    const uint64_t hash = ZipFile::fnvHash64(name.c_str(), name.size());
    sizeTargets.push_back({hash, static_cast<uint16_t>(name.size()), static_cast<uint16_t>(i)});
    identityTargets.push_back({hash, static_cast<uint16_t>(name.size()), static_cast<uint16_t>(i), name.c_str()});
  }
  const auto byHash = [](const auto& a, const auto& b) { return a.hash < b.hash; };
  std::sort(sizeTargets.begin(), sizeTargets.end(), byHash);
  std::sort(identityTargets.begin(), identityTargets.end(), byHash);
  struct Result {
    int sizeMatches = 0;
    int identityMatches = 0;
    int exactMatches = 0;
    std::vector<uint32_t> sizes;
    std::vector<ZipFile::EntryIdentity> identities;
  };
  const auto lookUp = [&](ZipDirectoryCache* cache) {
    Result result;
    result.sizes.resize(entries.size());
    result.identities.resize(entries.size());
    ZipFile zip(path, cache);
    result.sizeMatches =
        zip.fillUncompressedSizes(sizeTargets.data(), sizeTargets.size(), result.sizes.data(), entries.size());
    result.identityMatches = zip.fillEntryIdentities(identityTargets.data(), identityTargets.size(),
                                                     result.identities.data(), entries.size());
    std::vector<ZipFile::EntryIdentity> scratch(entries.size());
    result.exactMatches = zip.fillEntryIdentities(identityTargets.data(), identityTargets.size(), scratch.data(),
                                                  entries.size(), UINT16_MAX);
    return result;
  };
  const Result card = lookUp(nullptr);
  const size_t cardReads = Storage.readCalls(path);
  ZipDirectoryCache cache;
  const Result ram = lookUp(&cache);
  const size_t ramReads = Storage.readCalls(path) - cardReads;
  RecordProperty("card_reads", static_cast<int>(cardReads));
  RecordProperty("ram_reads", static_cast<int>(ramReads));
  ASSERT_TRUE(cache.bytes);
  EXPECT_LT(ramReads, 8u);
  EXPECT_GT(cardReads, 10 * ramReads);
  EXPECT_LT(card.exactMatches, 0);
  EXPECT_EQ(ram.exactMatches, card.exactMatches);
  EXPECT_EQ(ram.sizeMatches, card.sizeMatches);
  EXPECT_EQ(ram.identityMatches, card.identityMatches);
  EXPECT_EQ(ram.sizes, card.sizes);
  for (size_t i = 0; i < entries.size(); ++i) {
    EXPECT_EQ(ram.identities[i].found, card.identities[i].found) << i;
    EXPECT_EQ(ram.identities[i].crc32, card.identities[i].crc32) << i;
    EXPECT_EQ(ram.identities[i].uncompressedSize, card.identities[i].uncompressedSize) << i;
  }
}

constexpr char ENCRYPTION_MANIFEST[] = "META-INF/encryption.xml";

TEST_F(ZipCentralDirectory, EncryptionProbeKeepsTheDirectoryForLaterLookups) {
  for (const bool listed : {false, true}) {
    if (listed) entries.push_back({ENCRYPTION_MANIFEST, "encrypted", 0, 0, 9});
    Storage.put(path, buildZip(entries));
    ZipDirectoryCache cache;
    ZipFile zip(path, &cache);
    ASSERT_TRUE(zip.open());
    EXPECT_EQ(zip.scanListsEntry(ENCRYPTION_MANIFEST), listed);
    const size_t reads = Storage.readCalls(path);
    size_t size = 0;
    EXPECT_TRUE(zip.getInflatedFileSize(entries[599].name.c_str(), &size));
    EXPECT_EQ(Storage.readCalls(path), reads);
    zip.close();
  }
}

// A manifest the directory in RAM cannot show is still found, or a protected book would open as a plain one.
TEST_F(ZipCentralDirectory, EncryptionProbeScansTheCardWhenTheDirectoryIsUnusual) {
  // The declared directory ends before the manifest.
  auto understated = buildZip({{"a", "1", 0, 0, 1}, {ENCRYPTION_MANIFEST, "encrypted", 0, 0, 2}});
  const size_t end = understated.size() - 22;
  understated[end + 8] = understated[end + 10] = 1;
  understated[end + 12] = 47;
  const auto embeddedNull = buildZip({{std::string(ENCRYPTION_MANIFEST) + std::string("\0x", 2), "encrypted", 0, 0, 2}});
  const auto ordinary = buildZip({{"a", "1", 0, 0, 1}, {ENCRYPTION_MANIFEST, "encrypted", 0, 0, 2}});
  struct Case {
    std::vector<uint8_t> bytes;
    bool psram;
  };
  for (const auto& test : {Case{understated, true}, Case{embeddedNull, true}, Case{ordinary, false}}) {
    fakeheap::reset(test.psram);
    Storage.put(path, test.bytes);
    ZipDirectoryCache cache;
    EXPECT_TRUE(ZipFile(path, &cache).scanListsEntry(ENCRYPTION_MANIFEST));
  }
}
