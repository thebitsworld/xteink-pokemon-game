#pragma once
// Vòng đệm khung thô của chip chạm FT6336U (câu 207): 16 khung gần nhất có ngón hoặc bất thường, kèm tuổi khung phím và khung màn
// gần nhất. Dùng để trả lời "phím chết thì chip có còn báo khung vùng phím không". 16 x 12 byte + 20 byte, không cấp phát.
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdio>

namespace freeink::metalio_plus {

enum class ChamLoai : uint8_t { Man = 0, Phim = 1, Rac = 2, Loi = 3 };

struct ChamVong {
  static constexpr uint8_t N = 16;
  struct Muc {
    uint32_t ms;
    uint16_t x, y;
    uint8_t mode, td, loai, ngat;
  };
  Muc m[N] = {};
  uint8_t dau = 0, dem = 0;
  uint32_t phimLuc = 0, manLuc = 0;
  bool coPhim = false, coMan = false;
  std::atomic<uint32_t> ver{0};  // số lẻ khi đang ghi

  // d = 7 byte đọc từ thanh ghi 0x00 (mọi giá trị nếu loai là Loi). Khung rảnh bình thường không vào vòng.
  void ghi(uint32_t ms, ChamLoai loai, const uint8_t d[7], uint8_t ngat) {
    const bool ngon = loai != ChamLoai::Loi && (d[2] & 0x0F) != 0;
    const uint16_t x = static_cast<uint16_t>(((d[3] & 0x0F) << 8) | d[4]), y = static_cast<uint16_t>(((d[5] & 0x0F) << 8) | d[6]);
    ver.fetch_add(1);
    if (loai == ChamLoai::Phim) { phimLuc = ms; coPhim = true; }                  // CHAM_V3
    if (loai == ChamLoai::Man && ngon) { manLuc = ms; coMan = true; }             // CHAM_V4
    if (ngon || loai == ChamLoai::Rac || loai == ChamLoai::Loi || (d[0] & 0x70)) {  // CHAM_V1
      m[dau] = {ms, x, y, d[0], d[2], static_cast<uint8_t>(loai), ngat};
      dau = static_cast<uint8_t>((dau + 1) % N);                                     // CHAM_V2
      if (dem < N) ++dem;
    }
    ver.fetch_add(1);
  }

  // "pm=<tuổi ms khung phím cuối, -1 chưa có> mn=<tuổi ms khung màn cuối> | ms/mode/td/x/y/loai/ngat ..." mới nhất cuối. Cắt ở n-1.
  size_t dump(char* out, size_t n, uint32_t now) const {
    if (!n) return 0;
    ChamVong c;
    for (int t = 0; t < 4; ++t) {  // chép nhất quán với bên ghi, thử lại khi trúng lúc ghi
      const uint32_t v = ver.load();
      if (v & 1) continue;
      for (uint8_t i = 0; i < N; ++i) c.m[i] = m[i];
      c.dau = dau; c.dem = dem; c.phimLuc = phimLuc; c.manLuc = manLuc; c.coPhim = coPhim; c.coMan = coMan;
      if (v == ver.load()) break;
    }
    size_t at = 0;
    auto them = [&](const char* f, auto... a) {
      if (at + 1 >= n) return;
      const int w = std::snprintf(out + at, n - at, f, a...);
      if (w > 0) at += static_cast<size_t>(w) < n - at ? static_cast<size_t>(w) : n - at - 1;  // CHAM_V6
    };
    them("pm=%ld mn=%ld |", c.coPhim ? static_cast<long>(now - c.phimLuc) : -1L, c.coMan ? static_cast<long>(now - c.manLuc) : -1L);  // CHAM_V5
    for (uint8_t i = 0; i < c.dem; ++i) {
      const Muc& e = c.m[(c.dau + N - c.dem + i) % N];
      them(" %lu/%02X/%u/%u/%u/%u/%u", static_cast<unsigned long>(e.ms), static_cast<unsigned>(e.mode), static_cast<unsigned>(e.td & 0x0F),
           static_cast<unsigned>(e.x), static_cast<unsigned>(e.y), static_cast<unsigned>(e.loai), static_cast<unsigned>(e.ngat));
    }
    return at;
  }
};

}  // namespace freeink::metalio_plus
