import assert from 'node:assert/strict';
import { mkdtempSync, readFileSync, readdirSync, writeFileSync, existsSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import test from 'node:test';
import { buildManifest } from '../tools/build-manifest.mjs';
import { fetchReleaseFile, parseNotes, releaseFileRows, releaseFilesFor, sha256Hex } from '../js/releases.js';
import { DEVICES, checkAppImage, plusFullInstallPlan, plusUpdatePlan, securityProblems, xteinkPlan } from '../js/flash-core.js';
import { SITE_ROOT, STRINGS, localizeMessage, pickLang, translator } from '../js/i18n.js';

const siteDir = new URL('..', import.meta.url);
const PAGES = ['index.html', 'install.html', 'flash.html', 'locked.html', 'manual.html', 'fonts.html'];
// Vietnamese is the main site at the root; English lives under en/ and shares the root's assets and js.
const LANGS = { vi: siteDir, en: new URL('en/', siteDir) };
const read = (lang, name) => readFileSync(new URL(name, LANGS[lang]), 'utf8');
const each = (fn) => {
  for (const lang of Object.keys(LANGS)) for (const page of PAGES) fn(lang, page, read(lang, page));
};
const idsOf = (html) => new Set([...html.matchAll(/id="([^"]+)"/g)].map((m) => m[1]));
const shotsOf = (html) => [...html.matchAll(/src="(?:\.\.\/)?assets\/shots\/(\w+)\/([\w-]+)\.png"/g)].map((m) => ({ lang: m[1], name: m[2] }));

test('every page exists in both languages and only those pages', () => {
  for (const lang of Object.keys(LANGS)) {
    const found = readdirSync(LANGS[lang]).filter((name) => name.endsWith('.html')).sort();
    assert.deepEqual(found, [...PAGES].sort(), `${lang} pages`);
  }
});

test('each page declares its language', () => {
  each((lang, page, html) => assert.match(html, new RegExp(`<html lang="${lang}">`), `${lang}/${page}`));
});

test('every page links to every other page and its local files exist', () => {
  each((lang, page, html) => {
    for (const other of PAGES) {
      assert.match(html, new RegExp(`href="${other}`), `${lang}/${page} has no link to ${other}`);
    }
    for (const [, ref] of html.matchAll(/(?:href|src)="([^"#?:]+)(?:[#?][^"]*)?"/g)) {
      if (ref.startsWith('//')) continue;
      assert.ok(existsSync(new URL(ref, new URL(page, LANGS[lang]))), `${lang}/${page} refers to missing ${ref}`);
    }
  });
});

test('the language switch links each page to the same page in the other language', () => {
  for (const page of PAGES) {
    const vi = read('vi', page).match(/<div class="lang-switch"[^>]*>(.*?)<\/div>/);
    const en = read('en', page).match(/<div class="lang-switch"[^>]*>(.*?)<\/div>/);
    assert.ok(vi && en, `${page} has a language switch in both languages`);
    assert.match(vi[1], new RegExp(`<a href="en/${page}" hreflang="en"[^>]*>English</a>`), `vi/${page}`);
    assert.match(en[1], new RegExp(`<a href="\\.\\./${page}" hreflang="vi"[^>]*>Tiếng Việt</a>`), `en/${page}`);
  }
});

test('both languages keep the same anchors, so the switch can carry #section', () => {
  for (const page of PAGES) {
    assert.deepEqual([...idsOf(read('vi', page))].sort(), [...idsOf(read('en', page))].sort(), page);
  }
});

test('in-page anchors used across pages exist', () => {
  for (const lang of Object.keys(LANGS)) {
    const ids = new Map(PAGES.map((page) => [page, idsOf(read(lang, page))]));
    for (const page of PAGES) {
      for (const [, target, anchor] of read(lang, page).matchAll(/href="([a-z-]+\.html)?(?:\?[^"#]*)?#([^"]+)"/g)) {
        const file = target || page;
        assert.ok(ids.get(file)?.has(anchor), `${lang}/${page} links to ${file}#${anchor}, which does not exist`);
      }
    }
  }
});

test('screenshots: each language uses its own set, in the same places, at their real size', () => {
  for (const page of PAGES) {
    const vi = shotsOf(read('vi', page));
    const en = shotsOf(read('en', page));
    assert.ok(vi.every((shot) => shot.lang === 'vi'), `vi/${page} uses a non-Vietnamese screenshot`);
    assert.ok(en.every((shot) => shot.lang === 'en'), `en/${page} uses a non-English screenshot`);
    assert.deepEqual(vi.map((shot) => shot.name), en.map((shot) => shot.name), `${page}: screenshots differ between languages`);
  }
  each((lang, page, html) => {
    for (const [tag] of html.matchAll(/<img [^>]*assets\/shots\/[^>]*>/g)) {
      assert.match(tag, /width="430" height="720"/, `${lang}/${page}: ${tag}`);
      assert.match(tag, /alt="/, `${lang}/${page}: ${tag}`);
    }
  });
  assert.ok(shotsOf(read('vi', 'manual.html')).length >= 5, 'the manual shows a few screenshots');
});

test('install guide keeps the SD-card safety rules', () => {
  const en = read('en', 'install.html');
  assert.match(en, /Do not format the card/i);
  assert.match(en, /root/);
  assert.match(en, /SD Card Firmware Update/);
  assert.match(en, /xteink-pokemon-sd-card-assets\.zip/);
  const vi = read('vi', 'install.html');
  assert.match(vi, /Không định dạng \(format\) thẻ/);
  assert.match(vi, /thư mục gốc/);
  assert.match(vi, /Cập nhật chương trình cơ sở thẻ SD/);
  assert.match(vi, /xteink-pokemon-sd-card-assets\.zip/);
});

test('Metalio backup is optional but skipping it needs an explicit acknowledgement', () => {
  for (const lang of Object.keys(LANGS)) assert.match(read(lang, 'flash.html'), /id="do-backup" checked/);
  const en = read('en', 'flash.html');
  assert.match(en, /without a backup/i);
  assert.match(en, /take responsibility/i);
  assert.match(en, /Bluetooth chip/);
  const vi = read('vi', 'flash.html');
  assert.match(vi, /không sao lưu/i);
  assert.match(vi, /tự chịu trách nhiệm/i);
  assert.match(vi, /chip Bluetooth/);
});

test('the flasher page explains how to get a missing or busy port back', () => {
  const en = read('en', 'flash.html');
  assert.match(en, /Close the Serial Monitor/);
  assert.match(en, /press and release <b>Reset<\/b>/);
  const vi = read('vi', 'flash.html');
  assert.match(vi, /Đóng Serial Monitor/);
  assert.match(vi, /bấm rồi thả nút <b>Reset<\/b>/);
});

test('release notes become plain blocks, never markup', () => {
  const blocks = parseNotes('### Fixed\n\n- **Quick turns** (X3): every\n  press counts, see [guide](https://x.y)\n- `b` <img src=x>\n\nBye');
  assert.deepEqual(blocks, [
    { type: 'heading', spans: [{ text: 'Fixed', bold: false }] },
    { type: 'item', spans: [{ text: 'Quick turns', bold: true }, { text: ' (X3): every press counts, see guide', bold: false }] },
    { type: 'item', spans: [{ text: 'b <img src=x>', bold: false }] },
    { type: 'text', spans: [{ text: 'Bye', bold: false }] },
  ]);
  assert.deepEqual(parseNotes(undefined), []);
});

test('the scripts find the site root from their own place, so en/ pages fetch the same files', () => {
  assert.equal(SITE_ROOT, siteDir.href);
  for (const name of ['flasher.js', 'fonts.js']) {
    const js = readFileSync(new URL(`js/${name}`, siteDir), 'utf8');
    assert.match(js, /new URL\('(firmware|fonts)\/', SITE_ROOT\)/, name);
  }
});

test('script strings exist in both languages and core messages read in Vietnamese', () => {
  assert.deepEqual(Object.keys(STRINGS.vi).sort(), Object.keys(STRINGS.en).sort());
  assert.equal(pickLang('vi'), 'vi');
  assert.equal(pickLang('vi-VN'), 'vi');
  assert.equal(pickLang('en'), 'en');
  assert.equal(pickLang(undefined), 'en');
  const vi = translator('vi');
  const en = translator('en');
  assert.equal(en('connected', { chip: 'ESP32-S3', mac: 'aa' }), 'Connected: ESP32-S3, MAC aa.');
  assert.equal(vi('connected', { chip: 'ESP32-S3', mac: 'aa' }), 'Đã kết nối: ESP32-S3, MAC aa.');

  // Every message flash-core.js and releases.js can produce has a Vietnamese wording.
  const header = (chip) => {
    const img = new Uint8Array(64);
    img[0] = 0xe9;
    img[12] = chip;
    return img;
  };
  const xteinkRows = [
    { type: 0, subtype: 0x10, offset: 0x10000, size: 0x100000, label: 'app0' },
    { type: 1, subtype: 0, offset: 0xe000, size: 0x2000, label: 'otadata' },
  ];
  const messages = [
    ...checkAppImage(new Uint8Array(4), DEVICES['x4-pro']).errors,
    ...checkAppImage(header(5), DEVICES['x4-pro'], 8).errors,
    ...checkAppImage(header(9), DEVICES['x4-pro']).warnings,
    ...checkAppImage(header(32), DEVICES['metalio-plus']).errors,
    ...plusFullInstallPlan({ bootloader: new Uint8Array(0x7000), table: new Uint8Array(0x1000), app: header(32) }).errors,
    ...xteinkPlan({ tableRows: [], app: header(5) }).errors,
    ...securityProblems({ flags: 0b100000101, flashCryptCnt: 1 }),
    ...plusUpdatePlan({ app: header(32) }).files.map((file) => file.label),
    ...xteinkPlan({ tableRows: xteinkRows, app: header(5) }).files.map((file) => file.label),
    'bootloader, partition table, otadata (nvs blanked)',
    'whole flash (backup)',
    'Download of x.bin failed (404).',
    'x.bin: got 1 bytes, expected 2.',
    'x.bin: the checksum does not match the release.',
  ];
  assert.ok(messages.length > 15);
  for (const message of messages) {
    assert.equal(localizeMessage(message, 'en'), message);
    assert.notEqual(localizeMessage(message, 'vi'), message, `no Vietnamese for: ${message}`);
  }
});

test('build-manifest copies release files and records their checksums', async () => {
  const assets = mkdtempSync(join(tmpdir(), 'assets-'));
  const out = mkdtempSync(join(tmpdir(), 'site-fw-'));
  writeFileSync(join(assets, 'firmware-x4-pro.bin'), 'pro');
  writeFileSync(join(assets, 'firmware-metalio-plus.bin'), 'plus');
  writeFileSync(join(assets, 'metalio-plus-bootloader.bin'), 'boot');
  const manifest = buildManifest(assets, out, 'v2.3.0', '2026-12-04T00:00:00Z', '\n- One\n');
  assert.equal(manifest.version, '2.3.0');
  assert.deepEqual(Object.keys(manifest.devices).sort(), ['metalio-plus', 'x4-pro']);
  assert.equal(manifest.devices['metalio-plus'].partitions, undefined);
  assert.equal(manifest.devices['x4-pro'].app.sha256, await sha256Hex(new TextEncoder().encode('pro')));
  assert.equal(manifest.notes, '- One');
  assert.deepEqual(JSON.parse(readFileSync(join(out, 'manifest.json'), 'utf8')), manifest);
  assert.deepEqual(releaseFileRows(manifest, 'metalio-plus').map((row) => row.path), ['firmware-metalio-plus.bin', 'metalio-plus-bootloader.bin']);
  assert.deepEqual(releaseFileRows(manifest, 'x3-x4'), []);
  assert.ok(releaseFilesFor(manifest, 'x4-pro'));
  assert.equal(releaseFilesFor(manifest, 'x3-x4'), null);

  const fakeFetch = async (url) => {
    const bytes = readFileSync(url);
    return { ok: true, arrayBuffer: async () => bytes.buffer.slice(bytes.byteOffset, bytes.byteOffset + bytes.length) };
  };
  const bytes = await fetchReleaseFile(manifest.devices['x4-pro'].app, `${out}/`, fakeFetch);
  assert.equal(new TextDecoder().decode(bytes), 'pro');
  await assert.rejects(fetchReleaseFile({ ...manifest.devices['x4-pro'].app, sha256: '0'.repeat(64) }, `${out}/`, fakeFetch), /checksum/);
});
