import { ESPLoader, Transport } from '../vendor/esptool-js/esptool.js';
import {
  DEVICES,
  PLUS,
  checkAppImage,
  formatBytes,
  hex,
  imageHeader,
  macForFile,
  macFromBackupName,
  parsePartitionTable,
  plusFullInstallPlan,
  plusUpdatePlan,
  securityProblems,
  xteinkPlan,
} from './flash-core.js';
import { md5Hex } from './md5.js';
import {
  RELEASES_URL,
  fetchReleaseFile,
  loadManifest,
  parseNotes,
  releaseFileRows,
  releaseFilesFor,
  sha256Hex,
} from './releases.js';
import { SITE_ROOT, localize, t } from './i18n.js';

// The release files sit at the site's root, also when this page is opened from en/.
const FIRMWARE_BASE = new URL('firmware/', SITE_ROOT).href;

// MD5 of the partition table (its 0xc00 bytes at 0x8000) on a unit already on partitions_metalio_plus.csv
// (docs/development/metalio-e-ink4-plus.md, "Web flasher"). Only the table's own length is compared: the rest of the
// 0x8000 sector need not be blank (a unit on our table reported "other firmware" when the whole sector was hashed).
const PLUS_TABLE_BYTES = 0xc00;
const PLUS_TABLE_MD5 = 'd631bd00100de780783b64209c0900fe';
const ESPRESSIF_VID = 0x303a;

const $ = (sel) => document.querySelector(sel);
const $$ = (sel) => Array.from(document.querySelectorAll(sel));

const state = {
  device: null,
  action: null,
  source: null, // null until the user picks one: then the release when there is one, else own files
  manifest: null,
  busy: false,
};

const ACTIONS = {
  xteink: [
    { id: 'install', title: t('action.install.title'), text: t('action.install.text') },
    { id: 'backup', title: t('action.backup.title'), text: t('action.backup.text') },
    { id: 'restore', title: t('action.restore.title'), text: t('action.xteinkRestore.text') },
  ],
  metalio: [
    { id: 'update', title: t('action.update.title'), text: t('action.update.text') },
    { id: 'full', title: t('action.full.title'), text: t('action.full.text') },
    { id: 'restore', title: t('action.restore.title'), text: t('action.restore.text') },
    { id: 'backup', title: t('action.backup.title'), text: t('action.plusBackup.text') },
  ],
};

// ---------- log and progress ----------

const logEl = () => $('#log');
function log(line, kind = '') {
  const el = logEl();
  const row = document.createElement('div');
  if (kind) row.className = kind;
  row.textContent = line;
  el.append(row);
  el.scrollTop = el.scrollHeight;
}
const terminal = {
  clean() {},
  writeLine(data) {
    log(data);
  },
  write(data) {
    if (String(data).trim()) log(data);
  },
};

function progress(label, done, total) {
  $('#progress').hidden = false;
  $('#progress-label').textContent = label;
  const pct = total ? Math.min(100, Math.floor((done / total) * 100)) : 0;
  $('#progress-bar').style.width = `${pct}%`;
  $('#progress-pct').textContent = total ? `${pct}%` : '';
}

function setStatus(text, kind = 'info') {
  const el = $('#status');
  el.hidden = !text;
  el.className = `notice ${kind}`;
  el.textContent = text;
}

// ---------- form state ----------

function deviceFromQuery() {
  const id = new URLSearchParams(location.search).get('device');
  return DEVICES[id] ? id : null;
}

function renderActions() {
  const box = $('#actions');
  box.innerHTML = '';
  if (!state.device) {
    const note = document.createElement('p');
    note.className = 'muted';
    note.textContent = t('pickReaderFirst');
    box.append(note);
    return;
  }
  const list = ACTIONS[DEVICES[state.device].family];
  if (!list.some((a) => a.id === state.action)) state.action = list[0].id;
  for (const action of list) {
    const label = document.createElement('label');
    label.className = 'choice';
    label.innerHTML = `<input type="radio" name="action" value="${action.id}"><span><strong></strong><small></small></span>`;
    label.querySelector('input').checked = action.id === state.action;
    label.querySelector('strong').textContent = action.title;
    label.querySelector('small').textContent = action.text;
    label.querySelector('input').addEventListener('change', () => {
      state.action = action.id;
      refresh();
    });
    box.append(label);
  }
}

