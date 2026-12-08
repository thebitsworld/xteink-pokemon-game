// Pure helpers for the web flasher: device table, image and partition-table checks, and the
// write plans. No browser or serial code here, so node --test can run all of it.

export const SECTOR = 0x1000;

// esp_image_header_t chip_id values.
export const CHIP_IDS = { 'ESP32-C3': 5, 'ESP32-S3': 9, 'ESP32-S31': 32 };

export const DEVICES = {
  'x3-x4': {
    id: 'x3-x4',
    name: 'Xteink X3 / X4',
    chip: 'ESP32-C3',
    boardTag: 'x4',
    assetStem: 'xteink-pokemon-x3-x4-firmware',
    otaName: 'firmware-x3-x4.bin',
    family: 'xteink',
  },
  'x4-pro': {
    id: 'x4-pro',
    name: 'Xteink X4 Pro',
    chip: 'ESP32-S3',
    boardTag: 'x4pro',
    assetStem: 'xteink-pokemon-x4-pro-firmware',
    otaName: 'firmware-x4-pro.bin',
    family: 'xteink',
  },
  'x4-classic': {
    id: 'x4-classic',
    name: 'Xteink X4 Classic',
    chip: 'ESP32-S3',
    boardTag: 'x4c',
    assetStem: 'xteink-pokemon-x4-classic-firmware',
    otaName: 'firmware-x4-classic.bin',
    family: 'xteink',
  },
  'metalio-plus': {
    id: 'metalio-plus',
    name: 'Metalio E-Ink4 Plus',
    chip: 'ESP32-S31',
    boardTag: 'metalio_plus',
    assetStem: 'xteink-pokemon-metalio-plus-firmware',
    otaName: 'firmware-metalio-plus.bin',
    family: 'metalio',
  },
};

// Metalio Plus layout (partitions_metalio_plus.csv). The S31 ROM loads the bootloader from 0x2000.
export const PLUS = {
  flashBytes: 16 * 1024 * 1024,
  bootloader: 0x2000,
  table: 0x8000,
  tableBytes: 0xc00,
  nvs: 0x9000,
  otadata: 0xd000,
  app: 0x10000,
  slotBytes: 0x7e0000,
  // Charger read-only, or (USB-C audio builds) only its OTG boost switched on and off: the owner's one exception.
  writesStamps: ['PLUS-WRITES:gauge=0;charger=0;', 'PLUS-WRITES:gauge=0;charger=otg;'],
  // RTC watchdog: a firmware that armed it keeps it running in ROM download mode, where it resets the chip
  // halfway through a long write (scripts/metalio_plus/flash_plus.py). Cleared before every write.
  rtcWdt: { config0: 0x20801000, wprotect: 0x20801018, wkey: 0x50d83aa1 },
};

const BOARD_PREFIX = 'CROSSPOINT-BOARD-V1:';

function countBytes(haystack, needle) {
  const n = new TextEncoder().encode(needle);
  let count = 0;
  outer: for (let i = 0; i + n.length <= haystack.length; i++) {
    for (let j = 0; j < n.length; j++) {
      if (haystack[i + j] !== n[j]) continue outer;
    }
    count++;
    i += n.length - 1;
  }
  return count;
}

/** The "<board>" names of every CROSSPOINT-BOARD-V1:<board>; tag in an image. */
export function boardTags(image) {
  const prefix = new TextEncoder().encode(BOARD_PREFIX);
  const tags = [];
  outer: for (let i = 0; i + prefix.length < image.length; i++) {
    for (let j = 0; j < prefix.length; j++) {
      if (image[i + j] !== prefix[j]) continue outer;
    }
    let end = i + prefix.length;
    let name = '';
    while (end < image.length && end - i < 64 && image[end] !== 0x3b) {
      const c = image[end];
      if (c < 0x20 || c > 0x7e) break;
      name += String.fromCharCode(c);
      end++;
    }
    if (image[end] === 0x3b) tags.push(name);
    i = end;
  }
  return tags;
}

/** Image header facts: [ok, chipId, flashSizeCode]. */
export function imageHeader(image) {
  if (!(image instanceof Uint8Array) || image.length < 24 || image[0] !== 0xe9) {
    return { ok: false };
  }
  return { ok: true, chipId: image[12] | (image[13] << 8), flashSizeCode: image[3] >> 4 };
}

export function chipNameForId(chipId) {
  return Object.keys(CHIP_IDS).find((name) => CHIP_IDS[name] === chipId) ?? `chip id ${chipId}`;
}

/**
 * Checks an application image against a device. Returns { errors, warnings }.
 * A missing board tag is only a warning on Xteink devices (older builds had none);
 * on the Plus the tag and the PLUS-WRITES stamp are required, as flash_plus.py does.
 */
