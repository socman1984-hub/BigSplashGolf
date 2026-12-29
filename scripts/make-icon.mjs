// The game's icon (unreal/OpenTeeGolf/Build/Windows/Application.ico): the website's logo
// (docs/img/logo.svg) on a green tile. Run it again if the logo changes:
//   node scripts/make-icon.mjs [preview.png]
// Needs sharp (it comes with the optional voice packages: npm install).
import fs from 'node:fs';
import path from 'node:path';
import { fileURLToPath } from 'node:url';
import sharp from 'sharp';

const ROOT = path.join(path.dirname(fileURLToPath(import.meta.url)), '..');
const logo = fs.readFileSync(path.join(ROOT, 'docs', 'img', 'logo.svg'), 'utf8');
const art = logo.slice(logo.indexOf('>') + 1, logo.lastIndexOf('</svg>'));
const SIZES = [16, 24, 32, 48, 64, 128, 256];

// (the logo fills more of the small ones, where the taskbar and window title draw it)
const tile = (size) => {
  const w = size <= 32 ? 62 : 70, x = 32 - w / 2, y = 33 - w / 2;   // (the logo's middle is 32, 33)
  return Buffer.from(`<svg xmlns="http://www.w3.org/2000/svg" width="${size}" height="${size}" viewBox="${x} ${y} ${w} ${w}">
<rect x="${x}" y="${y}" width="${w}" height="${w}" rx="${w * 0.18}" fill="#174a2b"/>${art}</svg>`);
};
const pngs = await Promise.all(SIZES.map((s) => sharp(tile(s)).png().toBuffer()));

// An .ico: a header, an entry a picture (its size, where it is), then the pictures as PNG
const head = Buffer.alloc(6 + 16 * SIZES.length);
head.writeUInt16LE(1, 2);
head.writeUInt16LE(SIZES.length, 4);
let at = head.length;
SIZES.forEach((s, i) => {
  const o = 6 + 16 * i;
  head[o] = head[o + 1] = s % 256;   // (256 is written 0)
  head.writeUInt16LE(1, o + 4);
  head.writeUInt16LE(32, o + 6);
  head.writeUInt32LE(pngs[i].length, o + 8);
  head.writeUInt32LE(at, o + 12);
  at += pngs[i].length;
});
const out = path.join(ROOT, 'unreal', 'OpenTeeGolf', 'Build', 'Windows', 'Application.ico');
fs.writeFileSync(out, Buffer.concat([head, ...pngs]));
console.log(`${path.relative(ROOT, out)}: ${SIZES.join(', ')} px, ${at} bytes`);
if (process.argv[2]) fs.writeFileSync(process.argv[2], pngs.at(-1));
