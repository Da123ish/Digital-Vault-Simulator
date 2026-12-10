const http = require('http');
const fs = require('fs');
const path = require('path');
const crypto = require('crypto');
const { spawn, spawnSync } = require('child_process');

const PORT = process.env.PORT || 3000;
const BACK = path.join(__dirname, 'backend');
const SRC = path.join(BACK, 'digital_vault.c');
const EXE = path.join(BACK, process.platform === 'win32' ? 'vault.exe' : 'vault');
const PUBLIC = path.join(__dirname, 'public');
const IDLE_MS = 30 * 60 * 1000;
const MAX_FAILS = 3;
const LOCK_MS = 30 * 1000;

if (!fs.existsSync(EXE) || fs.statSync(EXE).mtimeMs < fs.statSync(SRC).mtimeMs) {
  console.log('Compiling C backend...');
  const r = spawnSync('gcc', [SRC, '-o', EXE], { stdio: 'inherit' });
  if (r.status !== 0) {
    console.error('gcc not found or compile failed. Install gcc (MinGW on Windows) and run again.');
    process.exit(1);
  }
}

let chain = Promise.resolve();
function runC(args, lines) {
  const job = chain.then(() => new Promise(resolve => {
    const p = spawn(EXE, ['--api', ...args], { cwd: BACK });
    let out = '';
    p.stdout.on('data', d => { out += d; });
    p.on('error', () => resolve({ ok: false, error: 'backend_failed' }));
    p.on('close', () => {
      try { resolve(JSON.parse(out)); } catch (e) { resolve({ ok: false, error: 'backend_failed' }); }
    });
    p.stdin.on('error', () => {});
    p.stdin.end(lines.join('\n') + '\n');
  }));
  chain = job.catch(() => {});
  return job;
}

const sessions = new Map();
function newSession(pw) {
  const t = crypto.randomBytes(24).toString('hex');
  sessions.set(t, { pw, last: Date.now() });
  return t;
}
function getSession(req) {
  const m = /^Bearer ([a-f0-9]+)$/.exec(req.headers.authorization || '');
  if (!m) return null;
  const s = sessions.get(m[1]);
  if (!s) return null;
  if (Date.now() - s.last > IDLE_MS) { sessions.delete(m[1]); return null; }
  s.last = Date.now();
  s.token = m[1];
  return s;
}

let fails = 0, lockUntil = 0;
const lockLeft = () => Math.max(0, Math.ceil((lockUntil - Date.now()) / 1000));

const okStr = (s, min = 0) =>
  typeof s === 'string' && !/[\r\n]/.test(s) && Buffer.byteLength(s) <= 49 && s.length >= min;

function send(res, code, obj) {
  res.writeHead(code, { 'Content-Type': 'application/json', 'Cache-Control': 'no-store' });
  res.end(JSON.stringify(obj));
}

function readBody(req) {
  return new Promise(resolve => {
    let b = '';
    req.on('data', d => { b += d; if (b.length > 10000) req.destroy(); });
    req.on('end', () => { try { resolve(JSON.parse(b || '{}')); } catch (e) { resolve({}); } });
    req.on('error', () => resolve({}));
  });
}

