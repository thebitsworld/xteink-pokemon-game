// Strings the site's scripts show, in the page's language (<html lang="vi"> or "en").
// The pages themselves are written once per language (site/*.html in Vietnamese, site/en/*.html in
// English); this table covers only text the scripts produce. flash-core.js and releases.js stay
// English (their tests match on it): localizeMessage() turns their messages into Vietnamese.

const EN = {
  // flasher: actions
  'action.install.title': 'Install or update',
  'action.install.text': 'Writes the firmware into the first app slot. Books, settings and saves on the SD card stay as they are.',
  'action.backup.title': 'Back up only',
  'action.backup.text': 'Reads the whole flash into a file on this computer and changes nothing.',
  'action.update.title': 'Update',
  'action.update.text': 'For a Plus already running this firmware. Writes only the app; Wi-Fi and settings stay.',
  'action.full.title': 'Full install',
  'action.full.text': 'From the stock firmware or any other firmware. Rewrites the bootloader, partition table and app from scratch.',
  'action.restore.title': 'Restore a backup',
  'action.restore.text': 'Writes a 16 MB backup made by this page (or flash_plus.py) back to the same unit.',
  'action.plusBackup.text': 'Reads the whole 16 MB flash into a file on this computer and changes nothing.',
  'action.xteinkRestore.text': 'Writes a backup made by this page back to the same reader.',
  'pickReaderFirst': 'Pick your reader first.',
  // flasher: firmware source
  'release.note': 'Release v{version}{date}.',
  'release.missingForDevice': 'The latest release has no files for {device} yet. Use your own files.',
  'release.thisReader': 'this reader',
  'release.unavailable': 'Release files are not available on this copy of the site. Use your own files.',
  // flasher: the big button
  'go.install': 'Connect and install',
  'go.update': 'Connect and update',
  'go.full': 'Connect and install from scratch',
  'go.restore': 'Connect and restore',
  'go.backup': 'Connect and back up',
  'go.default': 'Connect',
  // flasher: files
  'choose.firmware': 'Choose the firmware file.',
  'choose.bootloader': 'Choose bootloader.bin.',
  'choose.table': 'Choose partitions.bin.',
  'choose.backup': 'Choose the backup file.',
  'download.release': 'Downloading release v{version}…',
  'download.ok': '  {path}: {size}, checksum OK',
  'download.noBoot': 'This release has no bootloader or partition table for a full install.',
  'download.bootOk': '  bootloader and partition table: checksum OK',
  'notImage': 'The firmware file is not an ESP32 firmware image.',
  // flasher: writing
  'verify.failed': 'Verification failed at {address} ({label}).',
  'verify.ok': '  verified {address} {label}',
  'write.file': 'Writing {label} at {address} ({size})…',
  'write.progress': 'Writing {n} of {count}',
  'write.checking': 'Checking what was written',
  'backup.start': 'Backing up {size}. Keep the cable in and the page open; this takes a while.',
  'backup.progress': 'Backing up, about {minutes} min left',
  'backup.saved': 'Backup saved as {name} (SHA-256 {sha}…). Keep it somewhere safe.',
  'backup.done': 'Backup finished. Nothing was written to the reader. If it does not start by itself, unplug the cable, hold Power for 10 seconds, then press it once.',
  // flasher: chip and security
  'chip.wrong': 'The reader on the cable has an {found}, but {device} uses an {chip}. Check the model you picked.',
  'chip.unknown': 'unknown chip',
  'security.unreported': '(The chip did not report its security flags.)',
  'security.refused': '{problems} This page cannot write to this reader.',
  'connected': 'Connected: {chip}, MAC {mac}.',
  'table.rows': 'Partition table: {rows}',
  'table.none': 'none found',
  'table.ours': "Partition table: this firmware's two-slot table.",
  'table.other': "Partition table: another firmware's (stock or a different one).",
  'warning': 'Warning: {text}',
  'restart.reader': 'Restarting the reader…',
  'restart.unit': 'Restarting the unit…',
  'done.xteink': '{device} updated. It restarts into the new firmware; your books and saves are untouched.',
  'done.full': 'Installed from scratch. The Plus restarts into the new firmware; set up Wi-Fi again in Settings. If the screen has not changed after half a minute, unplug the cable, hold Power for 10 seconds, then press it once.',
  'done.update': 'Updated. The Plus restarts into the new firmware with its settings kept. If the screen has not changed after half a minute, unplug the cable, hold Power for 10 seconds, then press it once.',
  'done.progress': 'Done',
  // flasher: restore
  'restore.size': 'The backup is {size}, not 16 MB.',
  'restore.otherUnit': "This backup is from another unit ({fileMac}); the unit on the cable is {mac}. Restoring it would give this unit another unit's data.",
  'restore.noMac': 'The file name carries no MAC address, so the page cannot check it belongs to this unit. Tick the box to restore anyway.',
  'restore.done': 'Backup restored. The unit restarts into whatever it ran when the backup was made. If the screen has not changed after half a minute, unplug the cable, hold Power for 10 seconds, then press it once.',
  'restore.sizeXteink': 'The backup is {size}; this reader has {flash} of flash.',
  'restore.doneXteink': 'Backup restored. The reader restarts into whatever it ran when the backup was made.',
  'update.needsFull': "This unit is not on this firmware's partition table yet, so Update cannot be used. Choose Full install.",
  // flasher: connection problems
  'port.none': 'No reader was chosen. If your reader is not in the list, see "The reader does not show up" below.',
  'hint.locked': ' This reader is USB-locked: follow the guide for locked readers.',
  'hint.timeout': ' Wake the reader, try another USB cable or port, and close any other program using the port.',
  // fonts page
  'fonts.download': 'Download ZIP',
  'fonts.singleSizes': 'Single sizes',
  'fonts.unpublished': 'The font catalog is not published yet. Use the release page below, or convert a font yourself.',
  'fonts.status': '{device}: {shown} of {total} families, release {tag}.',
};