function needs() {
  const family = state.device ? DEVICES[state.device].family : null;
  const a = state.action;
  return {
    app: (family === 'xteink' && a === 'install') || (family === 'metalio' && (a === 'update' || a === 'full')),
    boot: family === 'metalio' && a === 'full',
    restore: a === 'restore',
    backupOption: (family === 'xteink' && a === 'install') || (family === 'metalio' && (a === 'update' || a === 'full')),
  };
}

function effectiveSource() {
  const release = releaseFilesFor(state.manifest, state.device);
  if (state.source === 'files' || !release) return 'files';
  return 'release';
}

function refresh() {
  $$('input[name=device]').forEach((input) => {
    input.checked = input.value === state.device;
  });
  renderActions();
  const n = needs();
  const device = state.device ? DEVICES[state.device] : null;
  const release = releaseFilesFor(state.manifest, state.device);

  $('#firmware-step').hidden = !(n.app || n.restore);
  $('#source-choice').hidden = !n.app;
  $('#restore-input').hidden = !n.restore;
  $('#source-release').disabled = !release;
  const source = effectiveSource();
  $('#source-release').checked = source === 'release';
  $('#source-files').checked = source === 'files';
  $('#release-note').textContent = release
    ? t('release.note', { version: state.manifest.version, date: state.manifest.publishedAt ? `, ${state.manifest.publishedAt.slice(0, 10)}` : '' })
    : state.manifest
      ? t('release.missingForDevice', { device: device?.name ?? t('release.thisReader') })
      : t('release.unavailable');
  $('#release-details').hidden = !(n.app && source === 'release');
  renderReleaseDetails();
  $('#own-files').hidden = !(n.app && source === 'files');
  $('#file-boot-row').hidden = !n.boot;
  $('#file-table-row').hidden = !n.boot;

  $('#backup-step').hidden = !n.backupOption;
  const isPlus = device?.family === 'metalio';
  $('#backup-plus-note').hidden = !isPlus;
  const backupOn = $('#do-backup').checked;
  // Skipping the backup needs an explicit acknowledgement on the Plus only: its stock firmware has no download.
  $('#no-backup-ack').hidden = !(isPlus && n.backupOption && !backupOn);
  $('#full-ack').hidden = !(isPlus && state.action === 'full');
  $('#plus-idle-note').hidden = !isPlus;

  const ready =
    state.device &&
    !state.busy &&
    'serial' in navigator &&
    (!isPlus || !n.backupOption || backupOn || $('#no-backup-ack input').checked) &&
    (!(isPlus && state.action === 'full') || $('#full-ack input').checked);
  $('#go').disabled = !ready;
  $('#go').textContent = t(['install', 'update', 'full', 'restore', 'backup'].includes(state.action) ? `go.${state.action}` : 'go.default');
}

// Notes and checksums both come from the manifest the flasher downloads by, so they always match the files.
function renderReleaseDetails() {
  const rows = releaseFileRows(state.manifest, state.device);
  const blocks = parseNotes(state.manifest?.notes);
  $('#release-notes').hidden = !blocks.length;
  $('#release-files').hidden = !rows.length;

  const notes = $('#release-notes-body');
  notes.innerHTML = '';
  let list = null;
  for (const block of blocks) {
    let el;
    if (block.type === 'item') {
      if (!list) {
        list = document.createElement('ul');
        notes.append(list);
      }
      el = document.createElement('li');
      list.append(el);
    } else {
      list = null;
      el = document.createElement(block.type === 'heading' ? 'h4' : 'p');
      notes.append(el);
    }
    for (const span of block.spans) {
      const part = document.createElement(span.bold ? 'b' : 'span');
      part.textContent = span.text;
      el.append(part);
    }
  }

  const files = $('#release-files-body');
  files.innerHTML = '';
  for (const row of rows) {
    const item = document.createElement('li');
    const name = document.createElement('b');
    name.textContent = row.path;
    const sum = document.createElement('code');
    sum.className = 'checksum';
    sum.textContent = row.sha256;
    item.append(name, ` · ${formatBytes(row.size)}`, document.createElement('br'), sum);
    files.append(item);
  }
}

