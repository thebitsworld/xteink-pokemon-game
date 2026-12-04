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
import { RELEASES_URL, fetchReleaseFile, loadManifest, releaseFilesFor, sha256Hex } from './releases.js';

// MD5 of the first 0x1000 bytes at 0x8000 on a unit already on partitions_metalio_plus.csv
// (docs/development/metalio-e-ink4-plus.md, "Web flasher (plan)").
const PLUS_TABLE_SECTOR_MD5 = '30646b3bfe9ff3c1a845b4c9f5e0bcbe';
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
    { id: 'install', title: 'Install or update', text: 'Writes the firmware into the first app slot. Books, settings and saves on the SD card stay as they are.' },
    { id: 'backup', title: 'Back up only', text: 'Reads the whole flash into a file on this computer and changes nothing.' },
  ],
  metalio: [
    { id: 'update', title: 'Update', text: 'For a Plus already running this firmware. Writes only the app; Wi-Fi and settings stay.' },
    { id: 'full', title: 'Full install', text: 'From the stock firmware or any other firmware. Rewrites the bootloader, partition table and app from scratch.' },
    { id: 'restore', title: 'Restore a backup', text: 'Writes a 16 MB backup made by this page (or flash_plus.py) back to the same unit.' },
    { id: 'backup', title: 'Back up only', text: 'Reads the whole 16 MB flash into a file on this computer and changes nothing.' },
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
    box.innerHTML = '<p class="muted">Pick your reader first.</p>';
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
    ? `Release v${state.manifest.version}${state.manifest.publishedAt ? `, ${state.manifest.publishedAt.slice(0, 10)}` : ''}.`
    : state.manifest
      ? `The latest release has no files for ${device?.name ?? 'this reader'} yet. Use your own files.`
      : 'Release files are not available on this copy of the site. Use your own files.';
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
  $('#go').textContent = {
    install: 'Connect and install',
    update: 'Connect and update',
    full: 'Connect and install from scratch',
    restore: 'Connect and restore',
    backup: 'Connect and back up',
  }[state.action] ?? 'Connect';
}

async function readFileInput(selector, what) {
  const file = $(selector).files?.[0];
  if (!file) throw new Error(`Choose ${what}.`);
  return { bytes: new Uint8Array(await file.arrayBuffer()), name: file.name };
}

/** The firmware files for this run: { app, bootloader?, table? } as Uint8Arrays. */
async function gatherFirmware() {
  const n = needs();
  const out = {};
  if (!n.app) return out;
  if (effectiveSource() === 'release') {
    const entry = releaseFilesFor(state.manifest, state.device);
    log(`Downloading release v${state.manifest.version}…`);
    out.app = await fetchReleaseFile(entry.app);
    log(`  ${entry.app.path}: ${formatBytes(out.app.length)}, checksum OK`);
    if (n.boot) {
      if (!entry.bootloader || !entry.partitions) throw new Error('This release has no bootloader or partition table for a full install.');
      out.bootloader = await fetchReleaseFile(entry.bootloader);
      out.table = await fetchReleaseFile(entry.partitions);
      log('  bootloader and partition table: checksum OK');
    }
  } else {
    out.app = (await readFileInput('#file-app', 'the firmware file')).bytes;
    if (n.boot) {
      out.bootloader = (await readFileInput('#file-boot', 'bootloader.bin')).bytes;
      out.table = (await readFileInput('#file-table', 'partitions.bin')).bytes;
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
    if (got !== want) throw new Error(`Verification failed at ${hex(file.address)} (${file.label}).`);
    log(`  verified ${hex(file.address)} ${file.label}`, 'ok');
  }
}

async function writeFiles(loader, files) {
  const total = files.reduce((sum, f) => sum + f.data.length, 0);
  let before = 0;
  for (const [index, file] of files.entries()) {
    log(`Writing ${file.label} at ${hex(file.address)} (${formatBytes(file.data.length)})…`);
    await loader.writeFlash({
      fileArray: [{ data: file.data, address: file.address }],
      flashMode: 'keep',
      flashFreq: 'keep',
      flashSize: 'keep',
      eraseAll: false,
      compress: true,
      reportProgress: (_i, written, size) => {
        progress(`Writing ${index + 1} of ${files.length}`, before + (written / size) * file.data.length, total);
      },
    });
    before += file.data.length;
  }
  progress('Checking what was written', 0, 0);
  await verifyWrites(loader, files);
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
  log(`Backing up ${formatBytes(size)}. Keep the cable in and the page open; this takes a while.`);
  const started = Date.now();
  const data = await loader.readFlash(0, size, (_packet, done, total) => {
    const elapsed = (Date.now() - started) / 1000;
    const rate = done / Math.max(elapsed, 0.1);
    const left = Math.round((total - done) / Math.max(rate, 1));
    progress(`Backing up, about ${Math.ceil(left / 60)} min left`, done, total);
  });
  const sha = await sha256Hex(data);
  const date = new Date().toISOString().slice(0, 10);
  const name = `${deviceId}-backup-${macForFile(mac)}-${date}.bin`;
  saveBlob(data, name);
  saveBlob(new TextEncoder().encode(`${sha}  ${name}\nmac ${mac}\nflash_bytes ${data.length}\n`), `${name}.sha256`);
  log(`Backup saved as ${name} (SHA-256 ${sha.slice(0, 16)}…). Keep it somewhere safe.`, 'ok');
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
    throw new Error(`The reader on the cable has an ${name ?? 'unknown chip'}, but ${device.name} uses an ${device.chip}. Check the model you picked.`);
  }
}

