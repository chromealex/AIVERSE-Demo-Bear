// Icons of the planning panel (docs/construction.js `paths`, stroked as in docs/style.css #plans svg), rendered
// to PNG for the RmlUi HUD: taiga/ui/plan<i>.png (normal) and plan<i>_on.png (pressed). Needs Playwright's
// Chromium. Run: node tools/aiverse/make_icons.mjs
import {readFileSync, writeFileSync, mkdirSync} from 'node:fs'
import {createRequire} from 'node:module'
const require = createRequire(import.meta.url)
const {chromium} = require('playwright')

const root = new URL('../../', import.meta.url)
const source = readFileSync(new URL('docs/construction.js', root), 'utf8')
const paths = JSON.parse(source.match(/const paths=(\[[\s\S]*?\])\n/)[1].replace(/'/g, '"'))
const out = new URL('taiga/ui/', root)
mkdirSync(out, {recursive: true})

const browser = await chromium.launch()
const page = await browser.newPage({viewport: {width: 132, height: 110}, deviceScaleFactor: 1})
for (const [i, d] of paths.entries()) {
  for (const [suffix, color] of [['', '#e3d8b8'], ['_on', '#ffdc91']]) {
    await page.setContent(`<html><body style="margin:0;background:transparent">
      <svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 48 40" width="132" height="110">
      <path d="${d}" fill="none" stroke="${color}" stroke-width="1.55" stroke-linecap="round" stroke-linejoin="round"/></svg></body></html>`)
    const png = await page.locator('svg').screenshot({omitBackground: true})
    writeFileSync(new URL(`plan${i}${suffix}.png`, out), png)
  }
}
// The panel's small buttons (docs/index.html #leftTurn, #rightTurn, #closePlan), 24 x 24 view box.
const small = {turn_left: ['M3 5v6h6M3 11a9 9 0 1 1 2 7', '#fffaed'], turn_right: ['M21 5v6h-6m6 0a9 9 0 1 0-2 7', '#fffaed'],
               close: ['M6 6l12 12M6 18 18 6', '#fffaed'], close_dark: ['M6 6l12 12M6 18 18 6', '#2b2419']}
await page.setViewportSize({width: 72, height: 72})
for (const [name, [d, color]] of Object.entries(small)) {
  await page.setContent(`<html><body style="margin:0;background:transparent">
    <svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" width="72" height="72">
    <path d="${d}" fill="none" stroke="${color}" stroke-width="1.8" stroke-linecap="round" stroke-linejoin="round"/></svg></body></html>`)
  writeFileSync(new URL(`${name}.png`, out), await page.locator('svg').screenshot({omitBackground: true}))
}
// The bear on the field book map (atlas.js drawMap arrow), pointing up.
await page.setContent(`<html><body style="margin:0;background:transparent">
  <svg xmlns="http://www.w3.org/2000/svg" viewBox="-20 -24 40 44" width="72" height="72">
  <path d="M0 -20 14 15 0 9 -14 15Z" fill="#fffdf1" stroke="#10231d" stroke-width="1.5"/></svg></body></html>`)
writeFileSync(new URL('arrow_dark.png', out), await page.locator('svg').screenshot({omitBackground: true}))
await browser.close()
console.log(`taiga/ui: ${paths.length * 2} plan icons, ${Object.keys(small).length} buttons`)