async function readFileInput(selector, missingKey) {
  const file = $(selector).files?.[0];
  if (!file) throw new Error(t(missingKey));
  return { bytes: new Uint8Array(await file.arrayBuffer()), name: file.name };
}

/** The firmware files for this run: { app, bootloader?, table? } as Uint8Arrays. */
async function gatherFirmware() {
  const n = needs();
  const out = {};
  if (!n.app) return out;
  if (effectiveSource() === 'release') {
    const entry = releaseFilesFor(state.manifest, state.device);
    log(t('download.release', { version: state.manifest.version }));
    out.app = await fetchReleaseFile(entry.app, FIRMWARE_BASE);
    log(t('download.ok', { path: entry.app.path, size: formatBytes(out.app.length) }));
    if (n.boot) {
      if (!entry.bootloader || !entry.partitions) throw new Error(t('download.noBoot'));
      out.bootloader = await fetchReleaseFile(entry.bootloader, FIRMWARE_BASE);
      out.table = await fetchReleaseFile(entry.partitions, FIRMWARE_BASE);
      log(t('download.bootOk'));
    }
  } else {
    out.app = (await readFileInput('#file-app', 'choose.firmware')).bytes;
    if (n.boot) {
      out.bootloader = (await readFileInput('#file-boot', 'choose.bootloader')).bytes;
      out.table = (await readFileInput('#file-table', 'choose.table')).bytes;
    }
  }
  return out;
}

// ---------- serial session ----------

function normaliseMd5(value) {
  const s = String(value).toLowerCase();
  if (s.length === 64) {
    // The ROM answers with 32 ASCII hex characters, which esptool-js prints as hex again.
    let text = '';
    for (let i = 0; i < 64; i += 2) text += String.fromCharCode(parseInt(s.slice(i, i + 2), 16));
    if (/^[0-9a-f]{32}$/i.test(text)) return text.toLowerCase();
  }
  return s;
}

function padTo4(data) {
  if (data.length % 4 === 0) return data;
  const out = new Uint8Array(data.length + (4 - (data.length % 4))).fill(0xff);
  out.set(data);
  return out;
}

async function verifyWrites(loader, files) {
  for (const file of files) {
    const data = padTo4(file.data);
    const want = md5Hex(data);
    const got = normaliseMd5(await loader.flashMd5sum(file.address, data.length));
    if (got !== want) throw new Error(t('verify.failed', { address: hex(file.address), label: localize(file.label) }));
    log(t('verify.ok', { address: hex(file.address), label: localize(file.label) }), 'ok');
  }
}

// The ROM loader assumes a small flash until told its size (esptool's flash_set_parameters, SPI_SET_PARAMS 0x0b,
// sent before every write); esptool-js never sends it, so on the S31 the bootloader area (first 64 KB) wrote but
// FLASH_BEGIN for the app at 0x10000 (6.9 MB) failed with "status 1,6".
async function setRomFlashSize(loader, totalBytes) {
  const words = [0, totalBytes, 64 * 1024, 4 * 1024, 256, 0xffff]; // id, size, block, sector, page, status mask
  const data = new Uint8Array(words.length * 4);
  const view = new DataView(data.buffer);
  words.forEach((w, i) => view.setUint32(i * 4, w, true));
  await loader.checkCommand('set SPI params', 0x0b, data);
}

// esptool-js keeps the stub's 16 KB write blocks even when no stub runs; the ROM loader takes 1 KB blocks (esptool's
// ESPLoader.FLASH_WRITE_SIZE) and refuses bigger ones with "status 1,5" (invalid message), as the S31 did.
const ROM_FLASH_WRITE_SIZE = 0x400;

