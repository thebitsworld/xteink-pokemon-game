// What the board shows, read from PLAN.md, CHANGELOG.md, git and the firmware folder. Nothing is stored or changed.
import { execFile } from 'node:child_process';
import { readdir, readFile, stat } from 'node:fs/promises';
import { homedir } from 'node:os';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import { promisify } from 'node:util';

const run = promisify(execFile);
const HERE = path.dirname(fileURLToPath(import.meta.url));
export const FIRMWARE = process.env.BOARD_FIRMWARE || path.join(homedir(), 'firmware-builds');

export async function git(args, cwd = HERE) {
  const { stdout } = await run('git', args, { cwd, maxBuffer: 64 << 20, windowsHide: true });
  return stdout.replace(/\r\n/g, '\n');
}
const tryGit = (args, cwd) => git(args, cwd).catch(() => '');

// The main checkout, also when the board runs from another worktree.
export const mainFolder = async () => (await git(['worktree', 'list', '--porcelain'])).match(/^worktree (.+)$/m)[1];

// --- PLAN.md ---------------------------------------------------------------------------------------------------------

const CLOSED = /^(Đã có trong code|Nguồn tham khảo|Đã bỏ|Đã xong)/;
const strip = (text) => text.replace(/\[([^\]]+)\]\([^)]*\)/g, '$1').replace(/\*\*|`/g, '');

function sections(text) {
  const list = [];
  for (const line of text.split('\n')) {
    const head = line.match(/^(#{2,3}) (.+)$/);
    if (head) list.push({ level: head[1].length, title: head[2], lines: [] });
    else if (list.length) list.at(-1).lines.push(line);
  }
  return list;
}

// Top-level entries: "243. ..." or "- ...", with their continuation lines.
function entries(lines) {
  const list = [];
  let open = null;
  for (const line of lines) {
    const start = line.match(/^(?:(\d+)\. |- )(.*)$/);
    if (start) list.push((open = { id: start[1] ? Number(start[1]) : null, lines: [start[2]] }));
    else if (/^\s+\S/.test(line) && open) open.lines.push(line);
    else if (/^\S/.test(line)) open = null;
  }
  return list;
}

function describe(entry, group) {
  let text = entry.lines.map((l) => l.trim()).join('\n');
  const tags = {};
  for (let m; (m = text.match(/^(?:\*\*\((máy)\)\*\*|\[(vừa|nhỏ|lớn|to)[^\]]*\])\s*/)); text = text.slice(m[0].length)) {
    if (m[1]) tags.unit = true;
    else tags.size = m[2];
  }
  text = text.replace(/^\*\*\((máy)\)\s+/, () => ((tags.unit = true), '**'));
  const bold = text.match(/^\*\*([\s\S]+?)\*\*/);
  const first = strip(bold ? bold[1] : text.split(/(?<=[.:;])\s/)[0]).replace(/\s+/g, ' ').trim();
  return { id: entry.id, group, title: first.length > 150 ? `${first.slice(0, 147)}...` : first, ...tags, body: entry.lines.join('\n') };
}

export function parsePlan(text) {
  const all = sections(text);
  const groups = [], items = [], tests = [], chosen = [];
  const mentioned = { done: new Set(), dropped: new Set() };
  for (const s of all) {
    const title = strip(s.title);
    if (/^Thử trên máy một thể/.test(title)) {
      for (const e of entries(s.lines)) tests.push({ body: e.lines.join('\n') });
    } else if (/^Việc đã chọn/.test(title)) {
      for (const e of entries(s.lines)) chosen.push({ body: e.lines.join('\n') });
    } else if (/^(Đã xong|Đã bỏ)/.test(title)) {
      const set = title.startsWith('Đã xong') ? mentioned.done : mentioned.dropped;
      for (const m of s.lines.join('\n').matchAll(/\*\*(\d{1,3})(?=[\s*,(:])/g)) set.add(Number(m[1]));
    } else if (!CLOSED.test(title)) {
      const key = title.match(/^([A-Z]\d?)\. /)?.[1] ?? title;
      const mine = entries(s.lines).map((e) => describe(e, key));
      if (mine.length) groups.push({ key, title: title.replace(/^[A-Z]\d?\. /, '') });
      items.push(...mine);
    }
  }
  return { updated: text.match(/Cập nhật lần cuối: (\d{4}-\d\d-\d\d)/)?.[1] ?? null, groups, items, tests, chosen, mentioned };
}

// --- git -------------------------------------------------------------------------------------------------------------

const planNumbers = (text) =>
  [...text.matchAll(/PLAN (\d+(?:-\d+)?(?:(?:, | and )\d+(?:-\d+)?)*)/g)].flatMap((m) =>
    m[1].split(/, | and /).flatMap((part) => {
      const [a, b = a] = part.split('-').map(Number);
      return b >= a && b - a < 40 ? Array.from({ length: b - a + 1 }, (_, i) => a + i) : [a];
    }));

async function readBranches(root) {
  const trees = {};
  await Promise.all((await git(['worktree', 'list', '--porcelain'], root)).split('\n\n').map(async (block) => {
    const folder = block.match(/^worktree (.+)$/m)?.[1], branch = block.match(/^branch refs\/heads\/(.+)$/m)?.[1];
    if (!branch) return;
    const status = await tryGit(['status', '--porcelain'], folder);
    trees[branch] = { folder, edited: status.split('\n').filter((l) => l && !l.startsWith('??')).length };
  }));
  const format = ['%(refname:short)', '%(objectname:short)', '%(committerdate:iso-strict)', '%(contents:subject)'].join('%1f');
  const names = (await git(['for-each-ref', '--sort=-committerdate', `--format=${format}`, 'refs/heads'], root)).trim().split('\n').map((l) => l.split('\x1f'));
  const list = await Promise.all(names.map(async ([name, sha, date, subject]) => {
    const [counts, remote, log] = await Promise.all([
      tryGit(['rev-list', '--left-right', '--count', `main...${name}`], root),
      tryGit(['rev-list', '--left-right', '--count', `refs/remotes/origin/${name}...${name}`], root),
      name === 'main' ? '' : tryGit(['log', '--no-merges', '--format=%h%x1f%cI%x1f%s', '-60', `main..${name}`], root),
    ]);
    const [behind, ahead] = counts.trim().split('\t').map(Number);
    const [remoteOnly, localOnly] = remote ? remote.trim().split('\t').map(Number) : [null, null];
    const commits = log.trim() ? log.trim().split('\n').map((l) => { const [h, at, s] = l.split('\x1f'); return { sha: h, date: at, subject: s, plan: planNumbers(s) }; }) : [];
    return { name, sha, date, subject, ahead, behind, remoteOnly, localOnly, commits, ...(trees[name] ?? {}) };
  }));
  return list;
}

// --- firmware and releases -------------------------------------------------------------------------------------------

async function readFirmware() {
  const list = [];
  for (const folder of await readdir(FIRMWARE, { withFileTypes: true }).catch(() => [])) {
    if (!folder.isDirectory()) continue;
    const root = path.join(FIRMWARE, folder.name);
    const images = [];
    for (const e of await readdir(root, { withFileTypes: true })) {
      const file = path.join(root, e.name, 'firmware.bin');
      const info = e.isDirectory() ? await stat(file).catch(() => null) : null;
      if (!info) continue;
      const log = await readFile(path.join(root, `${e.name}.log`), 'utf8').catch(() => '');
      // The last line counts: the X3 build prints one for its framework step too.
      const flash = [...log.matchAll(/Flash: \[.*?\]\s+([\d.]+)% \(used (\d+) bytes from (\d+)/g)].at(-1);
      images.push({ env: e.name, bytes: info.size, date: info.mtime.toISOString(), flash: flash ? { percent: Number(flash[1]), free: flash[3] - flash[2] } : null });
    }
    if (images.length) list.push({ name: folder.name, folder: root, date: images.map((i) => i.date).sort().at(-1), sha: folder.name.match(/[0-9a-f]{9}$/)?.[0] ?? null, images });
  }
  return list.sort((a, b) => b.date.localeCompare(a.date));
}

export function parseChangelog(text) {
  return sections(text).reduce((list, s) => {
    const head = s.level === 2 && s.title.match(/^\[([^\]]+)\](?: - (\S+))?/);
    if (head) list.push({ version: head[1], date: head[2] ?? null, parts: [] });
    else if (list.length && s.level === 3) list.at(-1).parts.push({ title: s.title, body: s.lines.join('\n').trim() });
    return list;
  }, []);
}

// --- everything ------------------------------------------------------------------------------------------------------

const validRef = (ref) => /^[\w][\w./-]*$/.test(ref) && !ref.includes('..');
export const fileAt = (root, ref, file) => validRef(ref) ? git(['show', `${ref}:${file}`], root) : Promise.reject(new Error('ref'));

export async function board(ref = 'main') {
  const root = await mainFolder();
  const [planText, logText, branches, firmware, tag, mainLog, onRemote] = await Promise.all([
    fileAt(root, ref, 'PLAN.md'), fileAt(root, ref, 'CHANGELOG.md'), readBranches(root), readFirmware(),
    tryGit(['describe', '--tags', '--abbrev=0', '--match', 'v*', 'main'], root),
    git(['log', '-25', '--no-merges', '--format=%h%x1f%cI%x1f%s', 'main'], root),
    tryGit(['log', '-1', '--format=%cI', 'refs/remotes/origin/main'], root),
  ]);
  const plan = parsePlan(planText);
  // Work on a branch that is not in main. A trial merge repeats the commits of others, so the smallest branch names it.
  const working = new Map();
  for (const b of [...branches].sort((x, y) => x.commits.length - y.commits.length)) {
    for (const c of b.commits) for (const n of /^docs/.test(c.subject) ? [] : c.plan) {
      if (!working.has(n)) working.set(n, { branch: b.name, wip: /^WIP\b/i.test(c.subject) });
    }
  }
  const groupTitle = Object.fromEntries(plan.groups.map((g) => [g.key, g.title]));
  for (const item of plan.items) {
    const open = /chờ chủ dự án (chọn|quyết)/i.test(groupTitle[item.group]) || /chưa duyệt/i.test(item.body) ? 'choose' : 'open';
    if (item.id === null) { item.state = open; continue; }
    const work = working.get(item.id);
    const merged = /đã gộp vào main/i.test(item.body);
    // Listed as done, but the entry itself says what is left.
    const partly = /Còn chưa|chờ chủ:/.test(item.body);
    if (/chờ thử trên máy/i.test(groupTitle[item.group])) item.unit = true;
    item.state = work ? (work.wip ? 'wip' : 'review') : item.unit ? 'unit' : merged || (plan.mentioned.done.has(item.id) && !partly) ? 'done' : plan.mentioned.dropped.has(item.id) ? 'dropped' : open;
    if (work) item.branch = work.branch;
  }
  const plans = await Promise.all(branches.filter((b) => b.name !== 'main' && b.ahead).map(async (b) =>
    (await tryGit(['diff', '--name-only', `main...${b.name}`, '--', 'PLAN.md'], root)).trim() ? b.name : null));
  const { mentioned, ...shown } = plan;
  return {
    ref, refs: ['main', ...plans.filter(Boolean)], root, tag: tag.trim(), readAt: new Date().toISOString(), remoteAt: onRemote.trim(),
    plan: shown, branches, firmware, changelog: parseChangelog(logText),
    commits: mainLog.trim().split('\n').map((l) => { const [sha, date, subject] = l.split('\x1f'); return { sha, date, subject }; }),
  };
}
