// Plays the game and checks it. Pass a folder to also save screenshots there.
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { execFile } from 'node:child_process';
import { availableParallelism } from 'node:os';
import { Game, labels, define, define8, directive, sceneFor, levelFiles, shots, SONGS, ARROW, AREAS, MAX_LIGHTS, A, B, LEFT, RIGHT, START, DOWN, UP } from './game.mjs';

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
  'the famous code gives 30 hits, from a gamepad or the web page'() {
    // The page's Up key also presses A.
    for (const up of [[UP], [UP, A]]) for (const level of [0, 2]) {
      const g = new Game({ title: true });
      const press = (...b) => { g.hold(...b); g.run(3); g.hold(); g.run(3); };
      for (let i = 0; i < level; i++) press(RIGHT);
      press(B); press(...up);                  // a false start, and one Up too many
      press(...up); press(...up); press(DOWN); press(DOWN);
      press(LEFT); press(RIGHT); press(LEFT); press(RIGHT); press(B);
      assert.equal(g.byte('tough'), 0);
      press(A); g.run(20);
      assert.equal(g.byte('tough'), 1);
      assert.equal(g.byte('in_title'), 1, 'its A does not start the game');
      assert.match(g.row(19), new RegExp(`LEVEL ${level + 1} `), 'the level is as it was');
      assert.match(g.row(21), /ARMORED/);
      if (!level) g.shot('code');
      press(START); g.run(60);
      assert.equal(g.byte('area'), level * 2);
      g.skipScene(); g.run(30);
      if (!level) g.shot('armored');
      // Even heavy hits in an alert cost one.
      let hits = 0;
      for (; hits < 40 && !g.byte('state'); hits++) {
        const was = g.byte('health');
        g.poke('hurt', 0); g.poke('alert', 50); g.poke('extra', 2);
        for (let f = 0; f < 60 && g.byte('health') === was; f++) {
          const x = g.word('px') + 4;
          g.poke('bul_kind', 1, 0); g.poke('bul_x', x & 255, 0); g.poke('bul_x', x >> 8, 1); { const y = (g.word('py') + 6) * 16; g.poke('bul_y', y & 255, 0); g.poke('bul_y', y >> 8, 1); }
          g.run(1);
        }
        assert.equal(g.byte('health'), was - 1);
      }
      assert.equal(hits, 30);
    }
    const g = new Game({ title: true });
    for (const b of [UP, UP, DOWN, DOWN, LEFT, RIGHT, LEFT, B, A]) { g.hold(b); g.run(3); g.hold(); g.run(3); }
    assert.equal(g.byte('tough'), 0, 'a wrong code does nothing');
    assert.equal(g.byte('in_title'), 0);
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
      const g = besideGuard(area, i, -100);
      g.noFoes(); g.poke('alert', 0); g.run(1);
      const row = g.guard(i).y >> 4, seen = new Set();
      let turns = 0, last = g.guard(i).x, dir = 0; // patrols, once no bat or drone is about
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
  'running past everyone does not work: the gates shut'() {
    const got = [];
    for (let area = 0; area < AREAS - 1; area++) {
      const g = new Game({ area });
      let deaths = 0;
      for (let f = 0; f < 60 * 60 && !g.byte('in_scene'); f++) { g.runRight(true, true); deaths = g.byte('deaths'); } // never fires, never hides
      got.push(g.byte('in_scene') && !deaths ? 'through' : `${deaths} deaths`);
    }
    console.log(`    a minute of running: ${got.join(', ')}`);
    assert.ok(!got.includes('through'));
  },
  'a gate shuts for the alert, opens after it, and is where Rudolph comes back'() {
    for (let area = 0; area < AREAS - 1; area++) for (const n of [0, 1]) {
      const g = new Game({ area }), col = g.at('gate_cols', area * 2 + n), row = g.at('gate_rows', area * 2 + n);
      const clear = () => { g.noFoes(); for (let i = 0; i < 8; i++) g.poke('guard_state', 0, i); g.poke('squad', 1); };
      clear(); g.hoverNear(() => (col - 2) * 16); clear();
      g.place((col - 2) * 16, row * 16);
      for (let f = 0; f < 60; f++) { clear(); g.poke('alert', 50); g.hold(RIGHT); g.run(1); }
      assert.equal(g.word('px'), col * 16 - 10, `area ${area + 1}: gate ${n + 1} is shut`);
      if (n === 0) { g.shot(`gate${area}`); g.checkScreen(); }
      g.poke('alert', 0);
      for (let f = 0; f < 30; f++) { clear(); g.hold(RIGHT); g.run(1); }
      assert.ok(g.word('px') > col * 16 + 8, 'open');
      assert.equal(g.byte('checkpoint'), col);
      g.hold(); g.poke('health', 1); g.place(g.word('px'), 238); g.run(100);
      assert.equal(g.byte('state'), 0);
      assert.equal(g.word('px') >> 4, col + 1);
      assert.equal(g.byte('grounded'), 1);
    }
  },
  'beating the whole squad ends the alert'() {
    const g = besideGuard(0, 1, -50);
    g.noFoes(); g.poke('health', 4);
    g.place(g.guard(1).x - 50, g.guard(1).y); g.poke('guard_right', 0, 1);
    for (let f = 0; f < 20 && !g.byte('alert'); f++) g.run(1);
    assert.equal(g.byte('squad'), 4);
    let most = 0, beaten = 0, f = 0;
    const was = [];
    for (; f < 3000 && g.byte('alert'); f++) {
      g.poke('hurt', 60); g.poke('alert', 99);
      const here = [...Array(8).keys()].filter((i) => g.guard(i).state === 1 && Math.abs(g.guard(i).x - g.word('px')) < 170);
      most = Math.max(most, here.length);
      // Each one goes down a while after arriving.
      for (const i of here) if ((was[i] = (was[i] ?? 0) + 1) > 100) { g.poke('guard_state', 3, i); was[i] = 0; beaten++; }
      g.run(1);
    }
    assert.ok(f < 3000, 'the alert ends');
    assert.equal(beaten, 5, 'the guard who saw him, and four more');
    assert.equal(g.hearts, 3, 'wins back a heart');
  },
  'the box can creep, but freezes under a guard\'s eye or is caught'() {
    const creep = (freeze) => {
      const g = besideGuard(0, 1, -40);
      g.noFoes();
      g.poke('guard_right', 1, 1); g.place(g.guard(1).x - 40, g.guard(1).y);
      g.hold(DOWN, RIGHT); g.run(40);
      assert.equal(g.byte('alert'), 0);
      const from = g.word('px'); g.run(20);
      assert.ok(g.word('px') - from > 8 && g.word('px') - from < 16, 'slowly');
      g.poke('guard_right', 0, 1); // he turns around
      for (let f = 0; f < 60; f++) {
        if (freeze && g.at('guard_mood', 1)) g.hold(DOWN);
        g.run(1);
        if (f === 12) g.shot(`creep${+freeze}`);
      }
      return g.byte('alert');
    };
    assert.equal(creep(true), 0);
    assert.ok(creep(false) > 80);
  },
  'each new enemy wakes for a careless Rudolph, and not for a box'() {
    const calm = { 0: 64, 1: 48, 2: 20, 3: 0, 4: -64 }; // how near to try, in pixels
    for (let area = 0; area < AREAS - 1; area++) {
      const theme = new Game({ area }).at('area_theme', area), dx = calm[theme];
      const meet = (box) => {
        const g = new Game({ area });
        // The first one with floor below it.
        const n = [0, 1, 2, 3].find((i) => i < g.foes && g.solid((g.foe(i).x + dx) >> 4, 13)), home = g.foe(n);
        const only = () => { for (let i = 0; i < 8; i++) g.poke('guard_state', 0, i); for (let i = 0; i < 4; i++) if (i !== n) g.poke('foe_state', 0, i); g.poke('squad', 1); };
        only(); g.poke('foe_state', 0, n);
        g.hoverNear(() => home.x + dx); g.poke('alert', 0); g.poke('foe_state', 1, n); g.poke('foe_right', 0, n);
        g.place(home.x + dx, 192);
        let woke = 0, hurt = 0;
        for (let f = 0; f < 200; f++) {
          only();
          if (f < 4) { for (let i = 0; i < 6; i++) g.poke('bul_kind', 0, i); g.poke('health', (3 + area) * 2); g.poke('hurt', 0); }
          if (box) { g.hold(DOWN); if (f < 4) { g.poke('foe_state', 1, n); g.poke('foe_timer', 0, n); g.poke('foe_right', 0, n); g.poke('alert', 0); } }
          else if (theme <= 1) g.hold(f % 80 < 40 ? LEFT : RIGHT);   // galloping about
          g.run(1);
          if (f === (theme === 4 ? 20 : 60)) g.shot(`foe${area}-${box ? 'box' : 'awake'}`);
          if (f > 3 && (g.foe(n).state !== 1 || g.byte('alert'))) woke = 1;
          if (g.hearts < 3 + area) hurt = 1;
        }
        return { woke, hurt, alert: g.byte('alert') };
      };
      assert.equal(meet(false).woke, 1, `area ${area + 1}: wakes`);
      const box = meet(true);
      assert.deepEqual([box.woke, box.hurt, box.alert], [0, 0, 0], `area ${area + 1}: fooled by the box`);
    }
  },
  'steel reindeer shrug off beams from the front, and can be taken down from behind'() {
    const g = new Game({ area: 6 });
    const only = () => { for (let i = 0; i < 8; i++) g.poke('guard_state', 0, i); for (let i = 1; i < 4; i++) g.poke('foe_state', 0, i); g.poke('squad', 1); };
    g.hoverNear(() => g.foe(0).x - 60); only(); g.poke('alert', 0);
    g.place(g.foe(0).x - 60, g.foe(0).y); g.poke('foe_right', 0);
    g.hold(RIGHT); g.run(1); g.hold(B); g.run(18);
    assert.equal(g.at('foe_hp', 0), 2);
    const h = new Game({ area: 6 });
    h.hoverNear(() => h.foe(0).x + 24); for (let i = 0; i < 8; i++) h.poke('guard_state', 0, i); h.poke('alert', 0);
    h.poke('foe_right', 0); h.place(h.foe(0).x + 24, h.foe(0).y); h.run(2);
    h.hold(B); h.run(3); h.shot('steelgrab'); h.hold(); h.run(60);
    assert.equal(h.foe(0).state, 0);
    assert.equal(h.byte('alert'), 0);
  },
  'a boss gives warning before a hit that costs extra'() {
    for (const [area, cost] of [[0, 2], [3, 2], [7, 3]]) {
      const g = new Game({ area });
      for (let f = 0; f < 3000 && !g.byte('in_scene'); f++) { g.poke('health', 6); g.poke('alert', 0); g.place(g.word16('cam_max') + 130, 192); g.run(1); }
      g.run(20); g.skipScene(); g.run(20);
      let warned = 0;
      for (let f = 0; f < 4000 && g.byte('boss_mode') !== 6; f++) { warned = g.byte('boss_mode') === 8 ? warned + 1 : 0; g.place(g.word16('cam_max') + 100, 40); g.run(1); if (warned === 20) g.shot(`warning${area}`); }
      assert.ok(warned >= 30, `area ${area + 1}: ${warned} frames of warning`);
      const before = g.hearts;
      for (let f = 0; f < 60 && g.hearts === before && g.byte('boss_mode') === 6; f++) { g.poke('hurt', 0); g.place(g.word('boss_x'), 192); g.run(1); }
      assert.equal(before - g.hearts, cost, `area ${area + 1}`);
    }
  },
  'bosses dodge a beam, but not two in a row'() {
    for (const area of [0, 4, 7]) {
      const g = new Game({ area });
      for (let f = 0; f < 3000 && !g.byte('in_scene'); f++) { g.poke('health', 6); g.poke('alert', 0); g.place(g.word16('cam_max') + 130, 192); g.run(1); }
      g.run(20); g.skipScene(); g.run(8);
      const mode = g.byte('boss_mode'), hp = g.byte('boss_hp');
      g.hold(RIGHT); g.run(2); g.hold(B); g.run(2); g.hold();
      let moved = false;
      for (let f = 0; f < 70 && !moved; f++) { g.run(1); moved ||= g.byte('boss_mode') !== mode; }
      assert.ok(moved, `area ${area + 1} reacts`);
      assert.equal(g.byte('boss_hp'), hp, `area ${area + 1} is not hit`);
      assert.ok(g.byte('cool') > 40, 'and can not do it again at once');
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
        past.push({ x: g.word('boss_x'), mode: g.byte('boss_mode'), knives: [...g.bullets(), ...g.look().bullets.filter((b) => b.kind === 5)] });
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
        g.noFoes(); g.poke('alert', 0);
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
    for (let f = 0; g.byte('state') === 0; f++) {
      assert.ok(f < 2000, 'the guard hurts');
      g.noFoes(); g.poke('alert', 0); g.poke('guard_right', 0);
      if (left.at(-1) !== g.hearts) left.push(g.hearts);
      if (g.hearts === 0.5 && !g.took) { g.took = 1; g.poke('hurt', 60); g.run(3); g.shot(`half${area}`); }
      // Not on the frames when he looks, which would raise the alert and cost more.
      g.poke('hurt', (g.byte('frame') & 3) === 3 ? 9 : 0); g.place(g.guard(0).x - 4, g.guard(0).y); g.run(1);
    }
    assert.deepEqual(left, [...Array.from({ length: start }, (_, i) => start - i), 0.5]);
  }])),
  ...Object.fromEntries([0, 1, 3, 4, 5, 6, 7, 8].map((area) => [`the boss of area ${area + 1} can be beaten with ordinary reflexes`, () => {
    let wins = 0, seed = 7 + area;
    const fights = 12, left = [], random = () => (seed = seed * 48271 % 2147483647) / 2147483647;
    let time = 0;
    for (let n = 0; n < fights; n++) {
      const lag = 14 + n % 6, g = new Game({ area });
      for (let f = 0; f < 3000 && !g.byte('in_scene'); f++) { g.poke('health', 6); g.poke('alert', 0); g.place(g.word16('cam_max') + 130, 192); g.run(1); }
      g.run(20); g.skipScene(); g.run(10 + Math.floor(random() * 40));
      assert.equal(g.hearts, 3 + area);
      for (let f = 0; f < 60 * 120 && g.byte('boss_state') === 1 && !g.byte('state'); f++) { g.fightLate(lag, random); time++; }
      if (g.byte('boss_state') === 2) { wins++; left.push(g.hearts); }
      else if (process.env.TRACE) console.log(`lost: ${g.byte('boss_hp')} left, state ${g.byte('state')}`);
    }
    console.log(`    area ${area + 1}: won ${wins} of ${fights} with slow reactions, about ${(time / fights / 60).toFixed(0)}s each, with ${left.join(' ')} of ${3 + area} hearts left`);
    assert.ok(wins >= fights * 0.6, `won only ${wins}`);
  }])),
  'a boss gets his last words even if Rudolph is already at the cage'() {
    const g = new Game();
    for (let f = 0; f < 3000 && !g.byte('in_scene'); f++) { g.poke('health', 6); g.poke('alert', 0); g.place(g.word16('cam_max') + 130, 192); g.run(1); }
    g.run(20); g.skipScene(); g.run(20);
    g.poke('boss_state', 2); g.poke('wait', 20);
    for (let f = 0; f < 60 && !g.byte('in_scene'); f++) { g.place(g.word16('cam_max') + 224, 192); g.run(1); }
    watchScene(g, sceneFor(0, 'defeat'));
    g.run(10);
    assert.equal(g.byte('max_health') / 2, 4, 'and leaves a heart');
  },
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
// Every area with its scenes, by a player who never sneaks.
for (let area = 0; area < AREAS; area++) tests[`area ${area + 1} (${levelFiles[area]}) can be finished, with its scenes`] = () => {
  const g = new Game({ area });
  let frames = 0, late = 0, boss = 0, bossDeaths = 0, lastX = 0, hits = 0;
  let lastPx = 0, quiet = 0; // frames since the screen was last off, as it is after dying
  const step = (move) => {
    move();
    quiet = g.byte('state') === 1 || g.byte('in_scene') || g.word('px') < lastPx - 100 ? -30 : quiet + 1;
    lastPx = g.word('px');
    if (quiet > 0 && !g.byte('frame_ready')) { late++; lateAt.push(g.word('px')); }
    if (++frames % 10 === 0 && quiet > 2) g.checkScreen();
  };
  const lateAt = [];
  while (!g.byte('in_scene')) {
    assert.ok(frames < 12000, `bot stuck at column ${g.word('px') >> 4}`);
    assert.ok(g.byte('deaths') < 4, `bot keeps dying near column ${lastX >> 4}`);
    if (g.byte('grounded')) lastX = g.word('px');
    step(() => g.blast());
    if (frames % 150 === 0) g.shot(`area${area}-${frames}`);
  }
  const reached = frames, health = g.hearts, fell = g.byte('deaths');
  g.poke('deaths', 0);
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
  console.log(`    ${(reached / 60).toFixed(0)}s of fighting to the boss, with ${fell} deaths and ${health} of ${3 + area} hearts left; beat the boss on try ${bossDeaths + 1}, ${(boss / 60).toFixed(0)}s of fighting; ${late} slow frames of ${frames}`);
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
        { timeout: 150000, env: { ...process.env, PART: String(i) } }, (error, stdout, stderr) => done({ failed: !!error, text: stdout + stderr })));
    }
  };
  await Promise.all(Array.from({ length: Math.max(1, Math.min(6, availableParallelism() - 2)) }, worker));
  console.log(results.map((r) => r.text).join('').trimEnd());
  const failed = results.filter((r) => r.failed).length;
  console.log(`${failed} of ${all.length} tests failed`);
  process.exit(failed ? 1 : 0);
}