async function writeFiles(loader, files) {
  if (loader.IS_STUB !== true) loader.FLASH_WRITE_SIZE = ROM_FLASH_WRITE_SIZE;
  const total = files.reduce((sum, f) => sum + f.data.length, 0);
  let before = 0;
  for (const [index, file] of files.entries()) {
    log(t('write.file', { label: localize(file.label), address: hex(file.address), size: formatBytes(file.data.length) }));
    await loader.writeFlash({
      fileArray: [{ data: file.data, address: file.address }],
      flashMode: 'keep',
      flashFreq: 'keep',
      flashSize: 'keep',
      eraseAll: false,
      // Through the ROM, uncompressed: esptool-js adds the ROM's "encrypted" word to FLASH_DEFL_BEGIN only for
      // S2/S3/C3/C2, while FLASH_BEGIN carries it for every ROM (as esptool's flash_begin). After the stub ran (a
      // backup) writes compress.
      compress: loader.IS_STUB === true,
      reportProgress: (_i, written, size) => {
        progress(t('write.progress', { n: index + 1, count: files.length }), before + (written / size) * file.data.length, total);
      },
    });
    before += file.data.length;
  }
  progress(t('write.checking'), 0, 0);
  await verifyWrites(loader, files);
}

// Restart the Plus into the new firmware. Toggling RTS (esptool-js's hard_reset) left the unit in the ROM loader over
// USB-Serial/JTAG: the owner had to hold Power. esptool restarts the S31 with the RTC (LP) watchdog instead
// (ESP32C3ROM.watchdog_reset, reused for esp32s31): unlock, timeout 2000, enable with stage 0 = system reset and
// flash boot on, lock. The chip may reset before it answers the last write.
async function plusWatchdogReset(loader) {
  const { config0, wprotect, wkey } = PLUS.rtcWdt;
  try {
    await loader.writeReg(wprotect, wkey);
    await loader.writeReg(config0 + 4, 2000);
    await loader.writeReg(config0, ((1 << 31) | (5 << 28) | (1 << 8) | 2) >>> 0);
    await loader.writeReg(wprotect, 0);
  } catch (error) {
    console.debug('watchdog reset: no answer (the chip restarted)', error);
  }
  await new Promise((resolve) => setTimeout(resolve, 500));
}

async function quietRtcWatchdog(loader) {
  const { config0, wprotect, wkey } = PLUS.rtcWdt;
  await loader.writeReg(wprotect, wkey);
  await loader.writeReg(config0, 0);
  await loader.writeReg(wprotect, 0);
}

function saveBlob(bytes, name) {
  const url = URL.createObjectURL(new Blob([bytes], { type: 'application/octet-stream' }));
  const a = document.createElement('a');
  a.href = url;
  a.download = name;
  document.body.append(a);
  a.click();
  a.remove();
  setTimeout(() => URL.revokeObjectURL(url), 60_000);
}

async function backupFlash(loader, mac, deviceId) {
  const size = deviceId === 'metalio-plus' ? PLUS.flashBytes : await flashSize(loader);
  log(t('backup.start', { size: formatBytes(size) }));
  const started = Date.now();
  const data = await loader.readFlash(0, size, (_packet, done, total) => {
    const elapsed = (Date.now() - started) / 1000;
    const rate = done / Math.max(elapsed, 0.1);
    const left = Math.round((total - done) / Math.max(rate, 1));
    progress(t('backup.progress', { minutes: Math.ceil(left / 60) }), done, total);
  });
  const sha = await sha256Hex(data);
  const date = new Date().toISOString().slice(0, 10);
  const name = `${deviceId}-backup-${macForFile(mac)}-${date}.bin`;
  saveBlob(data, name);
  saveBlob(new TextEncoder().encode(`${sha}  ${name}\nmac ${mac}\nflash_bytes ${data.length}\n`), `${name}.sha256`);
  log(t('backup.saved', { name, sha: sha.slice(0, 16) }), 'ok');
  return data;
}

async function flashSize(loader) {
  const size = await loader.detectFlashSize();
  const bytes = loader.flashSizeBytes(size || '16MB');
  return bytes > 0 ? bytes : 16 * 1024 * 1024;
}

async function openLoader(port, { baudrate }) {
  const transport = new Transport(port, false);
  const loader = new ESPLoader({ transport, baudrate, romBaudrate: 115200, terminal, debugLogging: false });
  return { transport, loader };
}

function requireChip(loader, device) {
  const name = loader.chip?.CHIP_NAME;
  if (name !== device.chip) {
    throw new Error(t('chip.wrong', { found: name ?? t('chip.unknown'), device: device.name, chip: device.chip }));
  }
}

