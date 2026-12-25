#include "nes.h"
#include "scene.h"
#include "../build/scenes.h"
#include "../build/songs.h"

/* Screen layout, in 8-pixel tiles */
#define TEXT_LEFT   3
#define NAME_ROW    15
#define RADIO_ROW   17   /* first of up to 4 lines, every other row */
#define BLACK_ROW   11

#define TYPE_FRAMES 2    /* extra frames after each letter */
#define COMMA_PAUSE 8
#define STOP_PAUSE  16   /* after a sentence */

#define NOBODY      2

u8 in_scene, in_title, tough;
void prize_sound(void);  /* sound.c */

static const u8 *script;
static u8 pad, pad_new, skip;
static u8 on_radio, faces, speaker;
static u8 col, row;

static const u8 text_colors[4] = { 0x0F, 0x08, 0x10, 0x30 };

/* Shows one frame. All waiting goes through here, so Start always works. */
static void next_frame(void) {
    static u8 last;
    wait_frame();
    last = pad;
    pad = read_pad();
    pad_new = pad & ~last;
    if (pad_new & PAD_START) skip = 1;
}

static void pause(u8 frames) {
    static u8 left;
    left = frames;
    while (left && !skip && !(pad & PAD_A)) {
        next_frame();
        --left;
    }
}

/* Draws a run of one tile on the next frame. */
static void put(u8 x, u8 y, u8 tile, u8 count) {
    static u16 address;
    address = y;
    address <<= 5;
    address += 0x2000;
    address += x;
    fill_hi = (u8)(address >> 8);
    fill_lo = (u8)address;
    fill_tile = tile;
    fill_count = count;
    next_frame();
}

/* Each radio has three banks of faces: both quiet, left or right talking. */
static void show_mouth(u8 open) {
    static u8 bank;
    if (!on_radio) return;
    bank = faces;
    if (open && speaker != NOBODY) bank += 2 + (speaker << 1);
    set_background_bank(1, bank);
}

static void blip(void) {
    sfx_lock[1] = 5;
    PULSE2[0] = 0x42;
    PULSE2[1] = 0;
    PULSE2[2] = speaker ? 0xA0 : 0x40;
    PULSE2[3] = speaker ? 0x08 : 0x09;
}

/* ---- Building a screen, with the display off --------------------------- */

static void begin_screen(void) {
    static u16 n;
    static u8 i;

    show_mouth(0);
    screen_off();
    hide_sprites();
    set_background_bank(0, FONT_BANK);
    vram_address(0x2000);
    for (n = 0; n < 1024; ++n) PPU_DATA = 0;
    load_palette(text_colors, 4);
    vram_address(0x3F10);
    for (i = 0; i < 16; ++i) PPU_DATA = 0x0F;
    speaker = NOBODY;
}

static void draw_portrait(u8 x, u8 tile, u8 attr_x, u8 attr, u8 attr_low) {
    static u8 r, i;
    static u16 at;

    at = 0x2000 + 3 * 32 + x;
    vram_address(at);
    PPU_DATA = TILE_TOPLEFT;
    for (i = 0; i < 8; ++i) PPU_DATA = TILE_TOP;
    PPU_DATA = TILE_TOPRIGHT;
    for (r = 0; r < 8; ++r) {
        at += 32;
        vram_address(at);
        PPU_DATA = TILE_LEFT;
        for (i = 0; i < 8; ++i) {
            PPU_DATA = tile;
            ++tile;
        }
        PPU_DATA = TILE_RIGHT;
    }
    at += 32;
    vram_address(at);
    PPU_DATA = TILE_BOTTOMLEFT;
    for (i = 0; i < 8; ++i) PPU_DATA = TILE_BOTTOM;
    PPU_DATA = TILE_BOTTOMRIGHT;

    vram_address(0x23C8 + attr_x);
    PPU_DATA = attr;
    PPU_DATA = attr;
    vram_address(0x23D0 + attr_x);
    PPU_DATA = attr_low;
    PPU_DATA = attr_low;
}

static void draw_string(u16 address, const u8 *text) {
    static u8 i;
    vram_address(address);
    for (i = 0; text[i]; ++i) PPU_DATA = text[i] - 32;
}