const VI = {
  'action.install.title': 'Cài mới hoặc cập nhật',
  'action.install.text': 'Ghi firmware vào khe ứng dụng đầu tiên. Sách, cài đặt và save trên thẻ SD vẫn giữ nguyên.',
  'action.backup.title': 'Chỉ sao lưu',
  'action.backup.text': 'Đọc toàn bộ bộ nhớ flash ra một tệp trên máy tính này, không thay đổi gì trên máy đọc.',
  'action.update.title': 'Cập nhật',
  'action.update.text': 'Cho máy Plus đang chạy firmware này. Chỉ ghi phần ứng dụng; Wi-Fi và cài đặt được giữ lại.',
  'action.full.title': 'Cài từ đầu',
  'action.full.text': 'Từ firmware gốc hoặc bất kỳ firmware nào khác. Ghi lại bootloader, bảng phân vùng và ứng dụng từ đầu.',
  'action.restore.title': 'Khôi phục bản sao lưu',
  'action.restore.text': 'Ghi bản sao lưu 16 MB do trang này (hoặc flash_plus.py) tạo ra trở lại đúng máy đó.',
  'action.plusBackup.text': 'Đọc toàn bộ 16 MB flash ra một tệp trên máy tính này, không thay đổi gì trên máy.',
  'action.xteinkRestore.text': 'Ghi bản sao lưu do trang này tạo ra trở lại đúng máy đọc đó.',
  'pickReaderFirst': 'Hãy chọn máy đọc của bạn trước.',
  'release.note': 'Bản phát hành v{version}{date}.',
  'release.missingForDevice': 'Bản phát hành mới nhất chưa có tệp cho {device}. Hãy dùng tệp của bạn.',
  'release.thisReader': 'máy đọc này',
  'release.unavailable': 'Bản sao này của trang không kèm tệp phát hành. Hãy dùng tệp của bạn.',
  'go.install': 'Kết nối và cài',
  'go.update': 'Kết nối và cập nhật',
  'go.full': 'Kết nối và cài từ đầu',
  'go.restore': 'Kết nối và khôi phục',
  'go.backup': 'Kết nối và sao lưu',
  'go.default': 'Kết nối',
  'choose.firmware': 'Hãy chọn tệp firmware.',
  'choose.bootloader': 'Hãy chọn tệp bootloader.bin.',
  'choose.table': 'Hãy chọn tệp partitions.bin.',
  'choose.backup': 'Hãy chọn tệp sao lưu.',
  'download.release': 'Đang tải bản phát hành v{version}…',
  'download.ok': '  {path}: {size}, mã kiểm tra khớp',
  'download.noBoot': 'Bản phát hành này không có bootloader hoặc bảng phân vùng để cài từ đầu.',
  'download.bootOk': '  bootloader và bảng phân vùng: mã kiểm tra khớp',
  'notImage': 'Tệp đã chọn không phải firmware ESP32.',
  'verify.failed': 'Kiểm tra thất bại ở {address} ({label}).',
  'verify.ok': '  đã kiểm tra {address} {label}',
  'write.file': 'Đang ghi {label} tại {address} ({size})…',
  'write.progress': 'Đang ghi {n}/{count}',
  'write.checking': 'Đang kiểm tra dữ liệu vừa ghi',
  'backup.start': 'Đang sao lưu {size}. Giữ nguyên cáp và đừng đóng trang; việc này mất khá lâu.',
  'backup.progress': 'Đang sao lưu, còn khoảng {minutes} phút',
  'backup.saved': 'Đã lưu bản sao lưu thành {name} (SHA-256 {sha}…). Hãy cất nó ở nơi an toàn.',
  'backup.done': 'Sao lưu xong. Không có gì được ghi vào máy đọc. Nếu máy không tự khởi động, rút cáp, giữ nút nguồn 10 giây rồi bấm nguồn một lần.',
  'chip.wrong': 'Máy đọc đang cắm dùng chip {found}, nhưng {device} dùng chip {chip}. Hãy kiểm tra lại dòng máy đã chọn.',
  'chip.unknown': 'không rõ',
  'security.unreported': '(Chip không báo cờ bảo mật của nó.)',
  'security.refused': '{problems} Trang này không thể ghi vào máy đọc này.',
  'connected': 'Đã kết nối: {chip}, MAC {mac}.',
  'table.rows': 'Bảng phân vùng: {rows}',
  'table.none': 'không tìm thấy',
  'table.ours': 'Bảng phân vùng: bảng hai khe của firmware này.',
  'table.other': 'Bảng phân vùng: của firmware khác (firmware gốc hoặc một firmware khác).',
  'warning': 'Lưu ý: {text}',
  'restart.reader': 'Đang khởi động lại máy đọc…',
  'restart.unit': 'Đang khởi động lại máy…',
  'done.xteink': 'Đã cập nhật {device}. Máy khởi động lại vào firmware mới; sách và save của bạn vẫn nguyên vẹn.',
  'done.full': 'Đã cài từ đầu. Máy Plus khởi động lại vào firmware mới; hãy thiết lập lại Wi-Fi trong Cài đặt. Nếu sau nửa phút màn hình chưa đổi, rút cáp, giữ nút nguồn 10 giây rồi bấm nguồn một lần.',
  'done.update': 'Đã cập nhật. Máy Plus khởi động lại vào firmware mới, cài đặt vẫn được giữ. Nếu sau nửa phút màn hình chưa đổi, rút cáp, giữ nút nguồn 10 giây rồi bấm nguồn một lần.',
  'done.progress': 'Xong',
  'restore.size': 'Bản sao lưu có dung lượng {size}, không phải 16 MB.',
  'restore.otherUnit': 'Bản sao lưu này là của một máy khác ({fileMac}); máy đang cắm là {mac}. Khôi phục sẽ chép dữ liệu của máy kia sang máy này.',
  'restore.noMac': 'Tên tệp không có địa chỉ MAC nên trang không kiểm tra được tệp có thuộc máy này không. Đánh dấu ô xác nhận nếu vẫn muốn khôi phục.',
  'restore.done': 'Đã khôi phục bản sao lưu. Máy khởi động lại vào đúng firmware nó chạy lúc sao lưu. Nếu sau nửa phút màn hình chưa đổi, rút cáp, giữ nút nguồn 10 giây rồi bấm nguồn một lần.',
  'restore.sizeXteink': 'Bản sao lưu có dung lượng {size}; máy đọc này có {flash} flash.',
  'restore.doneXteink': 'Đã khôi phục bản sao lưu. Máy đọc khởi động lại vào đúng firmware nó chạy lúc sao lưu.',
  'update.needsFull': 'Máy này chưa dùng bảng phân vùng của firmware này nên không thể chọn Cập nhật. Hãy chọn Cài từ đầu.',
  'port.none': 'Bạn chưa chọn máy đọc nào. Nếu máy không có trong danh sách, xem mục "Máy đọc không hiện ra" bên dưới.',
  'hint.locked': ' Máy đọc này bị khoá USB: hãy làm theo hướng dẫn cho máy bị khoá.',
  'hint.timeout': ' Hãy đánh thức máy đọc, thử cáp hoặc cổng USB khác, và đóng các chương trình khác đang dùng cổng.',
  'fonts.download': 'Tải ZIP',
  'fonts.singleSizes': 'Từng cỡ chữ',
  'fonts.unpublished': 'Danh mục phông chữ chưa được đăng. Hãy dùng trang phát hành bên dưới, hoặc tự chuyển đổi phông.',
  'fonts.status': '{device}: {shown}/{total} bộ phông, bản phát hành {tag}.',
};