async function checkSecurity(loader) {
  let info = null;
  try {
    info = await loader.getSecurityInfo();
  } catch {
    log(t('security.unreported'));
  }
  const problems = securityProblems(info);
  if (problems.length) {
    const err = new Error(t('security.refused', { problems: problems.map(localize).join(' ') }));
    err.locked = true;
    throw err;
  }
}

async function runXteink(port, device, fw) {
  // 921600 gave write timeouts on an X4 Pro; 460800 works (USB-Serial/JTAG ignores it anyway).
  const { transport, loader } = await openLoader(port, { baudrate: 460800 });
  try {
    await loader.main('default_reset');
    requireChip(loader, device);
    await checkSecurity(loader);
    const mac = await loader.chip.readMac(loader);
    log(t('connected', { chip: device.chip, mac }));

    if (state.action === 'backup') {
      await backupFlash(loader, mac, device.id);
      return t('backup.done');
    }

    if (state.action === 'restore') {
      // A backup made by this page: the whole flash of this reader (PLAN 3), checked against its size and MAC.
      const { bytes, name } = await readFileInput('#file-restore', 'choose.backup');
      const size = await flashSize(loader);
      if (bytes.length !== size) {
        throw new Error(t('restore.sizeXteink', { size: formatBytes(bytes.length), flash: formatBytes(size) }));
      }
      const fileMac = macFromBackupName(name);
      if (fileMac && fileMac !== macForFile(mac)) {
        throw new Error(t('restore.otherUnit', { fileMac, mac: macForFile(mac) }));
      }
      if (!fileMac && !$('#restore-ack').checked) {
        throw new Error(t('restore.noMac'));
      }
      await writeFiles(loader, [{ address: 0, data: bytes, label: 'whole flash (backup)' }]);
      log(t('restart.reader'));
      await loader.after('hard_reset');
      return t('restore.doneXteink');
    }

    const tableRows = parsePartitionTable(await loader.readFlash(0x8000, 0xc00));
    log(t('table.rows', { rows: tableRows.map((r) => `${r.label}@${hex(r.offset)}`).join(', ') || t('table.none') }));
    const plan = xteinkPlan({ tableRows, app: fw.app });
    const slot = tableRows.find((r) => r.type === 0)?.size;
    const check = checkAppImage(fw.app, device, slot);
    const errors = [...check.errors, ...plan.errors];
    if (errors.length) throw new Error(errors.map(localize).join(' '));
    check.warnings.forEach((w) => log(t('warning', { text: localize(w) }), 'warn'));

    if ($('#do-backup').checked) await backupFlash(loader, mac, device.id);
    await writeFiles(loader, plan.files);
    log(t('restart.reader'));
    await loader.after('hard_reset');
    return t('done.xteink', { device: device.name });
  } finally {
    await transport.disconnect().catch(() => {});
  }
}

