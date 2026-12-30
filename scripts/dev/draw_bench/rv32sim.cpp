// RV32IMC interpreter for bench.cpp: runs a static ELF and prints, between the marks, instructions, an estimate of
// ESP32-C3 cycles (160 MHz, flash behind the 16 KB cache), and for each group of functions given as name=part,part
// (parts of mangled names) the calls from outside the group and the time in them, callees included.
// The cycle costs are a model, not a measurement: load 2, taken branch 3, jump 2, divide 20, cache miss MISS cycles.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <elf.h>

static std::vector<uint8_t> mem(128u << 20);
static uint32_t x[32], pc, flashEnd, heapTop;
static uint64_t insns, cycles, misses;
static uint32_t MISS = 300;
static uint32_t tags[64][8];
static uint8_t order[64][8];
static void cache(uint32_t a) {
  if (a >= flashEnd) return;
  const uint32_t line = a >> 5, set = line & 63;
  for (int i = 0; i < 8; ++i) {
    const uint8_t w = order[set][i];
    if (tags[set][w] == line + 1) {
      memmove(order[set] + 1, order[set], i);
      order[set][0] = w;
      return;
    }
  }
  const uint8_t w = order[set][7];
  memmove(order[set] + 1, order[set], 7);
  order[set][0] = w;
  tags[set][w] = line + 1;
  ++misses;
  cycles += MISS;
}
template <class T>
static T ld(uint32_t a) {
  if (a > mem.size() - 8) {
    fprintf(stderr, "bad load %08x at %08x\n", a, pc);
    exit(3);
  }
  T v;
  memcpy(&v, &mem[a], sizeof v);
  return v;
}
template <class T>
static T load(uint32_t a) {
  cache(a);
  cycles += 1;
  return ld<T>(a);
}
template <class T>
static void store(uint32_t a, T v) {
  if (a > mem.size() - 8 || a < 0x1000) {
    fprintf(stderr, "bad store %08x at %08x\n", a, pc);
    exit(3);
  }
  memcpy(&mem[a], &v, sizeof v);
}
static int32_t sx(uint32_t v, int bits) { return (int32_t)(v << (32 - bits)) >> (32 - bits); }
static uint32_t alu(int f3, bool alt, uint32_t a, uint32_t b) {
  switch (f3) {
    case 0: return alt ? a - b : a + b;
    case 1: return a << (b & 31);
    case 2: return (int32_t)a < (int32_t)b;
    case 3: return a < b;
    case 4: return a ^ b;
    case 5: return alt ? (uint32_t)((int32_t)a >> (b & 31)) : a >> (b & 31);
    case 6: return a | b;
    default: return a & b;
  }
}
static uint32_t muldiv(int f3, uint32_t a, uint32_t b) {
  const int32_t sa = a, sb = b;
  if (f3 >= 4) cycles += 19;
  switch (f3) {
    case 0: return a * b;
    case 1: return ((int64_t)sa * sb) >> 32;
    case 2: return ((int64_t)sa * (uint64_t)b) >> 32;
    case 3: return ((uint64_t)a * b) >> 32;
    case 4: return b == 0 ? ~0u : (a == 0x80000000u && b == ~0u) ? a : sa / sb;
    case 5: return b == 0 ? ~0u : a / b;
    case 6: return b == 0 ? a : (a == 0x80000000u && b == ~0u) ? 0 : sa % sb;
    default: return b == 0 ? a : a % b;
  }
}
static void bad(uint32_t i) {
  fprintf(stderr, "bad instruction %08x at %08x, ra %08x\n", i, pc, x[1]);
  exit(4);
}
struct Group {
  std::string name;
  std::vector<std::string> parts;
  uint64_t calls = 0, all = 0, time = 0, missed = 0, start = 0, startMisses = 0;
  uint32_t back = 0, sp = 0;  // where the outermost call returns to; 0: not inside
};
static std::vector<Group> groups;
static std::vector<uint8_t> isWatched;  // bit n: an entry point of group n
static std::vector<uint32_t> owner;
static std::vector<std::string> names;
static std::vector<uint64_t> spent;