static void call_screen(u8 id, u8 in_person) {
    static u8 i, lower;
    static const u8 *colors;

    begin_screen();
    on_radio = 1;
    faces = radio_banks[id];
    show_mouth(0);
    colors = radio_colors + (u16)id * 12;
    lower = radio_lower[id];
    vram_address(0x3F04);
    for (i = 0; i < 12; ++i) PPU_DATA = colors[i];
    draw_portrait(3, 128, 1, 0x55, lower == 1 ? 0xF5 : 0x55);
    draw_portrait(19, 192, 5, 0xAA, lower == 2 ? 0xFA : 0xAA);
    if (!in_person) {
        draw_string(0x2000 + 5 * 32 + 14, "RADIO");
        draw_string(0x2000 + 7 * 32 + 14, "12.25");
        vram_address(0x2000 + 9 * 32 + 14);
        for (i = 0; i < 4; ++i) PPU_DATA = TILE_BAR;
        PPU_DATA = TILE_NOBAR;
    }
    draw_string(0x2000 + 27 * 32 + 3, "A:Next          Start:Skip");
    screen_on(0x0A);
    if (in_person) {
        pause(30);
        return;
    }

    sfx_lock[0] = 44;
    PULSE1[0] = 0x84;    /* call tone */
    PULSE1[1] = 0;
    PULSE1[2] = 0x70;
    PULSE1[3] = 0x08;
    pause(8);
    PULSE1[2] = 0x54;
    PULSE1[3] = 0x08;
    pause(24);
}

/* ---- Text --------------------------------------------------------------- */

static void clear_page(void) {
    static u8 i, y;
    y = on_radio ? RADIO_ROW : BLACK_ROW;
    for (i = 0; i < 4 && !skip; ++i) {
        put(TEXT_LEFT, y, 0, 26);
        y += 2;
    }
}

static void home(void) {
    col = TEXT_LEFT;
    row = on_radio ? RADIO_ROW : BLACK_ROW;
}

static void type_letter(u8 c) {
    static u8 letter;

    letter = c;
    if (letter != ' ') {
        show_mouth(col & 2);
        if (col & 1) blip();
        put(col, row, letter - 32, 1);
        if (letter == '.' || letter == '?' || letter == '!') {
            show_mouth(0);
            pause(STOP_PAUSE);
        } else if (letter == ',') {
            pause(COMMA_PAUSE);
        } else {
            pause(TYPE_FRAMES);
        }
    }
    ++col;
}

static void wait_for_button(void) {
    static u8 blink;

    show_mouth(0);
    blink = 0;
    pad_new = 0;
    while (!skip && !(pad_new & (PAD_A | PAD_B))) {
        if (!(blink & 15)) put(28, 25, (blink & 16) ? 0 : TILE_ARROW, 1);
        else next_frame();
        ++blink;
    }
    put(28, 25, 0, 1);
}

/* One flash, then black. A single flash, to be kind to sensitive eyes. */
static void gunshot(void) {
    sfx_lock[3] = 150;
    NOISE[0] = 0x0F;
    NOISE[2] = 0x0B;
    NOISE[3] = 0x08;
    fill_hi = 0x3F;
    fill_lo = 0;
    fill_tile = 0x30;
    fill_count = 1;
    next_frame();
    next_frame();
    fill_tile = 0x06;
    fill_count = 1;
    next_frame();
    NOISE[0] = 0x05;     /* fade out */
    NOISE[3] = 0x08;
    pad = 0;             /* holding A does not rush this */
    pause(20);
    fill_tile = 0x0F;
    fill_count = 1;
    ppu_mask = 0;
    next_frame();
    pause(100);
}

static void set_speaker(void) {
    static u8 count, x;

    speaker = *script++;
    count = *script++;
    put(TEXT_LEFT, NAME_ROW, 0, 26);
    x = speaker ? TEXT_LEFT + 26 - count : TEXT_LEFT;  /* under their face */
    while (count) {
        put(x, NAME_ROW, *script - 32, 1);
        ++script;
        ++x;
        --count;
    }
}

/* Scrolls one pixel every other frame. The screen is 30 rows tall and wraps
   around, so each row that leaves the top is reused at the bottom. */