export function checkAppImage(image, device, slotBytes = null) {
  const errors = [];
  const warnings = [];
  const header = imageHeader(image);
  if (!header.ok) {
    errors.push('This file is not an ESP32 firmware image.');
    return { errors, warnings };
  }
  const wantChip = CHIP_IDS[device.chip];
  if (header.chipId !== wantChip) {
    errors.push(`This firmware is built for ${chipNameForId(header.chipId)}, but ${device.name} uses ${device.chip}.`);
  }
  if (slotBytes && image.length > slotBytes) {
    errors.push(`The firmware (${image.length} bytes) does not fit the app slot (${slotBytes} bytes).`);
  }
  const tags = boardTags(image);
  if (tags.length > 1) {
    errors.push(`The firmware carries ${tags.length} board tags (${tags.join(', ')}); refusing it.`);
  } else if (tags.length === 1 && tags[0] !== device.boardTag) {
    errors.push(`The firmware is made for board "${tags[0]}", not ${device.name} ("${device.boardTag}").`);
  } else if (tags.length === 0) {
    if (device.family === 'metalio') {
      errors.push('The firmware has no Metalio Plus board tag.');
    } else {
      warnings.push('The firmware has no board tag, so it cannot be checked against your model. Make sure you picked the right file.');
    }
  }
  if (device.family === 'metalio' &&
      (countBytes(image, 'PLUS-WRITES:') !== 1 || !PLUS.writesStamps.some((s) => countBytes(image, s) === 1))) {
    errors.push('The firmware lacks the "PLUS-WRITES:gauge=0;charger=0" (or charger=otg) stamp this flasher requires.');
  }
  return { errors, warnings };
}

/** Parses a binary partition table into [{type, subtype, offset, size, label}]. */
export function parsePartitionTable(bytes) {
  const rows = [];
  for (let i = 0; i + 32 <= bytes.length; i += 32) {
    if (bytes[i] !== 0xaa || bytes[i + 1] !== 0x50) break;
    const view = new DataView(bytes.buffer, bytes.byteOffset + i, 32);
    let label = '';
    for (let j = 12; j < 28 && bytes[i + j] !== 0; j++) label += String.fromCharCode(bytes[i + j]);
    rows.push({
      type: bytes[i + 2],
      subtype: bytes[i + 3],
      offset: view.getUint32(4, true),
      size: view.getUint32(8, true),
      label,
    });
  }
  return rows;
}

export function findPartition(rows, type, subtype) {
  return rows.find((row) => row.type === type && row.subtype === subtype) ?? null;
}

/** True when the Plus table read from the chip is byte for byte ours (padded with 0xFF). */
export function sameTable(onChip, ours, length = PLUS.tableBytes) {
  for (let i = 0; i < length; i++) {
    const a = onChip[i] ?? 0xff;
    const b = i < ours.length ? ours[i] : 0xff;
    if (a !== b) return false;
  }
  return true;
}

export function isPlusTwoSlotTable(rows) {
  const apps = rows.filter((row) => row.type === 0).map((row) => [row.subtype, row.offset, row.size]);
  apps.sort((a, b) => a[0] - b[0]);
  return (
    apps.length === 2 &&
    apps[0][0] === 0x10 && apps[0][1] === PLUS.app && apps[0][2] === PLUS.slotBytes &&
    apps[1][0] === 0x11 && apps[1][1] === PLUS.app + PLUS.slotBytes && apps[1][2] === PLUS.slotBytes
  );
}

// zlib-style CRC-32 (the one esp_ota uses, seeded 0xFFFFFFFF, no final xor).
let crcTable = null;
function crc32Raw(bytes, seed) {
  if (!crcTable) {
    crcTable = new Uint32Array(256);
    for (let n = 0; n < 256; n++) {
      let c = n;
      for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1;
      crcTable[n] = c >>> 0;
    }
  }
  let crc = seed >>> 0;
  for (const b of bytes) crc = crcTable[(crc ^ b) & 0xff] ^ (crc >>> 8);
  return crc >>> 0;
}

/** zlib.crc32(data, value) in Python terms. */
export function zlibCrc32(bytes, value = 0) {
  return (crc32Raw(bytes, (value ^ 0xffffffff) >>> 0) ^ 0xffffffff) >>> 0;
}

/** Two otadata sectors selecting ota_0 (seq 1, ESP_OTA_IMG_VALID), as flash_plus.py writes them. */
export function otadataSelectingOta0() {
  const out = new Uint8Array(2 * SECTOR).fill(0xff);
  const view = new DataView(out.buffer);
  view.setUint32(0, 1, true);
  view.setUint32(24, 2, true); // ESP_OTA_IMG_VALID
  const seq = new Uint8Array([1, 0, 0, 0]);
  view.setUint32(28, zlibCrc32(seq, 0xffffffff), true);
  return out;
}

