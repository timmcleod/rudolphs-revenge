/* The Naughty List, part two, then Santa and the ending. */
#include "game.h"
#include "../build/scene_ids.h"
#include "../build/songs.h"
#pragma code-name ("BOSSES")
#pragma rodata-name ("BOSSES")

#define DECOYS 2

u16 santa_x;
u8 hush;
static u16 decoy_x[DECOYS];
static u8 decoy_on[DECOYS];
static u8 seed, angry, special, santa_wait, ticks, santa_down;
static u16 gap;

static void hide_whisper(void) {
    boss_mode = HIDING;
    wait = 40;
}

void start_boss2(void) {
    hush = santa_down = special = ticks = 0;
    decoy_on[0] = decoy_on[1] = 0;
    santa_x = cam_max + 212;
    santa_wait = 150;
    seed = frame;
    if (boss_kind == WHISPER) hide_whisper();
}

static void measure(void) {
    face_player();
    gap = faces_right ? px - boss_x : boss_x - px;
}

/* ---- Soot: only the lamp shows in the dark. Hit it, and he moves. He sees
   a beam coming too, and brings the ceiling down. ------------------------- */

static void soot(void) {
    if (boss_mode == CHARGING) {
        if (boss_step(leap_right, 2)) return;
        boss_mode = WAITING;
        wait = angry ? 100 : 130;
        hit_sound();
        return;
    }
    --wait;
    if (boss_mode == HIDING) {
        if (!boss_step(leap_right, 3)) leap_right ^= 1;
        if (wait) return;
        measure();
        if (gap < 60) {                      /* never right on top of him */
            wait = 6;
            return;
        }
        boss_mode = WAITING;
        wait = 110;
        return;
    }
    if (boss_mode == WINDUP) {
        if (!special && wait > 12) face_player();
        if (wait) return;
        if (special) {
            /* One right above Rudolph, and one to either side. */
            add_bullet(ROCK, px + 4, 24, 0, 8);
            add_bullet(ROCK, px + 60, 24, 0, 2);
            add_bullet(ROCK, px - 52, 24, 0, 2);
            boom_sound();
            boss_mode = WAITING;
            wait = angry ? 100 : 130;
            return;
        }
        boss_mode = CHARGING;
        leap_right = faces_right;
        jump_sound();
        return;
    }
    face_player();
    if (dodging(angry ? 150 : 190)) {        /* lamp out, and gone */
        boss_mode = HIDING;
        wait = 40;
        leap_right = boss_x < cam_max + 108;
        puzzled_sound();
        return;
    }
    if (wait == 70) lob(BOMB, boss_x);
    if (!wait) {
        special = ++turns & 1;
        wind_up(special ? 40 : 34);
    }
}

static void draw_soot(void) {
    if (boss_mode == HIDING) return;
    spr_x = boss_x - cam;
    spr_y = boss_y - 1;
    /* The lamp dims just before he charges. */
    if (boss_mode != WINDUP || (wait & 4)) {
        spr_x += 4;
        spr_tile = SPR_LAMP;
        spr_attr = PAL_RUDOLPH;
        draw8();
        spr_x -= 4;
    }
    measure();
    if (gap > 60 && boss_state == FIGHTING) return;
    spr_attr = (safe & 4) ? PAL_WHITE : PAL_GUARD;
    if (!faces_right) spr_attr |= FLIP_X;
    spr_tile = SPR_SOOTTOP;
    draw16();
    spr_y += 16;
    spr_tile = (boss_mode == CHARGING && (boss_x & 8)) ? SPR_SOOTBOT2 : SPR_SOOTBOT1;
    draw16();
}

/* ---- Whisper: three figures, and one shadow. Hears a beam coming, and
   trades places with a decoy. --------------------------------------------- */

static void throw_low(u16 from) {
    add_bullet(KNIFE, from + 4, boss_y + 20, px > from ? 2 : -2, 0);
    beam_sound();
}

