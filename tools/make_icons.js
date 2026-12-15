#!/usr/bin/env node
/* Regenerates web/icons/*.png, web/favicon.ico and web/og-image.jpg from
 * web/favicon.svg + real gameplay render web/screenshots/gameplay-wide.webp.
 *   NODE_PATH=tests/e2e/node_modules node tools/make_icons.js
 */
const path = require('path');
const fs = require('fs');
const { chromium } = require('playwright');

const WEB = path.join(__dirname, '..', 'web');
const svg = fs.readFileSync(path.join(WEB, 'favicon.svg'), 'utf8');
const strokes = svg.match(/<g[\s\S]*<\/g>/)[0];
const defs = svg.match(/<defs>[\s\S]*<\/defs>/)[0];

// Full-bleed square (maskable: artwork kept inside the central 60% safe zone)
function square(maskable) {
    const s = maskable ? 0.62 : 0.88, o = (64 - 64 * s) / 2;
    return `<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64">${defs}
      <rect width="64" height="64" fill="url(#bg)"/>
      <g transform="translate(${o} ${o}) scale(${s})">${strokes}</g></svg>`;
}

// Composite OG preview directly over the real 3D gameplay screenshot!
const shotPath = path.join(WEB, 'screenshots', 'gameplay-wide.webp');
const shotB64 = fs.existsSync(shotPath)
    ? 'data:image/webp;base64,' + fs.readFileSync(shotPath).toString('base64')
    : '';

const og = `<!doctype html><html><head><meta charset="utf-8"><style>
  * { box-sizing: border-box; }
  body {
    margin: 0; width: 1200px; height: 630px; overflow: hidden; position: relative;
    font-family: system-ui, -apple-system, "Segoe UI", Roboto, Ubuntu, sans-serif;
    color: #f3efe6; background: #0c0e10;
  }
  .bg-img {
    position: absolute; inset: 0; width: 100%; height: 100%;
    object-fit: cover; object-position: 50% 48%;
    transform: scale(1.22) translate(9%, 3%);
    filter: contrast(1.08) saturate(1.10);
  }
  .scrim {
    position: absolute; inset: 0;
    background:
      linear-gradient(90deg, rgba(10, 12, 14, 0.96) 0%, rgba(10, 12, 14, 0.86) 42%, rgba(10, 12, 14, 0.16) 72%, rgba(10, 12, 14, 0.06) 100%),
      linear-gradient(180deg, rgba(10, 12, 14, 0.20) 0%, rgba(10, 12, 14, 0.36) 100%);
  }
  .top-rule { position: absolute; top: 0; left: 0; right: 0; height: 7px; background: #e9a229; }
  .wrap {
    position: absolute; left: 64px; top: 68px; bottom: 54px; width: 640px;
    display: flex; flex-direction: column;
  }
  .eyebrow {
    font: 700 17px/1 ui-monospace, Menlo, Consolas, monospace;
    letter-spacing: 0.16em; text-transform: uppercase;
    color: #f6ba49; margin-bottom: 20px;
  }
  .brand { display: flex; align-items: center; gap: 18px; margin-bottom: 24px; }
  .brand svg { width: 68px; height: 68px; flex: none; }
  h1 {
    font-size: 76px; line-height: 1; margin: 0; font-weight: 900; white-space: nowrap;
    letter-spacing: -0.035em; color: #f3efe6;
  }
  p {
    font-size: 27px; line-height: 1.42; margin: 0 0 34px;
    color: #d0cdc4; max-width: 34ch;
  }
  .chips { display: flex; gap: 10px; flex-wrap: nowrap; }
  .chip {
    font: 700 16px/1 ui-monospace, Menlo, Consolas, monospace;
    letter-spacing: 0.04em; text-transform: uppercase; white-space: nowrap;
    padding: 10px 14px; border-radius: 5px;
    border: 1px solid rgba(235, 228, 214, 0.26);
    background: rgba(14, 17, 20, 0.82); color: #f3efe6;
  }
  .chip.hi { border-color: #e9a229; background: rgba(233, 162, 41, 0.20); color: #f6ba49; }
  .url {
    margin-top: auto; white-space: nowrap;
    font: 700 21px/1 ui-monospace, Menlo, Consolas, monospace;
    color: #f6ba49; letter-spacing: 0.03em;
  }
</style></head><body>
  ${shotB64 ? `<img class="bg-img" src="${shotB64}" alt="">` : ''}
  <div class="scrim"></div>
  <div class="top-rule"></div>
  <div class="wrap">
    <div class="eyebrow">SIMULARE 3D · WEBASSEMBLY · WEBGL 2</div>
    <div class="brand">
      ${svg.replace('<svg ', '<svg width="72" height="72" ')}
      <h1>Tornada 3D</h1>
    </div>
    <p>Controlează o tornadă prin 10 sectoare EF0–EF5, sate 3D și nori supercell — direct în browser.</p>
    <div class="chips">
      <span class="chip hi">10 sectoare EF0–EF5</span>
      <span class="chip">Radar Doppler</span>
      <span class="chip">Clasament global</span>
    </div>
    <div class="url">tornado.micutu.com · gratuit, fără instalare</div>
  </div>
</body></html>`;

(async () => {
    const browser = await chromium.launch({ executablePath: process.env.CHROME || undefined });
    const page = await browser.newPage();
    const shots = [
        ['icons/icon-192.png', 192, square(false)], ['icons/icon-512.png', 512, square(false)],
        ['icons/maskable-512.png', 512, square(true)], ['icons/apple-touch-icon.png', 180, square(false)],
    ];
    for (const [file, size, art] of shots) {
        await page.setViewportSize({ width: size, height: size });
        await page.setContent(`<html><body style="margin:0">${art.replace('<svg ', `<svg width="${size}" height="${size}" `)}</body></html>`);
        await page.screenshot({ path: path.join(WEB, file), clip: { x: 0, y: 0, width: size, height: size } });
    }
    await page.setViewportSize({ width: 32, height: 32 });
    await page.setContent(`<html><body style="margin:0">${svg.replace('<svg ', '<svg width="32" height="32" ')}</body></html>`);
    const png = await page.screenshot({ clip: { x: 0, y: 0, width: 32, height: 32 }, omitBackground: true });
    const ico = Buffer.alloc(22);
    ico.writeUInt16LE(0, 0); ico.writeUInt16LE(1, 2); ico.writeUInt16LE(1, 4);
    ico.writeUInt8(32, 6); ico.writeUInt8(32, 7);
    ico.writeUInt16LE(1, 10); ico.writeUInt16LE(32, 12);
    ico.writeUInt32LE(png.length, 14); ico.writeUInt32LE(22, 18);
    fs.writeFileSync(path.join(WEB, 'favicon.ico'), Buffer.concat([ico, png]));

    await page.setViewportSize({ width: 1200, height: 630 });
    await page.setContent(og, { waitUntil: 'load' });
    await page.screenshot({ path: path.join(WEB, 'og-image.jpg'), type: 'jpeg', quality: 86 });
    await browser.close();
    console.log('icons + og-image written to web/');
})().catch(e => { console.error(e); process.exit(1); });
