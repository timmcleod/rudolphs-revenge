/* The Naughty List. Each boss is two 16x16 sprites tall. */
#include "game.h"
#pragma code-name ("GAME")
#pragma rodata-name ("GAME")

#define SILVERBELL 0
#define BAUBLE     1
#define PUNCHLINE  2
#define WALNUT     3

#define WAITING    0
#define LEAPING    1
#define MARCHING   2
#define HIDING     3    /* Punchline: shut in the box, sliding around */
#define SHAKING    4
#define POPPED     5
#define CHARGING   6    /* Walnut */
#define STUNNED    7

#define CAGE_ROOM  40   /* bosses stay this far from the right edge */

u8 boss_state, boss_hp;
u16 boss_x;
u8 boss_y;                       /* top of the sprite, in pixels */
u8 boss_mode;
static int fine_y, floor_y, rise;    /* 1/16 pixels */
static u8 kind, wait, safe, faces_right, leap_right, low_next, thrown;

void reset_boss(void) {
    boss_state = NO_BOSS;
}

void start_boss(void) {
    static const u8 *info;
    static u16 col;

    info = area_info + (area << 3);
    kind = info[7];
    col = info[3];
    boss_x = col << 4;
    boss_y = (info[4] - 1) << 4;
    floor_y = (int)boss_y << 4;
    fine_y = floor_y;
    rise = 0;
    boss_hp = kind == PUNCHLINE ? JACK_HP : BOSS_HP;
    boss_state = FIGHTING;
    boss_mode = kind == PUNCHLINE ? HIDING : WAITING;
    wait = 70;
    safe = faces_right = leap_right = low_next = thrown = 0;
}

static void face_player(void) {
    faces_right = px > boss_x;
}

/* Returns 0 when stopped by the edge of the arena. */
static u8 step(u8 right, u8 pixels) {
    static u16 x;
    x = boss_x;
    if (right) x += pixels;
    else x -= pixels;
    if (x < cam_max + 16 || x > cam_max + (240 - CAGE_ROOM)) return 0;
    boss_x = x;
    return 1;
}

static void throw_knives(void) {
    static int vx;
    vx = faces_right ? 3 : -3;
    /* Low knives must be jumped. High ones only catch a jumping deer. */
    add_bullet(KNIFE, boss_x + 4, boss_y + (low_next ? 21 : 3), vx, 0);
    if (boss_hp <= BOSS_HP / 2) add_bullet(KNIFE, boss_x + 4, boss_y + 12, vx, -14);
    low_next ^= 1;
    beam_sound();
}

static void silverbell(void) {
    if (boss_mode == WAITING) {
        face_player();
        --wait;
        if (wait == 20) throw_knives();
        if (!wait) {
            boss_mode = LEAPING;
            leap_right = boss_x < cam_max + 100;
            rise = -78;
            thrown = 0;
            jump_sound();
        }
        return;
    }
    step(leap_right, 2);
    rise += 3;
    fine_y += rise;
    if (rise >= 0 && !thrown) {
        thrown = 1;
        if (boss_hp <= BOSS_HP / 2) {
            face_player();
            add_bullet(KNIFE, boss_x + 4, boss_y + 10, faces_right ? 2 : -2, 32);
        }
    }
    if (fine_y >= floor_y) {
        fine_y = floor_y;
        boss_mode = WAITING;
        wait = boss_hp <= BOSS_HP / 2 ? 44 : 64;
    }
    boss_y = (u8)(fine_y >> 4);
}

static void lob_bomb(u8 extra) {
    static u16 gap;
    static int vx;

    /* A bomb is in the air about 40 frames, so this lands near Rudolph. */
    gap = faces_right ? px - boss_x : boss_x - px;
    vx = (gap >> 5) + extra;
    if (vx > 5) vx = 5;
    if (!faces_right) vx = -vx;
    add_bullet(BOMB, boss_x + 4, boss_y, vx, -46);
}

static void bauble(void) {
    --wait;
    if (boss_mode == WAITING) {
        face_player();
        if (wait == 16) {
            lob_bomb(0);
            if (boss_hp <= BOSS_HP / 2) lob_bomb(2);
            beam_sound();
        }
        if (!wait) {
            boss_mode = MARCHING;
            wait = 40;
        }
        return;
    }
    step(faces_right, 1);
    if (!wait) {
        boss_mode = WAITING;
        wait = boss_hp <= BOSS_HP / 2 ? 36 : 56;
    }
}

static void punchline(void) {
    static u8 angry, side;
    static u16 gap;

    angry = boss_hp <= JACK_HP / 2;
    --wait;
    if (boss_mode == HIDING) {
        face_player();
        gap = faces_right ? px - boss_x : boss_x - px;
        /* Always slower than a running Rudolph. */
        if (gap > 6) step(faces_right, angry && (wait & 1) ? 2 : 1);
        if (wait && (gap > 10 || wait > 50)) return;
        boss_mode = SHAKING;
        wait = JACK_SHAKE;
        hit_sound();
    } else if (boss_mode == SHAKING) {
        if (wait) return;
        boss_mode = POPPED;
        wait = JACK_OPEN;
        jump_sound();
    } else {
        face_player();
        if (wait == JACK_THROW || (angry && wait == JACK_THROW2)) {
            for (side = 0; side < 2; ++side)
                add_bullet(KNIFE, boss_x + 4, boss_y + 20, side ? 2 : -2, 0);
            beam_sound();
        }
        if (wait) return;
        boss_mode = HIDING;
        wait = 90;
    }
}

