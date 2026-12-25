// The real ROM in an emulator, with ways to read its variables and to play it.
import assert from 'node:assert/strict';
import { readFileSync, readdirSync, writeFileSync } from 'node:fs';
import { deflateSync } from 'node:zlib';
import * as jsnes from 'jsnes';

const rom = readFileSync('build/rudolph.nes', 'binary');
export const shots = process.argv[2]?.includes('/') ? process.argv[2] : undefined;
export const labels = Object.fromEntries(readFileSync('build/labels.txt', 'utf8')
  .split('\n').filter(Boolean).map((l) => l.split(' ')).map(([, a, n]) => [n.slice(1), parseInt(a, 16)]));
const header = readFileSync('build/assets.h', 'utf8');
export const define = (n) => +header.match(new RegExp(`#define ${n} (\\d+)`))[1];
export const GOAL = define('META_GOAL'), AREAS = define('AREA_COUNT'), MAX_GUARDS = define('MAX_GUARDS'), MAX_LIGHTS = define('MAX_LIGHTS');
export const levelFiles = readdirSync('levels').filter((f) => f.endsWith('.txt')).sort();
export const directive = (area, kind) => readFileSync(`levels/${levelFiles[area]}`, 'utf8').match(new RegExp(`^@${kind} (.+)$`, 'm'))?.[1].split(' ') ?? [];
export const sceneFor = (area, kind) => ({ intro: directive(area, 'intro')[0], outro: directive(area, 'outro')[0], boss: directive(area, 'boss')[1], defeat: directive(area, 'boss')[2] })[kind];
export const SONGS = ['none', ...readdirSync('songs').filter((f) => f.endsWith('.txt')).sort().map((f) => f.slice(0, -4))];
const BULLET_TILES = ['CORK', 'KNIFE', 'BOMB'].map((n) => define(`SPR_${n}`));
export const ARROW = 0x2000 + 25 * 32 + 28;
export const define8 = (n) => +readFileSync('src/tuning.h', 'utf8').match(new RegExp(`#define ${n}\\s+(\\d+)`))[1];
export const { BUTTON_A: A, BUTTON_B: B, BUTTON_LEFT: LEFT, BUTTON_RIGHT: RIGHT, BUTTON_START: START, BUTTON_DOWN: DOWN, BUTTON_UP: UP } = jsnes.Controller;

// C names get an underscore; names inside the assembly files don't.
const address = (n) => labels[`_${n}`] ?? labels[n] ?? assert.fail(`no label ${n}`);