static void roll(void) {
    static u8 r, i, blanks;

    begin_screen();
    on_radio = 0;
    screen_on(0x0A);
    r = 0;
    blanks = 0;
    while (blanks < 30 && !skip) {
        if (*script == SCENE_END) {
            ++blanks;
        } else {
            for (i = 0; i < 26; ++i) col_tiles[i] = script[i] - 32;
            script += 26;
            line_hi = 0x20 + (r >> 3);
            line_lo = (r << 5) + TEXT_LEFT;
            line_count = 26;
        }
        next_frame();
        if (++r == 30) r = 0;
        put(TEXT_LEFT, r, 0, 26);
        for (i = 0; i < 8; ++i) {
            ++scroll_y;
            if (scroll_y == 240) scroll_y = 0;
            next_frame();
            next_frame();
        }
    }
}

void play_scene(u8 id) {
    static u8 c;

    set_program_bank(scene_banks[id]);
    in_scene = 1;
    skip = on_radio = 0;
    pad = 0xFF;          /* ignore buttons already held down */
    script = scene_list[id];

    while (!skip) {
        c = *script++;
        if (c == SCENE_END) break;
        if (c == SCENE_BLACK) {
            begin_screen();
            on_radio = 0;
            screen_on(0x0A);
            home();
            pause(30);
        } else if (c == SCENE_RADIO) {
            call_screen(*script++, 0);
            home();
        } else if (c == SCENE_FACE) {
            call_screen(*script++, 1);
            home();
        } else if (c == SCENE_MUSIC) {
            play_music(*script++);
        } else if (c == SCENE_ROLL) {
            roll();
        } else if (c == SCENE_SHOT) {
            gunshot();
        } else if (c == SCENE_SPEAKER) {
            set_speaker();
        } else if (c == SCENE_LINE) {
            col = TEXT_LEFT;
            row += 2;
        } else if (c == SCENE_PAGE) {
            wait_for_button();
            clear_page();
            home();
        } else {
            type_letter(c);
        }
    }
    in_scene = 0;
}

/* You know the one. Start comes after it, as usual. */
#define CODE_LENGTH 10
static const u8 code[CODE_LENGTH] = {
    PAD_UP, PAD_UP, PAD_DOWN, PAD_DOWN,
    PAD_LEFT, PAD_RIGHT, PAD_LEFT, PAD_RIGHT, PAD_B, PAD_A
};
static const u8 code_word[7] = { 'A', 'R', 'M', 'O', 'R', 'E', 'D' };

u8 title_screen(u8 levels) {
    static u8 count, choice, i, step, before;

    count = levels;
    choice = step = tough = 0;
    in_title = 1;
    play_music(SONG_TITLE);
    skip = 0;
    begin_screen();
    on_radio = 1;
    faces = radio_banks[TITLE_RADIO];
    show_mouth(0);
    vram_address(0x3F04);
    for (i = 0; i < 12; ++i) PPU_DATA = radio_colors[(u8)(TITLE_RADIO * 12 + i)];
    draw_portrait(11, 192, 3, 0xAA, 0xFA);
    draw_string(0x2000 + 15 * 32 + 8, "RUDOLPH'S REVENGE");
    draw_string(0x2000 + 19 * 32 + 10, "<  LEVEL 1  >");
    draw_string(0x2000 + 23 * 32 + 10, "PRESS  START");
    screen_on(0x0A);
    pad = 0xFF;
    do {
        next_frame();
        /* The web page's Up key also presses A, to jump. */
        if (pad_new & PAD_UP) pad_new = PAD_UP;
        if (pad_new && !tough) {
            if (pad_new == code[step]) {
                if (step == 4) before = choice;
                ++step;
            } else if (pad_new != PAD_UP) {
                step = 0;
            } else if (step != 2) {
                step = 1;
            }
            if (step == CODE_LENGTH) {
                tough = 1;
                prize_sound();
                choice = before;         /* Left and Right moved it */
                put(19, 19, '1' - 32 + choice, 1);
                for (i = 0; i < 7; ++i) put(12 + i, 21, code_word[i] - 32, 1);
                pad_new = 0;             /* this A does not start the game */
            }
        }
        i = choice;
        if ((pad_new & PAD_RIGHT) && choice + 1 < count) ++choice;
        if ((pad_new & PAD_LEFT) && choice) --choice;
        if (i != choice) {
            blip();
            put(19, 19, '1' - 32 + choice, 1);
        }
    } while (!skip && !(pad_new & PAD_A));
    in_title = 0;
    return choice;
}