async function api(req, res, p) {
  const m = req.method;

  if (m === 'GET' && p === '/api/status') {
    const r = await runC(['status'], []);
    return send(res, 200, { ok: true, exists: !!r.exists, retryAfter: lockLeft(), attempts: fails });
  }

  if (m === 'POST' && p === '/api/setup') {
    const { password } = await readBody(req);
    if (!okStr(password, 4)) return send(res, 400, { ok: false, error: 'bad_password' });
    const r = await runC(['init'], [password]);
    if (!r.ok) return send(res, 400, r);
    return send(res, 200, { ok: true, token: newSession(password) });
  }

  if (m === 'POST' && p === '/api/login') {
    if (lockLeft() > 0) return send(res, 429, { ok: false, error: 'locked', retryAfter: lockLeft() });
    const { password } = await readBody(req);
    const r = okStr(password) ? await runC(['check'], [password]) : { ok: false, error: 'wrong_password' };
    if (r.ok) { fails = 0; return send(res, 200, { ok: true, token: newSession(password) }); }
    if (r.error === 'no_vault') return send(res, 404, r);
    fails++;
    if (fails >= MAX_FAILS) {
      fails = 0;
      lockUntil = Date.now() + LOCK_MS;
      return send(res, 429, { ok: false, error: 'locked', retryAfter: lockLeft() });
    }
    return send(res, 401, { ok: false, error: 'wrong_password', attempts: fails, left: MAX_FAILS - fails });
  }

  const s = getSession(req);
  if (!s) return send(res, 401, { ok: false, error: 'unauthorized' });

  if (m === 'POST' && p === '/api/logout') {
    sessions.delete(s.token);
    return send(res, 200, { ok: true });
  }

  if (m === 'GET' && p === '/api/entries') return send(res, 200, await runC(['list'], [s.pw]));

  if (m === 'POST' && p === '/api/entries') {
    const b = await readBody(req);
    if (!okStr(b.title, 1) || !okStr(b.username) || !okStr(b.password, 1))
      return send(res, 400, { ok: false, error: 'bad_input' });
    return send(res, 200, await runC(['add'], [s.pw, b.title, b.username, b.password]));
  }

  const em = /^\/api\/entries\/(\d{1,3})(\/password)?$/.exec(p);
  if (em) {
    const id = em[1];
    if (m === 'GET' && em[2]) return send(res, 200, await runC(['get', id], [s.pw]));
    if (m === 'PUT' && !em[2]) {
      const b = await readBody(req);
      if (!okStr(b.title, 1) || !okStr(b.username) || !okStr(b.password, 1))
        return send(res, 400, { ok: false, error: 'bad_input' });
      return send(res, 200, await runC(['update', id], [s.pw, b.title, b.username, b.password]));
    }
    if (m === 'DELETE' && !em[2]) return send(res, 200, await runC(['delete', id], [s.pw]));
  }

  if (m === 'POST' && p === '/api/change-password') {
    const b = await readBody(req);
    if (b.current !== s.pw) return send(res, 401, { ok: false, error: 'wrong_password' });
    if (!okStr(b.next, 4)) return send(res, 400, { ok: false, error: 'bad_password' });
    const r = await runC(['changepw'], [s.pw, b.next]);
    if (r.ok) s.pw = b.next;
    return send(res, 200, r);
  }

  if (m === 'POST' && p === '/api/wipe') {
    const b = await readBody(req);
    if (b.password !== s.pw) return send(res, 401, { ok: false, error: 'wrong_password' });
    const r = await runC(['wipe'], [s.pw]);
    sessions.clear();
    return send(res, 200, r);
  }

  return send(res, 404, { ok: false, error: 'not_found' });
}

const TYPES = { '.html': 'text/html; charset=utf-8', '.js': 'text/javascript', '.css': 'text/css', '.png': 'image/png', '.svg': 'image/svg+xml', '.ico': 'image/x-icon' };

http.createServer(async (req, res) => {
  try {
    const p = decodeURIComponent(new URL(req.url, 'http://localhost').pathname);
    if (p.startsWith('/api/')) return await api(req, res, p);
    const file = path.normalize(path.join(PUBLIC, p === '/' ? 'index.html' : p));
    if (!file.startsWith(PUBLIC) || !fs.existsSync(file) || fs.statSync(file).isDirectory()) {
      res.writeHead(404); return res.end('Not found');
    }
    res.writeHead(200, { 'Content-Type': TYPES[path.extname(file)] || 'application/octet-stream' });
    fs.createReadStream(file).pipe(res);
  } catch (e) {
    send(res, 500, { ok: false, error: 'backend_failed' });
  }
}).listen(PORT, '127.0.0.1', () => {
  console.log('Digital Vault running at http://localhost:' + PORT);
});
