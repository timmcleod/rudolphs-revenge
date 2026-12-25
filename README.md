# Rudolph's Revenge

A stealth platformer for the Nintendo Entertainment System, written in C. The same ROM
runs in the browser, in desktop NES emulators, and on a real console with a
flash cartridge.

## Play

**[Play it in your browser](https://timmcleod.github.io/rudolphs-revenge/)**

To build it yourself, you need [Node.js](https://nodejs.org) and the cc65
compiler (`brew install cc65`), then run `npm install` once.

    npm start        # build, then play at http://localhost:8080
    npm test         # build, then a bot plays the ROM and checks it
    npm run test:sneak   # slower: proves every area can be finished unseen

The ROM is `build/rudolph.nes`. The web version is the `dist/` folder, which can
go on any static web host.

| | Browser | NES |
|---|---|---|
| Move | Arrow keys or A/D | D-pad |
| Jump (hold to go higher) | Up, W, Space, or Z | A |
| Nose beam | X, C, or J | B |
| Silent takedown, close behind a guard | X, C, or J | B |
| Hide in the gift box | Hold Down or S | Hold Down |
| Creep along inside it | Down with Left or Right | Down with Left or Right |
| 30 hits (at the title) | Up, Up, Down, Down, Left, Right, Left, Right, X, Z | The usual code: …B, A |
| Next page in a cutscene (hold to type faster) | Up, W, Space, or Z | A |
| Start, or skip a cutscene | Enter | Start |
| Pick a level on the title screen | Left and Right | Left and Right |
| Mute | M | |

The dashes in front of a guard show exactly what he can see. Step inside them,
or into a searchlight, and the alert goes up: guards chase and shoot, then
search, then calm down. Nose beams are loud, and any guard who hears one raises
the alert too. Stomps and takedowns are silent, and a takedown wins back a heart.

During an alert the laser gates shut and a squad comes running. Either hide
until it is over, which goes faster in the gift box, or beat the whole squad.
From level 3 on, every hit during an alert costs an extra heart. If Rudolph
dies, he comes back at the last gate he passed.

Get into the gift box while nobody is looking, and a guard who notices it will
walk over, puzzle over it, and turn his back. That is your chance. The box can
also creep along, but freeze when a guard gives you a "?".

Each place has its own special enemy, and none of them mind a box that sits still:

| | Where | What wakes it |
|---|---|---|
| Snowman | Outdoors | Running past. He throws snowballs, then blows the whistle |
| Wind-up mouse | Toy factory | The sound of hooves. It races at you and blows up |
| Bat | Old mines | The light of your nose |
| Drone | Headquarters | Walking under it. During an alert it follows and shoots |
| Steel reindeer | Assembly line | Seeing you. Beams bounce off its front, so get behind it |

Bosses watch what you do: they dodge beams, though never two in a row, and
punish bad habits. A "!" means a special attack that costs two hearts, or three
from level 3 on.

You start with 3 hearts and gain one for every boss you beat. Each level also
hides a piece of body armor somewhere hard to reach. It outlines one of your
hearts, and a hit takes only half of an outlined heart instead of all of it.

There are four levels of two areas each, then the finale. In the old mines of
level 3, only what is near Rudolph's nose is lit, and guards can see that glow
from farther away. The gift box hides it.

## Change things

- `src/tuning.h`: speed, jump, health, sight ranges, and other numbers
- `levels/`: each area, drawn in text; `1a_perimeter.txt` explains the format
- `assets/tiles.txt`: the pixel art, drawn in text
- `scenes/`: cutscene scripts; `briefing.txt` explains the format
- `songs/`: the music, as text; `sneak.txt` explains the format
- `assets/portraits/`: radio portraits, each with a closed and an open mouth
- `assets/font.txt`: the cutscene font
- `src/main.c`: the order of play; `level`, `player`, `health`, `shots`, `guards`, `enemies`, `bosses`,
  and `sound` each have their own file next to it.
  `boss.c` and `boss2.c` hold how each boss moves
- `src/scene.c`: cutscene player
- `src/music.s`: music player
- `nes.cfg`: how the cartridge (MMC3) is laid out
- `src/crt0.s`: startup and screen-update assembly

The playable page is the `gh-pages` branch, which holds a copy of `dist/`.

## License

[MIT](LICENSE). The web page includes the [jsnes](https://github.com/bfirsh/jsnes)
emulator, which has its own Apache 2.0 license.
