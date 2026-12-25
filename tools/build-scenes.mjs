// Turns scenes/*.txt, assets/font.txt, and assets/portraits/*.txt into
// build/scenes.h, build/scene_ids.h, and build/chr.bin (all graphics banks).
import { existsSync, readFileSync, readdirSync, writeFileSync } from 'node:fs';
import { cArray, fail, lines, songNumber, tile } from './art.mjs';

const WIDTH = 26, ROWS = 4;
const END = 0, BLACK = 1, RADIO = 2, SPEAKER = 3, FACE = 4, SHOT = 5, MUSIC = 6, ROLL = 7, LINE = 10, PAGE = 12;
const KB = 1024;
const chr = new Uint8Array(256 * KB);
chr.set(readFileSync('build/tiles.chr'), 0);   // banks 0-7: the game
chr.set(readFileSync('build/pages.chr'), 251 * KB); // banks 251-255: a page of sprites per level
const FONT_BANK = 8;
let nextBank = 10;

// --- Font ---
const glyphs = [];
for (const line of lines('assets/font.txt')) {
  if (/^(char|piece) \S/.test(line)) glyphs.push({ line, pixels: [] });
  else if (/^[.123]{8}$/.test(line)) (glyphs.at(-1) ?? fail('font.txt: pixels before a name')).pixels.push(line);
  else if (line && !line.startsWith('; ')) fail(`font.txt: can't read "${line}"`);
}
if (glyphs.length > 128) fail('font.txt: more than 128 tiles');
const ids = [`#define FONT_BANK ${FONT_BANK}`];
glyphs.forEach((g, i) => {
  const [kind, name] = g.line.split(' ');
  if (g.pixels.length !== 8) fail(`font.txt: "${g.line}" needs 8 rows of 8`);
  if (kind === 'char' && (name === 'space' ? ' ' : name) !== String.fromCharCode(32 + i)) fail(`font.txt: "${name}" is out of order`);
  if (kind === 'piece') ids.push(`#define TILE_${name} ${i}`);
  chr.set(tile(g.pixels, 0, 0), FONT_BANK * KB + i * 16);
});

// --- Portraits ---
const portraits = {};
function portrait(name) {
  if (portraits[name]) return portraits[name];
  const path = `assets/portraits/${name}.txt`;
  if (!existsSync(path)) fail(`no portrait at ${path}`);
  const p = { closed: [], open: [] };
  let part;
  for (const line of lines(path)) {
    if (!line || line.startsWith(';')) continue;
    const palette = line.match(/^(colors|lower)((?:\s+[0-9A-Fa-f]{2}){3})$/);
    if (palette) p[palette[1]] = palette[2].trim().split(/\s+/).map((c) => parseInt(c, 16));
    else if (line === 'closed' || line === 'open') part = p[line];
    else if (part && /^[.123]{64}$/.test(line)) part.push(line);
    else fail(`${path}: can't read "${line}"`);
  }
  if (p.colors?.length !== 3 || p.closed.length !== 64 || p.open.length !== 64)
    fail(`${path}: needs 3 colors and two 64x64 pictures, "closed" and "open"`);
  return portraits[name] = p;
}
const faceTiles = (pixels) => {
  const out = new Uint8Array(KB);
  for (let i = 0; i < 64; i++) out.set(tile(pixels, (i % 8) * 8, (i >> 3) * 8), i * 16);
  return out;
};
const radios = [];
function radio(left, right) {
  const key = `${left} ${right}`;
  const known = radios.findIndex((r) => r.key === key);
  if (known >= 0) return known;
  if (nextBank + 6 > 250) fail('out of graphics banks for portraits');
  const [l, r] = [portrait(left), portrait(right)];
  [[l.closed, r.closed], [l.open, r.closed], [l.closed, r.open]].flat()
    .forEach((face, i) => chr.set(faceTiles(face), (nextBank + i) * KB));
  if (l.lower && r.lower) fail(`${left} and ${right} both have "lower" colors; only one can`);
  radios.push({
    key, bank: nextBank, lower: l.lower ? 1 : r.lower ? 2 : 0,
    colors: [0x0F, ...l.colors, 0x0F, ...r.colors, 0x0F, ...(l.lower ?? r.lower ?? [0x0F, 0x0F, 0x0F])],
  });
  nextBank += 6;
  return radios.length - 1;
}

// --- Scripts ---
const text = (s, where) => [...s].map((ch) => {
  const code = ch.charCodeAt(0);
  if (code < 32 || code > 126) fail(`${where}: the font has no "${ch}"`);
  return code;
});
const tidy = (s) => s.replace(/[‘’]/g, "'").replace(/[“”]/g, '"').replace(/…/g, '...').replace(/\s*[—–]\s*/g, ' - ');

function wrap(words, where) {
  const out = [''];
  for (const w of words.split(/\s+/).filter(Boolean)) {
    if (w.length > WIDTH) fail(`${where}: "${w}" is longer than ${WIDTH} letters`);
    if (!out.at(-1)) out[out.length - 1] = w;
    else if (out.at(-1).length + 1 + w.length <= WIDTH) out[out.length - 1] += ` ${w}`;
    else out.push(w);
  }
  return out;
}