/* Five places to stand. Use three that are not on top of Rudolph. */
static void place_figures(void) {
    static u8 spot, tries, placed;
    static u16 x;

    seed = seed * 5 + frame + 3;
    spot = seed & 7;
    while (spot >= 5) spot -= 5;
    placed = 0;
    for (tries = 0; tries < 5 && placed < 3; ++tries) {
        x = (u16)spot * 42;
        x += cam_max + 24;
        spot += 2;
        if (spot >= 5) spot -= 5;
        if ((u16)(px + 38 - x) < 76) continue;
        if (!placed) {
            boss_x = x;
        } else {
            decoy_x[placed - 1] = x;
            decoy_on[placed - 1] = 1;
        }
        ++placed;
    }
}

static void whisper(void) {
    static u8 i;
    static u16 x;

    --wait;
    if (boss_mode == HIDING) {
        if (wait == 20) decoy_on[0] = decoy_on[1] = 0;
        if (wait) return;
        place_figures();
        boss_mode = WAITING;
        wait = angry ? 110 : 140;
        return;
    }
    face_player();
    if (boss_mode == WINDUP) {
        if (wait) return;
        add_bullet(ORB, boss_x + 4, boss_y + 18, faces_right ? 1 : -1, 0);
        hurt_sound();
        boss_mode = WAITING;
        wait = 50;                           /* past the knives */
        return;
    }
    if (dodging(170) && decoy_on[0]) {
        x = boss_x;
        boss_x = decoy_x[0];
        decoy_x[0] = x;
        puzzled_sound();
    }
    if (wait == 90 && (turns & 1)) {
        turns = 0;
        wind_up(44);
        return;
    }
    if (wait == 70) throw_low(boss_x);
    if (wait == 40 && decoy_on[0]) throw_low(decoy_x[0]);
    if (angry && wait == 16 && decoy_on[1]) throw_low(decoy_x[1]);
    for (i = 0; i < DECOYS; ++i) {
        if (!decoy_on[i] || !shot_hits(decoy_x[i], boss_y, 32)) continue;
        decoy_on[i] = 0;
        puzzled_sound();
        throw_low(decoy_x[i]);
    }
    if (!wait) {
        ++turns;
        hide_whisper();
    }
}

static void draw_figure(u16 x) {
    spr_x = x - cam;
    spr_y = boss_y - 1;
    if (boss_mode == HIDING) {
        if (wait < 20) return;
        spr_attr = PAL_WHITE;
        spr_tile = SPR_STEAM;
        draw16();
        spr_y += 16;
        draw16();
        return;
    }
    spr_attr = PAL_GUARD;
    if (px < x) spr_attr = PAL_GUARD | FLIP_X;
    spr_tile = SPR_WHISTOP;
    draw16();
    spr_y += 16;
    spr_tile = SPR_WHISBOT;
    draw16();
}

static void draw_whisper(void) {
    static u8 i;

    if (boss_mode != HIDING) {
        spr_x = boss_x - cam;
        spr_y = boss_y + 27;
        spr_tile = SPR_SHADOW;
        spr_attr = PAL_GUARD;
        draw8();
        spr_x += 8;
        spr_attr = PAL_GUARD | FLIP_X;
        draw8();
    }
    draw_figure(boss_x);
    if (boss_state != FIGHTING) return;
    for (i = 0; i < DECOYS; ++i) if (decoy_on[i]) draw_figure(decoy_x[i]);
}

/* ---- Tinsel: watch the laser. Low means jump, high means don't, and
   jumping too early brings it up. ----------------------------------------- */

static void draw_laser(void) {
    static u8 n;
    static u16 x;

    if (wait < 16 && (wait & 2)) return;
    spr_y = boss_y + (low_next ? 19 : 1);
    spr_tile = SPR_DASHRED;
    spr_attr = PAL_RUDOLPH;
    x = boss_x - cam;
    if (frame & 1) x += faces_right ? 16 : -16;
    for (n = 0; n < 4; ++n) {
        if (faces_right) x += 32;
        else x -= 32;
        spr_x = x;
        if (x < 256) draw8();
    }
}

