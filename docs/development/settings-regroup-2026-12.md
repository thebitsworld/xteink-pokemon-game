# Sắp xếp lại Settings và các menu vuốt (2026-12-06, đã làm)

**Chủ dự án chọn (2026-12-06):** Settings 6 nhóm (A), quick panel bố cục mới (3a), drawer Đi tới + Công cụ (3b).
Đã làm trên main (đã push 2026-12-06), build và smoke simulator qua, **chưa thử trên máy thật**. Khác với đề xuất bên dưới:
- "Phím AI mở trợ lý" (Plus) nằm ở trang gốc Điều khiển, không vào trang Nút cạnh (trang đó là danh sách hành động
  riêng của `ControlsOptionsActivity`).
- Máy nút mở drawer ở tab **Đi tới** (cùng vị trí thứ 3 của tab "Thêm" cũ, nên phím quen tay không đổi), không phải
  "Công cụ".
- Tab Đi tới xếp Tự lật trang ngay sau Tìm trong sách (trước chú thích và dấu trang): ở cuối danh sách thì trên X4 Pro
  phải cuộn mới thấy.
- `STR_SYNC_SERVER_SETUP_FIRST` (có đường dẫn Settings) bỏ khỏi 33 ngôn ngữ khác: các máy đó hiện câu tiếng Anh với
  đường dẫn mới thay vì đường dẫn cũ sai.

Kiểm kê từ code (`src/SettingsList.h` các hàm `build*List`, `src/SettingsList.cpp` `forEachBaseSetting`,
`SettingsActivity`, `FrontlightPanelActivity`, `EpubReaderMenuModel.h`). Ký hiệu máy:
**X3** = X3/X4 (C3, chỉ nút), **Pro** = X4 Pro (cảm ứng, đèn, phím Home), **Cl** = X4 Classic, **Plus** = Metalio Plus.
Dòng không ghi máy là có trên mọi máy.

## 1. Hiện tại (trước)

Trang Settings: 4 nhóm **Màn hình / Đọc sách / Điều khiển / Hệ thống**.

| Nhóm | Dòng (theo thứ tự trên máy) |
|---|---|
| Màn hình | Màn hình ngủ ›, Đèn nền › (Pro, Plus), Hiệu chỉnh màn hình (Plus: trong đó có Panel VCOM), Tần suất làm mới, Chế độ tối, Sửa phai nắng (máy nút) |
| Đọc sách | Phông ›, Bố cục trang ›, Thanh trạng thái, Số trang nhà xuất bản, Tắt cảm ứng (cảm ứng), Kiểu nhúng, Ảnh, **Hiệu ứng lật trang (Plus)**, Từ điển, Cách lập chỉ mục |
| Điều khiển | Phím Home › (Pro), Nút nguồn ›, Nút trước › (máy có nút), Nút cạnh › (**Plus: thêm "phím cạnh trong sách", 2 phím chạm trước, rung**), Thao tác nhanh, Chạm & cử chỉ › (cảm ứng), Lật trang nghiêng / Hướng / Độ nhạy / Chỉ trang sau (máy có cảm biến), **Tự xoay (Plus)**, Điều hướng menu |
| Hệ thống | **Thiết bị ›**, Tệp & bộ nhớ đệm ›, Tính năng ›, **Desk ›**, Thống kê đọc ›, **Nâng cao ›** (chỉ 1 dòng: công suất phát Wi-Fi), **Wi-Fi (công tắc)**, **Mạng Wi-Fi**, **Bluetooth** (remote/tay cầm), **AI** (Pro, Plus), Máy chủ đồng bộ, Máy chủ OPDS, Plugin, Kiểm tra cập nhật, Cập nhật từ thẻ SD, Ghi chú phát hành, Giới thiệu |
| Hệ thống > Thiết bị | Tên máy, Thời gian chờ ngủ, **Plus: Tắt máy sau khi chờ, Kiểu chờ, Tiết kiệm CPU, Âm lượng loa, Đầu ra âm thanh › (tai nghe Bluetooth / tai USB-C / loa), Pin ›**, Màn hình khởi động, Ngôn ngữ, Tải ngôn ngữ, Bố cục bàn phím, Định dạng giờ, Múi giờ, Định dạng ngày, Dấu phân cách ngày, Đồng bộ giờ |

Vấn đề thấy được:
- Hệ thống có **17 dòng** (Plus), trang Thiết bị cũng **17 dòng**: Wi-Fi, Bluetooth, AI, Desk, cập nhật, giới thiệu
  nằm chung một danh sách dài, không có tiêu đề nhóm.
- Hai thứ "Bluetooth" ở hai nơi khác nhau: **remote/tay cầm** ở Hệ thống, **tai nghe** ở Hệ thống > Thiết bị >
  "Đầu ra âm thanh". Âm lượng loa cũng ở Thiết bị.
