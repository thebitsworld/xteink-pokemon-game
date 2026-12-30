// The project's board: PLAN.md, branches, firmware and releases on one page. Read only, this computer only.
//   node scripts/dev/board/server.mjs        http://127.0.0.1:8790   (BOARD_PORT, BOARD_FIRMWARE)
import { createServer } from 'node:http';
import { readFile } from 'node:fs/promises';
import { board, fileAt, mainFolder } from './data.mjs';

const PORT = Number(process.env.BOARD_PORT || 8790);
const FRESH_MS = 5000;
const cache = new Map();

function cached(ref) {
  const have = cache.get(ref);
  if (have && Date.now() - have.at < FRESH_MS) return have.data;
  const data = board(ref);
  cache.set(ref, { at: Date.now(), data });
  data.catch(() => cache.delete(ref));
  return data;
}

const server = createServer(async (request, response) => {
  const send = (status, type, body) => {
    response.writeHead(status, {
      'content-type': `${type}; charset=utf-8`, 'cache-control': 'no-store', 'x-content-type-options': 'nosniff',
      'content-security-policy': "default-src 'none'; style-src 'unsafe-inline'; script-src 'self'; connect-src 'self'; img-src data:; base-uri 'none'; frame-ancestors 'none'",
    });
    response.end(body);
  };
  // Another site must not read this one through a name that points at 127.0.0.1.
  if (![`127.0.0.1:${PORT}`, `localhost:${PORT}`].includes(request.headers.host)) return send(403, 'text/plain', 'Forbidden');
  if (request.method !== 'GET') return send(405, 'text/plain', 'Read only');
  const url = new URL(request.url, `http://127.0.0.1:${PORT}`);
  try {
    const here = (name) => readFile(new URL(name, import.meta.url));
    if (url.pathname === '/') return send(200, 'text/html', await here('index.html'));
    if (url.pathname === '/app.js') return send(200, 'text/javascript', await here('app.js'));
    if (url.pathname === '/api/board') {
      const ref = url.searchParams.get('ref') || 'main';
      const known = (await cached('main')).refs;
      if (!known.includes(ref)) return send(404, 'text/plain', 'No such branch');
      return send(200, 'application/json', JSON.stringify(await cached(ref)));
    }
    if (url.pathname === '/api/doc') {
      const file = url.searchParams.get('file') || '';
      if (!/^[\w][\w./-]*\.md$/.test(file) || file.includes('..')) return send(404, 'text/plain', 'No such document');
      return send(200, 'text/plain', await fileAt(await mainFolder(), 'main', file));
    }
    send(404, 'text/plain', 'Not found');
  } catch (error) {
    console.error(error);
    send(500, 'text/plain', String(error.message ?? error).split('\n')[0]);
  }
});
server.on('error', (error) => {
  console.error(error.code === 'EADDRINUSE' ? `Port ${PORT} is taken: the board may be running already.` : error);
  process.exit(1);
});
server.listen(PORT, '127.0.0.1', () => console.log(`Board: http://127.0.0.1:${PORT}`));
