// Draws a 16x16 sprite from assets/tiles.txt as a 192x192 PNG, for the page's icon.
import { crc32, deflateSync } from 'node:zlib';
import { fail, lines } from './art.mjs';

const SCALE = 12;
// Night sky, then Rudolph's antlers, fur, and nose.
const colors = [[0x00, 0x23, 0x7c], [0xf4, 0xe8, 0x9c], [0xb8, 0x66, 0x1c], [0xff, 0x2a, 0x1c]];

function chunk(type, data) {
  const body = Buffer.concat([Buffer.from(type), data]);
  const out = Buffer.alloc(body.length + 8);
  out.writeUInt32BE(data.length, 0);
  body.copy(out, 4);
  out.writeUInt32BE(crc32(body), body.length + 4);
  return out;
}

export function icon(sprite) {
  const all = lines('assets/tiles.txt');
  const at = all.indexOf(`sprite ${sprite}`);
  if (at < 0) fail(`assets/tiles.txt: no sprite called "${sprite}"`);
  const rows = all.slice(at + 1, at + 17).flatMap((row) => {
    const line = Buffer.from([0, ...[...row].flatMap((c) => Array(SCALE).fill(Number(c) || 0))]);
    return Array(SCALE).fill(line);
  });
  const header = Buffer.alloc(13);
  header.writeUInt32BE(16 * SCALE, 0);
  header.writeUInt32BE(16 * SCALE, 4);
  header.set([8, 3], 8);  // 8 bits per pixel, palette colors
  return Buffer.concat([
    Buffer.from([0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a]),
    chunk('IHDR', header), chunk('PLTE', Buffer.from(colors.flat())),
    chunk('IDAT', deflateSync(Buffer.concat(rows))), chunk('IEND', Buffer.alloc(0)),
  ]);
}