async function checkSecurity(loader) {
  let info = null;
  try {
    info = await loader.getSecurityInfo();
  } catch {
    log('(The chip did not report its security flags.)');
  }
  const problems = securityProblems(info);
  if (problems.length) {
    const err = new Error(`${problems.join(' ')} This page cannot write to this reader.`);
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
    log(`Connected: ${device.chip}, MAC ${mac}.`);

    if (state.action === 'backup') {
      await backupFlash(loader, mac, device.id);
      return 'Backup finished. Nothing was written to the reader.';
    }

    const tableRows = parsePartitionTable(await loader.readFlash(0x8000, 0xc00));
    log(`Partition table: ${tableRows.map((r) => `${r.label}@${hex(r.offset)}`).join(', ') || 'none found'}`);
    const plan = xteinkPlan({ tableRows, app: fw.app });
    const slot = tableRows.find((r) => r.type === 0)?.size;
    const check = checkAppImage(fw.app, device, slot);
    const errors = [...check.errors, ...plan.errors];
    if (errors.length) throw new Error(errors.join(' '));
    check.warnings.forEach((w) => log(`Warning: ${w}`, 'warn'));

    if ($('#do-backup').checked) await backupFlash(loader, mac, device.id);
    await writeFiles(loader, plan.files);
    log('Restarting the reader…');
    await loader.after('hard_reset');
    return `${device.name} updated. It restarts into the new firmware; your books and saves are untouched.`;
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
    log(`Connected: ESP32-S31, MAC ${mac}.`);
    await loader.flashSpiAttach(0);

    if (state.action === 'backup') {
      await loader.runStub();
      await backupFlash(loader, mac, device.id);
      return 'Backup finished. Nothing was written to the reader.';
    }

    if (state.action === 'restore') {
      const { bytes, name } = await readFileInput('#file-restore', 'the backup file');
      if (bytes.length !== PLUS.flashBytes) throw new Error(`The backup is ${formatBytes(bytes.length)}, not 16 MB.`);
      const fileMac = macFromBackupName(name);
      if (fileMac && fileMac !== macForFile(mac)) {
        throw new Error(`This backup is from another unit (${fileMac}); the unit on the cable is ${macForFile(mac)}. Restoring it would give this unit another unit's data.`);
      }
      if (!fileMac && !$('#restore-ack').checked) {
        throw new Error('The file name carries no MAC address, so the page cannot check it belongs to this unit. Tick the box to restore anyway.');
      }
      await quietRtcWatchdog(loader);
      await writeFiles(loader, [{ address: 0, data: bytes, label: 'whole flash (backup)' }]);
      await loader.after('hard_reset');
      return 'Backup restored. The unit restarts into whatever it ran when the backup was made.';
    }

    const tableMd5 = normaliseMd5(await loader.flashMd5sum(PLUS.table, 0x1000));
    const ours = fw.table ? md5Hex(padTable(fw.table)) : PLUS_TABLE_SECTOR_MD5;
    const onOurTable = tableMd5 === ours || tableMd5 === PLUS_TABLE_SECTOR_MD5;
    log(onOurTable ? 'Partition table: this firmware\'s two-slot table.' : 'Partition table: another firmware\'s (stock or a different one).');

    const check = checkAppImage(fw.app, device, PLUS.slotBytes);
    if (check.errors.length) throw new Error(check.errors.join(' '));
    check.warnings.forEach((w) => log(`Warning: ${w}`, 'warn'));

    let plan;
    if (state.action === 'update') {
      if (!onOurTable) {
        throw new Error('This unit is not on this firmware\'s partition table yet, so Update cannot be used. Choose Full install.');
      }
      plan = plusUpdatePlan({ app: fw.app });
    } else {
      plan = plusFullInstallPlan({ bootloader: fw.bootloader, table: fw.table, app: fw.app });
      if (plan.errors.length) throw new Error(plan.errors.join(' '));
    }

    if ($('#do-backup').checked) {
      await loader.runStub();
      await backupFlash(loader, mac, device.id);
    }
    await quietRtcWatchdog(loader);
    await writeFiles(loader, plan.files);
    log('Restarting the unit…');
    await loader.after('hard_reset');
    return state.action === 'full'
      ? 'Installed from scratch. The Plus restarts into the new firmware; set up Wi-Fi again in Settings.'
      : 'Updated. The Plus restarts into the new firmware with its settings kept.';
  } finally {
    await transport.disconnect().catch(() => {});
  }
}

function padTable(table) {
  const out = new Uint8Array(0x1000).fill(0xff);
  out.set(table.slice(0, 0x1000));
  return out;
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
    if (fw.app && !imageHeader(fw.app).ok) throw new Error('The firmware file is not an ESP32 firmware image.');
    const filters = $('#all-ports').checked ? [] : [{ usbVendorId: ESPRESSIF_VID }];
    let port;
    try {
      port = await navigator.serial.requestPort({ filters });
    } catch {
      throw Object.assign(new Error('No reader was chosen. If your reader is not in the list, see "The reader does not show up" below.'), { noPort: true });
    }
    const message = device.family === 'metalio' ? await runPlus(port, device, fw) : await runXteink(port, device, fw);
    progress('Done', 1, 1);
    setStatus(message, 'ok');
    log(message, 'ok');
  } catch (error) {
    console.error(error);
    let text = error?.message ?? String(error);
    if (error?.locked && device.family === 'xteink') {
      text += ' This reader is USB-locked: follow the guide for locked readers.';
    }
    if (/timed out|Failed to connect|No serial data|sync/i.test(text) && !error?.noPort) {
      text += ' Wake the reader, try another USB cable or port, and close any other program using the port.';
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
  state.manifest = await loadManifest();
  refresh();
}

init();
