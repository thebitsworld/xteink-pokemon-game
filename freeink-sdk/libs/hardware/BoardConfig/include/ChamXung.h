#pragma once
// Khi nào xung reset chip chạm FT6336U lúc khởi tạo (câu 207). Hãng và firmware khác xung MỌI lần khởi tạo; tenor/reader hiện chỉ xung sau
// khởi động lại mềm. coMoi = cờ TR_CHAM_XUNG_MOI_LAN (mặc định tắt tới khi founder thử ngủ sâu 19/11).
#include <cstdint>

// Cảm ứng FT6336U hibernate trước ngủ sâu (nguon::nguSau), thức thì xung RST (P1.2, chung 4G). Tắt tới khi đo dòng ngủ trên máy (N032).
#ifndef TR_CHAM_NGU_SAU
#define TR_CHAM_NGU_SAU 0
#endif

namespace freeink::metalio_plus {

enum class LyDoKhoiDong : uint8_t { Mem, BatNguon, NguSau, Khac };

// FT6336U: địa chỉ, thanh ghi chế độ nguồn (ID_G_PMODE), giá trị hibernate. Ra khỏi hibernate chỉ bằng xung RST.
constexpr uint8_t CHAM_DIA_CHI = 0x38, CHAM_REG_PMODE = 0xA5, CHAM_HIBERNATE = 0x03;

// thucHenGio: lần thức do hẹn giờ ngủ nông, nhảy thẳng về ngủ nên xung 310 ms chỉ tốn pin và có thể nuốt lần bấm đánh thức.
// chamNgu: cờ TR_CHAM_NGU_SAU, chip có thể đã hibernate nên khởi động nào cũng phải xung, kể cả thức hẹn giờ (có cáp thì máy chạy tiếp) và
// panic, watchdog, sụt áp lọt giữa lệnh hibernate và lúc ngủ.
inline bool nenXungKhoiDong(LyDoKhoiDong ly, bool coMoi, bool thucHenGio, bool chamNgu) {
  // Khởi động lại mềm: hành vi hiện có, không đổi theo cờ.
  if (ly == LyDoKhoiDong::Mem) return true;  // CHAM_X1
  if (chamNgu) return true;  // CHAM_X4
  if (!coMoi) return false;                  // CHAM_X2
  return !thucHenGio;                        // CHAM_X3
}

}  // namespace freeink::metalio_plus
