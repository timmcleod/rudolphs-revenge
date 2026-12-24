// Shared helpers for the text-based asset files.
import { readFileSync, readdirSync } from 'node:fs';

export const fail = (msg) => { throw new Error(msg); };
export const lines = (path) => readFileSync(path, 'utf8').split('\n').map((l) => l.trim());

// Two-bit-per-pixel NES tile from rows of "." and digits 1-3.
export function tile(pixels, x, y) {
  const out = new Uint8Array(16);
  for (let r = 0; r < 8; r++) for (let c = 0; c < 8; c++) {
    const v = Number(pixels[y + r][x + c]) || 0;
    out[r] |= (v & 1) << (7 - c);
    out[r + 8] |= (v >> 1) << (7 - c);
  }
  return out;
}

export const cArray = (name, data) => `const unsigned char ${name}[${data.length}] = {\n${
  data.map((v, i) => v + (i % 16 === 15 ? ',\n' : ',')).join('')}\n};\n`;

// Songs are numbered from 1 in this order; 0 is silence.
export const songNames = () => readdirSync('songs').filter((f) => /^[a-z0-9_]+\.txt$/.test(f)).sort().map((f) => f.slice(0, -4));
export const songNumber = (name, where) => {
  const n = ['none', ...songNames()].indexOf(name);
  return n < 0 ? fail(`${where}: no song called "${name}"`) : n;
};
