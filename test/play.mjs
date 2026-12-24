// Plays the real ROM in an emulator, reading the game's variables from memory.
// Pass a folder to also save screenshots there.
import assert from 'node:assert/strict';
import { readFileSync, writeFileSync } from 'node:fs';
import { deflateSync } from 'node:zlib';
import * as jsnes from 'jsnes';

const rom = readFileSync('build/rudolph.nes', 'binary');
const shots = process.argv[2];
const labels = Object.fromEntries(readFileSync('build/labels.txt', 'utf8')
  .split('\n').filter(Boolean).map((l) => l.split(' ')).map(([, a, n]) => [n.slice(1), parseInt(a, 16)]));
const header = readFileSync('build/assets.h', 'utf8');
const define = (n) => +header.match(new RegExp(`#define ${n} (\\d+)`))[1];
const ENEMY_ROWS = header.match(/enemy_rows\[\d+\] = \{([^}]*)/)[1].split(',').filter((v) => v.trim()).map(Number);
const COLS = define('LEVEL_COLS'), GOAL = define('META_GOAL');
const { BUTTON_A: A, BUTTON_B: B, BUTTON_LEFT: LEFT, BUTTON_RIGHT: RIGHT, BUTTON_START: START } = jsnes.Controller;

class Game {
  constructor(options = {}) {
    this.nes = new jsnes.NES({ onFrame: (b) => { this.screen = b; }, emulateSound: false });
    this.nes.loadROM(rom);
    this.held = new Set();
    if (options.scene) return;
    this.run(30);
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
  byte(n) { return this.nes.cpu.mem[labels[`_${n}`] ?? assert.fail(`no label ${n}`)]; }
  word(n) { const a = labels[`_${n}`]; const v = this.nes.cpu.mem[a] | this.nes.cpu.mem[a + 1] << 8; return v > 32767 ? v - 65536 : v; }
  enemy(i) {
    const at = labels._enemy_x + i * 2, mem = this.nes.cpu.mem;
    return { state: mem[labels._enemy_state + i], x: mem[at] | mem[at + 1] << 8, row: ENEMY_ROWS[i] };
  }
  // Drop Rudolph somewhere, standing still, and let the camera catch up.
  place(x, y) {
    const mem = this.nes.cpu.mem;
    const set = (n, v) => { mem[labels[`_${n}`]] = v & 255; mem[labels[`_${n}`] + 1] = v >> 8 & 255; };
    set('pos_x', x * 16); set('pos_y', y * 16); set('px', x); set('py', y); set('vel_x', 0); set('vel_y', 0);
  }
  // Hover above the level near a soldier until it is awake and on screen.
  goNear(i, dx) {
    for (let f = 0; f < 200; f++) { this.place(this.enemy(i).x + dx, 0); this.run(1); }
  }
  tile(c, r) { return r < 0 || r > 14 ? 0 : this.nes.cpu.mem[labels._level + c * 16 + r]; }
  solid(c, r) { return this.nes.cpu.mem[labels._meta_solid + this.tile(c, r)] === 1; }
  hold(...buttons) {
    for (const b of this.held) if (!buttons.includes(b)) this.nes.buttonUp(1, b);
    for (const b of buttons) if (!this.held.has(b)) this.nes.buttonDown(1, b);
    this.held = new Set(buttons);
  }
  // One frame of a simple player: run right, jump at walls and maybe at pits.
  runRight(jumpPits) {
    const x = this.word('px'), foot = (this.word('py') + 15) >> 4;
    let jump = this.held.has(A) && this.word('vel_y') < 0;
    if (this.byte('grounded') && !this.held.has(A)) {
      let floor = !jumpPits;
      for (let r = foot + 1; r < 15; r++) floor ||= this.solid((x + 10) >> 4, r);
      jump = this.solid((x + 24) >> 4, foot) || !floor;
    }
    const target = ENEMY_ROWS.some((row, i) => {
      const e = this.enemy(i), y = this.word('py');
      return e.state === 1 && e.x > x && e.x < x + 110 && Math.abs(y - row * 16) < 12;
    });
    const buttons = [RIGHT];
    if (jump) buttons.push(A);
    if (target && !this.held.has(B)) buttons.push(B);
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
    const colors = new Map();
    for (let i = 0; i < 256; i += 4) if (oam[i] < 240)
      for (let y = 1; y < 9; y++) for (let x = 0; x < 8; x++) covered.add((oam[i] + y) * 256 + oam[i + 3] + x);
    for (let y = 8; y < 232; y += 3) for (let x = 8; x < 248; x += 3) {
      const wx = x + cam, t = this.tile(wx >> 4, y >> 4);
      if (covered.has(y * 256 + x)) continue; // hidden by a sprite
      const id = mem[tiles + t * 4 + ((y >> 3) & 1) * 2 + ((wx >> 3) & 1)];
      const bit = 7 - (wx & 7), at = id * 16 + (y & 7);
      const v = (chr[at] >> bit & 1) | (chr[at + 8] >> bit & 1) << 1;
      const key = v ? mem[palettes + t] * 4 + v : 0, got = this.screen[y * 256 + x];
      if (!colors.has(key)) colors.set(key, got);
      assert.equal(got, colors.get(key), `wrong pixel at screen ${x},${y} with camera ${cam}`);
    }
    assert.ok(colors.size > 3, 'screen is blank');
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

const tests = {
  'briefing shows every word of the script, in order, then starts the level'() {
    const said = [], black = [];
    let part, speaker;
    for (const l of readFileSync('scenes/briefing.txt', 'utf8').split('\n').map((x) => x.trim())) {
      if (!l || l.startsWith(';')) continue;
      if (l.startsWith('[')) part = l;
      else if (part === '[black]') black.push(l);
      else said.push(l);
    }
    const g = new Game({ scene: true });
    const seenBlack = [], seenSaid = [];
    let frames = 0, pages = 0, shot = 0;
    g.run(20);
    assert.equal(g.byte('in_scene'), 1);
    while (g.byte('in_scene')) {
      // Wait for the arrow, which means the page is complete.
      let waited = 0;
      while (g.byte('in_scene') && g.nes.ppu.vramMem[0x2000 + 25 * 32 + 28] === 0) {
        g.run(1); frames++;
        assert.ok(++waited < 900, 'page never finished');
      }
      if (!g.byte('in_scene')) break;
      const name = g.row(15);
      if (name) {
        const words = [17, 19, 21, 23].map((r) => g.row(r)).filter(Boolean).join(' ');
        if (name === speaker && !seenSaid.at(-1).done) seenSaid.at(-1).words += ` ${words}`;
        else seenSaid.push({ name, words });
        const now = seenSaid.at(-1);
        now.done = said.includes(`${now.name}: ${now.words}`);
        speaker = name;
        assert.match(g.row(27), /^A:Next +Start:Skip$/);
      } else seenBlack.push(...[11, 13, 15, 17].map((r) => g.row(r)).filter(Boolean));
      if (pages === 0 || pages === 3 || pages === 4 || pages === 7) g.shot(`scene-${pages}`);
      pages++;
      g.hold(A); g.run(3); g.hold(); g.run(8);
    }
    assert.deepEqual(seenBlack, black);
    assert.deepEqual(seenSaid.map((s) => `${s.name}: ${s.words}`), said);
    console.log(`    ${pages} pages, ${(frames / 60).toFixed(0)}s of typing`);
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
        while (g.nes.ppu.vramMem[0x2000 + 25 * 32 + 28] === 0) {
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
  'soldiers patrol their floor without walking off'() {
    ENEMY_ROWS.forEach((row, i) => {
      const g = new Game();
      g.goNear(i, -100);
      const seen = new Set();
      let turns = 0, last = g.enemy(i).x, dir = 0;
      for (let f = 0; f < 900; f++) {
        g.place(Math.max(0, g.enemy(i).x - 100), 0); g.run(1);
        const { x } = g.enemy(i);
        for (const c of [x >> 4, (x + 15) >> 4])
          assert.ok(g.solid(c, row + 1) && !g.solid(c, row), `soldier ${i} off its floor at x=${x}`);
        if (x !== last) { if (dir && Math.sign(x - last) !== dir) turns++; dir = Math.sign(x - last); }
        last = x; seen.add(x);
      }
      assert.ok(turns > 0 && seen.size > 16, `soldier ${i} turned ${turns} times`);
    });
  },
  'stomping defeats a soldier and bounces'() {
    const g = new Game();
    g.goNear(0, -60);
    g.place(g.enemy(0).x, ENEMY_ROWS[0] * 16 - 50);
    let bounced = false;
    for (let f = 0; f < 40; f++) { g.run(1); bounced ||= g.word('vel_y') < 0; if (g.enemy(0).state === 2) g.shot('stomp'); }
    assert.equal(g.enemy(0).state, 0);
    assert.ok(bounced);
    assert.equal(g.byte('health'), 3);
  },
  'touching a soldier hurts once per flash, and three hits restart'() {
    const g = new Game();
    g.goNear(0, -60);
    const touch = () => { g.place(g.enemy(0).x - 4, ENEMY_ROWS[0] * 16); g.run(2); };
    touch();
    assert.equal(g.byte('health'), 2);
    touch();
    assert.equal(g.byte('health'), 2, 'safe while flashing');
    for (const left of [1, 0]) { g.goNear(0, -60); touch(); assert.equal(g.byte('health'), left); }
    assert.equal(g.byte('deaths'), 1);
    g.run(90);
    assert.equal(g.byte('state'), 0);
    assert.equal(g.byte('health'), 3);
    assert.ok(g.word('px') < 100);
    g.checkScreen();
  },
  'nose beam defeats soldiers, runs out, and refills'() {
    const g = new Game();
    g.goNear(0, -70);
    g.place(g.enemy(0).x - 70, ENEMY_ROWS[0] * 16); g.run(2);
    g.hold(RIGHT); g.run(1); g.hold(B); g.run(5); g.shot('beam'); g.hold(); g.run(60);
    assert.equal(g.enemy(0).state, 0);
    assert.equal(g.byte('health'), 3);
    const h = new Game();
    let shots = 0;
    for (let i = 0; i < 6; i++) {
      const before = h.byte('glow');
      h.hold(B); h.run(2); h.hold(); h.run(2);
      if (h.byte('glow') < before) shots++;
    }
    assert.equal(shots, 2, 'two beams at once at most');
    h.run(80);
    const start = h.byte('glow');
    h.run(300);
    assert.ok(start < 96 && h.byte('glow') === 96, 'refills to full');
  },
  'level can be finished, and scrolling draws correctly both ways'() {
    const g = new Game();
    let frames = 0, late = 0, lastX = 0;
    while (g.byte('state') !== 2) {
      assert.ok(++frames < 3600, `bot stuck at x=${g.word('px')}`);
      assert.equal(g.byte('deaths'), 0, `bot died near column ${lastX >> 4}`);
      if (g.byte('grounded')) lastX = g.word('px');
      g.runRight(true);
      // The emulator stops as vblank begins, when the next frame must be ready.
      if (!g.byte('frame_ready')) late++;
      if (frames % 10 === 0 && g.byte('state') === 0) g.checkScreen();
      if (frames % 200 === 0) g.shot(`run-${frames}`);
    }
    assert.equal(late, 0, `${late} frames took too long to compute`);
    g.hold(); g.run(60);
    g.shot('clear');
    console.log(`    finished in ${(frames / 60).toFixed(1)}s with ${g.byte('health')} of 3 health, ${ENEMY_ROWS.filter((_, i) => g.enemy(i).state === 0).length} of ${ENEMY_ROWS.length} soldiers defeated`);
    g.checkScreen();
    g.hold(START); g.run(20); g.hold(); g.run(10);
    assert.equal(g.byte('state'), 0);
    assert.ok(g.word('px') < 100);
    // Run back and forth over the first screens.
    for (const [dir, n] of [[RIGHT, 110], [LEFT, 140], [RIGHT, 110]])
      for (let f = 0; f < n; f++) { g.hold(dir); g.run(1); g.checkScreen(); }
  },
};

let failed = 0;
for (const [name, fn] of Object.entries(tests)) {
  try { fn(); console.log(`ok   ${name}`); } catch (e) { failed++; console.log(`FAIL ${name}\n    ${e.message}`); }
}
console.log(`Level is ${COLS} columns; ${failed} of ${Object.keys(tests).length} tests failed`);
process.exit(failed ? 1 : 0);