static void walnut(void) {
    if (boss_mode == CHARGING) {
        if (step(leap_right, 3)) return;
        boss_mode = STUNNED;          /* ran into the end of the arena */
        wait = 110;
        boom_sound();
        return;
    }
    --wait;
    if (boss_mode == STUNNED) {
        if (wait) return;
        boss_mode = WAITING;
        wait = boss_hp <= BOSS_HP / 2 ? 50 : 70;
        return;
    }
    face_player();
    if (wait == 40 || (wait == 30 && boss_hp <= BOSS_HP / 2)) {
        add_bullet(CORK, boss_x + 4, boss_y + 20, faces_right ? 3 : -3, 0);
        hit_sound();
    }
    if (!wait) {
        boss_mode = CHARGING;
        leap_right = faces_right;
        hurt_sound();
    }
}

/* Punchline is safe in the box, and Walnut is until he is stunned. */
static u8 armored(void) {
    if (kind == PUNCHLINE) return boss_mode != POPPED;
    if (kind == WALNUT) return boss_mode != STUNNED;
    return 0;
}

static void damage(void) {
    hit_sound();
    --boss_hp;
    if (boss_hp) return;
    boss_state = FALLING_DOWN;
    wait = 110;
    safe = 0;
    if (kind != SILVERBELL && kind != BAUBLE) boss_mode = kind == WALNUT ? STUNNED : POPPED;
    clear_bullets();
    boom_sound();
}

static void touch_boss(void) {
    if (safe) {
        --safe;
        return;
    }
    if (kind == PUNCHLINE && boss_mode != POPPED) {
        /* Beams clang off the box, and cost nothing, so there is always
           some glow left for when he pops up. */
        if (shot_hits(boss_x, boss_y + 16, 16)) {
            clang_sound();
            glow += GLOW_SHOT;
            if (glow > GLOW_MAX) glow = GLOW_MAX;
        }
        return;                                 /* the box itself is harmless */
    }
    if (shot_hits(boss_x, boss_y, 32)) {
        if (armored()) {
            hit_sound();
            return;
        }
        safe = 24;
        damage();
        return;
    }
    if ((u16)(px + 11 - boss_x) >= 23 || (u16)(py + 13 - boss_y) >= 43) return;
    if (vel_y > 0 && py < boss_y) {
        safe = 50;               /* long enough to bounce clear */
        bounce_player();
        if (armored()) hit_sound();
        else damage();
    } else if (boss_mode != STUNNED) {
        hurt_player(boss_x);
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
    spr_x = boss_x - cam;
    spr_y = (u8)(floor_y >> 4) + 15;
    spr_tile = SPR_REMAINS_BELL + (kind << 2);
    spr_attr = kind == BAUBLE || kind == WALNUT ? PAL_GUARD : PAL_SUIT;
    draw16();
}

static void draw_jack(void) {
    spr_attr = (safe & 4) ? PAL_WHITE : PAL_SUIT;
    spr_x = boss_x - cam;
    spr_y = boss_y + 15;
    if (boss_mode == SHAKING && (wait & 2)) ++spr_x;
    spr_tile = boss_mode == POPPED ? SPR_JACKOPEN : SPR_JACKBOX;
    draw16();
    if (boss_mode != POPPED) return;
    spr_y -= 15;
    if (wait & 8) --spr_y;       /* bobs on the spring */
    spr_tile = SPR_JACKTOP;
    draw16();
}

static void draw_boss(void) {
    static u8 throwing;

    if (kind == PUNCHLINE) {
        draw_jack();
        return;
    }
    throwing = boss_mode == WAITING && wait <= 26;
    spr_attr = PAL_SUIT;
    if (safe & 4) spr_attr = PAL_WHITE;
    if (kind != SILVERBELL) spr_attr = (safe & 4) ? PAL_WHITE : PAL_GUARD;
    if (!faces_right) spr_attr |= FLIP_X;
    spr_x = boss_x - cam;
    spr_y = boss_y - 1;
    if (kind == SILVERBELL) spr_tile = throwing ? SPR_BELLTOP2 : SPR_BELLTOP1;
    else if (kind == WALNUT) spr_tile = boss_mode == STUNNED ? SPR_NUTTOP2 : SPR_NUTTOP1;
    else spr_tile = throwing ? SPR_BAUBTOP2 : SPR_BAUBTOP1;
    draw16();
    spr_y += 16;
    if (kind == SILVERBELL) spr_tile = boss_mode == LEAPING ? SPR_BELLBOT2 : SPR_BELLBOT1;
    else if (kind == WALNUT) spr_tile = (boss_mode == CHARGING && ((u8)boss_x & 16)) ? SPR_NUTBOT2 : SPR_NUTBOT1;
    else spr_tile = (boss_mode == MARCHING && (wait & 8)) ? SPR_BAUBBOT2 : SPR_BAUBBOT1;
    draw16();
}

void update_boss(void) {
    if (boss_state == NO_BOSS) return;
    if (boss_state == FALLING_DOWN) {
        fall_down();
        if (wait & 1) ++boss_x;          /* shaking */
        draw_boss();
        if (wait & 1) --boss_x;
        return;
    }
    if (boss_state == BEATEN) {
        draw_remains();
        return;
    }
    if (kind == SILVERBELL) silverbell();
    else if (kind == BAUBLE) bauble();
    else if (kind == PUNCHLINE) punchline();
    else walnut();
    if (state == PLAYING) touch_boss();
    draw_boss();
}
