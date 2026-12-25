/* What all the bosses share. Each is two 16x16 sprites tall. */
#include "game.h"

#define CAGE_ROOM  40   /* bosses stay this far from the right edge */

u8 boss_state, boss_hp, boss_kind;
u16 boss_x;
u8 boss_y;                       /* top of the sprite, in pixels */
u8 boss_mode;
int fine_y, floor_y, rise;
u8 wait, safe, faces_right, leap_right, low_next, thrown, half_hp;

u8 cool, turns;                  /* frames until the next dodge; a count of moves */
u8 second_wave;                  /* Santa's second robot reindeer */

static const u8 health_of[] = { BOSS_HP, 7, JACK_HP, 7, 7, 7, 8, 10, 10, 10 };
static const u8 remains_tile[] = { SPR_REMAINS_BELL, SPR_REMAINS_BAUB, SPR_REMAINS_JACK, SPR_REMAINS_NUT, SPR_REMAINS_SOOT, SPR_REMAINS_WHIS, SPR_REMAINS_TINS, SPR_REMAINS_KRAM, SPR_REMAINS_BOT };
static const u8 remains_color[] = { PAL_SUIT, PAL_GUARD, PAL_SUIT, PAL_GUARD, PAL_GUARD, PAL_GUARD, PAL_SUIT, PAL_RUDOLPH, PAL_WHITE };

void reset_boss(void) {
    boss_state = NO_BOSS;
}

void start_boss(void) {
    static const u8 *info;
    static u16 col;

    info = area_info + (area << 3);
    boss_kind = info[7];
    col = info[3];
    boss_x = col << 4;
    boss_y = (info[4] - 1) << 4;
    floor_y = (int)boss_y << 4;
    fine_y = floor_y;
    rise = 0;
    boss_hp = health_of[boss_kind];
    half_hp = boss_hp >> 1;
    boss_state = FIGHTING;
    boss_mode = boss_kind == PUNCHLINE ? HIDING : WAITING;
    wait = 70;
    safe = faces_right = leap_right = low_next = thrown = second_wave = cool = turns = 0;
    if (boss_kind >= SOOT) {
        set_program_bank(BANK_BOSSES);
        start_boss2();
        set_program_bank(BANK_GAME);
    }
}

void face_player(void) {
    faces_right = px > boss_x;
}

u8 boss_step(u8 right, u8 pixels) {
    static u16 x;
    x = boss_x;
    if (right) x += pixels;
    else x -= pixels;
    if (x < cam_max + 16 || x > cam_max + (240 - CAGE_ROOM)) return 0;
    boss_x = x;
    return 1;
}

u8 boss_fall(void) {
    static u8 landed;
    rise += 3;
    fine_y += rise;
    landed = 0;
    if (fine_y >= floor_y) {
        fine_y = floor_y;
        landed = 1;
    }
    boss_y = (u8)(fine_y >> 4);
    return landed;
}

void wind_up(u8 frames) {
    boss_mode = WINDUP;
    wait = frames;
    alert_sound();
}

u8 dodging(u8 rest) {
    if (cool || !beam_coming(boss_x)) return 0;
    cool = rest;
    return 1;
}

void lob(u8 kind, u16 from) {
    static int vx;
    static u16 away;
    static u8 to_right;

    to_right = px > from;
    away = to_right ? px - from : from - px;
    vx = away >> 5;
    if (vx > 5) vx = 5;
    if (kind == BIGBOMB) vx = (away + 20) >> 6;      /* high and slow: time to run */
    if (!to_right) vx = -vx;
    add_bullet(kind, from + 4, boss_y, vx, kind == BIGBOMB ? -80 : -46);
    beam_sound();
}

static u8 armored(void) {
    if (boss_kind == PUNCHLINE) return boss_mode != POPPED;
    if (boss_kind == WALNUT) return boss_mode != STUNNED;
    if (boss_kind == KRAMPUS) return boss_mode == CHARGING;
    return boss_kind == ROBOT;
}

