// Drives the real SdFat FAT code against a card in memory: how many sectors a write reads, what a full or damaged card
// does, and what a power cut after any single sector write leaves behind. Built by test_sdfat_patches.py, once from the
// sources as they are patched for the readers and once without the allocation patches, to compare.
#include <FatLib/FatLib.h>
#include <lib/hal/HalFileWriteAnchor.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

#define CHECK(condition)                                                      \
  do {                                                                        \
    if (!(condition)) {                                                       \
      std::printf("FAILED line %d: %s\n", __LINE__, #condition);              \
      std::exit(1);                                                           \
    }                                                                         \
  } while (0)

namespace {

using Sector = std::array<uint8_t, 512>;
using Clusters = std::vector<uint32_t>;

uint32_t le(const uint8_t* p, const int bytes) {
  uint32_t v = 0;
  for (int i = bytes - 1; i >= 0; --i) v = v << 8 | p[i];
  return v;
}
void put(uint8_t* p, uint32_t v, const int bytes) {
  for (int i = 0; i < bytes; ++i, v >>= 8) p[i] = static_cast<uint8_t>(v);
}

class Card final : public FsBlockDeviceInterface {
 public:
  struct Write {
    uint32_t sector;
    Sector data;
  };
  std::unordered_map<uint32_t, Sector> sectors;
  uint32_t total = 0;
  unsigned reads = 0;
  unsigned writes = 0;
  std::vector<Write>* log = nullptr;

  bool isBusy() override { return false; }
  bool syncDevice() override { return true; }
  Sector_t sectorCount() override { return total; }
  bool readSector(const Sector_t sector, uint8_t* dst) override {
    CHECK(sector < total);
    ++reads;
    const auto it = sectors.find(sector);
    if (it == sectors.end()) {
      std::memset(dst, 0, 512);
    } else {
      std::memcpy(dst, it->second.data(), 512);
    }
    return true;
  }
  bool readSectors(const Sector_t sector, uint8_t* dst, const size_t count) override {
    for (size_t i = 0; i < count; ++i) readSector(sector + i, dst + i * 512);
    return true;
  }
  bool writeSector(const Sector_t sector, const uint8_t* src) override {
    CHECK(sector < total);
    ++writes;
    Sector& s = sectors[sector];
    std::memcpy(s.data(), src, 512);
    if (log) log->push_back({sector, s});
    return true;
  }
  bool writeSectors(const Sector_t sector, const uint8_t* src, const size_t count) override {
    for (size_t i = 0; i < count; ++i) writeSector(sector + i, src + i * 512);
    return true;
  }
  Sector at(const uint32_t sector) const {
    const auto it = sectors.find(sector);
    return it == sectors.end() ? Sector{} : it->second;
  }
};

uint8_t patternByte(const uint32_t seed, const uint32_t offset) {
  return static_cast<uint8_t>((seed * 31 + offset * 7 + (offset >> 9) * 13) | 1);
}

// Writes and checks a FAT volume without any SdFat code.
struct Volume {
  int type = 32;
  uint32_t start = 0;  // first sector of the volume, 0 = no partition table
  uint32_t perCluster = 1;
  uint32_t clusters = 66000;
  uint32_t reserved = 32;
  uint32_t fatSectors = 0;
  uint32_t rootEntries = 0;
  Card card;

  uint32_t lastCluster() const { return clusters + 1; }
  uint32_t entryBytes() const { return type / 8; }
  uint32_t fatStart() const { return start + reserved; }
  uint32_t dataStart() const { return fatStart() + 2 * fatSectors + rootEntries * 32 / 512; }
  uint32_t sectorOf(const uint32_t cluster) const { return dataStart() + (cluster - 2) * perCluster; }

  static Volume make(const int type, const uint32_t clusters, const uint32_t perCluster, const uint32_t start = 0) {
    Volume v;
    v.type = type;
    v.start = start;
    v.perCluster = perCluster;
    v.clusters = clusters;
    v.reserved = type == 32 ? 32 : 4;
    v.rootEntries = type == 32 ? 0 : 512;
    v.fatSectors = ((clusters + 2) * v.entryBytes() + 511) / 512;
    v.card.total = v.dataStart() + clusters * perCluster;
    if (start) {
      Sector mbr{};
      uint8_t* part = &mbr[446];
      part[4] = type == 32 ? 0x0C : 0x0E;
      put(part + 8, start, 4);
      put(part + 12, v.card.total - start, 4);
      mbr[510] = 0x55;
      mbr[511] = 0xAA;
      v.card.sectors[0] = mbr;
    }
    Sector boot{};
    boot[0] = 0xEB;
    boot[1] = 0x58;
    boot[2] = 0x90;
    std::memcpy(&boot[3], "TESTFAT ", 8);
    put(&boot[11], 512, 2);
    boot[13] = perCluster;
    put(&boot[14], v.reserved, 2);
    boot[16] = 2;
    put(&boot[17], v.rootEntries, 2);
    boot[21] = 0xF8;
    put(&boot[28], start, 4);
    put(&boot[32], v.card.total - start, 4);
    if (type == 32) {
      put(&boot[36], v.fatSectors, 4);
      put(&boot[44], 2, 4);
      put(&boot[48], 1, 2);
      boot[66] = 0x29;
      std::memcpy(&boot[71], "NO NAME    FAT32   ", 19);
    } else {
      put(&boot[22], v.fatSectors, 2);
      boot[38] = 0x29;
      std::memcpy(&boot[43], "NO NAME    FAT16   ", 19);
    }
    boot[510] = 0x55;
    boot[511] = 0xAA;
    v.card.sectors[start] = boot;
    v.setFat(0, 0x0FFFFFF8);
    v.setFat(1, 0x0FFFFFFF);
    if (type == 32) {
      v.setFat(2, 0x0FFFFFFF);
      v.setInfo(0xFFFFFFFF);
    }
    return v;
  }

  // The FSINFO sector's "look for free clusters from here".
  void setInfo(const uint32_t nextFree, const bool signatures = true) {
    Sector info{};
    if (signatures) {
      put(&info[0], 0x41615252, 4);
      put(&info[484], 0x61417272, 4);
      put(&info[508], 0xAA550000, 4);
    }
    put(&info[488], 0xFFFFFFFF, 4);
    put(&info[492], nextFree, 4);
    card.sectors[start + 1] = info;
  }
  void setInfoSector(const uint32_t sector) { put(&card.sectors[start][48], sector, 2); }

  void setFat(const uint32_t cluster, const uint32_t value) {
    const uint32_t offset = cluster * entryBytes();
    for (const uint32_t copy : {0u, fatSectors}) {
      put(&card.sectors[fatStart() + copy + offset / 512][offset % 512], value, entryBytes());
    }
  }
  uint32_t fat(const uint32_t cluster) const {
    const uint32_t offset = cluster * entryBytes();
    const auto it = card.sectors.find(fatStart() + offset / 512);
    if (it == card.sectors.end()) return 0;
    const uint32_t v = le(&it->second[offset % 512], entryBytes());
    return type == 32 ? v & 0x0FFFFFFF : v;
  }
  uint32_t freeClusters() const {
    uint32_t n = 0;
    for (uint32_t c = 2; c <= lastCluster(); ++c) n += fat(c) == 0;
    return n;
  }

  // A file in the root folder over exactly these clusters. Its bytes are written only when asked for.
  void addFile(const char* name83, const Clusters& chain, const int seed = -1) {
    for (size_t i = 0; i < chain.size(); ++i) {
      CHECK(fat(chain[i]) == 0);
      setFat(chain[i], i + 1 < chain.size() ? chain[i + 1] : 0x0FFFFFFF);
      for (uint32_t s = 0; seed >= 0 && s < perCluster; ++s) {
        Sector& data = card.sectors[sectorOf(chain[i]) + s];
        for (uint32_t b = 0; b < 512; ++b) data[b] = patternByte(seed, (i * perCluster + s) * 512 + b);
      }
    }
    const uint32_t root = type == 32 ? sectorOf(2) : fatStart() + 2 * fatSectors;
    Sector& dir = card.sectors[root + rootUsed / 16];
    CHECK(rootUsed / 16 < (type == 32 ? perCluster : rootEntries / 16));
    uint8_t* e = &dir[rootUsed % 16 * 32];
    ++rootUsed;
    std::memcpy(e, name83, 11);
    e[11] = 0x20;
    put(e + 20, chain.front() >> 16, 2);
    put(e + 26, chain.front(), 2);
    put(e + 28, static_cast<uint32_t>(chain.size() * perCluster * 512), 4);
  }
  uint32_t rootUsed = 0;
};

Clusters range(const uint32_t first, const uint32_t last) {
  Clusters c;
  for (uint32_t i = first; i <= last; ++i) c.push_back(i);
  return c;
}

struct Entry {
  std::string name;
  bool dir = false;
  uint32_t first = 0;
  uint32_t size = 0;
};

struct Report {
  unsigned shared = 0;    // clusters in two chains
  unsigned dangling = 0;  // chains running into a free or impossible cluster
  unsigned tooShort = 0;  // chains shorter than the file's size
  unsigned lost = 0;      // used clusters no file has
  unsigned mirror = 0;    // sectors where the two FAT copies differ
  std::map<std::string, Clusters> files;
  std::map<std::string, uint32_t> sizes;
  bool sound() const { return !shared && !dangling; }
};

class Checker {
 public:
  explicit Checker(const Volume& v) : v(v) {}
  Report run() {
    if (v.type == 32) {
      const Clusters root = chain(2, "/");
      walk(sectorsOf(root), "/");
    } else {
      std::vector<uint32_t> s;
      for (uint32_t i = 0; i < v.rootEntries / 16; ++i) s.push_back(v.fatStart() + 2 * v.fatSectors + i);
      walk(s, "/");
    }
    for (uint32_t c = 2; c <= v.lastCluster(); ++c) r.lost += v.fat(c) != 0 && !owner.count(c);
    for (uint32_t s = 0; s < v.fatSectors; ++s) {
      r.mirror += v.card.at(v.fatStart() + s) != v.card.at(v.fatStart() + v.fatSectors + s);
    }
    return r;
  }

 private:
  const Volume& v;
  Report r;
  std::map<uint32_t, std::string> owner;

  std::vector<uint32_t> sectorsOf(const Clusters& c) const {
    std::vector<uint32_t> s;
    for (const uint32_t x : c)
      for (uint32_t i = 0; i < v.perCluster; ++i) s.push_back(v.sectorOf(x) + i);
    return s;
  }
  Clusters chain(uint32_t c, const std::string& name) {
    Clusters out;
    while (true) {
      if (c < 2 || c > v.lastCluster() || v.fat(c) == 0) {
        ++r.dangling;
        return out;
      }
      if (!owner.emplace(c, name).second) {
        ++r.shared;
        return out;
      }
      out.push_back(c);
      const uint32_t next = v.fat(c);
      if (next >= (v.type == 32 ? 0x0FFFFFF8u : 0xFFF8u)) return out;
      c = next;
    }
  }
  void walk(const std::vector<uint32_t>& sectors, const std::string& path) {
    std::vector<Entry> entries;
    std::string longName;
    uint8_t longSum = 0;
    bool end = false;
    for (const uint32_t s : sectors) {
      const Sector data = v.card.at(s);
      for (int i = 0; i < 16 && !end; ++i) {
        const uint8_t* e = &data[i * 32];
        if (e[0] == 0) {
          end = true;
        } else if (e[0] == 0xE5) {
          longName.clear();
        } else if (e[11] == 0x0F) {
          std::string part;
          for (const int at : {1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30}) {
            const uint32_t ch = le(e + at, 2);
            if (ch == 0 || ch == 0xFFFF) break;
            part += static_cast<char>(ch);
          }
          longName = (e[0] & 0x40) ? part : part + longName;
          longSum = e[13];
        } else {
          uint8_t sum = 0;
          for (int b = 0; b < 11; ++b) sum = static_cast<uint8_t>((sum << 7 | sum >> 1) + e[b]);
          std::string name = sum == longSum ? longName : "";  // else left behind by a cut
          longName.clear();
          if (name.empty()) name.assign(reinterpret_cast<const char*>(e), 11);
          if (e[0] == '.' || (e[11] & 0x08)) continue;
          entries.push_back({name, (e[11] & 0x10) != 0, le(e + 20, 2) << 16 | le(e + 26, 2), le(e + 28, 4)});
        }
      }
      if (end) break;
    }
    for (const Entry& e : entries) {
      const std::string full = path + e.name;
      if (e.dir) {
        const Clusters c = chain(e.first, full);
        walk(sectorsOf(c), full + "/");
        continue;
      }
      const Clusters c = e.first ? chain(e.first, full) : Clusters{};
      r.files[full] = c;
      r.sizes[full] = e.size;
      r.tooShort += static_cast<uint64_t>(c.size()) * v.perCluster * 512 < e.size;
    }
  }
};

bool holdsPattern(const Volume& v, const Report& r, const std::string& name, const uint32_t seed) {
  const auto it = r.files.find(name);
  if (it == r.files.end()) return false;
  const uint32_t size = r.sizes.at(name);
  for (uint32_t offset = 0; offset < size; offset += 512) {
    const uint32_t index = offset / 512 / v.perCluster;
    if (index >= it->second.size()) return false;
    const Sector data = v.card.at(v.sectorOf(it->second[index]) + offset / 512 % v.perCluster);
    for (uint32_t b = 0; b < 512 && offset + b < size; ++b) {
      if (data[b] != patternByte(seed, offset + b)) return false;
    }
  }
  return true;
}

// A mounted volume, written the way HalFile writes: new files are synced after their first 512 bytes and every 32 KB.
struct Fs {
  FatVolume fs;
  explicit Fs(Volume& v) { CHECK(fs.begin(&v.card, true, v.start ? 1 : 0)); }

  bool write(const char* path, const uint32_t size, const uint32_t seed, const oflag_t flags = O_WRONLY | O_CREAT | O_TRUNC,
             const uint32_t from = 0) {
    FatFile f;
    if (!f.open(&fs, path, flags)) return false;
    bool pending = hal_file_write_anchor::required(true, f.fileSize());
    const bool growth = pending;
    bool failed = false;
    size_t sinceSync = 0;
    std::vector<uint8_t> chunk;
    for (uint32_t done = 0; done < size;) {
      const uint32_t n = std::min<uint32_t>(size - done, 4096);
      chunk.resize(n);
      for (uint32_t i = 0; i < n; ++i) chunk[i] = patternByte(seed, from + done + i);
      if (hal_file_write_anchor::write(f, pending, growth, failed, sinceSync, chunk.data(), n) != n) {
        f.close();
        return false;
      }
      done += n;
    }
    return f.close();
  }
};

std::string only;
std::string dumpDir;

void dump(const Volume& v, const std::string& name) {
  if (dumpDir.empty()) return;
  FILE* f = std::fopen((dumpDir + "/" + name + ".img").c_str(), "wb");
  CHECK(f);
  static const uint8_t zero = 0;
  for (const auto& [sector, data] : v.card.sectors) {
    if (sector < v.start) continue;
    std::fseek(f, static_cast<long>(sector - v.start) * 512, SEEK_SET);
    std::fwrite(data.data(), 1, 512, f);
  }
  std::fseek(f, static_cast<long>(v.card.total - v.start) * 512 - 1, SEEK_SET);
  if (!v.card.sectors.count(v.card.total - 1)) std::fwrite(&zero, 1, 1, f);
  std::fclose(f);
}

// Sectors read by one action.
unsigned cost(Volume& v, const std::function<void()>& action) {
  const unsigned before = v.card.reads;
  action();
  return v.card.reads - before;
}

// A 15 GB card with 32 KB clusters, 2 GB of it used, like the owner's.
Volume bigCard(const uint32_t used, const uint32_t hint) {
  Volume v = Volume::make(32, 480000, 64);
  v.setInfo(hint);
  v.addFile("LOW     BIN", {3});
  for (uint32_t first = 4, n = 0; first < used + 4; first += 100000, ++n) {
    char name[12];
    std::snprintf(name, sizeof(name), "BOOKS%03uBIN", n);
    v.addFile(name, range(first, std::min(first + 99999, used + 3)));
  }
  return v;
}

void costs() {
  struct Case {
    const char* name;
    uint32_t used;
    uint32_t hint;
  };
  for (const Case& c : {Case{"2GB_hint", 65536, 65539}, Case{"2GB_nohint", 65536, 0xFFFFFFFF},
                        Case{"14GB_hint", 460000, 460003}, Case{"14GB_wronghint", 460000, 200000}}) {
    Volume v = bigCard(c.used, c.hint);
    Fs fs(v);
    const unsigned first = cost(v, [&] { CHECK(fs.write("first.bin", 2000, 1)); });
    const unsigned second = cost(v, [&] { CHECK(fs.write("second.bin", 2000, 2)); });
    CHECK(fs.fs.remove("LOW.BIN"));
    const unsigned afterDelete = cost(v, [&] { CHECK(fs.write("third.bin", 100000, 3)); });
    unsigned rewrites = 0;
    for (int i = 0; i < 20; ++i) {
      rewrites += cost(v, [&] {
        CHECK(fs.write("first.bin", 2000 + i, 4 + i));
        CHECK(fs.write("page.bin", 40000, 5 + i));
      });
    }
    std::printf("COST %s first=%u second=%u after_delete=%u rewrites20=%u\n", c.name, first, second, afterDelete,
                rewrites);
    const Report r = Checker(v).run();
    CHECK(r.sound() && !r.lost && !r.mirror && !r.tooShort);
    CHECK(holdsPattern(v, r, "/THIRD   BIN", 3));
    CHECK(static_cast<uint32_t>(fs.fs.freeClusterCount()) == v.freeClusters());
  }
}

void fullCard() {
  // One free cluster, anywhere, whatever the hint says.
  for (const int type : {32, 16}) {
    const uint32_t clusters = type == 32 ? 66000 : 20000;
    const uint32_t last = clusters + 1;
    for (const uint32_t hole : {3u, 4u, 9000u, last - 1, last}) {
      for (const uint32_t hint : {2u, 8999u, 9000u, 9001u, last, last + 1, 0u, 1u, 0xFFFFFFFFu, 0x10000003u}) {
        if (type == 16 && hint != 2) continue;
        Volume v = Volume::make(type, clusters, 1);
        if (type == 32) v.setInfo(hint);
        Clusters all;
        for (uint32_t c = type == 32 ? 3 : 2; c <= last; ++c)
          if (c != hole) all.push_back(c);
        v.addFile("FILLER  BIN", all);
        Fs fs(v);
        CHECK(fs.fs.freeClusterCount() == 1);
        CHECK(fs.write("a", 512, 7));
        Report r = Checker(v).run();
        CHECK(r.sound() && r.files.at("/A          ") == Clusters{hole});
        CHECK(fs.fs.freeClusterCount() == 0);
        // No cluster left: an error, and nothing on the card changes for the others.
        CHECK(!fs.write("b", 512, 8));
        unsigned reads = cost(v, [&] { CHECK(!fs.write("b", 512, 8)); });
        CHECK(reads <= 2 * v.fatSectors + 40);
        r = Checker(v).run();
        CHECK(r.sound() && !r.lost && holdsPattern(v, r, "/A          ", 7));
        CHECK(r.files.at("/FILLER  BIN") == all);
        // Freed space is found again.
        CHECK(fs.fs.remove("a"));
        CHECK(fs.write("b", 512, 9));
        r = Checker(v).run();
        CHECK(r.sound() && !r.lost && r.files.at("/B          ") == Clusters{hole});
        // A file that needs more than there is stops at what fits.
        CHECK(fs.fs.remove("b"));
        CHECK(!fs.write("c", 2048, 9));
        r = Checker(v).run();
        CHECK(r.sound() && !r.lost && !r.mirror);
        // A row of clusters: there is none, then exactly one.
        FatFile f;
        CHECK(fs.fs.remove("c"));
        CHECK(f.open(&fs.fs, "d", O_WRONLY | O_CREAT));
        CHECK(!f.preAllocate(1024));
        CHECK(f.preAllocate(512));
        CHECK(f.close());
        r = Checker(v).run();
        CHECK(r.sound() && !r.lost && r.files.at("/D          ") == Clusters{hole});
      }
    }
  }
}

// Random files on a small card that is always nearly full, compared with what they should hold.
void fragmented(const int type, const uint32_t seed) {
  std::srand(seed);
  Volume v = Volume::make(type, type == 32 ? 66000 : 5000, 1);
  const uint32_t last = v.lastCluster();
  Clusters filler;
  uint32_t open = 0;
  for (uint32_t c = type == 32 ? 3 : 2; c <= last; ++c) {
    if (open < 400 && std::rand() % (type == 32 ? 150 : 12) == 0) {
      ++open;
    } else {
      filler.push_back(c);
    }
  }
  v.addFile("FILLER  BIN", filler);
  if (type == 32) v.setInfo(std::rand() % (last + 10));
  std::map<int, std::pair<uint32_t, uint32_t>> want;  // file number: size, seed
  uint32_t reads = 0;
  for (int mount = 0; mount < 12; ++mount) {
    Fs fs(v);
    for (int step = 0; step < 40; ++step) {
      const int n = std::rand() % 12;
      char name[16];
      std::snprintf(name, sizeof(name), "f%02d.bin", n);
      const uint32_t size = std::rand() % 40000;
      const uint32_t s = std::rand() % 1000;
      reads += cost(v, [&] {
        if (std::rand() % 4 == 0) {
          CHECK(fs.fs.remove(name) == (want.count(n) != 0));
          want.erase(n);
        } else if (fs.write(name, size, s)) {
          want[n] = {size, s};
        } else {
          CHECK(fs.fs.remove(name));
          want.erase(n);
        }
      });
    }
    CHECK(static_cast<uint32_t>(fs.fs.freeClusterCount()) == v.freeClusters());
  }
  const Report r = Checker(v).run();
  CHECK(r.sound() && !r.lost && !r.mirror && !r.tooShort && r.files.size() == want.size() + 1);
  CHECK(r.files.at("/FILLER  BIN") == filler);
  for (const auto& [n, file] : want) {
    char name[16];
    std::snprintf(name, sizeof(name), "/F%02d     BIN", n);
    CHECK(r.sizes.at(name) == file.first && holdsPattern(v, r, name, file.second));
  }
  std::printf("COST fragmented%d_%u reads=%u\n", type, seed, reads);
  dump(v, "fragmented" + std::to_string(type) + "_" + std::to_string(seed));
}

void hints() {
  // Any FSINFO is only a place to start looking.
  for (const uint32_t start : {0u, 2048u}) {
    for (const uint32_t hint : {0u, 1u, 2u, 3u, 500u, 501u, 60000u, 66000u, 66001u, 66002u, 0xFFFFFFFFu, 0xFFFFFFFEu}) {
      for (const int damage : {0, 1, 2, 3, 4}) {
        Volume v = Volume::make(32, 66000, 1, start);
        v.addFile("KEEP    BIN", range(3, 500), 40);
        v.setInfo(hint, damage != 1);
        if (damage == 2) v.setInfoSector(0);
        if (damage == 3) v.setInfoSector(0xFFFF);
        if (damage == 4) v.setInfoSector(v.reserved);
        Fs fs(v);
        CHECK(fs.write("new file.bin", 9000, 41));
        CHECK(fs.write("KEEP.BIN", 3000, 42));
        const Report r = Checker(v).run();
        CHECK(r.sound() && !r.lost && !r.mirror);
        CHECK(holdsPattern(v, r, "/new file.bin", 41) && holdsPattern(v, r, "/KEEP    BIN", 42));
        CHECK(static_cast<uint32_t>(fs.fs.freeClusterCount()) == v.freeClusters());
      }
    }
  }
}

struct Scenario {
  const char* name;
  std::function<void(Fs&)> run;
  std::function<void(Volume&)> prepare = [](Volume&) {};
};

std::vector<Scenario> scenarios() {
  const auto rename = [](Fs& fs, const char* from, const char* to) { CHECK(fs.fs.rename(from, to)); };
  return {
      {"new_file", [](Fs& fs) { CHECK(fs.write("a new book.epub", 5000, 60)); }},
      {"new_empty_then_more",
       [](Fs& fs) {
         CHECK(fs.write("empty.txt", 0, 60));
         CHECK(fs.write("a.txt", 700, 61));
         CHECK(fs.write("b.txt", 700, 62));
       }},
      {"rewrite_truncate",
       [](Fs& fs) {
         CHECK(fs.write("OLD1.BIN", 4000, 60));
         CHECK(fs.write("OLD1.BIN", 1000, 61));
       }},
      {"delete_and_new",
       [](Fs& fs) {
         CHECK(fs.fs.remove("OLD1.BIN"));
         CHECK(fs.write("new.bin", 4000, 60));
         CHECK(fs.fs.remove("OLD2.BIN"));
         CHECK(fs.write("another new.bin", 9000, 61));
       }},
      {"replace_by_rename",
       [rename](Fs& fs) {
         CHECK(fs.write("old1.tmp", 3000, 60));
         CHECK(fs.fs.remove("OLD1.BIN"));
         rename(fs, "old1.tmp", "OLD1.BIN");
       }},
      {"append",
       [](Fs& fs) {
         for (int i = 0; i < 4; ++i) CHECK(fs.write("OLD2.BIN", 700, 51, O_WRONLY | O_APPEND, 4096 + 700 * i));
       }},
      {"two_open_and_delete",
       [](Fs& fs) {
         FatFile a, b;
         uint8_t buf[700];
         std::memset(buf, 0x5A, sizeof(buf));
         CHECK(a.open(&fs.fs, "a.bin", O_WRONLY | O_CREAT) && b.open(&fs.fs, "b.bin", O_WRONLY | O_CREAT));
         CHECK(a.write(buf, 512) == 512 && a.sync() && b.write(buf, 512) == 512 && b.sync());
         for (int i = 0; i < 6; ++i) CHECK(a.write(buf, 700) == 700 && b.write(buf, 700) == 700);
         CHECK(fs.fs.remove("OLD1.BIN"));
         for (int i = 0; i < 3; ++i) CHECK(a.write(buf, 700) == 700 && b.write(buf, 700) == 700);
         CHECK(b.close() && a.close());
       }},
      {"folders",
       [rename](Fs& fs) {
         CHECK(fs.fs.mkdir("a folder"));
         for (int i = 0; i < 9; ++i) {
           const std::string name = "a folder/chapter number " + std::to_string(i) + ".bin";
           CHECK(fs.write(name.c_str(), 600, 60 + i));
         }
         CHECK(fs.fs.mkdir("other"));
         rename(fs, "a folder", "other/moved folder");
         CHECK(fs.fs.remove("OLD1.BIN"));
         CHECK(fs.write("last.bin", 2000, 60));
       }},
      {"delete_long",
       [](Fs& fs) {
         CHECK(fs.fs.remove("LONG.BIN"));
         CHECK(fs.write("new.bin", 4000, 60));
       }},
      {"truncate_long", [](Fs& fs) { CHECK(fs.write("LONG.BIN", 40000, 60)); }},
      {"truncate_part",
       [](Fs& fs) {
         FatFile f;
         CHECK(f.open(&fs.fs, "LONG.BIN", O_RDWR));
         CHECK(f.seekSet(100000) && f.truncate());
         CHECK(f.seekSet(700) && f.truncate() && f.truncate());
         CHECK(f.close());
         CHECK(fs.write("new.bin", 4000, 60));
       }},
      {"long_new", [](Fs& fs) { CHECK(fs.write("long new.bin", 150000, 60)); }},
      {"nearly_full",
       [](Fs& fs) {
         CHECK(fs.fs.remove("OLD1.BIN"));
         CHECK(fs.write("new.bin", 4096, 60));
         CHECK(fs.write("OLD2.BIN", 4000, 61));
         CHECK(!fs.write("too big.bin", 4096, 62));
       },
       [](Volume& v) {
         Clusters rest;
         unsigned left = 4;
         for (uint32_t c = 3; c <= v.lastCluster(); ++c) {
           if (v.fat(c) != 0) continue;
           if (left && c % 1000 == 7) {
             --left;
           } else {
             rest.push_back(c);
           }
         }
         v.addFile("FILLER  BIN", rest);
       }},
  };
}

struct CutTotals {
  unsigned cuts = 0, dangling = 0, shared = 0, damaged = 0, lost = 0;
};

// Replays a scenario up to every single sector write, then goes on as a restarted reader would.
CutTotals cutEverywhere(const Scenario& scenario, const int type, const uint32_t hint) {
  // One sector a cluster, so that nearly every write allocates.
  Volume base = Volume::make(type, type == 32 ? 66000 : 5000, 1);
  // The files nothing in a scenario touches, around those it does.
  base.addFile("KEEP1   BIN", {3, 4, 5, 20, 21}, 31);
  base.addFile("OLD1    BIN", {6, 7, 8, 9, 10, 11, 12, 13}, 50);
  base.addFile("KEEP2   BIN", {14, 15, 16}, 32);
  base.addFile("OLD2    BIN", {17, 18, 19, 22, 23, 24, 25, 26}, 51);
  base.addFile("LONG    BIN", range(27, 700), 52);
  base.addFile("KEEP3   BIN", range(701, 760), 33);
  if (type == 32) base.setInfo(hint);
  scenario.prepare(base);
  std::vector<Card::Write> log;
  Volume done = base;
  {
    done.card.log = &log;
    Fs fs(done);
    scenario.run(fs);
    done.card.log = nullptr;
  }
  const Report end = Checker(done).run();
  CHECK(end.sound() && !end.lost && !end.mirror && !end.tooShort);
  const auto kept = [](const Volume& v, const Report& r) {
    return holdsPattern(v, r, "/KEEP1   BIN", 31) && holdsPattern(v, r, "/KEEP2   BIN", 32) &&
           holdsPattern(v, r, "/KEEP3   BIN", 33);
  };
  CHECK(kept(done, end));

  CutTotals t;
  Volume cut = base;
  for (size_t n = 0; n <= log.size(); ++n) {
    if (n) cut.card.sectors[log[n - 1].sector] = log[n - 1].data;
    ++t.cuts;
    const Report atCut = Checker(cut).run();
    t.lost = std::max(t.lost, atCut.lost);
    const bool dangling = atCut.dangling != 0;
    bool shared = atCut.shared != 0;
    bool damaged = !kept(cut, atCut);
    Volume after = cut;
    {
      Fs fs(after);
      const bool room = std::strcmp(scenario.name, "nearly_full") != 0;
      const bool wrote = fs.write("after1.bin", 6000, 70) && fs.write("after2.bin", 600, 71);
      CHECK(wrote || !room);
      // What the reader does with the file it was writing: writes it again.
      fs.write("OLD1.BIN", 2500, 72);
      fs.write("new.bin", 2500, 73);
      const Report r = Checker(after).run();
      shared |= r.shared != 0;
      damaged |= !kept(after, r) || (wrote && !(holdsPattern(after, r, "/AFTER1  BIN", 70) &&
                                                holdsPattern(after, r, "/AFTER2  BIN", 71)));
    }
    t.dangling += dangling;
    t.shared += shared;
    t.damaged += damaged;
    const std::string name = std::string(scenario.name) + "_" + std::to_string(type) + "_" + std::to_string(n);
    dump(cut, "cut_" + name);
    dump(after, "after_" + name);
  }
  return t;
}

void cuts() {
  for (const Scenario& s : scenarios()) {
    if (!only.empty() && only != s.name) continue;
    for (const int type : {32, 16}) {
      for (const uint32_t hint : {2u, 760u, 30000u}) {
        if (type == 16 && hint != 2) continue;
        const CutTotals t = cutEverywhere(s, type, hint);
        std::printf("CUT %s_fat%d_%u cuts=%u dangling=%u shared=%u damaged=%u lost=%u\n", s.name, type, hint, t.cuts,
                    t.dangling, t.shared, t.damaged, t.lost);
      }
    }
  }
}

}  // namespace

int main(const int argc, char** argv) {
  const std::string what = argc > 1 ? argv[1] : "";
  if (argc > 2) only = argv[2];
  if (argc > 3) dumpDir = argv[3];
  if (what == "costs") costs();
  if (what == "full") fullCard();
  if (what == "hints") hints();
  if (what == "fragmented") {
    for (uint32_t seed = 1; seed <= 6; ++seed) {
      fragmented(32, seed);
      fragmented(16, seed);
    }
  }
  if (what == "cuts") cuts();
  std::printf("DONE %s\n", what.c_str());
  return 0;
}
