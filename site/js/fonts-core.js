// Font catalog logic for fonts.html: no DOM, tested by site/test/fonts-core.test.mjs.
//
// The Site workflow copies the two catalogs of thebitsworld/xteink-pokemon-fonts into site/fonts/:
// fonts.json (X3/X4 sizes) and fonts-plus.json (Metalio Plus sizes), plus release.json {repo, tag}.
// Both catalogs list files of one release folder, where each family also has <Family>.zip and
// <Family>-plus.zip (lib/EpdFont/scripts/build-sd-fonts.py).

export const FONT_DEVICES = {
  xteink: { label: 'Xteink X3 / X4 / X4 Pro / X4 Classic', catalog: 'fonts.json', zipSuffix: '' },
  plus: { label: 'Metalio E-Ink4 Plus', catalog: 'fonts-plus.json', zipSuffix: '-plus' },
};

export function pointSizeOf(fileName) {
  const match = /_(\d+)\.cpfont$/.exec(fileName);
  return match ? Number(match[1]) : null;
}

// GitHub stores an uploaded asset's spaces as dots ("Lexend Deca_8.cpfont" -> "Lexend.Deca_8.cpfont"),
// as the firmware's FontDownloadActivity also assumes.
export function releaseAssetName(name) {
  return name.replaceAll(' ', '.');
}

export function releaseFileUrl(release, name) {
  return `https://github.com/${release.repo}/releases/download/${encodeURIComponent(release.tag)}/${encodeURIComponent(releaseAssetName(name))}`;
}

// One catalog (as fonts.json) -> rows for one device, sorted by name.
export function familiesFor(catalog, release, device) {
  const spec = FONT_DEVICES[device];
  if (!spec) throw new Error(`unknown device ${device}`);
  if (!catalog || !Array.isArray(catalog.families)) return [];
  return catalog.families
    .map((family) => {
      const files = (family.files || [])
        .map((file) => ({ ...file, pointSize: pointSizeOf(file.name) }))
        .filter((file) => file.pointSize !== null)
        .sort((a, b) => a.pointSize - b.pointSize);
      return {
        name: family.name,
        description: family.description || family.name,
        languages: family.languages || '',
        styles: family.styles || [],
        sizes: files.map((file) => file.pointSize),
        bytes: files.reduce((sum, file) => sum + (file.size || 0), 0),
        zipName: `${family.name}${spec.zipSuffix}.zip`,
        zipUrl: release ? releaseFileUrl(release, `${family.name}${spec.zipSuffix}.zip`) : null,
        files: files.map((file) => ({
          name: file.name,
          pointSize: file.pointSize,
          size: file.size,
          url: release ? releaseFileUrl(release, file.name) : null,
        })),
      };
    })
    .filter((family) => family.files.length > 0)
    .sort((a, b) => a.name.localeCompare(b.name));
}

export function matchesQuery(family, query) {
  const q = query.trim().toLowerCase();
  if (!q) return true;
  return [family.name, family.description, family.languages].some((text) => text.toLowerCase().includes(q));
}

export function formatMegabytes(bytes) {
  const mb = bytes / (1024 * 1024);
  return mb >= 10 ? `${Math.round(mb)} MB` : `${mb.toFixed(1)} MB`;
}

// Loads release.json and both catalogs from base (default ./fonts/). Missing files give nulls.
export async function loadFontCatalogs(base = './fonts/', fetchImpl = globalThis.fetch) {
  const get = async (name) => {
    try {
      const response = await fetchImpl(base + name, { cache: 'no-cache' });
      return response.ok ? await response.json() : null;
    } catch {
      return null;
    }
  };
  const [release, xteink, plus] = await Promise.all([get('release.json'), get('fonts.json'), get('fonts-plus.json')]);
  return { release, catalogs: { xteink, plus } };
}
