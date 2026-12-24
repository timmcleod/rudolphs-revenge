// Plays the real ROM in an emulator, reading the game's variables from memory.
// Pass a folder to also save screenshots there.
import assert from 'node:assert/strict';
import { readFileSync, readdirSync, writeFileSync } from 'node:fs';
import { deflateSync } from 'node:zlib';
import { execFile } from 'node:child_process';
import { availableParallelism } from 'node:os';
import * as jsnes from 'jsnes';

const rom = readFileSync('build/rudolph.nes', 'binary');
const shots = process.argv[2];
const labels = Object.fromEntries(readFileSync('build/labels.txt', 'utf8')
  .split('\n').filter(Boolean).map((l) => l.split(' ')).map(([, a, n]) => [n.slice(1), parseInt(a, 16)]));
const header = readFileSync('build/assets.h', 'utf8');
const define = (n) => +header.match(new RegExp(`#define ${n} (\\d+)`))[1];
const GOAL = define('META_GOAL'), AREAS = define('AREA_COUNT'), MAX_GUARDS = define('MAX_GUARDS'), MAX_LIGHTS = define('MAX_LIGHTS');
const levelFiles = readdirSync('levels').filter((f) => f.endsWith('.txt')).sort();
const directive = (area, kind) => readFileSync(`levels/${levelFiles[area]}`, 'utf8').match(new RegExp(`^@${kind} (.+)$`, 'm'))?.[1].split(' ') ?? [];
const sceneFor = (area, kind) => ({ intro: directive(area, 'intro')[0], outro: directive(area, 'outro')[0], boss: directive(area, 'boss')[1], defeat: directive(area, 'boss')[2] })[kind];
const SONGS = ['none', ...readdirSync('songs').filter((f) => f.endsWith('.txt')).sort().map((f) => f.slice(0, -4))];
const BULLET_TILES = ['CORK', 'KNIFE', 'BOMB'].map((n) => define(`SPR_${n}`));
const ARROW = 0x2000 + 25 * 32 + 28;
const define8 = (n) => +readFileSync('src/tuning.h', 'utf8').match(new RegExp(`#define ${n}\\s+(\\d+)`))[1];
const { BUTTON_A: A, BUTTON_B: B, BUTTON_LEFT: LEFT, BUTTON_RIGHT: RIGHT, BUTTON_START: START, BUTTON_DOWN: DOWN } = jsnes.Controller;

// C names get an underscore; names inside the assembly files don't.
const address = (n) => labels[`_${n}`] ?? labels[n] ?? assert.fail(`no label ${n}`);