- "Nâng cao" là một trang con chỉ có một dòng (công suất Wi-Fi), xa công tắc Wi-Fi.
- Ngày giờ, nguồn/pin, ngôn ngữ trộn chung trong Thiết bị.
- Dòng nghiêng (4-5 dòng) nằm thẳng trong Điều khiển, giữa các trang con.
- **Hai cài đặt không hiện ở đâu cả** (chỉ có trong web settings): "Dải đang đọc" của Desk (`deskReadingStrip`) và
  "Phím AI mở trợ lý" của Plus (`plusAiKey`).
- Cài đặt Đọc to (giọng, cỡ, tốc độ, tô sáng; Plus) chỉ mở được từ drawer trong sách.

## 2. Đề xuất (sau): 6 nhóm

Trang Settings thêm 2 nhóm: **Kết nối** và **Ứng dụng & tính năng**. Mỗi trang dài chia bằng tiêu đề nhóm nhỏ (kiểu
đã dùng ở trang Desk). Không đổi cách lưu cài đặt (khóa NVS/JSON giữ nguyên), chỉ đổi chỗ hiển thị.

| Nhóm (gợi ý dưới tên) | Dòng |
|---|---|
| **Màn hình** (Màn hình ngủ, đèn nền, làm mới) | như cũ |
| **Đọc sách** (Phông, bố cục, thanh trạng thái) | như cũ |
| **Điều khiển** (Nút, chạm, cử chỉ, nghiêng) | Phím Home ›, Nút nguồn ›, Nút trước ›, Nút cạnh ›, Thao tác nhanh, Chạm & cử chỉ ›, **Nghiêng & xoay ›** (lật trang nghiêng, hướng, độ nhạy, chỉ trang sau, tự xoay - Plus), Điều hướng menu. Plus: "Phím AI mở trợ lý" vào trang Nút cạnh (hiện lại dòng đang mất) |
| **Kết nối** (Wi-Fi, Bluetooth, âm thanh) — MỚI | _Wi-Fi_: Wi-Fi (công tắc), Mạng Wi-Fi ›, Công suất phát Wi-Fi. _Bluetooth_: Remote & tay cầm Bluetooth ›. _Âm thanh_ (Plus): Đầu ra âm thanh › (loa / tai nghe Bluetooth / tai USB-C), Âm lượng loa. _Đồng bộ_: Máy chủ đồng bộ (KOReader), Máy chủ OPDS |
| **Ứng dụng & tính năng** (Pokémon, Desk, AI, plugin) — MỚI | _Bật/tắt_: Pokémon, Ứng dụng, Trình chiếu ảnh. Desk › (thêm lại "Dải đang đọc"), AI › (Pro, Plus), Đọc to › (Plus, cùng trang với drawer), Plugin |
| **Hệ thống** (Ngôn ngữ, giờ, pin, cập nhật) | Thiết bị › (Tên máy, Ngôn ngữ, Tải ngôn ngữ, Bố cục bàn phím, Màn hình khởi động), **Ngày & giờ ›** (định dạng giờ, múi giờ, định dạng ngày, dấu phân cách, đồng bộ giờ; máy có đồng hồ), **Nguồn & pin ›** (Thời gian chờ ngủ; Plus: Tắt máy sau khi chờ, Kiểu chờ, Tiết kiệm CPU, Pin ›), Tệp & bộ nhớ đệm ›, Thống kê đọc ›, **Cập nhật ›** (kiểm tra, từ thẻ SD, ghi chú phát hành), Giới thiệu |

Số dòng ở trang gốc mỗi nhóm sau khi đổi (Plus): Kết nối 10 (có 4 tiêu đề), Ứng dụng 8, Hệ thống 7 (trước 17).
Trang "Nâng cao" bỏ (dòng duy nhất sang Kết nối).

Theo máy:

| Nhóm Kết nối | X3 | Pro | Cl | Plus |
|---|---|---|---|---|
| Wi-Fi, Mạng Wi-Fi, Công suất phát | ✓ | ✓ | ✓ | ✓ |
| Remote & tay cầm Bluetooth | ✓ (chỉ trong sách) | ✓ | ✓ | ✓ |
| Đầu ra âm thanh, Âm lượng loa | | | | ✓ |
| Máy chủ đồng bộ, OPDS | ✓ | ✓ | ✓ | ✓ |

| Nhóm Ứng dụng & tính năng | X3 | Pro | Cl | Plus |
|---|---|---|---|---|
| Pokémon, Ứng dụng, Trình chiếu ảnh, Desk, Plugin | ✓ | ✓ | ✓ | ✓ |
| AI | | ✓ | | ✓ |
| Đọc to | | | | ✓ |

Trang Settings gốc có 6 dòng hai tầng (84 px mỗi dòng): vừa màn X3/X4 cùng thanh tab và gợi ý phím.

## 3. Menu vuốt

### 3a. Vuốt từ trên xuống (Pro, Plus: quick panel, `FrontlightPanelActivity`)

