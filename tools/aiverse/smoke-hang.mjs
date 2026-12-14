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
const page = await browser.newPage({ viewport: { width: 1280, height: 760 } });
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
let stuck = 0;
for (let waited = 0; waited < seconds; waited += 5) {
  await new Promise((r) => setTimeout(r, 5000));
  const frames = await probe();
  console.log(`${stamp()} frames=${frames ?? 'NO ANSWER'}`);
  if (frames !== null) { stuck = 0; continue; }
  if (++stuck < 2) continue;
  for (let i = 0; i < 3; i++) {
    const paused = new Promise((r) => { cdp.once('Debugger.paused', r); setTimeout(() => r(null), 20000); });
    await cdp.send('Debugger.pause').catch((e) => console.log(`pause failed: ${e.message}`));
    const ev = await paused;
    if (!ev) { console.log(`${stamp()} main thread did not pause within 20 s (blocked outside JS/wasm, e.g. in a GPU call)`); break; }
    console.log(`${stamp()} stack ${i + 1}:`);
    for (const f of ev.callFrames.slice(0, 40))
      console.log(`  ${f.functionName || '(anonymous)'}  ${path.basename(scripts.get(f.location.scriptId) ?? '')}:${f.location.lineNumber}:${f.location.columnNumber ?? 0}`);
    await cdp.send('Debugger.resume').catch(() => {});
    await new Promise((r) => setTimeout(r, 2000));
  }
  break;
}
await browser.close().catch(() => {});
server.close();