static void damage(void) {
    hit_sound();
    --boss_hp;
    if (boss_hp) {
        if (boss_kind == SOOT || boss_kind == WHISPER) {
            boss_mode = HIDING;      /* gone, and back somewhere else */
            wait = 60;
            leap_right = boss_x < cam_max + 108;
        }
        return;
    }
    if (boss_kind == SANTA && !second_wave) {
        second_wave = 1;             /* another one drops out of the sky */
        boss_hp = health_of[SANTA] - 2;
        heal();                      /* a moment to breathe */
        heal();
        boss_mode = LEAPING;
        fine_y = 0;
        rise = 0;
        safe = 60;
        boom_sound();
        return;
    }
    boss_state = FALLING_DOWN;
    wait = 110;
    safe = 0;
    if (boss_kind == PUNCHLINE) boss_mode = POPPED;
    else if (boss_kind == WALNUT) boss_mode = STUNNED;
    else if (boss_kind >= SOOT) boss_mode = WAITING;
    clear_bullets();
    boom_sound();
}

static void touch_boss(void) {
    static u8 top, tall;

    if (safe) {
        --safe;
        return;
    }
    if (boss_mode == HIDING && boss_kind != PUNCHLINE) return;
    top = boss_y;
    tall = 32;
    if (boss_kind == PUNCHLINE && boss_mode != POPPED) {
        top += 16;
        tall = 16;
    }
    if (shot_hits(boss_x, top, tall)) {
        if (!armored()) {
            safe = 24;               /* damage may make this longer */
            damage();
            return;
        }
        /* Beams that clang off cost nothing. */
        clang_sound();
        glow += GLOW_SHOT;
        if (glow > GLOW_MAX) glow = GLOW_MAX;
        return;
    }
    /* The slam puts the box right beside him, so popping up does no harm. */
    if (boss_kind == PUNCHLINE && boss_mode == POPPED && wait > JACK_OPEN - 36) return;
    if ((tall == 16 && boss_mode != LEAPING) || boss_kind == ROBOT) return;    /* harmless */
    if ((u16)(px + 11 - boss_x) >= 23 || (u16)(py + 13 - boss_y) >= 43) return;
    if (vel_y > 0 && py < boss_y) {
        safe = 50;               /* long enough to bounce clear */
        bounce_player();
        if (armored()) hit_sound();
        else damage();
    } else if (boss_mode != STUNNED) {
        if (boss_mode == CHARGING || tall == 16) hurt_hard(boss_x);
        else hurt_player(boss_x);
    }
}

/* The last moments: standing, shaking, with explosions all over. */
static void fall_down(void) {
    static u8 n;

    --wait;
    if (fine_y < floor_y) {
        fine_y += 32;
        boss_y = (u8)(fine_y >> 4);
    }
    if (!wait) {
        boss_state = BEATEN;
        return;
    }
    if ((wait & 15) == 15) boom_sound();
    n = wait >> 4;
    spr_x = boss_x - cam;
    spr_x += (u8)(n * 13) & 15;
    spr_x -= 8;
    spr_y = boss_y + ((u8)(n * 11) & 15);
    spr_tile = SPR_BOOM;
    spr_attr = (wait & 4) ? PAL_WHITE : PAL_RUDOLPH;
    if (wait & 8) draw16();
}

/* What is left behind on the arena floor. */
static void draw_remains(void) {
    if (boss_kind == ROBOT) return;
    spr_x = boss_x - cam;
    spr_y = (u8)(floor_y >> 4) + 15;
    spr_tile = remains_tile[boss_kind];
    spr_attr = remains_color[boss_kind];
    draw16();
}

void update_boss(void) {
    if (boss_state == NO_BOSS) return;
    if (boss_state == FALLING_DOWN) {
        fall_down();
        if (wait & 1) ++boss_x;          /* shaking */
    } else if (boss_state == BEATEN) {
        draw_remains();
        if (boss_kind < SANTA) return;
    }
    if (boss_kind >= SOOT) {
        set_program_bank(BANK_BOSSES);
        if (boss_state == FIGHTING) move_boss2();
    } else {
        set_program_bank(BANK_BOSSES1);
        if (boss_state == FIGHTING) move_boss();
    }
    if (boss_state == FIGHTING && state == PLAYING) touch_boss();
    if (boss_kind >= SOOT) draw_boss2();
    else draw_boss();
    set_program_bank(BANK_GAME);
    if (cool) --cool;
    if (boss_mode == WINDUP && boss_state == FIGHTING && (wait & 4)) {
        spr_x = boss_x - cam + 4;
        spr_y = boss_y - 18;
        if (boss_kind == PUNCHLINE) spr_y += 16;
        spr_attr = PAL_RUDOLPH;
        spr_tile = SPR_BANGTOP;
        draw8();
        spr_y += 8;
        ++spr_tile;
        draw8();
    }
    if (boss_state == FALLING_DOWN && (wait & 1)) --boss_x;
}