static void tinsel(void) {
    if (boss_mode == LEAPING) {
        boss_step(leap_right, 2);
        if (!boss_fall()) return;
        boss_mode = WAITING;
        wait = 70;
        thrown = 0;
        return;
    }
    measure();
    if (boss_mode == WINDUP) {       /* the big one: always low, very fast */
        draw_laser();
        if (--wait) return;
        add_bullet(SLUG, boss_x + 4, boss_y + 20, faces_right ? 6 : -6, 0);
        boom_sound();
        boss_mode = STUNNED;
        wait = angry ? 70 : 90;
        return;
    }
    if ((gap < 50 && wait > 16) || (boss_mode == WAITING && dodging(angry ? 180 : 220))) {
        boss_mode = LEAPING;
        leap_right = boss_x < cam_max + 108;
        rise = -78;
        jump_sound();
        return;
    }
    --wait;
    if (boss_mode == STUNNED) {      /* reloading */
        if (wait) return;
        boss_mode = WAITING;
        wait = 60;
        if (++turns & 1) {
            low_next = 1;
            wind_up(56);
        }
        return;
    }
    if (wait == 22 && !grounded) low_next = 0;
    draw_laser();
    if (wait) return;
    add_bullet(KNIFE, boss_x + 4, boss_y + (low_next ? 20 : 2), faces_right ? 6 : -6, 0);
    hit_sound();
    seed = seed * 5 + frame + 1;
    /* Never three of a kind: the third shot of each clip is a low one. */
    low_next = (seed & 4) || thrown == 1;
    ++thrown;
    wait = angry ? 36 : 50;
    if (thrown == 3) {
        thrown = 0;
        boss_mode = STUNNED;
        wait = angry ? 60 : 80;
    }
}

static void draw_tall(u8 top, u8 bottom) {
    if (!faces_right) spr_attr |= FLIP_X;
    spr_x = boss_x - cam;
    spr_y = boss_y - 1;
    if (boss_mode == STUNNED) spr_y += 2;
    spr_tile = top;
    draw16();
    spr_y = boss_y + 15;
    spr_tile = bottom;
    draw16();
}

/* ---- Krampus: leaps, shakes the ground, then charges. ------------------- */

static void krampus(void) {
    if (boss_mode == LEAPING) {
        measure();
        if (gap > 6) boss_step(faces_right, 1);
        if (!boss_fall()) return;
        add_bullet(WAVE, boss_x + 4, boss_y + 22, 2, 0);
        add_bullet(WAVE, boss_x + 4, boss_y + 22, -2, 0);
        boom_sound();
        ++thrown;
        boss_mode = WAITING;
        wait = angry ? 56 : 76;
        return;
    }
    if (boss_mode == CHARGING) {
        if (boss_step(leap_right, 3)) return;
        boss_mode = STUNNED;
        wait = 100;
        boom_sound();
        return;
    }
    --wait;
    measure();
    if (boss_mode == WAITING) {
        if (dodging(angry ? 110 : 140)) wait = 0;    /* up and over it */
        /* Keeping your distance? He'll come to you. */
        if (gap > 150 && wait == 40) thrown = 2;
        if (angry && wait == 50 && thrown == 1) lob(BIGBOMB, boss_x);
        if (angry && wait == 30) {
            add_bullet(KNIFE, boss_x + 4, boss_y + 20, faces_right ? 3 : -3, 0);
            beam_sound();
        }
    }
    if (wait) return;
    if (boss_mode == STUNNED) {
        boss_mode = WAITING;
        wait = 50;
    } else if (boss_mode == WAITING && thrown >= 2 && wait == 0 && cool < 100) {
        thrown = 0;
        wind_up(40);
    } else if (boss_mode == WINDUP) {
        boss_mode = CHARGING;
        leap_right = faces_right;
        hurt_sound();
    } else {
        boss_mode = LEAPING;
        rise = -68;
        jump_sound();
    }
}

