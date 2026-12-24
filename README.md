# Rudolph's Revenge

A platformer for the Nintendo Entertainment System, written in C. The same ROM
runs in the browser, in desktop NES emulators, and on a real console with a
flash cartridge.

## Play

Needs [Node.js](https://nodejs.org) and the cc65 compiler (`brew install cc65`).

    npm start        # build, then play at http://localhost:8080
    npm test         # build, then a bot plays the ROM and checks it

The ROM is `build/rudolph.nes`. The web version is the `dist/` folder, which can
go on any static web host.

| | Browser | NES |
|---|---|---|
| Move | Arrow keys or A/D | D-pad |
| Jump (hold to go higher) | Space or Z | A |
| Nose beam | X, C, or J | B |
| Next page in a cutscene (hold to type faster) | Space or Z | A |
| Skip a cutscene, or restart after clearing | Enter | Start |

## Change things

- `src/tuning.h`: speed, jump height, gravity
- `levels/level1.txt`: the level, drawn in text
- `assets/tiles.txt`: the pixel art, drawn in text
- `scenes/`: cutscene scripts; `briefing.txt` explains the format
- `assets/portraits/`: radio portraits, each with a closed and an open mouth
- `assets/font.txt`: the cutscene font
- `src/main.c`: game code
- `src/scene.c`: cutscene player
- `nes.cfg`: how the cartridge (MMC3) is laid out
- `src/crt0.s`: startup and screen-update assembly
