// fonts.html: picks a device, lists the font families of its catalog, links each family's ZIP.
import { FONT_DEVICES, familiesFor, formatMegabytes, loadFontCatalogs, matchesQuery } from './fonts-core.js';
import { SITE_ROOT, t } from './i18n.js';

// The catalogs sit at the site's root, also when this page is opened from en/.
const FONTS_BASE = new URL('fonts/', SITE_ROOT).href;

const $ = (selector) => document.querySelector(selector);
const params = new URLSearchParams(location.search);
const state = {
  device: params.get('device') === 'plus' ? 'plus' : 'xteink',
  query: '',
  release: null,
  catalogs: { xteink: null, plus: null },
};

function el(tag, attrs = {}, ...children) {
  const node = document.createElement(tag);
  for (const [key, value] of Object.entries(attrs)) {
    if (key === 'class') node.className = value;
    else node.setAttribute(key, value);
  }
  for (const child of children) node.append(child);
  return node;
}

function familyCard(family) {
  const card = el('div', { class: 'card font-card' });
  card.append(el('h3', {}, family.name));
  card.append(el('p', {}, family.description));
  if (family.languages) card.append(el('p', { class: 'muted' }, family.languages));
  card.append(el('p', { class: 'muted' }, `${family.sizes.join(', ')} pt · ${formatMegabytes(family.bytes)}`));
  const buttons = el('div', { class: 'buttons' });
  buttons.append(el('a', { class: 'btn accent', href: family.zipUrl, download: '' }, t('fonts.download')));
  card.append(buttons);
  const details = el('details', {}, el('summary', {}, t('fonts.singleSizes')));
  const list = el('ul', { class: 'font-files' });
  for (const file of family.files) {
    list.append(el('li', {}, el('a', { href: file.url, download: '' }, file.name), ` · ${formatMegabytes(file.size || 0)}`));
  }
  details.append(list);
  card.append(details);
  return card;
}

function render() {
  for (const input of document.querySelectorAll('input[name="font-device"]')) {
    input.checked = input.value === state.device;
  }
  const status = $('#font-status');
  const list = $('#font-list');
  list.replaceChildren();
  const catalog = state.catalogs[state.device];
  if (!state.release || !catalog) {
    status.textContent = t('fonts.unpublished');
    return;
  }
  const families = familiesFor(catalog, state.release, state.device).filter((family) => matchesQuery(family, state.query));
  const total = familiesFor(catalog, state.release, state.device).length;
  status.textContent = t('fonts.status', { device: FONT_DEVICES[state.device].label, shown: families.length, total, tag: state.release.tag });
  for (const family of families) list.append(familyCard(family));
}

async function main() {
  for (const input of document.querySelectorAll('input[name="font-device"]')) {
    input.addEventListener('change', () => {
      state.device = input.value;
      const url = new URL(location.href);
      url.searchParams.set('device', state.device);
      history.replaceState(null, '', url);
      render();
    });
  }
  $('#font-search').addEventListener('input', (event) => {
    state.query = event.target.value;
    render();
  });
  const loaded = await loadFontCatalogs(FONTS_BASE);
  state.release = loaded.release;
  state.catalogs = loaded.catalogs;
  if (state.release) {
    $('#font-release-link').href = `https://github.com/${state.release.repo}/releases/tag/${encodeURIComponent(state.release.tag)}`;
  }
  render();
}

main();
