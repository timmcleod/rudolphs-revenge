# Rudolph's Revenge

A stealth platformer for the Nintendo Entertainment System, written in C. The same ROM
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
| Jump (hold to go higher) | Up, W, Space, or Z | A |
| Nose beam | X, C, or J | B |
| Hide in the gift box | Hold Down or S | Hold Down |
| Next page in a cutscene (hold to type faster) | Up, W, Space, or Z | A |
| Start, or skip a cutscene | Enter | Start |
| Pick a level on the title screen | Left and Right | Left and Right |

Guards and searchlights that spot you raise the alert: guards speed up, chase,
and shoot until the counter runs out. Stomping a guard is silent, but a nose
beam makes nearby guards turn around.

## Change things

- `src/tuning.h`: speed, jump, health, sight ranges, and other numbers
- `levels/`: each area, drawn in text; `1a_perimeter.txt` explains the format
- `assets/tiles.txt`: the pixel art, drawn in text
- `scenes/`: cutscene scripts; `briefing.txt` explains the format
- `assets/portraits/`: radio portraits, each with a closed and an open mouth
- `assets/font.txt`: the cutscene font
- `src/main.c`: the order of play; `level`, `player`, `shots`, `guards`, `boss`,
  and `sound` each have their own file next to it
- `src/scene.c`: cutscene player
- `nes.cfg`: how the cartridge (MMC3) is laid out
- `src/crt0.s`: startup and screen-update assembly