/* ---- Santa throws presents while the robot reindeer does the running. --- */

static void santa(void) {
    /* The reindeer dodges, but not twice in a row. */
    if (boss_mode == LEAPING) {
        if (boss_fall()) boss_mode = WAITING;
    } else if (boss_mode == CHARGING) {
        if (!boss_step(leap_right, 3)) {
            boss_mode = WAITING;
            wait = angry ? 50 : 70;
        }
    } else if (boss_mode == WINDUP) {        /* pawing the ground */
        if (!--wait) {
            boss_mode = CHARGING;
            face_player();
            leap_right = faces_right;
            hurt_sound();
        }
    } else {
        measure();
        if (gap > 96) boss_step(faces_right, (angry && (frame & 1)) ? 2 : 1);
        else if (gap < 60 && (frame & 1)) boss_step(!faces_right, 1);
        --wait;
        if (!wait || (angry && wait == 26 && thrown)) {
            add_bullet(LASER, boss_x + 4, boss_y + 20, faces_right ? 3 : -3, 0);
            beam_sound();
        }
        if (!wait) {
            wait = angry ? 64 : 84;
            ++thrown;
            if (thrown == 3) {
                thrown = 0;
                wind_up(38);
            }
        } else if (dodging(angry ? 100 : 130)) {
            boss_mode = LEAPING;
            rise = -66;
            jump_sound();
        }
    }
    --santa_wait;
    if (!santa_wait) {
        ++special;
        if (special == 3) {
            special = 0;
            lob(BIGBOMB, santa_x);           /* the big one, "!" and all */
            santa_wait = 140;
        } else {
            lob(BOMB, santa_x);
            santa_wait = angry ? 80 : 110;
        }
    }
    /* Beams can't hurt him, but they do put him off his aim. */
    if (shot_hits(santa_x, boss_y, 32)) {
        clang_sound();
        if (santa_wait < 180) santa_wait += 60;
    }
    if (px + 14 >= santa_x && py + 12 > boss_y) hurt_player(santa_x);
}

static void draw_santa(void) {
    spr_attr = PAL_WHITE | FLIP_X;
    spr_x = santa_x - cam - 8;
    spr_y = (u8)(floor_y >> 4) - 1;
    if (santa_down) spr_y += 8;              /* sitting in the wreckage */
    else if (santa_wait < 16) ++spr_y;
    spr_tile = SPR_SANTA2;
    draw16();
    if (special == 2 && santa_wait < 48 && (santa_wait & 4) && boss_state == FIGHTING && boss_kind == SANTA) {
        spr_attr = PAL_RUDOLPH;
        spr_y -= 18;
        spr_x += 12;
        spr_tile = SPR_BANGTOP;
        draw8();
        spr_y += 8;
        ++spr_tile;
        draw8();
        spr_y += 10;
        spr_x -= 12;
        spr_attr = PAL_WHITE | FLIP_X;
    }
    spr_x += 16;
    spr_tile = SPR_SANTA1;
    draw16();
    spr_y += 16;
    spr_tile = SPR_SANTA3;
    if (santa_down) draw16x8();
    else draw16();
    spr_x -= 16;
    spr_tile = SPR_SANTA4;
    if (santa_down) draw16x8();
    else draw16();
}

/* Both robots are Rudolph's shape, in steel. */
static void draw_steel(void) {
    spr_attr = PAL_WHITE;
    if (safe & 4) spr_attr = PAL_GUARD;
    if (!faces_right) spr_attr |= FLIP_X;
    spr_x = boss_x - cam;
    spr_y = boss_y + 7;
    if (boss_kind == SANTA && boss_mode == WINDUP && (wait & 4)) --spr_y;
    spr_tile = SPR_HEAD;
    draw16();
    spr_y = boss_y + 23;
    spr_tile = SPR_BODY1;
    if (boss_mode == LEAPING) spr_tile = SPR_BODY4;
    else if ((boss_kind == SANTA || boss_mode == MARCHING) && (boss_x & 4)) spr_tile = SPR_BODY2;
    draw16x8();
}

