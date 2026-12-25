// Turns assets/tiles.txt and levels/*.txt into build/tiles.chr, assets.h
// (names and sizes), assets_data.h (the data), and area_scenes.h.
import { mkdirSync, readdirSync, writeFileSync } from 'node:fs';
import { cArray, fail, lines as allLines, songNumber, tile } from './art.mjs';

const ROWS = 15, MAX_GUARDS = 8, MAX_LIGHTS = 3, MAX_JETS = 3, MAX_FOES = 4, MAX_GATES = 2, NO_SCENE = 255;
const BOSSES = ['silverbell', 'bauble', 'punchline', 'walnut', 'soot', 'whisper', 'tinsel', 'krampus', 'santa'];
const THEMES = ['outdoors', 'factory', 'tunnel', 'hq', 'assembly', 'rooftop']; // palettes are in src/level.c
const LEVEL_BANKS = [0, 3, 4, 5]; // see nes.cfg
const lines = (path) => allLines(path).filter((l) => !l.startsWith(';'));

// --- Graphics ---
// Sprites that only one level needs share the last 64 tiles, one page per level.
const PAGES = 5, PAGE_AT = 192, PAGE_BANK = 251;
const art = [];
let page = 0;
for (const line of lines('assets/tiles.txt')) {
  if (!line) continue;
  if (/^[.123]+$/.test(line)) art.at(-1).pixels.push(line);
  else if (line.startsWith('page ')) page = +line.slice(5);
  else {
    const [kind, name, a, b] = line.split(' ');
    art.push({ kind, name, a, b, page, pixels: [] });
  }
}
const chr = new Uint8Array(8192);
const pages = new Uint8Array(PAGES * 1024), pageNext = Array(PAGES + 1).fill(0);
const next = { bg: 0, sprite: 256 };
const add = (bank, data, page) => {
  if (page) {
    if (page > PAGES || pageNext[page] >= 64) fail(`too many tiles on sprite page ${page}`);
    pages.set(data, (page - 1) * 1024 + pageNext[page] * 16);
    return PAGE_AT + pageNext[page]++;
  }
  if (next[bank] >= (bank === 'bg' ? 256 : 256 + PAGE_AT)) fail(`too many ${bank} tiles`);
  chr.set(data, next[bank] * 16);
  return next[bank]++ & 255;
};
const sizes = { bg: [16, 16], sprite: [16, 16], half: [16, 8], icon: [8, 8] };
const defines = [], metaTiles = [], metaPalette = [], metaSolid = [], metaIndex = {};
for (const a of art) {
  const [w, h] = a.kind === 'glyph' ? [8, a.a.length * 8] : sizes[a.kind] ?? fail(`tiles.txt: unknown kind "${a.kind}"`);
  if (!a.pixels.length) a.pixels = Array(h).fill('.'.repeat(w));
  if (a.pixels.length !== h || a.pixels.some((p) => p.length !== w)) fail(`${a.kind} ${a.name}: expected ${w}x${h} pixels`);
  const ids = [];
  for (let y = 0; y < h; y += 8) for (let x = 0; x < w; x += 8) ids.push(add(a.kind === 'bg' ? 'bg' : 'sprite', tile(a.pixels, x, y), a.page));
  if (a.kind === 'bg') {
    metaIndex[a.name] = metaPalette.length;
    metaTiles.push(...ids);
    metaPalette.push(+a.a);
    metaSolid.push(+a.b);
  } else defines.push(`#define SPR_${a.name} ${ids[0]}`);
}
if (metaPalette.length > 64) fail('more than 64 level tiles');
if (metaIndex.cagebottom !== metaPalette.length - 1 || metaIndex.cagetop !== metaPalette.length - 2) fail('the cage must be the last two level tiles');