async function runPlus(port, device, fw) {
  const { transport, loader } = await openLoader(port, { baudrate: 460800 });
  try {
    // ROM download mode, no stub: writes go through the ROM as flash_plus.py does.
    await loader.detectChip('default_reset');
    requireChip(loader, device);
    await checkSecurity(loader);
    const mac = await loader.chip.readMac(loader);
    log(t('connected', { chip: 'ESP32-S31', mac }));
    await loader.flashSpiAttach(0);
    await setRomFlashSize(loader, PLUS.flashBytes);

    if (state.action === 'backup') {
      await loader.runStub();
      await backupFlash(loader, mac, device.id);
      log(t('restart.unit'));
      await plusWatchdogReset(loader); // the unit would otherwise wait in the ROM loader until Power is held
      return t('backup.done');
    }

    if (state.action === 'restore') {
      const { bytes, name } = await readFileInput('#file-restore', 'choose.backup');
      if (bytes.length !== PLUS.flashBytes) throw new Error(t('restore.size', { size: formatBytes(bytes.length) }));
      const fileMac = macFromBackupName(name);
      if (fileMac && fileMac !== macForFile(mac)) {
        throw new Error(t('restore.otherUnit', { fileMac, mac: macForFile(mac) }));
      }
      if (!fileMac && !$('#restore-ack').checked) {
        throw new Error(t('restore.noMac'));
      }
      await quietRtcWatchdog(loader);
      await writeFiles(loader, [{ address: 0, data: bytes, label: 'whole flash (backup)' }]);
      await plusWatchdogReset(loader);
      return t('restore.done');
    }

    const tableMd5 = normaliseMd5(await loader.flashMd5sum(PLUS.table, PLUS_TABLE_BYTES));
    const ours = fw.table ? md5Hex(fw.table.slice(0, PLUS_TABLE_BYTES)) : PLUS_TABLE_MD5;
    const onOurTable = tableMd5 === ours || tableMd5 === PLUS_TABLE_MD5;
    log(onOurTable ? t('table.ours') : t('table.other'));

    const check = checkAppImage(fw.app, device, PLUS.slotBytes);
    if (check.errors.length) throw new Error(check.errors.map(localize).join(' '));
    check.warnings.forEach((w) => log(t('warning', { text: localize(w) }), 'warn'));

    let plan;
    if (state.action === 'update') {
      if (!onOurTable) {
        throw new Error(t('update.needsFull'));
      }
      plan = plusUpdatePlan({ app: fw.app });
    } else {
      plan = plusFullInstallPlan({ bootloader: fw.bootloader, table: fw.table, app: fw.app });
      if (plan.errors.length) throw new Error(plan.errors.map(localize).join(' '));
    }

    if ($('#do-backup').checked) {
      await loader.runStub();
      // The stub starts from its own flash parameters: tell it the size again before it writes.
      await setRomFlashSize(loader, PLUS.flashBytes);
      await backupFlash(loader, mac, device.id);
    }
    await quietRtcWatchdog(loader);
    await writeFiles(loader, plan.files);
    log(t('restart.unit'));
    await plusWatchdogReset(loader);
    return state.action === 'full' ? t('done.full') : t('done.update');
  } finally {
    await transport.disconnect().catch(() => {});
  }
}

async function start() {
  const device = DEVICES[state.device];
  state.busy = true;
  refresh();
  logEl().innerHTML = '';
  setStatus('');
  $('#progress').hidden = true;
  try {
    const fw = await gatherFirmware();
    if (fw.app && !imageHeader(fw.app).ok) throw new Error(t('notImage'));
    const filters = $('#all-ports').checked ? [] : [{ usbVendorId: ESPRESSIF_VID }];
    let port;
    try {
      port = await navigator.serial.requestPort({ filters });
    } catch {
      throw Object.assign(new Error(t('port.none')), { noPort: true });
    }
    const message = device.family === 'metalio' ? await runPlus(port, device, fw) : await runXteink(port, device, fw);
    progress(t('done.progress'), 1, 1);
    setStatus(message, 'ok');
    log(message, 'ok');
  } catch (error) {
    console.error(error);
    const raw = error?.message ?? String(error);
    let text = localize(raw);
    if (error?.locked && device.family === 'xteink') {
      text += t('hint.locked');
    }
    if (/timed out|Failed to connect|No serial data|sync/i.test(raw) && !error?.noPort) {
      text += t('hint.timeout');
    }
    setStatus(text, 'error');
    log(text, 'err');
    if (error?.locked) $('#locked-hint').hidden = false;
  } finally {
    state.busy = false;
    refresh();
  }
}

// ---------- startup ----------

async function init() {
  if (!('serial' in navigator)) {
    $('#no-serial').hidden = false;
  }
  state.device = deviceFromQuery();
  $('#do-backup').checked = !state.device || DEVICES[state.device].family === 'metalio';
  $$('input[name=device]').forEach((input) =>
    input.addEventListener('change', () => {
      state.device = input.value;
      state.action = null;
      $('#do-backup').checked = DEVICES[state.device].family === 'metalio';
      history.replaceState(null, '', `?device=${state.device}`);
      refresh();
    }),
  );
  $$('input[name=source]').forEach((input) =>
    input.addEventListener('change', () => {
      state.source = input.value;
      refresh();
    }),
  );
  ['#do-backup', '#no-backup-ack input', '#full-ack input'].forEach((sel) => $(sel).addEventListener('change', refresh));
  $('#go').addEventListener('click', start);
  $('#releases-link').href = RELEASES_URL;
  refresh();
  state.manifest = await loadManifest(FIRMWARE_BASE);
  refresh();
}

init();