export const STRINGS = { en: EN, vi: VI };

/** 'vi' for any Vietnamese language tag, else 'en'. */
export function pickLang(tag) {
  return String(tag ?? '').toLowerCase().startsWith('vi') ? 'vi' : 'en';
}

function fill(text, vars) {
  return text.replace(/\{(\w+)\}/g, (all, name) => (name in vars ? String(vars[name]) : all));
}

export function translator(lang) {
  const table = STRINGS[lang] ?? EN;
  return (key, vars = {}) => fill(table[key] ?? EN[key] ?? key, vars);
}

// Messages flash-core.js and releases.js produce in English, with their Vietnamese wording.
const VI_MESSAGES = [
  [/^This file is not an ESP32 firmware image\.$/, () => 'Tệp này không phải firmware ESP32.'],
  [/^This firmware is built for (.+), but (.+) uses (.+)\.$/, (m) => `Firmware này dành cho chip ${m[1]}, nhưng ${m[2]} dùng chip ${m[3]}.`],
  [/^The firmware \((\d+) bytes\) does not fit the app slot \((\d+) bytes\)\.$/, (m) => `Firmware (${m[1]} byte) không vừa khe ứng dụng (${m[2]} byte).`],
  [/^The firmware carries (\d+) board tags \((.*)\); refusing it\.$/, (m) => `Firmware mang ${m[1]} thẻ dòng máy (${m[2]}); trang từ chối ghi.`],
  [/^The firmware is made for board "(.*)", not (.+) \("(.*)"\)\.$/, (m) => `Firmware này làm cho bo mạch "${m[1]}", không phải ${m[2]} ("${m[3]}").`],
  [/^The firmware has no Metalio Plus board tag\.$/, () => 'Firmware không có thẻ dòng máy Metalio Plus.'],
  [/^The firmware has no board tag, so it cannot be checked against your model\. Make sure you picked the right file\.$/, () => 'Firmware không có thẻ dòng máy nên không đối chiếu được với máy của bạn. Hãy chắc rằng bạn đã chọn đúng tệp.'],
  [/^The firmware lacks the "(.*)" stamp this flasher requires\.$/, (m) => `Firmware thiếu dấu "${m[1]}" mà trang nạp này yêu cầu.`],
  [/^The firmware lacks the "(.*)" \(or (.*)\) stamp this flasher requires\.$/, (m) => `Firmware thiếu dấu "${m[1]}" (hoặc ${m[2]}) mà trang nạp này yêu cầu.`],
  [/^bootloader\.bin is not an ESP32-S31 bootloader\.$/, () => 'bootloader.bin không phải bootloader cho ESP32-S31.'],
  [/^bootloader\.bin does not say 16 MB of flash\.$/, () => 'bootloader.bin không ghi kích thước flash 16 MB.'],
  [/^bootloader\.bin is too big: it would overrun the partition table\.$/, () => 'bootloader.bin quá lớn: nó sẽ đè lên bảng phân vùng.'],
  [/^partitions\.bin is not the Metalio Plus two-slot table\.$/, () => 'partitions.bin không phải bảng hai khe của Metalio Plus.'],
  [/^partitions\.bin has no nvs at 0x9000\.$/, () => 'partitions.bin không có nvs ở 0x9000.'],
  [/^partitions\.bin has no otadata at 0xd000\.$/, () => 'partitions.bin không có otadata ở 0xd000.'],
  [/^partitions\.bin is larger than the table area\.$/, () => 'partitions.bin lớn hơn vùng dành cho bảng phân vùng.'],
  [/^The partition table on the reader has no app0 slot\.$/, () => 'Bảng phân vùng trên máy đọc không có khe app0.'],
  [/^The firmware \((\d+) bytes\) does not fit app0 \((\d+) bytes\)\.$/, (m) => `Firmware (${m[1]} byte) không vừa khe app0 (${m[2]} byte).`],
  [/^Secure Boot is on\.$/, () => 'Secure Boot đang bật.'],
  [/^Flash encryption is on\.$/, () => 'Mã hoá flash đang bật.'],
  [/^The chip is in Secure Download Mode \(USB flashing is locked\)\.$/, () => 'Chip đang ở Secure Download Mode (nạp qua USB bị khoá).'],
  [/^USB is disabled in eFuse\.$/, () => 'USB bị tắt trong eFuse.'],
  [/^Download of (.+) failed \((\d+)\)\.$/, (m) => `Tải ${m[1]} thất bại (${m[2]}).`],
  [/^(.+): got (\d+) bytes, expected (\d+)\.$/, (m) => `${m[1]}: nhận ${m[2]} byte, cần ${m[3]} byte.`],
  [/^(.+): the checksum does not match the release\.$/, (m) => `${m[1]}: mã kiểm tra không khớp với bản phát hành.`],
  // write-plan labels
  [/^bootloader, partition table, otadata \(nvs blanked\)$/, () => 'bootloader, bảng phân vùng, otadata (xoá trắng nvs)'],
  [/^firmware \((ota_0|app0)\)$/, (m) => `firmware (khe ${m[1]})`],
  [/^otadata \(boot (ota_0|app0)\)$/, (m) => `otadata (khởi động ${m[1]})`],
  [/^whole flash \(backup\)$/, () => 'toàn bộ flash (bản sao lưu)'],
];

/** One English message from flash-core.js / releases.js in the given language (unknown ones stay as they are). */
export function localizeMessage(text, lang) {
  if (lang !== 'vi') return text;
  for (const [pattern, render] of VI_MESSAGES) {
    const m = pattern.exec(text);
    if (m) return render(m);
  }
  return text;
}

export const LANG = pickLang(globalThis.document?.documentElement?.lang);
export const t = translator(LANG);
export const localize = (text) => localizeMessage(text, LANG);

/** The site's root URL, from this script's own place (js/ sits at the root), so pages under en/ fetch the same files. */
export const SITE_ROOT = new URL('../', import.meta.url).href;
