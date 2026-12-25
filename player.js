// Runs the ROM (inlined by tools/build-web.mjs) in the jsnes emulator.
// This drives jsnes.NES directly: the jsnes.Browser wrapper stops drawing when
// the sound card runs at a rate other than 44100 Hz, as most Macs do.
const screen = document.getElementById('screen');
const startButton = document.getElementById('start');
const canvas = document.getElementById('canvas');
const context = canvas.getContext('2d');
const image = context.createImageData(256, 240);
const pixels = new Uint32Array(image.data.buffer);
const FRAME_MS = 1000 / 60.0988;
let nes, speakers;

function resize() {
  // Whole-number scaling keeps every pixel the same size.
  const scale = Math.max(1, Math.floor(Math.min(innerWidth / 256, (innerHeight - 80) / 240)));
  screen.style.width = `${256 * scale}px`;
  screen.style.height = `${240 * scale}px`;
}

const NES = { A: 0, B: 1, SELECT: 2, START: 3, UP: 4, DOWN: 5, LEFT: 6, RIGHT: 7 };
// Up jumps, and is also the real Up for the title screen.
const UP = [NES.UP, NES.A];
const KEYS = {
  32: NES.A, 90: NES.A,
  88: NES.B, 67: NES.B, 74: NES.B,
  37: NES.LEFT, 65: NES.LEFT, 39: NES.RIGHT, 68: NES.RIGHT,
  38: UP, 87: UP, 40: NES.DOWN, 83: NES.DOWN,
  13: NES.START,
};

// Collects each frame's sound and queues it to play right after the last one.
function createSpeakers() {
  const audio = new AudioContext();
  audio.resume();
  const volume = audio.createGain();
  volume.connect(audio.destination);
  const samples = new Float32Array(4096);
  let count = 0, playAt = 0;
  return {
    sampleRate: audio.sampleRate,
    toggleMute() { volume.gain.value = volume.gain.value ? 0 : 1; },
    write(left, right) { if (count < samples.length) samples[count++] = (left + right) / 2; },
    flush() {
      const now = audio.currentTime;
      if (playAt < now) playAt = now + 0.04;          // fell behind: rebuild a small cushion
      if (count && audio.state === 'running' && playAt < now + 0.15) {
        const buffer = audio.createBuffer(1, count, audio.sampleRate);
        buffer.getChannelData(0).set(samples.subarray(0, count));
        const source = audio.createBufferSource();
        source.buffer = buffer;
        source.connect(volume);
        source.start(playAt);
        playAt += buffer.duration;
      }
      count = 0;
    },
  };
}

// Browsers only allow sound after a key press or click, so wait for one.
function start(event) {
  if (nes || event.metaKey || event.ctrlKey || event.altKey) return;
  event.preventDefault();
  startButton.remove();

  speakers = createSpeakers();
  nes = new jsnes.NES({
    sampleRate: speakers.sampleRate,
    onAudioSample: speakers.write,
    onFrame: (frame) => { for (let i = 0; i < pixels.length; i++) pixels[i] = 0xFF000000 | frame[i]; },
  });
  nes.loadROM(atob(ROM_BASE64));

  let last = performance.now(), owed = 0;
  requestAnimationFrame(function tick(now) {
    // Keep NES speed on any display; after a long pause, don't race to catch up.
    owed = Math.min(owed + Math.max(0, now - last), FRAME_MS * 4);
    last = now;
    try {
      for (; owed >= FRAME_MS; owed -= FRAME_MS) {
        nes.frame();
        speakers.flush();
      }
    } catch (e) {
      console.error(e);
      alert(`The emulator stopped: ${e.message}`);
      return;
    }
    context.putImageData(image, 0, 0);
    requestAnimationFrame(tick);
  });
}

function onKey(event) {
  const button = KEYS[event.keyCode];
  if (!nes) {
    if (event.type === 'keydown') start(event);
  } else if (event.code === 'KeyM') {
    if (event.type === 'keydown' && !event.repeat) speakers.toggleMute();
  } else if (button !== undefined && (event.type === 'keyup' || !(event.metaKey || event.ctrlKey))) {
    event.preventDefault();
    for (const b of [button].flat()) {
      if (event.type === 'keydown') nes.buttonDown(1, b);
      else nes.buttonUp(1, b);
    }
  }
}

// A key released while the window is unfocused would otherwise stay held.
addEventListener('blur', () => {
  if (nes) for (const button of Object.values(NES)) nes.buttonUp(1, button);
});
addEventListener('resize', resize);
addEventListener('keydown', onKey);
addEventListener('keyup', onKey);
startButton.addEventListener('click', start);
resize();