export class Game {
  constructor(options = {}) {
    this.nes = new jsnes.NES({ onFrame: (b) => { this.screen = b; }, emulateSound: false });
    this.nes.loadROM(rom);
    this.held = new Set();
    this.run(20);
    assert.equal(this.byte('in_title'), 1);
    if (options.title) return;
    this.hold(START); this.run(3); this.hold();
    if (options.scene) return;
    this.run(30);
    this.nes.cpu.mem[labels._area] = options.area ?? 0;
    this.skipScene();
    this.run(30);
  }
  skipScene() {
    this.hold(START); this.run(2); this.hold();
    for (let f = 0; f < 60 && this.byte('in_scene'); f++) this.run(1);
    assert.equal(this.byte('in_scene'), 0, 'Start skips the scene');
  }
  // Text on one row of a cutscene.
  row(r) {
    const { vramMem, vramMirrorTable } = this.nes.ppu;
    let s = '';
    for (let c = 3; c < 29; c++) s += String.fromCharCode(32 + vramMem[vramMirrorTable[0x2000 + r * 32 + c]]);
    return s.trim();
  }
  byte(n) { return this.at(n, 0); }
  word(n) { const a = labels[`_${n}`]; const v = this.nes.cpu.mem[a] | this.nes.cpu.mem[a + 1] << 8; return v > 32767 ? v - 65536 : v; }
  poke(n, v, i = 0) { this.nes.cpu.mem[address(n) + i] = v; }
  at(n, i) { return this.nes.cpu.mem[address(n) + i]; }
  get guards() { return this.at('area_info', this.byte('area') * 8 + 5); }
  get lights() { return this.at('area_info', this.byte('area') * 8 + 6); }
  guard(i) {
    return { state: this.at('guard_state', i), x: this.at('guard_x', i * 2) | this.at('guard_x', i * 2 + 1) << 8,
      y: this.at('guard_y', i), right: this.at('guard_right', i) };
  }
  light(i) { return { x: this.at('light_x', i * 2) | this.at('light_x', i * 2 + 1) << 8, y: this.at('light_rows', this.byte('area') * MAX_LIGHTS + i) * 16 }; }
  get hearts() { return this.byte('health') / 2; }
  get song() { return SONGS[this.byte('music_song')]; }
  // Put Rudolph somewhere, standing still.
  place(x, y) {
    const set = (n, v) => { this.poke(n, v & 255); this.poke(n, v >> 8 & 255, 1); };
    set('pos_x', x * 16); set('pos_y', y * 16); set('px', x); set('py', y); set('vel_x', 0); set('vel_y', 0);
  }
  // Hover out of sight above a guard until the camera has caught up.
  hoverNear(x) { for (let f = 0; f < 220; f++) { this.place(Math.max(0, x()), 0); this.run(1); } }
  // Everything the bot should worry about, as {x, y} in pixels.
  bullets() {
    const m = this.nes.cpu.mem, out = [];
    for (let i = 0; i < 256; i += 4) {
      const t = m[0x201 + i];
      if (m[0x200 + i] < 240 && BULLET_TILES.includes(t)) out.push({ x: m[0x203 + i] + this.word('cam'), y: m[0x200 + i], bomb: t === BULLET_TILES[2] });
    }
    return out;
  }
  tile(c, r) { return r < 0 || r > 14 ? 0 : this.nes.cpu.mem[this.word16('level') + c * 16 + r]; }
  word16(n) { return this.at(n, 0) | this.at(n, 1) << 8; }
  solid(c, r) { return this.nes.cpu.mem[labels._meta_solid + this.tile(c, r)] === 1; }
  hold(...buttons) {
    for (const b of this.held) if (!buttons.includes(b)) this.nes.buttonUp(1, b);
    for (const b of buttons) if (!this.held.has(b)) this.nes.buttonDown(1, b);
    this.held = new Set(buttons);
  }
  // One frame of a simple player: run right, jump at walls, bullets, and maybe
  // pits, and shoot guards. It makes no attempt to be sneaky.
  runRight(jumpPits, peaceful) {
    const x = this.word('px'), y = this.word('py'), foot = (y + 15) >> 4;
    let jump = this.held.has(A) && this.word('vel_y') < 0;
    if (this.byte('grounded') && !this.held.has(A)) {
      let floor = !jumpPits;
      for (let r = foot + 1; r < 15; r++) floor ||= this.solid((x + 10) >> 4, r);
      jump = this.solid((x + 24) >> 4, foot) || !floor
        || this.bullets().some((b) => b.x > x && b.x < x + 44 && b.y > y - 8 && b.y < y + 16);
    }
    let target = false;
    for (let i = 0; i < this.guards; i++) {
      const g = this.guard(i);
      target ||= g.state === 1 && g.x > x && g.x < x + 120 && Math.abs(y - g.y) < 12;
    }
    const buttons = [RIGHT];
    // Wait for steam to clear, or for a moment when it will stay clear.
    const area = this.byte('area');
    for (let i = 0; i < this.at('area_jets', area); i++) {
      const jx = this.at('jet_cols', area * 3 + i) * 16, clock = (this.byte('frame') + i * 48) & 127;
      if (this.byte('grounded') && jx > x && jx - x < 48 && jx - x > 16 && (clock < 64 || clock > 92)) { buttons.length = 0; if (this.word('vel_x') > 0) buttons.push(LEFT); jump = false; }
    }
    if (jump) buttons.push(A);
    if (target && !peaceful && !this.held.has(B)) buttons.push(B);
    this.hold(...buttons);
    this.run(1);
  }
  foe(i) { return { state: this.at('foe_state', i), x: this.at('foe_x', i * 2) | this.at('foe_x', i * 2 + 1) << 8, y: this.at('foe_y', i), right: this.at('foe_right', i) }; }
  get foes() { return this.at('area_foes', this.byte('area')); }
  // Send the special enemies home, for tests about something else.
  noFoes() { for (let i = 0; i < 4; i++) this.poke('foe_state', 0, i); }
  // One frame of a player who has given up on sneaking: fight whoever comes
  // until the alert is over, then run on.
  blast() {
    if (this.byte('grounded')) this.still = false;
    if (this.still) { this.hold(...(this.word('vel_y') < 0 ? [A] : [])); this.run(1); return; }
    if (!this.byte('alert')) return this.runRight(true);
    const x = this.word('px'), y = this.word('py'), cam = this.word('cam'), theme = this.at('area_theme', this.byte('area'));
    const threats = [];
    for (let i = 0; i < 8; i++) { const e = this.guard(i); if (e.state === 1 && e.x > cam - 16 && e.x < cam + 256) threats.push({ ...e, d: e.x - x, dy: e.y - y }); }
    for (let i = 0; i < this.foes; i++) {
      const e = this.foe(i);
      if (e.state >= 1 && e.state <= 4 && !(theme === 0 && e.state === 1) && !(theme === 2 && e.state === 1) && e.x > cam && e.x < cam + 256) threats.push({ ...e, d: e.x - x, dy: e.y - y, foe: true });
    }
    threats.sort((a, b) => Math.abs(a.d) - Math.abs(b.d));
    const level = threats.filter((t) => Math.abs(t.dy) < 14), t = level[0];
    const buttons = [], facing = this.byte('facing') ? LEFT : RIGHT, ground = this.byte('grounded');
    const corks = [];
    for (let i = 0; i < 6; i++) {
      const kind = this.at('bul_kind', i); if (!kind) continue;
      const bx = this.word16n('bul_x', i), vx = this.word16n('bul_vx', i, true), by = this.word16n('bul_y', i, true) / 16;
      if (kind === 4 ? Math.abs(bx - x) < 34 : (bx - x) * vx < 0 && Math.abs(bx - x) < 46 && by > y - 10 && by < y + 18) corks.push(bx);
    }
    let jump = corks.length > 0;
    // Drones are too high to shoot from the ground.
    const drone = theme === 3 && threats.find((e) => e.foe && Math.abs(e.d) < 90 && e.dy < -20 + (ground ? 0 : 40));
    if (drone && !corks.length && (!level[0] || Math.abs(level[0].d) > 60)) {
      const toward = drone.d > 0 ? RIGHT : LEFT, up = [];
      if (facing !== toward || Math.abs(drone.d) < 20) up.push(Math.abs(drone.d) < 20 ? (toward === RIGHT ? LEFT : RIGHT) : toward);
      if ((ground && !this.held.has(A) && this.byte('glow') >= 32) || (this.held.has(A) && this.word('vel_y') < 0)) up.push(A);
      if (Math.abs(drone.dy) < 9 && facing === toward && !this.held.has(B)) up.push(B);
      this.hold(...up); this.run(1);
      return;
    }
    let floor = false;
    for (let r = (y >> 4) + 1; r < 15; r++) floor ||= this.solid((x + 8) >> 4, r) && this.solid((x + 14) >> 4, r);
    if (!ground && !floor) return this.runRight(true);
    // Coming down short of a pit, say off a guard's head: steer back.
    if (!ground && this.word('vel_y') > 0 && [2, 3].some((c) => { for (let r = (y >> 4) + 1; r < 15; r++) if (this.solid((x >> 4) + c, r)) return false; return true; })) {
      this.hold(LEFT); this.run(1);
      return;
    }
    if (t) {
      const toward = t.d > 0 ? RIGHT : LEFT, away = toward === RIGHT ? LEFT : RIGHT, near = Math.abs(t.d);
      if (near < 30) { jump = true; if (!ground) buttons.push(toward); }       // over him, or onto him
      else if (facing !== toward) buttons.push(toward);
      else if (near < 60 && this.byte('glow') < 32 && !this.solid((x + (away === LEFT ? -8 : 22)) >> 4, (y >> 4) + 1) === false) buttons.push(away);
      if (facing === toward && this.byte('glow') >= 32 && !this.held.has(B) && near < 170) buttons.push(B);
    } else if (jump && ground && this.pitAhead()) {
      this.still = true; // a pit is coming: hop on the spot instead of toward it
    } else if (threats.length === 0 || !level.length) {
      return this.runRight(true);
    }
    if (jump && ground && buttons.includes(RIGHT) && this.pitAhead()) { buttons.splice(buttons.indexOf(RIGHT), 1); this.still = true; }
    if ((jump && ground && !this.held.has(A)) || (this.held.has(A) && this.word('vel_y') < 0)) buttons.push(A);
    this.hold(...buttons);
    this.run(1);
  }
  // Would a running jump from here come down in a pit?
  pitAhead() {
    const x = this.word('px'), r = (this.word('py') >> 4) + 1;
    return [64, 76, 88, 100].some((d) => { for (let i = r; i < 15; i++) if (this.solid((x + d) >> 4, i)) return false; return true; });
  }
  word16n(n, i, signed) { const v = this.at(n, i * 2) | this.at(n, i * 2 + 1) << 8; return signed && v > 32767 ? v - 65536 : v; }
  // What a player can see of a boss fight.
  look() {
    const w = (n, i) => { const v = this.at(n, i * 2) | this.at(n, i * 2 + 1) << 8; return v > 32767 ? v - 65536 : v; };
    const bullets = [];
    for (let i = 0; i < 6; i++) if (this.at('bul_kind', i)) bullets.push({ kind: this.at('bul_kind', i), x: w('bul_x', i), y: w('bul_y', i) / 16, vx: w('bul_vx', i), vy: w('bul_vy', i) / 16 });
    return { kind: this.byte('boss_kind'), mode: this.byte('boss_mode'), x: this.word('boss_x'), right: this.byte('leap_right'), bullets };
  }
  // One frame against the bosses of levels 3 and 4. Everything about the boss
  // is seen "lag" frames late, but Rudolph's own position is felt at once.
  fightLate(lag, random = () => 0) {
    (this.past ??= []).push(this.look());
    const seen = this.past[Math.max(0, this.past.length - 1 - lag)], { kind, mode } = seen;
    const x = this.word('px'), lo = this.word16('cam_max') + 12, hi = lo + (kind === 8 ? 165 : 195), mid = (lo + hi) / 2;
    const near = Math.abs(seen.x - x), toward = seen.x > x ? RIGHT : LEFT, away = toward === RIGHT ? LEFT : RIGHT;
    const faces = (this.byte('facing') ? LEFT : RIGHT) === toward;
    const cornered = away === LEFT ? x < lo + 6 : x > hi - 6;
    let buttons = [], jump = false, shoot = kind === 3 ? mode === 7 : !(mode === 3 || (kind === 7 && mode === 6));
    if (near < (mode === 8 ? 125 : 62) && !cornered) buttons.push(away);
    else if (near < 62 && (kind === 7 && mode === 1 || kind === 8)) buttons.push(toward);
    else if (near > 125 || !faces) buttons.push(toward);
    if (mode === 6) {                                    // a charge: jump over it
      const speed = kind === 0 ? 4 : kind >= 7 || kind === 3 ? 3 : 2, comes = seen.x + (seen.right ? speed : -speed) * lag - x;
      buttons = [];
      if ((comes > 0) !== !!seen.right && Math.abs(comes) < 26 + speed * 14) { jump = true; }
      if (!this.byte('grounded')) buttons.push(seen.right ? LEFT : RIGHT);
    }
    for (const b of seen.bullets) {
      const bx = b.x + b.vx * lag, d = bx - x;
      if (b.kind === 3 || b.kind === 8) {                                // a bomb: be elsewhere
        const up = b.kind === 8 ? 80 : 46, lands = b.x + b.vx * Math.max(0, up * 0.87 - (up / 16 + b.vy) / (3 / 16));
        if (Math.abs(lands - x) < (b.kind === 8 ? 62 : 46) || Math.abs(b.x - x) < 40) { this.run2 ??= x < mid ? RIGHT : LEFT; buttons = [this.run2]; }
      } else if (b.kind === 4 || b.kind === 9) {
        if (Math.abs(b.x - x) < (b.kind === 9 ? 62 : 44)) buttons = [b.x > x && x > lo + 6 ? LEFT : RIGHT];
      } else if (b.kind === 10) {                       // a rock: step out from under it
        if (Math.abs(b.x - x - 4) < 26) buttons = [b.x - 4 > x && x > lo + 6 ? LEFT : RIGHT];
      } else if (b.y + 5 >= 190 && d * b.vx < 0 && Math.abs(d) < 14 + Math.abs(b.vx) * 9) jump = true;
    }
    if (!seen.bullets.some((b) => b.kind === 3 || b.kind === 8)) this.run2 = undefined;
    const rising = this.held.has(A) && this.word('vel_y') < 0;
    if (rising || (jump && this.byte('grounded') && !this.held.has(A))) buttons.push(A);
    if (shoot && faces && !this.held.has(B) && this.byte('glow') >= 32 && random() < 0.25) buttons.push(B);
    this.hold(...buttons);
    this.run(1);
  }
  // One frame of boss fighting: keep some distance, face them, shoot, dodge.
  fightBoss() {
    if (![2, 3].includes(this.byte('boss_kind'))) return this.fightLate(0);
    const x = this.word('px'), y = this.word('py'), bx = this.word('boss_x'), by = this.byte('boss_y');
    const left = this.word16('cam_max') + 12, right = left + 180;
    const near = Math.abs(bx - x), toward = bx > x ? RIGHT : LEFT, away = bx > x ? LEFT : RIGHT;
    const buttons = [];
    const facing = this.byte('facing') ? LEFT : RIGHT;
    const cornered = away === LEFT ? x < left + 8 : x > right - 8;
    if (near < 56 && !cornered) buttons.push(away);
    else if (near < 56) buttons.push(toward);
    else if (near > 110 || facing !== toward) buttons.push(toward);
    // Bombs land where Rudolph stood, so step out from under them.
    const bomb = this.bullets().find((b) => b.bomb && Math.abs(b.x - x) < 70);
    if (bomb && this.byte('grounded')) {
      const flee = bomb.x + (bx > x ? -20 : 20) > x ? LEFT : RIGHT;
      const wall = flee === LEFT ? x < left + 12 : x > right - 12;
      buttons.length = 0;
      buttons.push(wall ? (flee === LEFT ? RIGHT : LEFT) : flee);
    }
    // Colonel Walnut: jump his charge, and save beams for when he is stunned.
    // Punchline: keep away from the shaking box, and shoot when he pops up.
    const kind = this.at('area_info', this.byte('area') * 8 + 7), mode = this.byte('boss_mode');
    let shoot = true, leap = false;
    if (kind === 3) {
      shoot = mode === 7;
      if (mode === 6) { buttons.length = 0; leap = near < 52; if (leap || !this.byte('grounded')) buttons.push(toward); }
      else if (mode === 7) { buttons.length = 0; if (facing !== toward || near > 90) buttons.push(toward); else if (near < 40 && !cornered) buttons.push(away); }
    } else if (kind === 2) {
      shoot = mode === 5;
      if (mode !== 5) { buttons.length = 0; this.flee ??= x < left + 90 ? RIGHT : LEFT; if (near < 64) buttons.push(this.flee); }
      else this.flee = undefined;
    }
    const threat = this.bullets().some((b) => Math.abs(b.x - x) < 40 && b.y > y - 2 && b.y < y + 16);
    const airborne = this.word('vel_y') < 0 && this.held.has(A);
    if (airborne || (this.byte('grounded') && !this.held.has(A) && (threat || leap || (kind < 2 && cornered && near < 44 && by > 120)))) buttons.push(A);
    if (shoot && facing === toward && !this.held.has(B) && this.byte('glow') >= 32 && y > by - 4 && y < by + 28) buttons.push(B);
    this.hold(...buttons);
    this.run(1);
  }
  run(frames) {
    while (frames--) {
      // What appears on screen is the state computed during the frame before.
      this.shown = { cam: this.word('cam'), px: this.word('px'), py: this.word('py'), oam: this.nes.cpu.mem.slice(0x200, 0x300) };
      this.nes.frame();
    }
  }
  // Pixels must match the level map, which catches scrolling mistakes.
  checkScreen() {
    const { cam, oam } = this.shown, covered = new Set(), chr = readFileSync('build/tiles.chr'), mem = this.nes.cpu.mem;
    const palettes = labels._meta_palette, tiles = labels._meta_tiles;
    const colors = new Map(), dark = this.byte('dark');
    if (dark && this.byte('alert')) return;
    for (let i = 0; i < 256; i += 4) if (oam[i] < 240)
      for (let y = 1; y < 9; y++) for (let x = 0; x < 8; x++) covered.add((oam[i] + y) * 256 + oam[i + 3] + x);
    for (let y = 8; y < 232; y += 3) for (let x = 8; x < 248; x += 3) {
      const wx = x + cam, t = this.tile(wx >> 4, y >> 4);
      if (covered.has(y * 256 + x)) continue; // hidden by a sprite
      const id = mem[tiles + t * 4 + ((y >> 3) & 1) * 2 + ((wx >> 3) & 1)];
      const bit = 7 - (wx & 7), at = id * 16 + (y & 7);
      const v = (chr[at] >> bit & 1) | (chr[at + 8] >> bit & 1) << 1;
      // In the dark, only what is well inside or outside Rudolph's glow is certain.
      const cols = Math.abs((wx >> 4) - (this.word('px') + 8 >> 4)), rows = Math.abs((y >> 4) - (this.word('py') >> 4)), lit = cols <= 2 && rows <= 1;
      if (dark && !lit && cols < 6) continue;
      const palette = dark && mem[palettes + t] !== 3 ? (lit ? mem[palettes + t] : 0) : mem[palettes + t];
      const key = v ? palette * 4 + v : 0, got = this.screen[y * 256 + x];
      if (!colors.has(key)) colors.set(key, got);
      assert.equal(got, colors.get(key), `wrong pixel at screen ${x},${y} with camera ${cam}`);
    }
    assert.ok(colors.size > (dark ? 1 : 3), 'screen is blank');
  }
  shot(name) {
    if (!shots) return;
    const raw = Buffer.alloc(240 * (256 * 3 + 1));
    this.screen.forEach((p, i) => {
      const o = (i >> 8) * 769 + 1 + (i & 255) * 3;
      raw[o] = p & 255; raw[o + 1] = p >> 8 & 255; raw[o + 2] = p >> 16 & 255;
    });
    const crc = (b) => { let c = -1; for (const x of b) { c ^= x; for (let k = 0; k < 8; k++) c = c >>> 1 ^ (c & 1 ? 0xEDB88320 : 0); } return ~c >>> 0; };
    const chunk = (type, data) => {
      const body = Buffer.concat([Buffer.from(type), data]), out = Buffer.alloc(body.length + 8);
      out.writeUInt32BE(data.length); body.copy(out, 4); out.writeUInt32BE(crc(body), body.length + 4); return out;
    };
    const ihdr = Buffer.from([0, 0, 1, 0, 0, 0, 0, 240, 8, 2, 0, 0, 0]);
    writeFileSync(`${shots}/${name}.png`, Buffer.concat([Buffer.from('89504e470d0a1a0a', 'hex'),
      chunk('IHDR', ihdr), chunk('IDAT', deflateSync(raw)), chunk('IEND', Buffer.alloc(0))]));
  }
}
