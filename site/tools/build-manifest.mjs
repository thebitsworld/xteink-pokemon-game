#!/usr/bin/env node
// Copies a release's firmware files into the site and writes firmware/manifest.json for the web flasher.
//
//   node site/tools/build-manifest.mjs <release-assets-dir> <site/firmware> <tag> [published-at] [release-notes.md]
//
// The manifest is the page's one source for the version, the release notes and each file's size and SHA-256.
// The flasher fetches these from the site's own origin (GitHub's release downloads send no CORS headers).
// A device whose files are missing from the release is left out; the flasher then offers "My own files".
import { createHash } from 'node:crypto';
import { copyFileSync, existsSync, mkdirSync, readFileSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';

export const ASSETS = {
  'x3-x4': { app: 'firmware-x3-x4.bin' },
  'x4-pro': { app: 'firmware-x4-pro.bin' },
  'x4-classic': { app: 'firmware-x4-classic.bin' },
  'metalio-plus': {
    app: 'firmware-metalio-plus.bin',
    bootloader: 'metalio-plus-bootloader.bin',
    partitions: 'metalio-plus-partitions.bin',
  },
};

export function buildManifest(assetsDir, outDir, tag, publishedAt = '', notes = '') {
  mkdirSync(outDir, { recursive: true });
  const devices = {};
  for (const [device, files] of Object.entries(ASSETS)) {
    if (!existsSync(join(assetsDir, files.app))) continue;
    const entry = {};
    for (const [role, name] of Object.entries(files)) {
      const source = join(assetsDir, name);
      if (!existsSync(source)) continue;
      const bytes = readFileSync(source);
      copyFileSync(source, join(outDir, name));
      entry[role] = { path: name, size: bytes.length, sha256: createHash('sha256').update(bytes).digest('hex') };
    }
    devices[device] = entry;
  }
  const manifest = { version: String(tag).replace(/^v/, ''), publishedAt, notes: String(notes).trim(), devices };
  writeFileSync(join(outDir, 'manifest.json'), JSON.stringify(manifest, null, 2) + '\n');
  return manifest;
}

if (import.meta.url === `file://${process.argv[1]}` || process.argv[1]?.endsWith('build-manifest.mjs')) {
  const [assetsDir, outDir, tag, publishedAt, notesFile] = process.argv.slice(2);
  if (!assetsDir || !outDir || !tag) {
    console.error('usage: build-manifest.mjs <release-assets-dir> <out-dir> <tag> [published-at] [release-notes.md]');
    process.exit(2);
  }
  const notes = notesFile && existsSync(notesFile) ? readFileSync(notesFile, 'utf8') : '';
  const manifest = buildManifest(assetsDir, outDir, tag, publishedAt, notes);
  console.log(`manifest for v${manifest.version}: ${Object.keys(manifest.devices).join(', ') || 'no devices'}`);
}