// --- Levels ---
const legend = {
  '.': 'sky', '#': 'snow', '=': 'deck', K: 'crate', H: 'hazard', W: 'window', '*': 'star', T: 'tree', f: 'fence',
  l: 'lamp', d: 'dish', X: 'brace', '~': 'water', C: 'cagetop', c: 'cagebottom', S: 'sky', E: 'sky', L: 'sky', B: 'sky', A: 'sky', N: 'sky', I: 'sky',
  '>': 'beltright', '<': 'beltleft', P: 'pipe', G: 'gear', R: 'rocket', J: 'valve',
  o: 'rock', Y: 'timber', i: 'lantern', s: 'server', m: 'screen', r: 'rack',
};
function readArea(file) {
  const bad = (msg) => fail(`levels/${file}: ${msg}`);
  const scenes = {}, chunks = [[]];
  for (const line of lines(`levels/${file}`)) {
    if (line.startsWith('@')) {
      const [cmd, ...args] = line.slice(1).split(/\s+/);
      if (!['theme', 'music', 'intro', 'boss', 'outro'].includes(cmd)) bad(`can't read "${line}"`);
      scenes[cmd] = args;
    } else if (line) chunks.at(-1).push(line);
    else if (chunks.at(-1).length) chunks.push([]);
  }
  const grid = Array(ROWS).fill('');
  chunks.filter((c) => c.length).forEach((c, n) => {
    const w = c[0].length;
    if (c.length > ROWS || c.some((r) => r.length !== w)) bad(`chunk ${n + 1}: rows must be equally wide, at most ${ROWS} of them`);
    for (let r = 0; r < ROWS; r++) grid[r] += r < ROWS - c.length ? '.'.repeat(w) : c[r - ROWS + c.length];
  });
  // Columns come in pairs for coloring, and must fit in a byte with room to scroll.
  const cols = grid[0].length;
  if (cols % 2 || cols < 48 || cols > 230) bad(`${cols} columns wide; need an even 48-230`);
  const solid = (c, r) => metaSolid[metaIndex[legend[grid[r]?.[c]] ?? bad(`unknown character "${grid[r]?.[c]}"`)]];
  const found = { S: [], E: [], L: [], J: [], B: [], C: [], A: [], N: [], I: [] }, data = [];
  for (let c = 0; c < cols; c++) {
    for (let r = 0; r < ROWS; r++) {
      const ch = grid[r][c];
      let name = legend[ch] ?? bad(`unknown character "${ch}"`);
      found[ch]?.push([c, r]);
      if ('ELJBAI'.includes(ch) && !solid(c, r + 1)) bad(`"${ch}" at column ${c + 1} has no floor under it`);
      if (ch === '#' && r && grid[r - 1][c] === '#') name = 'dirt';
      data.push(metaIndex[name]);
    }
    data.push(0); // pad each column to 16 bytes so lookups are shifts
  }
  for (const [ch, what] of [['S', 'start'], ['B', 'boss'], ['C', 'cage']]) if (found[ch].length !== (ch === 'C' && scenes.boss?.[0] === 'santa' ? 0 : 1)) bad(`needs exactly one ${what} (${ch})`);
  if (found.S[0][0] > 7) bad('the start (S) must be in the first 8 columns');
  if (found.E.length > MAX_GUARDS || found.L.length > MAX_LIGHTS || found.J.length > MAX_JETS) bad(`at most ${MAX_GUARDS} guards (E), ${MAX_LIGHTS} searchlights (L), and ${MAX_JETS} steam jets (J)`);
  for (const [c, r] of found.L) for (let i = -3; i <= 4; i++) if (solid(c + i, r) || !solid(c + i, r + 1)) bad(`the searchlight at column ${c + 1} needs flat floor from 3 tiles left to 4 right`);
  const [bc, br] = found.B[0];
  if (bc < cols - 15 || bc > cols - 4) bad('the boss (B) must be inside the last 16 columns, away from the cage');
  for (let c = cols - 16; c < cols - 1; c++) if (solid(c, br) || solid(c, br - 1) || !solid(c, br + 1)) bad('the last 16 columns need a flat, open floor');
  for (const [c] of [...found.E, ...found.L, ...found.J, ...found.A]) if (c >= cols - 17) bad('no guards, searchlights, jets, or armor in the boss arena');
  if (found.N.length > MAX_FOES || found.I.length > MAX_GATES) bad(`at most ${MAX_FOES} special enemies (N) and ${MAX_GATES} gates (I)`);
  for (const [c] of [...found.N, ...found.I]) if (c >= cols - 17) bad('no special enemies or gates in the boss arena');
  // Rudolph comes back to life just past a gate.
  for (const [c, r] of found.I) for (let i = -2; i <= 2; i++) if (solid(c + i, r) || solid(c + i, r - 1) || !solid(c + i, r + 1)) bad(`the gate at column ${c + 1} needs flat, open floor two tiles each way`);
  const boss = BOSSES.indexOf(scenes.boss?.[0]);
  if (boss < 0 || !scenes.boss[2] || !scenes.outro?.[0]) bad(`needs "@boss NAME scene defeat_scene" (${BOSSES.join(' or ')}) and "@outro scene"`);
  const theme = THEMES.indexOf(scenes.theme?.[0] ?? 'outdoors');
  scenes.song = songNumber(scenes.music?.[0] ?? 'none', `levels/${file}`);
  if (theme < 0) bad(`@theme must be ${THEMES.join(' or ')}`);
  return { foes: found.N, gates: found.I, theme, jets: found.J, armor: found.A, cols, start: found.S[0], guards: found.E, lights: found.L, boss, bossAt: [bc, br], scenes, data };
}
const files = readdirSync('levels').filter((f) => f.endsWith('.txt')).sort();
const areas = files.map(readArea);
// Levels are two areas each, and the finale is one more.
if (areas.length % 2 !== 1) fail('expected pairs of areas, then the finale');
for (let i = 0; i + 1 < areas.length; i += 2) if (areas[i].armor.length + areas[i + 1].armor.length !== 1) fail(`${files[i]} and ${files[i + 1]}: need exactly one piece of body armor (A) between them`);
let bank = 0, used = 0;
for (const a of areas) {
  if (used + a.data.length > 8192) { bank++; used = 0; }
  if (bank >= LEVEL_BANKS.length) fail('out of level banks; add one to nes.cfg');
  a.bank = LEVEL_BANKS[bank];
  used += a.data.length;
}