int main(int argc, char** argv) {
  if (argc > 2) MISS = atoi(argv[2]);
  for (int w = 3; w < argc && groups.size() < 8; ++w) {
    std::string text = argv[w];
    Group g;
    g.name = text.substr(0, text.find('='));
    text = text.substr(text.find('=') + 1) + ",";
    for (size_t at; (at = text.find(',')) != std::string::npos; text = text.substr(at + 1)) g.parts.push_back(text.substr(0, at));
    groups.push_back(g);
  }
  FILE* f = fopen(argv[1], "rb");
  std::vector<uint8_t> elf;
  for (int c; (c = fgetc(f)) != EOF;) elf.push_back(c);
  const auto* h = (Elf32_Ehdr*)elf.data();
  uint32_t end = 0;
  for (int i = 0; i < h->e_phnum; ++i) {
    const auto* p = (Elf32_Phdr*)(elf.data() + h->e_phoff + i * h->e_phentsize);
    if (p->p_type != PT_LOAD) continue;
    memcpy(&mem[p->p_vaddr], elf.data() + p->p_offset, p->p_filesz);
    end = std::max(end, p->p_vaddr + p->p_memsz);
    if (!(p->p_flags & PF_W)) flashEnd = std::max(flashEnd, p->p_vaddr + p->p_memsz);
  }
  isWatched.resize(flashEnd / 2 + 1);
  owner.resize(flashEnd / 2 + 1);
  names.push_back("?");
  const auto* sh = (Elf32_Shdr*)(elf.data() + h->e_shoff);
  for (int i = 0; i < h->e_shnum; ++i) {
    if (sh[i].sh_type != SHT_SYMTAB) continue;
    const char* str = (char*)elf.data() + sh[sh[i].sh_link].sh_offset;
    const auto* sym = (Elf32_Sym*)(elf.data() + sh[i].sh_offset);
    for (unsigned k = 0; k < sh[i].sh_size / sizeof *sym; ++k) {
      if (ELF32_ST_TYPE(sym[k].st_info) != STT_FUNC || sym[k].st_value >= flashEnd) continue;
      names.push_back(str + sym[k].st_name);
      for (uint32_t a = sym[k].st_value; a < sym[k].st_value + sym[k].st_size; a += 2) owner[a / 2] = names.size() - 1;
      for (size_t g = 0; g < groups.size(); ++g)
        for (const auto& part : groups[g].parts)
          if (names.back().find(part) != std::string::npos) isWatched[sym[k].st_value / 2] |= 1 << g;
    }
  }
  spent.resize(names.size());
  for (auto& s : order)
    for (int i = 0; i < 8; ++i) s[i] = i;
  heapTop = (end + 4095) & ~4095u;
  pc = h->e_entry;
  for (;;) {
    cache(pc);
    const uint64_t c0 = cycles;
    const uint32_t at = pc;
    for (auto& g : groups)
      if (g.back == pc && g.sp == x[2]) {
        g.time += c0 - g.start;
        g.missed += misses - g.startMisses;
        g.back = 0;
      }
    if (isWatched[pc / 2])
      for (size_t n = 0; n < groups.size(); ++n) {
        auto& g = groups[n];
        if (!(isWatched[pc / 2] >> n & 1)) continue;
        ++g.all;
        if (g.back) continue;
        ++g.calls;
        g.back = x[1];
        g.sp = x[2];
        g.start = c0;
        g.startMisses = misses;
      }
    ++insns;
    ++cycles;
    uint32_t i = ld<uint32_t>(pc);
    uint32_t next;
    if ((i & 3) != 3) {
      i &= 0xffff;
      next = pc + 2;
      const int rd = (i >> 7) & 31, rs2 = (i >> 2) & 31, r1 = ((i >> 7) & 7) + 8, r2 = ((i >> 2) & 7) + 8;
      const int32_t imm6 = sx(((i >> 7) & 32) | ((i >> 2) & 31), 6);
      const auto jump = [&] {
        return sx(((i >> 1) & 0x800) | ((i >> 7) & 0x10) | ((i >> 1) & 0x300) | ((i << 2) & 0x400) | ((i >> 1) & 0x40) |
                      ((i << 1) & 0x80) | ((i >> 2) & 0xe) | ((i << 3) & 0x20),
                  12);
      };
      switch ((i & 3) << 3 | i >> 13) {
        case 0: {
          const uint32_t n = ((i >> 7) & 0x30) | ((i >> 1) & 0x3c0) | ((i >> 4) & 4) | ((i >> 2) & 8);
          if (!n) bad(i);
          x[r2] = x[2] + n;
          break;
        }
        case 2: x[r2] = load<uint32_t>(x[r1] + (((i >> 7) & 0x38) | ((i >> 4) & 4) | ((i << 1) & 0x40))); break;
        case 6: store<uint32_t>(x[r1] + (((i >> 7) & 0x38) | ((i >> 4) & 4) | ((i << 1) & 0x40)), x[r2]); break;
        case 8: x[rd] += imm6; break;
        case 9: x[1] = next; next = pc + jump(); cycles += 1; break;
        case 10: x[rd] = imm6; break;
        case 11:
          if (rd == 2)
            x[2] += sx(((i >> 3) & 0x200) | ((i >> 2) & 0x10) | ((i << 1) & 0x40) | ((i << 4) & 0x180) | ((i << 3) & 0x20), 10);
          else
            x[rd] = (uint32_t)imm6 << 12;
          break;
        case 12:
          switch ((i >> 10) & 3) {
            case 0: x[r1] >>= imm6 & 31; break;
            case 1: x[r1] = (int32_t)x[r1] >> (imm6 & 31); break;
            case 2: x[r1] &= imm6; break;
            default:
              if (i & 0x1000) bad(i);
              switch ((i >> 5) & 3) {
                case 0: x[r1] -= x[r2]; break;
                case 1: x[r1] ^= x[r2]; break;
                case 2: x[r1] |= x[r2]; break;
                default: x[r1] &= x[r2];
              }
          }
          break;
        case 13: next = pc + jump(); cycles += 1; break;
        case 14:
        case 15:
          if ((x[r1] == 0) == ((i >> 13) == 6)) {
            next = pc + sx(((i >> 4) & 0x100) | ((i >> 7) & 0x18) | ((i << 1) & 0xc0) | ((i >> 2) & 6) | ((i << 3) & 0x20), 9);
            cycles += 2;
          }
          break;
        case 16: x[rd] <<= imm6 & 31; break;
        case 18: x[rd] = load<uint32_t>(x[2] + (((i >> 7) & 0x20) | ((i >> 2) & 0x1c) | ((i << 4) & 0xc0))); break;
        case 20:
          if (rs2) {
            x[rd] = (i & 0x1000 ? x[rd] : 0) + x[rs2];
          } else {
            const uint32_t to = x[rd];
            if (i & 0x1000) x[1] = next;
            next = to & ~1u;
            cycles += 2;
          }
          break;
        case 22: store<uint32_t>(x[2] + (((i >> 7) & 0x3c) | ((i >> 1) & 0xc0)), x[rs2]); break;
        default: bad(i);
      }
    } else {
      next = pc + 4;
      const int rd = (i >> 7) & 31, rs1 = (i >> 15) & 31, rs2 = (i >> 20) & 31, f3 = (i >> 12) & 7;
      const int32_t immI = (int32_t)i >> 20;
      switch (i & 0x7f) {
        case 0x37: x[rd] = i & 0xfffff000; break;
        case 0x17: x[rd] = pc + (i & 0xfffff000); break;
        case 0x6f:
          x[rd] = next;
          next = pc + sx(((i >> 11) & 0x100000) | (i & 0xff000) | ((i >> 9) & 0x800) | ((i >> 20) & 0x7fe), 21);
          cycles += 1;
          break;
        case 0x67: {
          const uint32_t to = (x[rs1] + immI) & ~1u;
          x[rd] = next;
          next = to;
          cycles += 2;
          break;
        }
        case 0x63: {
          const uint32_t a = x[rs1], b = x[rs2];
          bool t = f3 < 2 ? a == b : f3 < 6 ? (int32_t)a < (int32_t)b : a < b;
          if (f3 & 1) t = !t;
          if (t) {
            next = pc + sx(((i >> 19) & 0x1000) | ((i << 4) & 0x800) | ((i >> 20) & 0x7e0) | ((i >> 7) & 0x1e), 13);
            cycles += 2;
          }
          break;
        }
        case 0x03: {
          const uint32_t a = x[rs1] + immI;
          x[rd] = f3 == 0   ? (int32_t)load<int8_t>(a)
                  : f3 == 1 ? (int32_t)load<int16_t>(a)
                  : f3 == 2 ? load<uint32_t>(a)
                  : f3 == 4 ? load<uint8_t>(a)
                            : load<uint16_t>(a);
          break;
        }
        case 0x23: {
          const uint32_t a = x[rs1] + (((int32_t)i >> 25 << 5) | rd);
          if (f3 == 0) store<uint8_t>(a, x[rs2]);
          else if (f3 == 1) store<uint16_t>(a, x[rs2]);
          else store<uint32_t>(a, x[rs2]);
          break;
        }
        case 0x13: x[rd] = alu(f3, f3 == 5 && (i >> 30 & 1), x[rs1], immI); break;
        case 0x33: x[rd] = (i >> 25) == 1 ? muldiv(f3, x[rs1], x[rs2]) : alu(f3, i >> 30 & 1, x[rs1], x[rs2]); break;
        case 0x0f: break;
        case 0x73:
          if (i == 0x73) {
            if (x[17] == 64) {
              fwrite(&mem[x[11]], 1, x[12], stdout);
              x[10] = x[12];
            } else if (x[17] == 93) {
              return x[10];
            } else if (x[17] == 214) {
              const uint32_t old = heapTop;
              heapTop += x[10];
              x[10] = old;
            } else if (x[17] == 1000) {
              if (x[10]) {
                insns = cycles = misses = 0;
                for (auto& g : groups) g.calls = g.all = g.time = g.missed = g.back = 0;
                std::fill(spent.begin(), spent.end(), 0);
              } else {
                printf("%-7s insns=%.2fM misses=%lluk ms160=%.1f (no misses %.1f)", (char*)&mem[x[11]], insns / 1e6,
                       (unsigned long long)misses / 1000, cycles / 160e3, (cycles - misses * MISS) / 160e3);
                printf("\n");
                for (auto& g : groups)
                  if (g.calls)
                    printf("      %-9s %6.2f ms %5.1f%%  calls %llu (nested %llu)  cycles a call %.0f  misses %llu\n",
                           g.name.c_str(), g.time / 160e3, 100.0 * g.time / cycles, (unsigned long long)g.calls,
                           (unsigned long long)(g.all - g.calls), (double)g.time / g.calls, (unsigned long long)g.missed);
                if (getenv("TOP")) {
                  for (int k = 0; k < atoi(getenv("TOP")); ++k) {
                    size_t best = 0;
                    for (size_t n = 0; n < spent.size(); ++n)
                      if (spent[n] > spent[best]) best = n;
                    printf("      %.1f ms %s\n", spent[best] / 160e3, names[best].c_str());
                    spent[best] = 0;
                  }
                }
                fflush(stdout);
              }
            }
          }
          break;
        default: bad(i);
      }
    }
    x[0] = 0;
    spent[owner[at / 2]] += cycles - c0;
    pc = next;
  }
}