Hiện tại: tiêu đề "Đèn nền" + nút Home; Độ sáng (bóng đèn bật/tắt) + thanh trượt; Độ ấm; Âm lượng loa (Plus);
sách nói đang phát (Plus); hàng dưới cùng **6 biểu tượng không chữ**: Thống kê đọc, Đồng bộ & gửi, Đảo màu, Cài
đặt, Tắt/bật cảm ứng, Wi-Fi giữ kết nối (chỉ có gạch chân khi bật). Không có Bluetooth, không có đầu ra âm thanh.

Đề xuất:

```
┌──────────────────────────────────────┐
│ 10:42  Thứ Bảy 6/12        ⌂  ▮▮▮ 82%│  tiêu đề = giờ + ngày (không còn "Đèn nền")
├──────────────────────────────────────┤
│ [Wi-Fi] [BT] [Cảm ứng] [Tối] [Loa]   │  hàng công tắc: biểu tượng + chữ nhỏ,
│                                      │  ô tô đen khi đang bật; Loa = đầu ra âm thanh (Plus)
│ Độ sáng 40%                     💡   │
│ ─────●──────────────── - +           │
│ Độ ấm 20%                            │
│ ──●─────────────────── - +           │
│ Âm lượng 60%  (Plus)                 │
│ ────────●───────────── - +           │
│ ▶ Sách nói · Đang phát  |< -30 ▮▮ +30 >|  (khi có)
├──────────────────────────────────────┤
│ Thống kê    Đồng bộ & gửi    Cài đặt │  hàng lối tắt có chữ
│                ═══                   │  tay nắm đóng
└──────────────────────────────────────┘
```

- Công tắc trạng thái lên trên cùng (giống điện thoại), lối tắt mở màn khác xuống dưới, cả hai có chữ.
- Bluetooth: bật/tắt `bluetoothEnabled` (giữ lâu mở trang Remote & tay cầm). Loa (Plus): chạm đổi vòng loa → tai
  nghe Bluetooth → tai USB-C (chỉ các mục đã ghép/cắm), giữ lâu mở trang Đầu ra âm thanh.
- Màn hẹp hoặc chữ lớn: hàm `fit()` hiện có thu khoảng trống trước; nếu vẫn thiếu thì bỏ chữ dưới biểu tượng.

### 3b. Vuốt từ dưới lên

- Ngoài sách: về Home (giữ nguyên).
- Trong sách: drawer có 5 tab **Phông / Bố cục / Thêm / Vị trí / Cài đặt**. "Thêm" trộn Hỏi AI, Đọc to, tra từ,
  tìm, chương, đi tới %, tự lật, thống kê, chú thích; "Vị trí" trộn dấu trang, trích đoạn, đồng bộ, chụp màn hình, QR.

Đề xuất đổi tên và chia lại theo việc người đọc muốn làm:

| Tab mới | Mục |
|---|---|
| Phông | như cũ |
| Bố cục | như cũ |
| **Đi tới** | Chương, Đi tới %, Đi tới trang (khi có), Tìm trong sách, Chú thích (khi có), Đặt/bỏ dấu trang, Dấu trang, Tự lật trang |
| **Công cụ** | Hỏi AI (Pro, Plus), Đọc to / Dừng / Về chỗ đang đọc / Cài đặt đọc to (Plus), Tra từ, Lịch sử tra, Lưu trích đoạn, Trích đoạn, Thống kê đọc, Đồng bộ tiến độ, Đồng bộ gần, Gửi sách, Chụp màn hình, Mã QR |
| Sách (was Cài đặt) | như cũ (thanh trạng thái, điều khiển, từ điển của sách, đánh dấu đã đọc, xóa bộ đệm...) |

Máy nút mở drawer ở tab "Công cụ" (thay "Thêm"); máy cảm ứng vẫn mở ở "Phông".

## 4. Các lựa chọn cho chủ dự án

1. Settings: **A** 6 nhóm như trên (đề xuất) / **B** 5 nhóm (Kết nối mới; Desk, AI, tính năng vẫn trong Hệ thống
   nhưng gom vào trang con "Ứng dụng & tính năng") / **C** giữ 4 nhóm, chỉ thêm tiêu đề nhóm trong Hệ thống.
2. Quick panel vuốt xuống: làm như 3a / chỉ thêm chữ dưới biểu tượng / để nguyên.
3. Drawer trong sách: làm như 3b / để nguyên.

## 5. Ảnh hưởng khi làm

- `SettingsActivity::categoryCount` 4 → 6, `setCurrentSettingsForCategory`, `inkCategoryIcon/Hint`, chuỗi mới
  (EN + VI), web settings nhóm theo `category` (thêm `STR_CAT_CONNECTIONS`, `STR_CAT_APPS`).
- `getBaseSettingsCapacity()` không đổi (không thêm/bớt cài đặt lưu, chỉ hiện lại 2 dòng đã có).
- Smoke route: Settings (thứ tự nhóm, Wi-Fi/Bluetooth trong System), `--home-navigation`, drawer tab, quick panel.
- Không đụng `PlusHeadsetActivity` (phiên tai USB-C đang sửa file đó): chỉ đổi chỗ mở nó.