/* ---- The final boss. ---------------------------------------------------- */

void start_robot(void) {
    boss_kind = ROBOT;
    boss_state = FIGHTING;
    boss_mode = WAITING;
    boss_hp = 10;
    boss_x = cam_max + 172;
    boss_y = (u8)(floor_y >> 4);
    fine_y = floor_y;
    faces_right = safe = hush = ticks = 0;
    wait = 150;
    timer = 0;
    if (px + 60 > boss_x) {
        px = boss_x - 90;
        pos_x = px << 4;
    }
    vel_x = 0;
}

static void robot(void) {
    /* There is no way past him. */
    if (px + 24 > boss_x && boss_mode != POPPED) {
        px = boss_x - 24;
        pos_x = px << 4;
        vel_x = 0;
    }
    if (boss_mode == MARCHING) {
        ++ticks;
        if (!(ticks & 3)) --boss_x;
        if (ticks > 120) {
            hush = 1;
            if (!(ticks & 31)) hit_sound();
        }
        if (ticks < 240 && boss_x - px > 40) return;
        hush = 1;
        boss_mode = SHAKING;
        wait = 120;
        return;
    }
    --wait;
    if (boss_mode == SHAKING && !(wait & 15)) puzzled_sound();
    if (boss_mode == POPPED) {
        boss_hp = wait > 130 ? 5 : 0;
        if ((wait & 15) == 15 && wait > 50) boom_sound();
        if (wait == 130) santa_down = 1;
    }
    if (wait) return;
    if (boss_mode == WAITING) {
        boss_mode = MARCHING;
    } else if (boss_mode == SHAKING) {
        boss_mode = POPPED;
        wait = 170;
        boom_sound();
    } else {
        boss_state = BEATEN;
        timer = 0;
    }
}

static void draw_blast(void) {
    static u8 n;

    spr_attr = (wait & 4) ? PAL_WHITE : PAL_RUDOLPH;
    spr_tile = SPR_BOOM;
    n = wait >> 3;
    spr_x = boss_x - cam - 24 + ((u8)(n * 29) & 63);
    spr_y = boss_y - 24 + ((u8)(n * 19) & 47);
    draw16();
    spr_x = boss_x - cam - 24 + ((u8)(n * 13 + 20) & 63);
    spr_y = boss_y - 24 + ((u8)(n * 37 + 9) & 47);
    draw16();
}

static void draw_robot(void) {
    if (boss_state == BEATEN || (boss_mode == POPPED && wait < 130)) {
        if (boss_state == FIGHTING && wait > 50) draw_blast();
        draw_santa();
        spr_x = boss_x - cam;
        spr_y = boss_y + 15;
        spr_tile = SPR_REMAINS_BOT;
        spr_attr = PAL_WHITE;
        draw16();
        return;
    }
    if (boss_mode == POPPED) draw_blast();
    if (hush) {                              /* sparks */
        spr_tile = SPR_LAMP;
        spr_attr = PAL_RUDOLPH;
        spr_x = boss_x - cam + ((frame >> 1) & 15) - 4;
        spr_y = boss_y + 6 + ((u8)(frame * 3) & 15);
        if (frame & 4) draw8();
    }
    if (boss_mode == SHAKING && (wait & 2)) ++boss_x;
    draw_steel();
    if (boss_mode == SHAKING && (wait & 2)) --boss_x;
    draw_santa();
}

/* ------------------------------------------------------------------------- */

void move_boss2(void) {
    angry = boss_hp <= half_hp;
    if (boss_kind == SOOT) soot();
    else if (boss_kind == WHISPER) whisper();
    else if (boss_kind == TINSEL) tinsel();
    else if (boss_kind == KRAMPUS) krampus();
    else if (boss_kind == SANTA) santa();
    else robot();
}

