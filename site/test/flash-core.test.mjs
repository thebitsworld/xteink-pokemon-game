import assert from 'node:assert/strict';
import test from 'node:test';
import {
  DEVICES,
  PLUS,
  boardTags,
  checkAppImage,
  isPlusTwoSlotTable,
  macFromBackupName,
  otadataSelectingOta0,
  parsePartitionTable,
  plusFullInstallPlan,
  plusUpdatePlan,
  sameTable,
  securityProblems,
  xteinkPlan,
  zlibCrc32,
} from '../js/flash-core.js';

const enc = (s) => new TextEncoder().encode(s);

function image(chipId, extra = '', size = 4096, flashSizeCode = 4) {
  const out = new Uint8Array(size);
  out[0] = 0xe9;
  out[3] = flashSizeCode << 4;
  out[12] = chipId & 0xff;
  out[13] = chipId >> 8;
  out.set(enc(extra), 100);
  return out;
}

function tableRow(type, subtype, offset, size, label) {
  const row = new Uint8Array(32);
  row[0] = 0xaa;
  row[1] = 0x50;
  row[2] = type;
  row[3] = subtype;
  const view = new DataView(row.buffer);
  view.setUint32(4, offset, true);
  view.setUint32(8, size, true);
  row.set(enc(label), 12);
  return row;
}

function table(rows) {
  const out = new Uint8Array(rows.length * 32 + 32).fill(0xff);
  rows.forEach((row, i) => out.set(row, i * 32));
  return out;
}

const plusTable = table([
  tableRow(1, 0x02, 0x9000, 0x4000, 'nvs'),
  tableRow(1, 0x00, 0xd000, 0x2000, 'otadata'),
  tableRow(1, 0x01, 0xf000, 0x1000, 'phy_init'),
  tableRow(0, 0x10, 0x10000, 0x7e0000, 'ota_0'),
  tableRow(0, 0x11, 0x7f0000, 0x7e0000, 'ota_1'),
  tableRow(1, 0x03, 0xff0000, 0x10000, 'coredump'),
]);

const plusApp = image(32, 'xxCROSSPOINT-BOARD-V1:metalio_plus;yy PLUS-WRITES:gauge=0;charger=0;ichg=0 zz');

test('crc matches python zlib.crc32', () => {
  assert.equal(zlibCrc32(enc('123456789')), 0xcbf43926);
  assert.equal(zlibCrc32(new Uint8Array([1, 0, 0, 0]), 0xffffffff), 0x4743989a);
});

test('otadata selects ota_0 like flash_plus.py', () => {
  const data = otadataSelectingOta0();
  assert.equal(data.length, 0x2000);
  const view = new DataView(data.buffer);
  assert.equal(view.getUint32(0, true), 1);
  assert.equal(view.getUint32(24, true), 2);
  assert.equal(view.getUint32(28, true), 0x4743989a);
  assert.ok(data.slice(32).every((b) => b === 0xff));
});

test('board tags are found', () => {
  assert.deepEqual(boardTags(enc('aaCROSSPOINT-BOARD-V1:x4pro;bb')), ['x4pro']);
  assert.deepEqual(boardTags(enc('nothing here')), []);
});

test('app image checks chip, tag and stamp', () => {
  assert.deepEqual(checkAppImage(plusApp, DEVICES['metalio-plus'], PLUS.slotBytes).errors, []);
  const s3 = image(9, 'CROSSPOINT-BOARD-V1:x4pro;');
  assert.deepEqual(checkAppImage(s3, DEVICES['x4-pro']).errors, []);
  assert.match(checkAppImage(s3, DEVICES['x4-classic']).errors.join(), /x4pro/);
  assert.match(checkAppImage(s3, DEVICES['x3-x4']).errors.join(), /ESP32-S3/);
  const untagged = image(5);
  const result = checkAppImage(untagged, DEVICES['x3-x4']);
  assert.deepEqual(result.errors, []);
  assert.equal(result.warnings.length, 1);
  assert.match(checkAppImage(image(32, 'CROSSPOINT-BOARD-V1:metalio_plus;'), DEVICES['metalio-plus']).errors.join(), /PLUS-WRITES/);
  assert.match(checkAppImage(enc('not an image at all, nope'), DEVICES['x4-pro']).errors.join(), /not an ESP32/);
  // USB-C audio builds switch only the charger's OTG boost: charger=otg is accepted, other values are not.
  const plusTag = 'CROSSPOINT-BOARD-V1:metalio_plus;';
  assert.deepEqual(checkAppImage(image(32, plusTag + ' PLUS-WRITES:gauge=0;charger=otg;ichg=0'), DEVICES['metalio-plus']).errors, []);
  assert.match(checkAppImage(image(32, plusTag + ' PLUS-WRITES:gauge=0;charger=1;ichg=0'), DEVICES['metalio-plus']).errors.join(), /PLUS-WRITES/);
  assert.match(checkAppImage(image(32, plusTag + ' PLUS-WRITES:gauge=1;charger=otg;ichg=0'), DEVICES['metalio-plus']).errors.join(), /PLUS-WRITES/);
  assert.match(checkAppImage(image(32, plusTag + ' PLUS-WRITES:gauge=0;charger=0; PLUS-WRITES:gauge=0;charger=0;'), DEVICES['metalio-plus']).errors.join(), /PLUS-WRITES/);
});

