// CI diagnostic for a frozen web smoke: loads the build like platform/web/smoke.mjs, counts animation frames and,
// once the page stops answering, pauses the main thread through the DevTools protocol and prints its call stack.
//   node tools/aiverse/smoke-hang.mjs <site dir> [seconds] [query]
import { chromium } from 'playwright';
import http from 'node:http';
import fs from 'node:fs';
import path from 'node:path';

const root = path.resolve(process.argv[2] ?? 'build/aiverse-web');
const seconds = Number(process.argv[3] ?? 90);
const query = process.argv[4] ?? 'map=0';
const types = { '.html': 'text/html', '.js': 'text/javascript', '.wasm': 'application/wasm', '.json': 'application/json' };
const server = http.createServer((req, res) => {
  const file = path.join(root, decodeURIComponent(new URL(req.url, 'http://x').pathname));
  if (!file.startsWith(root) || !fs.existsSync(file) || fs.statSync(file).isDirectory()) { res.writeHead(404); res.end(); return; }
  res.writeHead(200, { 'Content-Type': types[path.extname(file)] ?? 'application/octet-stream'  });
  fs.createReadStream(file).pipe(res);
});
await new Promise((r) => server.listen(0, '127.0.0.1', r));
const browser = await chromium.launch({
  args: ['--use-gl=angle', '--use-angle=swiftshader', '--enable-unsafe-swiftshader', '--ignore-gpu-blocklist'],
});
const [vw, vh] = (process.env.VIEWPORT ?? '1280x760').split('x').map(Number);   // a smaller canvas tells fill-bound from draw-bound
const page = await browser.newPage({ viewport: { width: vw, height: vh } });
const t0 = Date.now();
const stamp = () => `${((Date.now() - t0) / 1000).toFixed(1)}s`;
page.on('console', (m) => console.log(`${stamp()} [${m.type()}] ${m.text().slice(0, 200)}`));
page.on('pageerror', (e) => console.log(`${stamp()} pageerror ${e.message}`));
page.on('crash', () => console.log(`${stamp()} PAGE CRASHED`));
await page.addInitScript(() => { window.__frames = 0; const t = () => { window.__frames++; requestAnimationFrame(t); }; requestAnimationFrame(t); });
const cdp = await page.context().newCDPSession(page);
const scripts = new Map();
cdp.on('Debugger.scriptParsed', (s) => scripts.set(s.scriptId, s.url));
await cdp.send('Debugger.enable');
await page.goto(`http://127.0.0.1:${server.address().port}/index.html?${query}`);
const probe = () => Promise.race([page.evaluate(() => window.__frames), new Promise((r) => setTimeout(() => r(null), 15000))]);
// Self time by function over `ms` of the main thread (wasm functions are named with --profiling-funcs).
async function profile(ms) {
  await cdp.send('Profiler.enable');
  await cdp.send('Profiler.setSamplingInterval', { interval: 1000 });
  await cdp.send('Profiler.start');
  await new Promise((r) => setTimeout(r, ms));
  const { profile: p } = await cdp.send('Profiler.stop');
  const byId = new Map(p.nodes.map((n) => [n.id, n]));
  const parent = new Map();
  for (const n of p.nodes) for (const c of n.children ?? []) parent.set(c, n.id);
  const self = new Map(), total = new Map();
  const dt = p.timeDeltas ?? [];
  p.samples.forEach((id, i) => {
    const t = (dt[i + 1] ?? dt[i] ?? 0) / 1000;
    const name = (n) => `${n.callFrame.functionName || '(anonymous)'} ${path.basename(n.callFrame.url || '')}`;
    const n = byId.get(id);
    self.set(name(n), (self.get(name(n)) ?? 0) + t);
    const seen = new Set();
    for (let k = id; k !== undefined; k = parent.get(k)) {
      const nm = name(byId.get(k));
      if (!seen.has(nm)) { seen.add(nm); total.set(nm, (total.get(nm) ?? 0) + t); }
    }
  });
  const top = (m, label) => {
    console.log(`${stamp()} ${label} (ms over ${ms} ms):`);
    for (const [k, v] of [...m].sort((a, b) => b[1] - a[1]).slice(0, 45)) console.log(`  ${v.toFixed(0).padStart(7)}  ${k}`);
  };
  top(self, 'self time'); top(total, 'inclusive time');
}
// What the browser's processes (GPU process above all) spend their time on: complete trace events by thread and name.
async function gpuTrace(ms) {
  await browser.startTracing(page, { categories: ['gpu', 'gpu.service', 'disabled-by-default-gpu.service', 'toplevel', 'viz', 'cc'] });
  await new Promise((r) => setTimeout(r, ms));
  const trace = JSON.parse((await browser.stopTracing()).toString());
  const events = trace.traceEvents ?? trace;
  const threads = new Map();
  for (const e of events) if (e.ph === 'M' && e.name === 'thread_name') threads.set(`${e.pid}:${e.tid}`, e.args?.name ?? '?');
  const sum = new Map();
  for (const e of events) {
    if (e.ph !== 'X' || !e.dur) continue;
    const k = `${threads.get(`${e.pid}:${e.tid}`) ?? e.tid} | ${e.name}`;
    const s = sum.get(k) ?? { ms: 0, n: 0 };
    s.ms += e.dur / 1000; s.n++; sum.set(k, s);
  }
  console.log(`${stamp()} trace (ms over ${ms} ms, count):`);
  for (const [k, v] of [...sum].sort((a, b) => b[1].ms - a[1].ms).slice(0, 50)) console.log(`  ${v.ms.toFixed(0).padStart(7)} ${String(v.n).padStart(6)}  ${k}`);
}
let last = null, slow = 0;
for (let waited = 0; waited < seconds; waited += 5) {
  await new Promise((r) => setTimeout(r, 5000));
  const frames = await probe();
  console.log(`${stamp()} frames=${frames ?? 'NO ANSWER'}`);
  if (frames === null) {
    const paused = new Promise((r) => { cdp.once('Debugger.paused', r); setTimeout(() => r(null), 20000); });
    await cdp.send('Debugger.pause').catch((e) => console.log(`pause failed: ${e.message}`));
    const ev = await paused;
    if (!ev) { console.log(`${stamp()} main thread did not pause within 20 s (blocked outside JS/wasm, e.g. in a GPU call)`); break; }
    for (const f of ev.callFrames.slice(0, 40))
      console.log(`  ${f.functionName || '(anonymous)'}  ${path.basename(scripts.get(f.location.scriptId) ?? '')}:${f.location.lineNumber}`);
    await cdp.send('Debugger.resume').catch(() => {});
    break;
  }
  // under 1 frame a second for two probes in a row: the page crawls; profile it
  if (process.env.NO_PROFILE) { last = frames; continue; }
  if (last !== null && (process.env.FORCE_PROFILE || frames - last < 5) && ++slow >= 2) { await profile(25000); await gpuTrace(20000).catch((e) => console.log(`trace failed: ${e.message}`)); break; }
  if (last !== null && frames - last >= 5) slow = 0;
  last = frames;
}
await browser.close().catch(() => {});
server.close();
