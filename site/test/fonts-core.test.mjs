import assert from 'node:assert/strict';
import test from 'node:test';
import {
  familiesFor,
  formatMegabytes,
  loadFontCatalogs,
  matchesQuery,
  pointSizeOf,
  releaseFileUrl,
} from '../js/fonts-core.js';

const release = { repo: 'thebitsworld/xteink-pokemon-fonts', tag: 'sd-fonts-m1-b4' };
const catalog = {
  version: 1,
  baseUrl: 'https://example.com/',
  families: [
    {
      name: 'Lora',
      description: 'Calligraphic serif',
      languages: 'Latin, Cyrillic',
      styles: ['regular', 'bold'],
      files: [
        { name: 'Lora_32.cpfont', size: 3_000_000, crc32: 1 },
        { name: 'Lora_16.cpfont', size: 1_000_000, crc32: 2 },
        { name: 'broken.cpfont', size: 5, crc32: 3 },
      ],
    },
    { name: 'Empty', description: 'No files', files: [] },
    { name: 'Alegreya', description: 'Serif', languages: 'Greek', files: [{ name: 'Alegreya_18.cpfont', size: 10 }] },
  ],
};

test('point sizes come from the file name', () => {
  assert.equal(pointSizeOf('Lexend Deca_22.cpfont'), 22);
  assert.equal(pointSizeOf('Lora.cpfont'), null);
  assert.equal(pointSizeOf('Lora_16.ttf'), null);
});

test('release files are links into the font release folder', () => {
  assert.equal(
    releaseFileUrl(release, 'Lexend Deca-plus.zip'),
    'https://github.com/thebitsworld/xteink-pokemon-fonts/releases/download/sd-fonts-m1-b4/Lexend%20Deca-plus.zip',
  );
});

test('families are sorted, sizes ascending, empty families dropped, ZIP per device', () => {
  const plus = familiesFor(catalog, release, 'plus');
  assert.deepEqual(plus.map((f) => f.name), ['Alegreya', 'Lora']);
  const lora = plus[1];
  assert.deepEqual(lora.sizes, [16, 32]);
  assert.equal(lora.bytes, 4_000_000);
  assert.equal(lora.zipName, 'Lora-plus.zip');
  assert.match(lora.zipUrl, /\/sd-fonts-m1-b4\/Lora-plus\.zip$/);
  assert.match(lora.files[0].url, /\/Lora_16\.cpfont$/);
  assert.equal(familiesFor(catalog, release, 'xteink')[1].zipName, 'Lora.zip');
  assert.deepEqual(familiesFor(null, release, 'xteink'), []);
  assert.throws(() => familiesFor(catalog, release, 'kindle'));
});

test('search matches name, description and languages', () => {
  const [alegreya, lora] = familiesFor(catalog, release, 'xteink');
  assert.ok(matchesQuery(lora, 'cyril'));
  assert.ok(matchesQuery(alegreya, 'GREEK'));
  assert.ok(!matchesQuery(alegreya, 'cyrillic'));
  assert.ok(matchesQuery(alegreya, '  '));
});

test('sizes read as megabytes', () => {
  assert.equal(formatMegabytes(1024 * 1024 * 4.42), '4.4 MB');
  assert.equal(formatMegabytes(1024 * 1024 * 12.7), '13 MB');
});

test('missing catalog files load as null instead of failing', async () => {
  const files = { './fonts/release.json': release, './fonts/fonts.json': catalog };
  const fakeFetch = async (url) => {
    if (url === './fonts/fonts-plus.json') throw new Error('offline');
    return url in files ? { ok: true, json: async () => files[url] } : { ok: false };
  };
  const loaded = await loadFontCatalogs('./fonts/', fakeFetch);
  assert.deepEqual(loaded.release, release);
  assert.equal(loaded.catalogs.xteink, catalog);
  assert.equal(loaded.catalogs.plus, null);
});