void draw_boss2(void) {
    if (boss_kind == ROBOT) {
        draw_robot();
        return;
    }
    if (boss_kind == SANTA) draw_santa();
    if (boss_state == BEATEN) return;
    if (boss_kind == SOOT) {
        draw_soot();
    } else if (boss_kind == WHISPER) {
        draw_whisper();
    } else if (boss_kind == TINSEL) {
        spr_attr = (safe & 4) ? PAL_WHITE : PAL_SUIT;
        draw_tall(SPR_TINTOP, boss_mode == LEAPING ? SPR_TINBOT2 : SPR_TINBOT1);
    } else if (boss_kind == KRAMPUS) {
        spr_attr = (safe & 4) ? PAL_WHITE : PAL_RUDOLPH;
        draw_tall(SPR_KRAMTOP, (boss_mode == LEAPING || (boss_mode == CHARGING && (boss_x & 16))) ? SPR_KRAMBOT2 : SPR_KRAMBOT1);
    } else {
        draw_steel();
    }
}

/* ---- The very end: nine friends, one red light. ------------------------- */

static const u8 card_colors[32] = {
    0x01, 0x11, 0x10, 0x30,  0x01, 0x11, 0x10, 0x30,
    0x01, 0x11, 0x10, 0x30,  0x01, 0x11, 0x10, 0x30,
    0x01, 0x38, 0x17, 0x16,  0x01, 0x30, 0x10, 0x16,
    0x01, 0x37, 0x17, 0x07,  0x01, 0x1A, 0x16, 0x30
};
static const u8 bob[8] = { 0, 1, 2, 2, 2, 1, 0, 0 };
static const u8 greeting[] = "MERRY CHRISTMAS TO ALL,";
static const u8 greeting2[] = "AND TO ALL A GOOD NIGHT";

void christmas_card(void) {
    static u16 n, x;
    static u8 i, y, t, last;

    screen_off();
    hide_sprites();
    set_background_bank(0, FONT_BANK);
    set_sprite_banks(4);
    vram_address(0x2000);
    for (n = 0; n < 1024; ++n) PPU_DATA = 0;
    load_palette(card_colors, 32);
    /* Stars, anywhere but behind the words. */
    n = 0x2041;
    for (i = 0; i < 44; ++i) {
        vram_address(n);
        PPU_DATA = (i & 3) ? '.' - 32 : '*' - 32;
        n += 11 + (i & 7);
    }
    vram_address(0x2000 + 24 * 32 + 5);
    for (i = 0; greeting[i]; ++i) PPU_DATA = greeting[i] - 32;
    vram_address(0x2000 + 26 * 32 + 5);
    for (i = 0; greeting2[i]; ++i) PPU_DATA = greeting2[i] - 32;
    play_music(SONG_CHRISTMAS);
    screen_on(0x18);

    t = 0;
    pad = 0xFF;
    for (;;) {
        last = pad;
        pad = read_pad();
        if ((pad & ~last) & (PAD_A | PAD_START)) break;
        ++t;
        begin_sprites();
        for (i = 0; i < 9; ++i) {
            x = 196 - i * 20;
            y = 34 + i * 11 + bob[(u8)((t >> 3) + i) & 7];
            spr_x = x;
            spr_y = y;
            spr_attr = i ? PAL_GUARD : PAL_RUDOLPH;
            spr_tile = i ? SPR_HEAD : SPR_HEADPATCH;
            draw16();
            spr_y = y + 16;
            spr_attr = i ? PAL_GUARD : PAL_SUIT;
            spr_tile = (u8)(t + (i << 2)) & 8 ? SPR_BODY2 : SPR_BODY4;
            draw16x8();
        }
        spr_x = 14;                          /* the presents, bringing up the rear */
        spr_y = 146 + bob[(u8)((t >> 3) + 9) & 7];
        spr_attr = PAL_WHITE;
        spr_tile = SPR_BOX;
        draw16();
        end_sprites();
        wait_frame();
    }
}
