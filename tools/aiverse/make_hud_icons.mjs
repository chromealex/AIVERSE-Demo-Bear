// Rasterizes the HUD icons of the three.js original (docs/index.html at 4f903fe: inline SVG strokes, style.css
// svg{fill:none; stroke:currentColor; stroke-linecap/linejoin:round}) into taiga/ui/icons/*.png for the RmlUi HUD.
// Usage: node tools/aiverse/make_hud_icons.mjs   (needs Playwright with Chromium)
import { createRequire } from 'node:module';
const { chromium } = createRequire(import.meta.url)('playwright');
import { fileURLToPath } from 'node:url';
import path from 'node:path';

const out = path.join(path.dirname(fileURLToPath(import.meta.url)), '../../taiga/ui/icons');
const cream = '#fff4db', gold = '#ffdd9e';
// [name, viewBox, paths, colour, stroke width (in viewBox units at the original's CSS size), size px]
const icons = [
  ['brand', '0 0 42 38', ['M1 32 12 13l4 7L25 4l16 28H1Zm9 0 9-16m-3 16 6-10 3 5 4-7 7 12M4 27l4 5'], '#ffdd9e', 1.68, 84],
  ['satiety', '0 0 24 24', ['M5 10c-3-4 1-7 3-4m8 0c2-3 6 0 3 4m-14 0C6 3 18 3 19 10c4 11-18 11-14 0ZM10 13l2 2 2-2z', 'M9 10h.2M15 10h.2'], cream, 1.55, 48],
  ['fish', '0 0 28 20', ['M2 4l6 5q9-9 18 1-9 10-18 1l-6 5ZM19 7q-2 3 0 6M22 10h.2'], '#ffdfaa', 1.55, 56],
  ['game', '0 0 24 24', ['M7 17q-3-5 2-6C3 0 9-1 11 9c2-12 8-8 3 1 4-1 7 3 6 6-1 5-12 5-13 1ZM16 14h.2'], '#ffdfaa', 1.55, 48],
  ['journal', '0 0 32 32', ['M5 5c5 0 8 .5 11 3 3-2.5 6-3 11-3v20c-4-.5-8 0-11 2-3-2-7-2.5-11-2ZM16 8v19M8.5 10l4 1m-4 3 4 1m7-4 4-1m-4 5 4-1'], gold, 1.55, 66],
  ['mouse', '0 0 24 24', ['M12 6v4'], cream, 1.68, 40, '<rect x="5" y="2" width="14" height="20" rx="7"/>'],
  ['pause', '0 0 24 24', ['M8.6 5.5v13m6.8-13v13'], cream, 3.3, 48],
  ['menu', '0 0 24 24', ['M2 5h20v14H2ZM3 9h18M3 15h18'], cream, 1.68, 48],
  // touch buttons (game.json topDown.buttons): #sprint, #swat of index.html; the act / call paw and voice marks
  ['run', '0 0 24 24', ['m5 17 7-6 7 6M5 10l7-6 7 6'], '#2a2116', 2.4, 64],
  ['swat', '0 0 24 24', ['M3 19Q7 7 11 4Q6 13 3 19ZM8 21Q12 8 17 3Q13 11 8 21ZM15 20Q18 10 22 6Q18 14 15 20Z'], '#2a2116', 1.8, 64],
  ['act', '0 0 24 24', ['M7.5 16c0-3 2-5.5 4.5-5.5s4.5 2.5 4.5 5.5-2 3.5-4.5 3.5-4.5-.5-4.5-3.5ZM5.5 9.5h.2M9.5 5.5h.2M14.5 5.5h.2M18.5 9.5h.2'], '#2a2116', 2.6, 64],
  // the weather preview's play button (main.js winterScene #snowReplay: ▶ / Ⅱ / ↻)
  ['wplay', '0 0 24 24', ['M8 5.5v13l10.5-6.5Z'], '#251c10', 2, 40],
  ['wpause', '0 0 24 24', ['M8.6 5.5v13m6.8-13v13'], '#251c10', 3.3, 40],
  ['wreplay', '0 0 24 24', ['M5 12a7 7 0 1 0 2.1-5M6.5 3.5v4h4'], '#251c10', 2.2, 40],
  ['call', '0 0 24 24', ['M3 10v4h4l5 4V6L7 10H3ZM15.5 9q2 3 0 6M18.5 6q4 6 0 12'], '#2a2116', 2, 64],
];

const browser = await chromium.launch();
const page = await browser.newPage({ deviceScaleFactor: 1 });
for (const [name, box, paths, colour, width, size, extra = ''] of icons) {
  const [, , w, h] = box.split(' ').map(Number);
  const px = Math.round(size * h / Math.max(w, h)), pw = Math.round(size * w / Math.max(w, h));
  const svg = `<svg xmlns="http://www.w3.org/2000/svg" viewBox="${box}" width="${pw}" height="${px}" fill="none" stroke="${colour}"
    stroke-width="${width}" stroke-linecap="round" stroke-linejoin="round">${extra}${paths.map(d => `<path d="${d}"/>`).join('')}</svg>`;
  await page.setContent(`<html><body style="margin:0;background:transparent">${svg}</body></html>`);
  await page.locator('svg').screenshot({ path: path.join(out, `${name}.png`), omitBackground: true });
}
await browser.close();
console.log('icons:', icons.map(i => i[0]).join(' '));
