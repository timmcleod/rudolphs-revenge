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
const COLS = define('LEVEL_COLS'), GOAL = define('META_GOAL');
const { BUTTON_A: A, BUTTON_LEFT: LEFT, BUTTON_RIGHT: RIGHT, BUTTON_START: START } = jsnes.Controller;

class Game {
  constructor() {
    this.nes = new jsnes.NES({ onFrame: (b) => { this.screen = b; }, emulateSound: false });
    this.nes.loadROM(rom);
    this.held = new Set();
    this.run(30);
  }
  byte(n) { return this.nes.cpu.mem[labels[`_${n}`] ?? assert.fail(`no label ${n}`)]; }
  word(n) { const a = labels[`_${n}`]; const v = this.nes.cpu.mem[a] | this.nes.cpu.mem[a + 1] << 8; return v > 32767 ? v - 65536 : v; }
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
    if (jump) this.hold(RIGHT, A); else this.hold(RIGHT);
    this.run(1);
  }
  run(frames) {
    while (frames--) {
      // What appears on screen is the state computed during the frame before.
      this.shown = { cam: this.word('cam'), px: this.word('px'), py: this.word('py'), state: this.byte('state') };
      this.nes.frame();
    }
  }
  // Pixels must match the level map, which catches scrolling mistakes.
  checkScreen() {
    const { cam, px, py, state } = this.shown, chr = readFileSync('build/tiles.chr'), mem = this.nes.cpu.mem;
    const palettes = labels._meta_palette, tiles = labels._meta_tiles;
    const colors = new Map();
    for (let y = 8; y < 232; y += 3) for (let x = 8; x < 248; x += 3) {
      const wx = x + cam, t = this.tile(wx >> 4, y >> 4);
      const sx = px - cam, sy = py;
      if (x >= sx - 3 && x < sx + 19 && y >= sy - 5 && y < sy + 21) continue; // Rudolph
      if (state === 2 && y >= 78 && y < 92) continue;            // text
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
    console.log(`    finished in ${(frames / 60).toFixed(1)}s`);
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