test('partition table parses and the Plus table is recognised', () => {
  const rows = parsePartitionTable(plusTable);
  assert.equal(rows.length, 6);
  assert.equal(rows[0].label, 'nvs');
  assert.ok(isPlusTwoSlotTable(rows));
  assert.ok(sameTable(plusTable.slice(0, 0xc00), plusTable));
  const other = plusTable.slice();
  other[40] ^= 1;
  assert.ok(!sameTable(other, plusTable));
});

test('Plus full install keeps 0x0-0x2000 and lays out one head image', () => {
  const bootloader = image(32, '', 0x5000);
  const plan = plusFullInstallPlan({ bootloader, table: plusTable, app: plusApp });
  assert.deepEqual(plan.errors, []);
  assert.equal(plan.files[0].address, 0x2000);
  assert.equal(plan.files[0].data.length, 0xe000);
  assert.equal(plan.files[0].data[0x8000 - 0x2000], 0xaa);
  assert.equal(plan.files[0].data[0x9000 - 0x2000], 0xff);
  assert.equal(new DataView(plan.files[0].data.buffer).getUint32(0xd000 - 0x2000, true), 1);
  assert.equal(plan.files[1].address, 0x10000);

  const wrongSize = plusFullInstallPlan({ bootloader: image(32, '', 0x5000, 3), table: plusTable, app: plusApp });
  assert.match(wrongSize.errors.join(), /16 MB/);
  const bigBoot = plusFullInstallPlan({ bootloader: image(32, '', 0x7000), table: plusTable, app: plusApp });
  assert.match(bigBoot.errors.join(), /overrun/);
});

test('Plus update writes otadata then the app', () => {
  const plan = plusUpdatePlan({ app: plusApp });
  assert.deepEqual(plan.files.map((f) => f.address), [0xd000, 0x10000]);
});

test('Xteink plan writes app0 and blanks otadata', () => {
  const rows = parsePartitionTable(table([
    tableRow(1, 0x02, 0x9000, 0x5000, 'nvs'),
    tableRow(1, 0x00, 0xe000, 0x2000, 'otadata'),
    tableRow(0, 0x10, 0x10000, 0x640000, 'app0'),
    tableRow(0, 0x11, 0x650000, 0x640000, 'app1'),
  ]));
  const plan = xteinkPlan({ tableRows: rows, app: image(5) });
  assert.deepEqual(plan.files.map((f) => f.address), [0xe000, 0x10000]);
  assert.ok(plan.files[0].data.every((b) => b === 0xff));
  assert.match(xteinkPlan({ tableRows: [], app: image(5) }).errors.join(), /app0/);
});

test('security flags refuse locked chips', () => {
  assert.deepEqual(securityProblems({ flags: 0, flashCryptCnt: 0 }), []);
  assert.equal(securityProblems({ flags: 1 << 2, flashCryptCnt: 0 }).length, 1);
  assert.equal(securityProblems({ flags: 1 << 8, flashCryptCnt: 1 }).length, 2);
});

test('backup names carry the MAC', () => {
  assert.equal(macFromBackupName('metalio-plus-backup-1c2904d53abe-2026-12-04.bin'), '1c2904d53abe');
  assert.equal(macFromBackupName('flash.bin'), null);
});
