# To-do & Habits

## Việc cần làm (To-do)

Một danh sách việc, mỗi việc có thể kèm ngày. Việc trễ hạn và việc hôm nay đứng đầu, rồi tới các ngày sau, việc không có ngày, cuối cùng là việc đã xong.

- Chạm vào một việc (hoặc bấm Select) để đánh dấu xong.
- **Add**: gõ việc mới, rồi chọn ngày.
- **Edit**: chuyển sang chế độ sửa, bấm vào việc nào thì mở việc đó để đổi ngày, đổi tên (Rename) hay xóa (Delete). **Tick** trở lại chế độ đánh dấu.
- **Clear done**: bỏ các việc đã xong.

Trên máy có đồng hồ, Desk hiện cùng danh sách này: việc hôm nay và việc trễ hạn nằm ở trang Việc & lịch.

## Thói quen (Habits)

Đánh dấu việc đã làm mỗi ngày. Bảy ô vuông là bảy ngày gần nhất: ô đặc là đã làm, dấu chấm là ngày không có kế hoạch. "In a row" đếm số ngày có kế hoạch bạn giữ được liên tiếp; hôm nay chưa làm thì chưa mất chuỗi cho tới khi hết ngày.

- **Add**: thêm thói quen, rồi tắt những ngày không cần làm.
- **< Day** và **Day >**: lùi về ngày trước để đánh dấu bù.

Tối đa 12 thói quen; giữ 24 tháng gần nhất.

## Máy không có đồng hồ (X4)

Ứng dụng đứng ở một ngày cho tới khi bạn chuyển ngày: nút **Day** ở trang To-do. Dòng dưới tiêu đề có ghi rõ.

## Tệp dữ liệu

Cả hai là văn bản thường trong /.crosspoint/apps-data/todo/, sửa được trên máy tính (mỗi tệp tối đa 4 KB, chừng một trăm việc).

- todo.txt mỗi dòng một việc: `[ ] 2026-12-31 Trả tiền nhà`, `[x] Mua sữa`, hoặc chỉ ghi tên việc.
- habits.txt có dòng `habit mon,wed,fri Chạy bộ` rồi tới các ngày đã làm: `2026-12 1-5,8`.