const padded = (list, max, pick) => [...list.map((p) => p[pick]), ...Array(max - list.length).fill(0)];
const arrays = {
  meta_tiles: metaTiles, meta_palette: metaPalette, meta_solid: metaSolid,
  // Eight bytes per area, in the order the C code reads them.
  area_info: areas.flatMap((a) => [a.cols, ...a.start, ...a.bossAt, a.guards.length, a.lights.length, a.boss]),
  guard_cols: areas.flatMap((a) => padded(a.guards, MAX_GUARDS, 0)),
  guard_rows: areas.flatMap((a) => padded(a.guards, MAX_GUARDS, 1)),
  light_cols: areas.flatMap((a) => padded(a.lights, MAX_LIGHTS, 0)),
  light_rows: areas.flatMap((a) => padded(a.lights, MAX_LIGHTS, 1)),
  jet_cols: areas.flatMap((a) => padded(a.jets, MAX_JETS, 0)),
  jet_rows: areas.flatMap((a) => padded(a.jets, MAX_JETS, 1)),
  area_jets: areas.map((a) => a.jets.length),
  foe_cols: areas.flatMap((a) => padded(a.foes, MAX_FOES, 0)),
  foe_rows: areas.flatMap((a) => padded(a.foes, MAX_FOES, 1)),
  gate_cols: areas.flatMap((a) => padded(a.gates, MAX_GATES, 0)),
  gate_rows: areas.flatMap((a) => padded(a.gates, MAX_GATES, 1)),
  area_foes: areas.map((a) => a.foes.length),
  armor_cols: areas.map((a) => a.armor[0]?.[0] ?? 0),   // 0 for none
  armor_rows: areas.map((a) => a.armor[0]?.[1] ?? 0),
  area_theme: areas.map((a) => a.theme),
  area_bank: areas.map((a) => a.bank),
};
const note = '/* Generated by tools/build-assets.mjs. Do not edit. */\n';
mkdirSync('build', { recursive: true });
writeFileSync('build/tiles.chr', chr);
writeFileSync('build/pages.chr', pages);
writeFileSync('build/assets.h', `${note}#ifndef ASSETS_H
#define ASSETS_H
${defines.join('\n')}
#define META_GOAL ${metaIndex.cagetop}
${THEMES.map((t, i) => `#define THEME_${t.toUpperCase()} ${i}`).join('\n')}
#define META_BELTRIGHT ${metaIndex.beltright}
#define META_BELTLEFT ${metaIndex.beltleft}
#define AREA_COUNT ${areas.length}
#define MAX_GUARDS ${MAX_GUARDS}
#define MAX_LIGHTS ${MAX_LIGHTS}
#define MAX_JETS ${MAX_JETS}
#define MAX_FOES ${MAX_FOES}
#define MAX_GATES ${MAX_GATES}
#define SPRITE_PAGE_BANK ${PAGE_BANK}
extern const unsigned char * const area_levels[${areas.length}];
${Object.entries(arrays).map(([n, d]) => `extern const unsigned char ${n}[${d.length}];`).join('\n')}
#endif
`);
writeFileSync('build/assets_data.h', `${note}${Object.entries(arrays).map(([n, d]) => cArray(n, d)).join('')}
${areas.map((a, i) => `#pragma rodata-name (push, "LEVELS${a.bank}")\n${cArray(`level_${i}`, a.data)}#pragma rodata-name (pop)\n`).join('')}const unsigned char * const area_levels[${areas.length}] = { ${areas.map((_, i) => `level_${i}`).join(', ')} };
`);
const scene = (name) => name ? `SCENE_ID_${name.toUpperCase()}` : NO_SCENE;
writeFileSync('build/area_scenes.h', `${note}#define NO_SCENE ${NO_SCENE}
${[['intro', 0], ['boss', 1], ['boss', 2, 'defeat'], ['outro', 0]].map(([k, n, as]) =>
    `static const unsigned char area_${as ?? k}_scene[] = { ${areas.map((a) => scene(a.scenes[k]?.[n])).join(', ')} };`).join('\n')}
static const unsigned char area_song[] = { ${areas.map((a) => a.scenes.song).join(', ')} };
static const unsigned char boss_song[] = { ${[...BOSSES, 'robot'].map((b) => songNumber(b, 'bosses')).join(', ')} };
`);
console.log(`Areas: ${areas.map((a) => `${a.cols} columns, ${a.guards.length} guards`).join('; ')}. Tiles: ${next.bg}/256 background, ${next.sprite - 256}/${PAGE_AT} sprite, and ${pageNext.slice(1).join(', ')} of 64 on the pages.`);