function compile(file) {
  const out = [];
  let mode, people = [], page = [], talking = -1;
  const pages = (rows, where) => {
    for (let i = 0; i < rows.length; i += ROWS) {
      rows.slice(i, i + ROWS).forEach((r, n) => { if (n) out.push(LINE); out.push(...text(r, where)); });
      out.push(PAGE);
    }
  };
  const flush = (where) => {
    if (page.length > ROWS) fail(`${where}: a black page holds ${ROWS} lines`);
    pages(page.map((l) => ' '.repeat((WIDTH - l.length) >> 1) + l), where);
    page = [];
  };
  lines(`scenes/${file}`).forEach((raw, n) => {
    const line = tidy(raw), where = `scenes/${file} line ${n + 1}`;
    if (line.startsWith(';')) return;
    if (mode === 'roll' && !line.startsWith('[')) {
      if (line.length > WIDTH) fail(`${where}: longer than ${WIDTH} letters`);
      out.push(...text((' '.repeat((WIDTH - line.length) >> 1) + line).padEnd(WIDTH), where));
      return;
    }
    if (!line) return flush(where);
    if (line.startsWith('[')) {
      flush(where);
      const [cmd, ...args] = line.replace(/^\[|\]$/g, '').split(/\s+/);
      if (cmd === 'black' && !args.length) { mode = 'black'; out.push(BLACK); }
      else if (cmd === 'roll' && !args.length) { mode = 'roll'; out.push(ROLL); }
      else if (cmd === 'music' && args.length === 1) out.push(MUSIC, songNumber(args[0], where));
      else if (cmd === 'shot' && !args.length) { mode = ''; out.push(SHOT); }
      else if ((cmd === 'radio' || cmd === 'face') && args.length === 2) {
        mode = 'radio'; people = args.map((a) => a.split('_')[0]); talking = -1;
        out.push(cmd === 'radio' ? RADIO : FACE, radio(...args));
      } else fail(`${where}: can't read ${line}`);
    } else if (mode === 'black') {
      if (line.length > WIDTH) fail(`${where}: longer than ${WIDTH} letters`);
      page.push(line);
    } else if (mode === 'radio') {
      const [, name, words] = line.match(/^([^:\s]+):\s*(.+)$/) ?? fail(`${where}: expected "NAME: words"`);
      const who = people.indexOf(name.toLowerCase());
      if (who < 0) fail(`${where}: ${name} is not on this radio call`);
      if (who !== talking) out.push(SPEAKER, who, name.length, ...text(name.toUpperCase(), where));
      talking = who;
      pages(wrap(words, where), where);
    } else fail(`${where}: after a command, expected [black], [radio left right], or [face left right]`);
  });
  flush(`scenes/${file}`);
  out.push(END);
  return out;
}

const names = readdirSync('scenes').filter((f) => f.endsWith('.txt')).sort().map((f) => f.slice(0, -4));
for (const n of names) if (!/^[a-z][a-z0-9_]*$/.test(n)) fail(`scenes/${n}.txt: use lowercase letters, digits, and _ in the name`);
radio('kringle', 'rudolph'); // also used by the title screen
const scripts = names.map((n) => compile(`${n}.txt`));
const size = scripts.reduce((sum, s) => sum + s.length, 0);
const SCENE_BANKS = [1, 7, 8];                 // see nes.cfg
let slot = 0, used = 0;
const banks = scripts.map((s) => {
  if (used + s.length > 8 * KB) { slot++; used = 0; }
  if (slot >= SCENE_BANKS.length) fail('out of scene banks; add one to nes.cfg');
  used += s.length;
  return SCENE_BANKS[slot];
});

const note = '/* Generated by tools/build-scenes.mjs. Do not edit. */\n';
writeFileSync('build/chr.bin', chr);
writeFileSync('build/scene_ids.h', note + `${ids[0]}\n` + names.map((n, i) => `#define SCENE_ID_${n.toUpperCase()} ${i}\n`).join(''));
writeFileSync('build/scenes.h', `${note}${ids.slice(1).join('\n')}
#define SCENE_END ${END}
#define SCENE_BLACK ${BLACK}
#define SCENE_RADIO ${RADIO}
#define SCENE_SPEAKER ${SPEAKER}
#define SCENE_FACE ${FACE}
#define SCENE_SHOT ${SHOT}
#define SCENE_MUSIC ${MUSIC}
#define SCENE_ROLL ${ROLL}
#define TITLE_RADIO ${radio('kringle', 'rudolph')}
#define SCENE_LINE ${LINE}
#define SCENE_PAGE ${PAGE}
${cArray('radio_banks', radios.length ? radios.map((r) => r.bank) : [0])}${
  cArray('radio_lower', radios.length ? radios.map((r) => r.lower) : [0])}${
  cArray('radio_colors', radios.length ? radios.flatMap((r) => r.colors) : [0])}
${scripts.map((s, i) => `#pragma rodata-name (push, "SCENES${banks[i]}")\n${cArray(`scene_${names[i]}`, s)}#pragma rodata-name (pop)\n`).join('')}
${cArray('scene_banks', banks)}static const unsigned char * const scene_list[${names.length}] = { ${names.map((n) => `scene_${n}`).join(', ')} };
`);
console.log(`Scenes: ${names.length}, ${size} of ${SCENE_BANKS.length * 8 * KB} bytes. Graphics: ${nextBank} of 256 KB.`);
