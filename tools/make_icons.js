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
    object-fit: cover; object-position: 50% 62%;
    transform: scale(1.32) translate(5%, -3%);
    filter: contrast(1.08) saturate(1.10);
  }
  .scrim {
    position: absolute; inset: 0;
    background:
      linear-gradient(90deg, rgba(8, 10, 13, 0.88) 0%, rgba(8, 10, 13, 0.68) 42%, rgba(8, 10, 13, 0.08) 72%, rgba(8, 10, 13, 0.0) 100%),
      linear-gradient(180deg, rgba(8, 10, 13, 0.12) 0%, rgba(8, 10, 13, 0.42) 100%);
  }
  .wrap {
    position: absolute; left: 68px; top: 82px; bottom: 58px; width: 680px;
    display: flex; flex-direction: column;
  }
  h1 {
    font-size: 82px; line-height: 0.98; margin: 0 0 22px; font-weight: 900; white-space: nowrap;
    letter-spacing: -0.038em; color: #ffffff;
    text-shadow: 0 4px 24px rgba(0, 0, 0, 0.72);
  }
  p {
    font-size: 27px; line-height: 1.42; margin: 0 0 34px;
    color: rgba(243, 241, 236, 0.88); max-width: 33ch;
    text-shadow: 0 2px 12px rgba(0, 0, 0, 0.72);
  }
  .meta {
    display: flex; gap: 14px; align-items: center; flex-wrap: nowrap; white-space: nowrap;
    font: 600 17px/1 system-ui, -apple-system, "Segoe UI", Roboto, sans-serif;
    color: rgba(243, 241, 236, 0.82);
    border-left: 3px solid #e6a336; padding-left: 16px;
  }
  .url {
    margin-top: auto; white-space: nowrap;
    font: 600 21px/1 ui-monospace, Menlo, Consolas, monospace;
    color: rgba(243, 241, 236, 0.86); letter-spacing: 0.02em;
  }
</style></head><body>
  ${shotB64 ? `<img class="bg-img" src="${shotB64}" alt="">` : ''}
  <div class="scrim"></div>
  <div class="wrap">
    <h1>Tornada 3D</h1>
    <p>Controlează o tornadă prin 10 sectoare EF0–EF5, sate 3D și nori supercell — direct în browser.</p>
    <div class="meta">
      <span>10 sectoare EF0–EF5</span>
      <span>·</span>
      <span>Radar Doppler</span>
      <span>·</span>
      <span>WebGL 2 / WASM</span>
    </div>
    <div class="url">tornado.micutu.com</div>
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
