// Firmware files published next to the site. The Pages workflow downloads the latest release's assets
// into ./firmware/ and writes ./firmware/manifest.json (site/tools/build-manifest.mjs), so the browser
// fetches them from the site's own origin: GitHub's release download links send no CORS headers.

export const REPO = 'thebitsworld/xteink-pokemon-game';
export const RELEASES_URL = `https://github.com/${REPO}/releases`;

export async function loadManifest(base = './firmware/', fetchImpl = fetch) {
  try {
    const response = await fetchImpl(`${base}manifest.json`, { cache: 'no-cache' });
    if (!response.ok) return null;
    const manifest = await response.json();
    if (!manifest || typeof manifest !== 'object' || !manifest.devices) return null;
    return manifest;
  } catch {
    return null;
  }
}

/** { app, bootloader?, partitions? } entries for a device, or null when the release has none. */
export function releaseFilesFor(manifest, deviceId) {
  const entry = manifest?.devices?.[deviceId];
  return entry?.app ? entry : null;
}

/** The files the release has for a device, as rows for the page: [{ path, size, sha256 }]. */
export function releaseFileRows(manifest, deviceId) {
  const entry = releaseFilesFor(manifest, deviceId);
  if (!entry) return [];
  return ['app', 'bootloader', 'partitions'].filter((role) => entry[role]).map((role) => entry[role]);
}

/** Splits **bold** out of a line: [{ text, bold }]. Other Markdown stays as plain text (links keep their label). */
function noteSpans(line) {
  const plain = line.replace(/\[([^\]]+)\]\([^)]*\)/g, '$1').replace(/`([^`]*)`/g, '$1');
  return plain
    .split(/\*\*(.+?)\*\*/)
    .map((text, i) => ({ text, bold: i % 2 === 1 }))
    .filter((span) => span.text);
}

/**
 * The release notes (the changelog's Markdown) as blocks: { type: 'heading' | 'item' | 'text', spans }.
 * The page builds them with textContent only, so nothing in the notes can become markup.
 */
export function parseNotes(markdown) {
  const blocks = [];
  let open = null;
  const flush = () => {
    if (open) blocks.push({ type: open.type, spans: noteSpans(open.text) });
    open = null;
  };
  for (const raw of String(markdown ?? '').split(/\r?\n/)) {
    const line = raw.trim();
    const heading = line.match(/^#{1,6}\s+(.*)$/);
    const item = line.match(/^[-*]\s+(.*)$/);
    if (!line) {
      flush();
    } else if (heading) {
      flush();
      blocks.push({ type: 'heading', spans: noteSpans(heading[1]) });
    } else if (item) {
      flush();
      open = { type: 'item', text: item[1] };
    } else if (open) {
      open.text += ` ${line}`;
    } else {
      open = { type: 'text', text: line };
    }
  }
  flush();
  return blocks;
}

export async function sha256Hex(bytes, subtle = globalThis.crypto?.subtle) {
  const digest = new Uint8Array(await subtle.digest('SHA-256', bytes));
  return Array.from(digest, (b) => b.toString(16).padStart(2, '0')).join('');
}

/** Downloads one manifest file and checks its size and SHA-256. */
export async function fetchReleaseFile(entry, base = './firmware/', fetchImpl = fetch) {
  const response = await fetchImpl(`${base}${entry.path}`);
  if (!response.ok) throw new Error(`Download of ${entry.path} failed (${response.status}).`);
  const bytes = new Uint8Array(await response.arrayBuffer());
  if (entry.size && bytes.length !== entry.size) {
    throw new Error(`${entry.path}: got ${bytes.length} bytes, expected ${entry.size}.`);
  }
  if (entry.sha256 && (await sha256Hex(bytes)) !== entry.sha256.toLowerCase()) {
    throw new Error(`${entry.path}: the checksum does not match the release.`);
  }
  return bytes;
}
