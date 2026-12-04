import assert from 'node:assert/strict';
import { mkdtempSync, readFileSync, readdirSync, writeFileSync, existsSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import test from 'node:test';
import { buildManifest } from '../tools/build-manifest.mjs';
import { fetchReleaseFile, releaseFilesFor, sha256Hex } from '../js/releases.js';

const siteDir = new URL('..', import.meta.url);
const read = (name) => readFileSync(new URL(name, siteDir), 'utf8');
const pages = readdirSync(siteDir).filter((name) => name.endsWith('.html'));

test('every page links to every other page and its local files exist', () => {
  for (const page of pages) {
    const html = read(page);
    for (const other of ['index.html', 'install.html', 'flash.html', 'locked.html', 'manual.html', 'fonts.html']) {
      assert.match(html, new RegExp(`href="${other}`), `${page} has no link to ${other}`);
    }
    for (const [, ref] of html.matchAll(/(?:href|src)="([^"#?:]+)(?:[#?][^"]*)?"/g)) {
      if (ref.startsWith('//')) continue;
      assert.ok(existsSync(new URL(ref, siteDir)), `${page} refers to missing ${ref}`);
    }
  }
});

test('in-page anchors used across pages exist', () => {
  const ids = new Map(pages.map((page) => [page, new Set([...read(page).matchAll(/id="([^"]+)"/g)].map((m) => m[1]))]));
  for (const page of pages) {
    for (const [, target, anchor] of read(page).matchAll(/href="([a-z-]+\.html)?(?:\?[^"#]*)?#([^"]+)"/g)) {
      const file = target || page;
      assert.ok(ids.get(file)?.has(anchor), `${page} links to ${file}#${anchor}, which does not exist`);
    }
  }
});

test('install guide keeps the SD-card safety rules', () => {
  const html = read('install.html');
  assert.match(html, /Do not format the card/i);
  assert.match(html, /root/);
  assert.match(html, /SD Card Firmware Update/);
  assert.match(html, /xteink-pokemon-sd-card-assets\.zip/);
});

test('Metalio backup is optional but skipping it needs an explicit acknowledgement', () => {
  const html = read('flash.html');
  assert.match(html, /id="do-backup" checked/);
  assert.match(html, /without a backup/i);
  assert.match(html, /take responsibility/i);
  assert.match(html, /Bluetooth chip/);
});

test('build-manifest copies release files and records their checksums', async () => {
  const assets = mkdtempSync(join(tmpdir(), 'assets-'));
  const out = mkdtempSync(join(tmpdir(), 'site-fw-'));
  writeFileSync(join(assets, 'firmware-x4-pro.bin'), 'pro');
  writeFileSync(join(assets, 'firmware-metalio-plus.bin'), 'plus');
  writeFileSync(join(assets, 'metalio-plus-bootloader.bin'), 'boot');
  const manifest = buildManifest(assets, out, 'v2.3.0', '2026-12-04T00:00:00Z');
  assert.equal(manifest.version, '2.3.0');
  assert.deepEqual(Object.keys(manifest.devices).sort(), ['metalio-plus', 'x4-pro']);
  assert.equal(manifest.devices['metalio-plus'].partitions, undefined);
  assert.equal(manifest.devices['x4-pro'].app.sha256, await sha256Hex(new TextEncoder().encode('pro')));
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