/**
 * Full install on the Plus: one image from 0x2000 to 0x10000 (bootloader, nvs blank, partition table,
 * otadata selecting ota_0, phy_init blank), then the app at 0x10000. 0x0-0x2000 is never touched.
 * The panel's VCOM lives in the Bluetooth/audio chip, not in this flash, so blanking nvs loses only
 * Wi-Fi passwords and settings, which the firmware recreates.
 */
export function plusFullInstallPlan({ bootloader, table, app }) {
  const errors = [];
  const boot = imageHeader(bootloader);
  if (!boot.ok || boot.chipId !== CHIP_IDS['ESP32-S31']) errors.push('bootloader.bin is not an ESP32-S31 bootloader.');
  else if (boot.flashSizeCode !== 4) errors.push('bootloader.bin does not say 16 MB of flash.');
  if (bootloader.length > PLUS.table - PLUS.bootloader) errors.push('bootloader.bin is too big: it would overrun the partition table.');
  const rows = parsePartitionTable(table);
  if (!isPlusTwoSlotTable(rows)) errors.push('partitions.bin is not the Metalio Plus two-slot table.');
  const nvs = findPartition(rows, 1, 0x02);
  const ota = findPartition(rows, 1, 0x00);
  if (!nvs || nvs.offset !== PLUS.nvs) errors.push('partitions.bin has no nvs at 0x9000.');
  if (!ota || ota.offset !== PLUS.otadata) errors.push('partitions.bin has no otadata at 0xd000.');
  if (table.length > PLUS.tableBytes) errors.push('partitions.bin is larger than the table area.');
  if (errors.length) return { errors, files: [] };

  const head = new Uint8Array(PLUS.app - PLUS.bootloader).fill(0xff);
  head.set(bootloader, 0);
  head.set(table, PLUS.table - PLUS.bootloader);
  head.set(otadataSelectingOta0(), PLUS.otadata - PLUS.bootloader);
  return {
    errors,
    files: [
      { address: PLUS.bootloader, data: head, label: 'bootloader, partition table, otadata (nvs blanked)' },
      { address: PLUS.app, data: app, label: 'firmware (ota_0)' },
    ],
  };
}

/** Update on the Plus: otadata selecting ota_0, then the app. Bootloader, table and nvs untouched. */
export function plusUpdatePlan({ app }) {
  return {
    errors: [],
    files: [
      { address: PLUS.otadata, data: otadataSelectingOta0(), label: 'otadata (boot ota_0)' },
      { address: PLUS.app, data: app, label: 'firmware (ota_0)' },
    ],
  };
}

/**
 * Xteink over USB: the app goes into the table's ota_0 (app0) and otadata is blanked, so the
 * bootloader starts app0. Nothing else is written: books, settings and saves stay on the SD card.
 */
export function xteinkPlan({ tableRows, app }) {
  const errors = [];
  const app0 = findPartition(tableRows, 0, 0x10) ?? findPartition(tableRows, 0, 0x00);
  const otadata = findPartition(tableRows, 1, 0x00);
  if (!app0) errors.push('The partition table on the reader has no app0 slot.');
  if (app0 && app.length > app0.size) errors.push(`The firmware (${app.length} bytes) does not fit app0 (${app0.size} bytes).`);
  if (errors.length) return { errors, files: [] };
  const files = [];
  if (otadata) {
    files.push({ address: otadata.offset, data: new Uint8Array(otadata.size).fill(0xff), label: 'otadata (boot app0)' });
  }
  files.push({ address: app0.offset, data: app, label: 'firmware (app0)' });
  return { errors, files };
}

/** Refusal reasons from GET_SECURITY_INFO (same checks as flash_plus.py). */
export function securityProblems(info) {
  if (!info) return [];
  const problems = [];
  const flags = info.flags >>> 0;
  if (flags & (1 << 0)) problems.push('Secure Boot is on.');
  let ones = 0;
  for (let c = info.flashCryptCnt >>> 0; c; c >>>= 1) ones += c & 1;
  if (ones % 2) problems.push('Flash encryption is on.');
  if (flags & (1 << 2)) problems.push('The chip is in Secure Download Mode (USB flashing is locked).');
  if (flags & (1 << 8)) problems.push('USB is disabled in eFuse.');
  return problems;
}

export function macForFile(mac) {
  return String(mac).toLowerCase().replace(/[^0-9a-f]/g, '');
}

/** Pulls a MAC (12 hex digits) out of a backup file name made by this site. */
export function macFromBackupName(name) {
  const m = String(name).toLowerCase().match(/backup-([0-9a-f]{12})/);
  return m ? m[1] : null;
}

export function formatBytes(n) {
  if (n >= 1024 * 1024) return `${(n / 1024 / 1024).toFixed(2)} MB`;
  if (n >= 1024) return `${(n / 1024).toFixed(1)} KB`;
  return `${n} B`;
}

export function hex(n) {
  return '0x' + n.toString(16);
}
