// node render.js <svg> <out.png> <widthPx> [background]
const { chromium } = require('playwright');
const fs = require('fs');
(async () => {
  const [svgPath, outPath, widthArg, bg] = process.argv.slice(2);
  const svg = fs.readFileSync(svgPath, 'utf8');
  const vb = svg.match(/viewBox="([^"]+)"/)[1].split(/\s+/).map(Number);
  const w = parseInt(widthArg, 10), h = Math.round(w * vb[3] / vb[2]);
  const browser = await chromium.launch();
  const page = await browser.newPage({ viewport: { width: w, height: h }, deviceScaleFactor: 1 });
  const inner = svg.replace(/ width="\d+" height="\d+"/, ` width="${w}" height="${h}"`);
  await page.setContent(`<html><body style="margin:0;background:${bg || 'transparent'}">${inner}</body></html>`);
  await page.screenshot({ path: outPath, omitBackground: !bg, clip: { x: 0, y: 0, width: w, height: h } });
  await browser.close();
})();