class Game {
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
  runRight(jumpPits) {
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
    if (target && !this.held.has(B)) buttons.push(B);
    this.hold(...buttons);
    this.run(1);
  }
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
    let buttons = [], jump = false, shoot = !(mode === 3 || (kind === 7 && mode === 6));
    if (near < 62 && !cornered) buttons.push(away);
    else if (near < 62 && (kind === 7 && mode === 1 || kind === 8)) buttons.push(toward);
    else if (near > 125 || !faces) buttons.push(toward);
    if (mode === 6) {                                    // a charge: jump over it
      const speed = kind >= 7 ? 3 : 2, comes = seen.x + (seen.right ? speed : -speed) * lag - x;
      buttons = [];
      if ((comes > 0) !== !!seen.right && Math.abs(comes) < 26 + speed * 9) { jump = true; }
      if (!this.byte('grounded')) buttons.push(seen.right ? LEFT : RIGHT);
    }
    for (const b of seen.bullets) {
      const bx = b.x + b.vx * lag, d = bx - x;
      if (b.kind === 3) {                                // a bomb: be elsewhere
        const lands = b.x + b.vx * Math.max(0, 40 - (46 / 16 + b.vy) / (3 / 16) / 1);
        if (Math.abs(lands - x) < 46 || Math.abs(b.x - x) < 40) { this.run2 ??= x < mid ? RIGHT : LEFT; buttons = [this.run2]; }
      } else if (b.kind === 4) {
        if (Math.abs(b.x - x) < 44) buttons = [b.x > x && x > lo + 6 ? LEFT : RIGHT];
      } else if (b.y + 5 >= 190 && d * b.vx < 0 && Math.abs(d) < 14 + Math.abs(b.vx) * 9) jump = true;
    }
    if (!seen.bullets.some((b) => b.kind === 3)) this.run2 = undefined;
    const rising = this.held.has(A) && this.word('vel_y') < 0;
    if (rising || (jump && this.byte('grounded') && !this.held.has(A))) buttons.push(A);
    if (shoot && faces && !this.held.has(B) && this.byte('glow') >= 32 && random() < 0.25) buttons.push(B);
    this.hold(...buttons);
    this.run(1);
  }
  // One frame of boss fighting: keep some distance, face them, shoot, dodge.
  fightBoss() {
    if (this.byte('boss_kind') > 3) return this.fightLate(0);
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

// Reads a whole cutscene off the screen and compares it with its script.
function watchScene(g, name) {
  const said = [], black = [];
  let part;
  for (const l of readFileSync(`scenes/${name}.txt`, 'utf8').split('\n').map((x) => x.trim())) {
    if (!l || l.startsWith(';')) continue;
    if (l.startsWith('[')) part = l;
    else if (part === '[black]') black.push(l);
    else said.push(l);
  }
  for (let f = 0; f < 120 && !g.byte('in_scene'); f++) g.run(1);
  assert.equal(g.byte('in_scene'), 1, `scene ${name} starts`);
  g.hold();
  const seenBlack = [], seenSaid = [], ppu = g.nes.ppu;
  let page = 0;
  for (;;) {
    let waited = 0;
    g.run(1);
    while (g.byte('in_scene') && ppu.vramMem[ARROW] === 0) { g.run(1); assert.ok(++waited < 900, 'page never finished'); }
    if (!g.byte('in_scene')) break;
    const speaker = g.byte('on_radio') && g.row(15);
    if (speaker) {
      const words = [17, 19, 21, 23].map((r) => g.row(r)).filter(Boolean).join(' ');
      const now = seenSaid.at(-1);
      if (now && now.name === speaker && !said.includes(`${now.name}: ${now.words}`)) now.words += ` ${words}`;
      else seenSaid.push({ name: speaker, words });
    } else seenBlack.push(...[11, 13, 15, 17].map((r) => g.row(r)).filter(Boolean));
    if (page++ < 5 || name.endsWith('falls')) g.shot(`scene-${name}-${page}`);
    g.hold(A); g.run(3); g.hold(); g.run(8);
  }
  assert.deepEqual(seenBlack, black);
  assert.deepEqual(seenSaid.map((s) => `${s.name}: ${s.words}`), said);
}

// Stand in an empty spot with one guard awake. Returns the guard's number.
function besideGuard(area, i, dx) {
  const g = new Game({ area });
  g.hoverNear(() => g.guard(i).x + dx);
  g.poke('alert', 0);
  return g;
}

const tests = {
  'title screen picks a level'() {
    const g = new Game({ title: true });
    g.shot('title');
    assert.match(g.row(15), /RUDOLPH'S REVENGE/);
    const press = (b) => { g.hold(b); g.run(3); g.hold(); g.run(3); };
    press(LEFT); assert.match(g.row(19), /LEVEL 1/);
    for (let i = 0; i < 9; i++) press(RIGHT);
    assert.match(g.row(19), new RegExp(`LEVEL ${AREAS >> 1} `));
    press(START); g.run(60);
    assert.equal(g.byte('in_title'), 0);
    assert.equal(g.byte('area'), (AREAS >> 1) * 2 - 2);
  },
  'every song makes sound, and no two sound alike'() {
    const heard = new Map();
    for (let n = 1; n < SONGS.length; n++) {
      const g = new Game({ title: true });
      g.poke('music_song', n); g.poke('starting', 1);
      const track = [], p = g.nes.papu;
      const parts = { square1: 0, square2: 0, triangle: 0, noise: 0 };
      for (let f = 0; f < 480; f++) {
        g.run(1);
        track.push(p.square1.progTimerMax, p.triangle.progTimerMax);
        if (g.at('note', 0)) parts.square1++;
        if (g.at('note', 2)) parts.triangle++;
      }
      assert.ok(parts.triangle > 40, `${SONGS[n]} has bass`);
      const key = track.join();
      assert.ok(!heard.has(key), `${SONGS[n]} sounds like ${heard.get(key)}`);
      heard.set(key, SONGS[n]);
    }
  },
  'conveyor belts carry Rudolph'() {
    const ride = (tile) => {
      for (let area = 0; area < AREAS; area++) {
        const g = new Game({ area });
        for (let c = 0; c < g.at('area_info', area * 8) - 20; c++) for (let r = 2; r < 15; r++) {
          if ([0, 1, 2].every((i) => g.tile(c + i, r) === define(tile) && !g.solid(c + i, r - 1) && !g.solid(c + i, r - 2))) {
            g.place((c + 1) * 16, (r - 1) * 16); g.run(20);
            return g.word('px') - (c + 1) * 16;
          }
        }
      }
      assert.fail(`no ${tile} in any level`);
    };
    assert.ok(ride('META_BELTRIGHT') > 10);
    assert.ok(ride('META_BELTLEFT') < -10);
  },
  'steam jets hurt, but only while they blow'() {
    const area = [...Array(AREAS).keys()].find((a) => new Game({ area: a }).at('area_jets', a) > 0);
    const g = new Game({ area }), x = g.at('jet_cols', area * 3) * 16, y = g.at('jet_rows', area * 3) * 16;
    g.hoverNear(() => x);
    for (let n = 0; n < g.guards; n++) g.poke('guard_state', 0, n);
    while ((g.byte('frame') & 127) !== 64) g.run(1);
    g.place(x, y); g.run(50);
    assert.equal(g.hearts, 5);
    g.run(60); g.shot('steam');
    assert.equal(g.hearts, 4);
  },
  'briefing shows every word of the script, in order, then starts the level'() {
    const g = new Game({ scene: true });
    g.run(20);
    watchScene(g, 'briefing');
    g.run(30);
    assert.equal(g.byte('state'), 0);
    assert.equal(g.byte('grounded'), 1, 'closing the scene does not make Rudolph jump');
    g.checkScreen();
  },
  'mouths move while talking, and holding A types faster'() {
    const time = (fast) => {
      const g = new Game({ scene: true });
      let f = 0;
      const faces = new Set();
      for (let page = 0; page < 5; page++) {
        while (g.nes.ppu.vramMem[ARROW] === 0) {
          if (fast) g.hold(A);
          g.run(1); f++;
          if (page === 3) { faces.add(Buffer.from(g.nes.ppu.vramMem.slice(0x800, 0x1000)).toString('base64')); if (f % 7 === 0) g.shot('scene-talk'); }
          assert.ok(f < 5000);
        }
        g.hold(); g.run(2); g.hold(A); g.run(3); if (!fast) g.hold(); g.run(8);
      }
      return { f, faces: faces.size };
    };
    const slow = time(false), fast = time(true);
    assert.equal(slow.faces, 2);
    assert.ok(fast.f < slow.f * 0.6, `${fast.f} vs ${slow.f} frames`);
  },
  'starts standing on the ground'() {
    const g = new Game();
    assert.equal(g.byte('state'), 0);
    assert.equal(g.byte('grounded'), 1);
    g.checkScreen();
    g.shot('start');
  },
  'jump height depends on how long the button is held'() {
    const height = (frames) => {
      const g = new Game(), floor = g.word('py');
      let top = floor;
      g.hold(A);
      for (let f = 0; f < 70; f++) { if (f === frames) g.hold(); g.run(1); top = Math.min(top, g.word('py')); }
      assert.equal(g.word('py'), floor, 'lands where it started');
      return floor - top;
    };
    const tap = height(2), full = height(60);
    console.log(`    tap ${tap}px, full ${full}px`);
    assert.ok(full >= 64 && full < 80 && tap < full / 2);
  },
  'holding jump does not bounce'() {
    const g = new Game();
    g.hold(A); g.run(80);
    for (let f = 0; f < 40; f++) { g.run(1); assert.equal(g.byte('grounded'), 1); }
  },
  'left edge of the level is a wall'() {
    const g = new Game();
    g.hold(LEFT); g.run(120);
    assert.equal(g.word('px'), 0);
  },
  'falling in a pit restarts the level'() {
    const g = new Game();
    for (let f = 0; f < 900 && !g.byte('deaths'); f++) g.runRight(false);
    assert.equal(g.byte('deaths'), 1);
    g.hold(); g.run(60);
    assert.equal(g.byte('state'), 0);
    assert.ok(g.word('px') < 100);
    g.checkScreen();
  },
  'calm guards patrol their floor without walking off'() {
    for (let area = 0; area < AREAS; area++) for (let i = 0; i < new Game({ area }).guards; i++) {
      const g = besideGuard(area, i, -100), row = g.guard(i).y >> 4, seen = new Set();
      let turns = 0, last = g.guard(i).x, dir = 0;
      for (let f = 0; f < 1600 && turns < 2; f++) {
        g.place(Math.max(0, g.guard(i).x - 100), 0); g.run(1);
        const { x } = g.guard(i);
        for (const c of [x >> 4, (x + 15) >> 4]) assert.ok(g.solid(c, row + 1) && !g.solid(c, row), `area ${area} guard ${i} off its floor at x=${x}`);
        if (x !== last) { if (dir && Math.sign(x - last) !== dir) turns++; dir = Math.sign(x - last); }
        last = x; seen.add(x);
      }
      assert.ok(turns > 0 && seen.size > 16, `area ${area} guard ${i} turned ${turns} times`);
      assert.equal(g.byte('alert'), 0);
    }
  },
  'stomping is silent, and bounces'() {
    const g = besideGuard(0, 0, 0);
    g.poke('guard_right', 1);
    g.place(g.guard(0).x, g.guard(0).y - 50);
    let bounced = false;
    for (let f = 0; f < 40; f++) { g.run(1); bounced ||= g.word('vel_y') < 0; }
    assert.equal(g.guard(0).state, 0);
    assert.ok(bounced);
    assert.equal(g.hearts, 3);
    assert.equal(g.byte('alert'), 0);
  },
  'touching a guard hurts once per flash, and three hits restart'() {
    const g = new Game();
    const touch = () => { g.hoverNear(() => g.guard(0).x + 8); g.poke('guard_right', 0); g.place(g.guard(0).x - 4, g.guard(0).y); g.run(2); };
    touch();
    assert.equal(g.hearts, 2);
    g.poke('guard_right', 0); g.place(g.guard(0).x - 4, g.guard(0).y); g.run(2);
    assert.equal(g.hearts, 2, 'safe while flashing');
    for (const left of [1, 0]) { touch(); assert.equal(g.hearts, left); }
    assert.equal(g.byte('deaths'), 1);
    g.run(90);
    assert.equal(g.byte('state'), 0);
    assert.equal(g.hearts, 3);
    assert.ok(g.word('px') < 100);
    g.checkScreen();
  },
  'nose beam defeats guards, runs out, and refills'() {
    const g = besideGuard(0, 0, 60);
    g.poke('guard_right', 0);
    g.place(g.guard(0).x + 60, g.guard(0).y); g.run(1);
    g.hold(LEFT); g.run(1); g.hold(B); g.run(30);
    assert.notEqual(g.guard(0).state, 1);
    const h = new Game();
    let shots = 0;
    for (let i = 0; i < 6; i++) {
      const before = h.byte('glow');
      h.hold(B); h.run(2); h.hold(); h.run(2);
      if (h.byte('glow') < before) shots++;
    }
    assert.equal(shots, 2, 'two beams at once at most');
    h.run(380);
    assert.equal(h.byte('glow'), 96, 'refills to full');
  },
  'guards only spot what is inside the dashes, and the alert makes them attack'() {
    const look = (dx, dy = 0) => {
      const g = besideGuard(0, 1, dx);
      g.poke('guard_right', 0, 1);
      g.run(1);
      for (let f = 0; f < 6; f++) { g.place(g.guard(1).x + dx, g.guard(1).y + dy); g.poke('guard_right', 0, 1); g.run(1); }
      return g;
    };
    const calm = look(-110);
    assert.equal(calm.byte('alert'), 0, 'past the end of the dashes');
    calm.shot('cone');
    // The dashes on screen reach exactly as far as he sees.
    const oam = calm.shown.oam, xs = [];
    for (let i = 0; i < 256; i += 4) if (oam[i] < 240 && oam[i + 1] === define('SPR_DASH')) xs.push(oam[i + 3] + calm.shown.cam);
    assert.equal(xs.length, 12);
    assert.ok(Math.abs(calm.guard(1).x + 8 - Math.min(...xs) - calm.at('guard_view', 1)) <= 2);
    assert.equal(look(70).byte('alert'), 0, 'behind');
    assert.equal(look(-60, -45).byte('alert'), 0, 'above the dashes');
    assert.ok(look(-90).byte('alert') > 90, 'just inside');
    const g = look(-60);
    assert.ok(g.byte('alert') > 90, 'in front');
    assert.equal(g.song, 'alert');
    g.shot('alert'); g.checkScreen();
    let fired = false;
    for (let f = 0; f < 90 && !fired; f++) { g.run(1); fired = g.at('bul_kind', 0) === 1; }
    assert.ok(fired, 'fires');
    // Lose them: hunting, then searching, then calm, each with its music.
    const songs = [];
    for (let f = 0; f < 700; f++) { g.place(g.guard(1).x - 60, 0); g.run(1); if (songs.at(-1) !== g.song) songs.push(g.song); if (g.byte('alert') === 40) g.shot('evade'); }
    assert.deepEqual(songs, ['alert', 'evade', directive(0, 'music')[0]]);
    assert.equal(g.byte('alert'), 0);
  },
  'walls block the view'() {
    // The first guard stands past two crates; stand on their other side.
    const g = besideGuard(0, 0, 0);
    let c = g.guard(0).x >> 4;
    const row = g.guard(0).y >> 4;
    while (!g.solid(c, row)) c--;
    const right = c;
    while (g.solid(c, row)) c--;
    for (let f = 0; f < 200; f++) {
      g.place(c * 16, row * 16); g.poke('guard_right', 0); g.run(1);
      if (g.guard(0).x < (right + 3) * 16) break;
    }
    assert.ok(g.guard(0).x - c * 16 < 96, 'near enough to see, but for the wall');
    assert.equal(g.byte('alert'), 0);
  },
  'sneaking up behind a guard and pressing B is a silent takedown'() {
    const g = besideGuard(0, 0, 80);
    g.poke('health', 4);
    g.poke('guard_right', 0);
    g.place(g.guard(0).x + 60, g.guard(0).y);
    let steps = 0;
    while (g.word('px') - g.guard(0).x > 24) { g.hold(LEFT); g.run(1); assert.ok(++steps < 300); }
    assert.equal(g.byte('alert'), 0);
    g.shot('grab');
    g.hold(B); g.run(4); g.shot('takedown'); g.hold(); g.run(80);
    assert.equal(g.guard(0).state, 0);
    assert.equal(g.byte('alert'), 0);
    assert.equal(g.byte('glow'), 96, 'no beam was fired');
    assert.equal(g.hearts, 3, 'wins back a heart');
  },
  'from the front, B is just a beam'() {
    const g = besideGuard(0, 0, -24);
    g.poke('guard_right', 0); g.place(g.guard(0).x - 24, g.guard(0).y); g.run(1);
    g.hold(B); g.run(3);
    assert.notEqual(g.guard(0).state, 4);
  },
  'an unseen gift box draws a guard in, puzzles him, and turns his back'() {
    const g = besideGuard(0, 1, -56);
    // Get in while his back is turned, then let him turn around.
    g.poke('guard_right', 1, 1); g.place(g.guard(1).x - 56, g.guard(1).y);
    g.hold(DOWN); g.run(3);
    assert.equal(g.byte('boxed'), 1);
    assert.equal(g.byte('box_seen'), 0);
    g.poke('guard_right', 0, 1);
    const moods = [];
    for (let f = 0; f < 700 && moods.at(-1) !== 3; f++) {
      g.run(1);
      const m = g.at('guard_mood', 1);
      if (moods.at(-1) !== m) { moods.push(m); if (m) g.shotSoon = 20; }
      if (g.shotSoon && !--g.shotSoon) g.shot(`mood${m}`);
      assert.equal(g.byte('alert'), 0);
    }
    assert.deepEqual(moods, [0, 1, 2, 3]);
    assert.equal(g.guard(1).right, 1, 'back turned');
    assert.equal(g.hearts, 3);
    // Strike straight out of the box.
    g.run(10); g.hold(DOWN, B); g.run(3); g.hold(); g.run(80);
    assert.equal(g.guard(1).state, 0);
    assert.equal(g.byte('alert'), 0);
  },
  'getting into the box in plain sight fools nobody'() {
    const g = besideGuard(0, 1, -60);
    g.place(g.guard(1).x - 60, g.guard(1).y); g.poke('guard_right', 0, 1); g.poke('guard_timer', 255, 1);
    g.hold(DOWN); g.run(12);
    assert.ok(g.byte('alert') > 90);
  },
  'searchlights raise the alert, but not for a gift box'() {
    for (let area = 0; area < AREAS; area++) for (let i = 0; i < new Game({ area }).lights; i++) {
      const wait = (box) => {
        const g = new Game({ area }), { x, y } = g.light(i);
        g.hoverNear(() => x);
        for (let n = 0; n < g.guards; n++) g.poke('guard_state', 0, n);
        g.poke('alert', 0);
        g.hold(...(box ? [DOWN] : []));
        // Start clear of the light, then let it sweep over.
        for (let f = 0; f < 500 && Math.abs(g.light(i).x + 8 - x) < 40; f++) { g.place(x, 0); g.run(1); }
        g.place(x, y);
        for (let f = 0; f < 200; f++) { g.run(1); if (g.byte('alert')) { g.shot('light'); return true; } }
        return false;
      };
      assert.equal(wait(false), true, `area ${area} light ${i}`);
      assert.equal(wait(true), false, `area ${area} light ${i} with box`);
    }
  },
  'Punchline can be beaten with ordinary reflexes'() {
    // Unlike the bot below, this player sees the boss and his knives late, by
    // a quarter to a third of a second, and in half the fights also wastes
    // beams on the closed box.
    let wins = 0, seed = 1;
    const fights = 16, left = [];
    const random = () => (seed = seed * 48271 % 2147483647) / 2147483647;
    for (let n = 0; n < fights; n++) {
      const lag = 15 + n % 6, spam = n % 2, past = [];
      const g = new Game({ area: 2 });
      for (let f = 0; f < 3000 && !g.byte('in_scene'); f++) { g.poke('health', 6); g.place(g.word16('cam_max') + 120, 192); g.run(1); }
      g.run(20); g.skipScene(); g.run(10 + Math.floor(random() * 40));
      g.poke('health', 6); // three hearts, to judge the fight and not the extra ones
      const lo = g.word16('cam_max') + 12;
      let flee = 0, jump = 0;
      for (let f = 0; f < 60 * 120 && g.byte('boss_state') === 1 && !g.byte('state'); f++) {
        past.push({ x: g.word('boss_x'), mode: g.byte('boss_mode'), knives: g.bullets() });
        const seen = past[Math.max(0, past.length - lag)];
        const x = g.word('px'), near = Math.abs(seen.x - x), toward = seen.x > x ? RIGHT : LEFT, away = toward === RIGHT ? LEFT : RIGHT;
        const faces = (g.byte('facing') ? LEFT : RIGHT) === toward, open = seen.mode === 5, buttons = [];
        if (!open) { flee ||= x < lo + 90 ? RIGHT : LEFT; if (near < 72) buttons.push(flee); }
        else { flee = 0; if (near < 48 && x > lo + 10 && x < lo + 200) buttons.push(away); else if (!faces) buttons.push(toward); }
        const old = past[Math.max(0, past.length - lag - 4)].knives;
        const coming = seen.knives.some((k) => Math.abs(k.x - x) < 84 && old.every((o) => Math.abs(o.x - x) > Math.abs(k.x - x)));
        if (coming && !jump && g.byte('grounded')) jump = 16 + Math.floor(random() * 6);
        if (jump && --jump) buttons.push(A);
        if ((open || spam) && faces && !g.held.has(B) && random() < 0.2) buttons.push(B);
        g.hold(...buttons); g.run(1);
      }
      if (g.byte('boss_state') === 2) { wins++; left.push(g.hearts); }
    }
    console.log(`    won ${wins} of ${fights} fights with slow reactions, with ${left.join(' ')} health left`);
    assert.ok(wins >= fights * 0.8, `won only ${wins} of ${fights}`);
  },
  ...Object.fromEntries([
    // Where to stand on each platform of the climb: [column, row].
    ['level 1', 1, 48, [[53, 10], [59, 8], [52, 6], [46.5, 5], [41, 7], [36, 7]]],
    ['level 2', 3, 32, [[37, 10], [42, 9], [49, 7], [54.5, 4], [59.5, 2]]],
    ['level 3', 4, 48, [[53, 10], [59, 8], [65, 6], [59.5, 4]]],
    ['level 4', 6, 32, [[37, 10], [42, 9], [36, 6], [41.5, 4], [46.5, 2]]],
  ].map(([name, area, from, climb]) => [`the body armor in ${name} can be reached on hoof, and halves damage`, () => {
    const g = new Game({ area });
    g.hoverNear(() => from * 16); g.place(from * 16, 192); g.run(20);
    const start = 3 + area;
    assert.equal(g.byte('armor'), 0);
    for (const [col, row] of climb) {
      const goal = col * 16;
      let f = 0;
      while (!g.byte('armor') && !(g.byte('grounded') && g.word('py') === row * 16 && Math.abs(g.word('px') - goal) < 12)) {
        assert.ok(++f < 400 && g.byte('state') === 0, `can't get to column ${col}, row ${row}; at ${g.word('px') / 16}, ${g.word('py') / 16}`);
        for (let i = 0; i < g.guards; i++) g.poke('guard_state', 0, i);
        g.poke('alert', 0);
        const x = g.word('px'), y = g.word('py'), v = g.word('vel_x') / 16, dx = goal - x, dir = dx > 0 ? RIGHT : LEFT, buttons = [];
        const ground = g.byte('grounded'), foot = dir === RIGHT ? x + 13 + 4 : x + 2 - 4;
        // Let go early enough to stop on the spot.
        if (Math.abs(dx) > v * v * 4 + 2 || Math.sign(v) !== Math.sign(dx)) buttons.push(dir);
        if (ground ? !g.held.has(A) && !g.solid(foot >> 4, (y >> 4) + 1) : g.held.has(A) && g.word('vel_y') < 0) buttons.push(A);
        g.hold(...buttons); g.run(1);
        if (f % 60 === 0) g.checkScreen();
      }
      g.shot(`climb${area}-${col}`);
    }
    assert.equal(g.byte('armor'), 1);
    g.hold(); g.run(20); g.shot(`armor${area}`);
    // It stays on after dying, and is not there to collect again.
    g.poke('health', 1); g.place(g.word('px'), 235); g.run(100);
    assert.equal(g.byte('state'), 0);
    assert.equal(g.byte('armor'), 1);
    assert.equal(g.hearts, start);
    // Whole hearts go first, then the armored one in two halves.
    g.hoverNear(() => g.guard(0).x);
    const left = [];
    while (g.byte('state') === 0) {
      if (left.at(-1) !== g.hearts) left.push(g.hearts);
      if (g.hearts === 0.5 && !g.took) { g.took = 1; g.poke('hurt', 60); g.run(3); g.shot(`half${area}`); }
      g.poke('hurt', 0); g.place(g.guard(0).x, g.guard(0).y); g.run(1);
    }
    assert.deepEqual(left, [...Array.from({ length: start }, (_, i) => start - i), 0.5]);
  }])),
  ...Object.fromEntries([4, 5, 6, 7, 8].map((area) => [`the boss of area ${area + 1} can be beaten with ordinary reflexes`, () => {
    let wins = 0, seed = 7 + area;
    const fights = 12, left = [], random = () => (seed = seed * 48271 % 2147483647) / 2147483647;
    let time = 0;
    for (let n = 0; n < fights; n++) {
      const lag = 14 + n % 6, g = new Game({ area });
      for (let f = 0; f < 3000 && !g.byte('in_scene'); f++) { g.poke('health', 6); g.place(g.word16('cam_max') + 130, 192); g.run(1); }
      g.run(20); g.skipScene(); g.run(10 + Math.floor(random() * 40));
      assert.equal(g.hearts, 3 + area);
      for (let f = 0; f < 60 * 120 && g.byte('boss_state') === 1 && !g.byte('state'); f++) { g.fightLate(lag, random); time++; }
      if (g.byte('boss_state') === 2) { wins++; left.push(g.hearts); }
      else if (process.env.TRACE) console.log(`lost: ${g.byte('boss_hp')} left, state ${g.byte('state')}`);
    }
    console.log(`    area ${area + 1}: won ${wins} of ${fights} with slow reactions, about ${(time / fights / 60).toFixed(0)}s each, with ${left.join(' ')} of ${3 + area} hearts left`);
    assert.ok(wins >= fights * 0.7, `won only ${wins}`);
  }])),
  'dying at a boss restarts at the boss, without the scene'() {
    const g = new Game();
    g.place(g.word16('cam_max') + 100, 192);
    for (let f = 0; f < 3000 && !g.byte('in_scene'); f++) { g.poke('health', 6); g.place(g.word16('cam_max') + 120, 192); g.run(1); }
    assert.equal(g.byte('in_scene'), 1);
    g.run(20); g.skipScene(); g.run(20);
    assert.equal(g.byte('boss_state'), 1);
    g.checkScreen(); g.shot('boss');
    g.poke('health', 2); g.place(g.word('boss_x'), g.byte('boss_y') + 16); g.run(2);
    assert.equal(g.byte('deaths'), 1);
    g.run(100);
    assert.equal(g.byte('in_scene'), 0);
    assert.equal(g.byte('boss_state'), 1);
    assert.equal(g.byte('boss_hp'), define8('BOSS_HP'));
    assert.equal(g.hearts, 3);
    assert.ok(g.word('px') > g.word16('cam_max'));
  },
};
// Robot Rudolph, mercy, the credits, and Christmas.
function finale(g, step) {
  g.run(40);
  assert.equal(g.byte('boss_kind'), 9);
  assert.equal(g.byte('boss_hp'), 10, 'a full bar of health');
  assert.equal(g.song, 'robot');
  g.checkScreen(); g.shot('robot-1');
  // All ten pieces of the bar are drawn, with no more than 8 sprites on a line.
  const oam = g.shown.oam, all = [...Array(64).keys()].map((i) => ({ y: oam[i * 4], tile: oam[i * 4 + 1] })).filter((o) => o.y < 100);
  assert.equal(all.filter((o) => o.tile === define('SPR_BOSSPIP')).length, 10);
  for (let y = 0; y < 100; y++) assert.ok(all.filter((o) => o.y <= y && o.y + 8 > y).length <= 8, `too many sprites on line ${y}`);
  const hearts = g.hearts, songs = new Set();
  let f = 0;
  // Fight as hard as possible: it makes no difference.
  for (; !g.byte('in_scene') && f < 3000; f++) {
    const mode = g.byte('boss_mode');
    step(() => { g.hold(...(mode < 4 ? [RIGHT, ...(f % 20 < 3 ? [B] : [])] : [])); g.run(1); });
    if (mode < 4) assert.equal(g.byte('boss_hp'), 10);
    songs.add(g.song);
    if (f % 60 === 0) g.shot(`robot-${100 + f}`);
  }
  assert.ok(f < 3000, 'the finale ends by itself');
  assert.deepEqual([...songs].slice(0, 2), ['robot', 'none'], 'the music cuts out');
  assert.equal(g.hearts, hearts, 'nobody gets hurt');
  g.shot('robot-end');
  watchScene(g, 'mercy');
  // Credits: every line goes by.
  const lines = readFileSync('scenes/credits.txt', 'utf8').split('[roll]')[1].split('\n').map((l) => l.trim()).filter(Boolean), seen = new Set();
  for (let i = 0; i < 120 && g.byte('scroll_y') === 0; i++) g.run(1);
  assert.equal(g.song, 'credits');
  for (let i = 0; g.byte('in_scene') && i < 5000; i++) {
    g.run(1);
    if (i % 8 === 0) for (let r = 0; r < 30; r++) seen.add(g.row(r));
    if (i % 400 === 200) g.shot(`credits-${i}`);
  }
  assert.deepEqual(lines.filter((l) => !seen.has(l)), []);
  watchScene(g, 'silver_gold');
  watchScene(g, 'christmas');
  g.run(60);
  assert.equal(g.song, 'christmas');
  assert.match(g.row(24), /RRY CHRISTMAS TO ALL,/);
  g.shot('card');
  g.hold(START); g.run(4); g.hold(); g.run(60);
  assert.equal(g.byte('in_title'), 1);
  console.log(`    the finale runs ${(f / 60).toFixed(0)}s from robot to mercy`);
}
// The whole of level 1: every scene, both areas, both bosses.
for (let area = 0; area < AREAS; area++) tests[`area ${area + 1} (${levelFiles[area]}) can be finished, with its scenes`] = () => {
  const g = new Game({ area });
  let frames = 0, late = 0, boss = 0, bossDeaths = 0, lastX = 0, hits = 0;
  const step = (move) => {
    move();
    if (!g.byte('in_scene') && !g.byte('frame_ready')) { late++; lateAt.push(g.word('px')); }
    if (++frames % 10 === 0 && !g.byte('in_scene') && g.byte('state') === 0) g.checkScreen();
  };
  const lateAt = [];
  while (!g.byte('in_scene')) {
    assert.ok(frames < 5000, `bot stuck at column ${g.word('px') >> 4}`);
    assert.equal(g.byte('deaths'), 0, `bot died near column ${lastX >> 4}`);
    if (g.byte('grounded')) lastX = g.word('px');
    step(() => g.runRight(true));
    if (frames % 150 === 0) g.shot(`area${area}-${frames}`);
  }
  const reached = frames, health = g.hearts;
  watchScene(g, sceneFor(area, 'boss'));
  g.run(20);
  assert.equal(g.song, directive(area, 'boss')[0], 'boss has a theme');
  while (g.byte('boss_state') === 1) {
    assert.ok(g.byte('deaths') < 12 && frames < 60000, `boss won: ${g.byte('boss_hp')} health left after ${g.byte('deaths')} tries`);
    const hp = g.hearts, was = { mode: g.byte('boss_mode'), x: g.word('px'), bx: g.word('boss_x'), y: g.word('py'), b: g.bullets() };
    step(() => g.fightBoss());
    if (process.env.TRACE && g.hearts < hp) console.log('hit', g.byte('boss_hp'), JSON.stringify(was));
    if (++boss % 100 === 0 && boss < 900) g.shot(`fight${area}-${boss}`);
  }
  bossDeaths = g.byte('deaths');
  assert.equal(g.byte('boss_state'), 2, 'falls dramatically');
  for (let f = 0; f < 50; f++) step(() => { g.hold(); g.run(1); });
  g.shot(`fall${area}`);
  watchScene(g, sceneFor(area, 'defeat'));
  if (area === AREAS - 1) return finale(g, step);
  g.run(30);
  assert.equal(g.byte('max_health') / 2, 4 + area, 'a new heart');
  assert.equal(g.byte('boss_state'), 3);
  g.checkScreen(); g.shot(`remains${area}`);
  for (let f = 0; f < 600 && g.byte('state') !== 2; f++) step(() => { g.hold(...(g.byte('boss_state') === 3 ? [RIGHT] : [])); g.run(1); });
  assert.equal(g.byte('state'), 2, 'reaches the cage');
  g.hold();
  watchScene(g, sceneFor(area, 'outro'));
  g.run(80);
  {
    assert.equal(g.byte('area'), area + 1);
    if (sceneFor(area + 1, 'intro')) watchScene(g, sceneFor(area + 1, 'intro'));
    else { assert.equal(g.byte('state'), 0); g.checkScreen(); }
  }
  console.log(`    ${(reached / 60).toFixed(0)}s to the boss with ${health} of ${3 + area} hearts; beat the boss on try ${bossDeaths + 1}, ${(boss / 60).toFixed(0)}s of fighting; ${late} slow frames of ${frames}`);
  assert.ok(late === 0, `${late} slow frames near columns ${[...new Set(lateAt.map((v) => v >> 4))].join(' ')}`);
};

const all = Object.entries(tests);
if (process.env.ONLY || process.env.PART) {
  let failed = 0;
  for (const [i, [name, fn]] of all.entries()) {
    if (process.env.ONLY ? !name.includes(process.env.ONLY) : i !== +process.env.PART) continue;
    try { fn(); console.log(`ok   ${name}`); } catch (e) { failed++; console.log(`FAIL ${name}\n    ${e.message}`); }
  }
  process.exit(failed ? 1 : 0);
} else {
  // One process per test, a few at a time, slowest (last) first.
  const waiting = all.map((_, i) => i).reverse(), results = [];
  const worker = async () => {
    for (let i; (i = waiting.shift()) !== undefined;) {
      results[i] = await new Promise((done) => execFile(process.execPath, process.argv.slice(1),
        { env: { ...process.env, PART: String(i) } }, (error, stdout, stderr) => done({ failed: !!error, text: stdout + stderr })));
    }
  };
  await Promise.all(Array.from({ length: Math.max(1, Math.min(6, availableParallelism() - 2)) }, worker));
  console.log(results.map((r) => r.text).join('').trimEnd());
  const failed = results.filter((r) => r.failed).length;
  console.log(`${failed} of ${all.length} tests failed`);
  process.exit(failed ? 1 : 0);
}
