/* The Naughty List. Each boss is two 16x16 sprites tall. */
#include "game.h"
#pragma code-name ("GAME")
#pragma rodata-name ("GAME")

#define SILVERBELL 0
#define BAUBLE     1

#define WAITING    0
#define LEAPING    1
#define MARCHING   2

#define CAGE_ROOM  40   /* bosses stay this far from the right edge */

u8 boss_state, boss_hp;
u16 boss_x;
u8 boss_y;                       /* top of the sprite, in pixels */
static int fine_y, floor_y, rise;    /* 1/16 pixels */
static u8 kind, mode, wait, safe, faces_right, leap_right, low_next, thrown;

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
    boss_hp = BOSS_HP;
    boss_state = FIGHTING;
    mode = WAITING;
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
    if (mode == WAITING) {
        face_player();
        --wait;
        if (wait == 20) throw_knives();
        if (!wait) {
            mode = LEAPING;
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
        mode = WAITING;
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
    if (mode == WAITING) {
        face_player();
        if (wait == 16) {
            lob_bomb(0);
            if (boss_hp <= BOSS_HP / 2) lob_bomb(2);
            beam_sound();
        }
        if (!wait) {
            mode = MARCHING;
            wait = 40;
        }
        return;
    }
    step(faces_right, 1);
    if (!wait) {
        mode = WAITING;
        wait = boss_hp <= BOSS_HP / 2 ? 36 : 56;
    }
}

static void damage(void) {
    hit_sound();
    --boss_hp;
    if (boss_hp) return;
    boss_state = FALLING_DOWN;
    wait = 90;
    clear_bullets();
    boom_sound();
}

static void touch_boss(void) {
    if (safe) {
        --safe;
        return;
    }
    if (shot_hits(boss_x, boss_y, 32)) {
        safe = 24;
        damage();
        return;
    }
    if ((u16)(px + 11 - boss_x) >= 23 || (u16)(py + 13 - boss_y) >= 43) return;
    if (vel_y > 0 && py < boss_y) {
        safe = 50;               /* long enough to bounce clear */
        bounce_player();
        damage();
    } else {
        hurt_player(boss_x);
    }
}

static void draw_boss(void) {
    static u8 throwing;

    throwing = mode == WAITING && wait <= 26;
    spr_attr = PAL_SUIT;
    if (safe & 4) spr_attr = PAL_WHITE;
    if (kind == BAUBLE) spr_attr = (safe & 4) ? PAL_WHITE : PAL_GUARD;
    if (!faces_right) spr_attr |= FLIP_X;
    spr_x = boss_x - cam;
    spr_y = boss_y - 1;
    if (kind == SILVERBELL) spr_tile = throwing ? SPR_BELLTOP2 : SPR_BELLTOP1;
    else spr_tile = throwing ? SPR_BAUBTOP2 : SPR_BAUBTOP1;
    draw16();
    spr_y += 16;
    if (kind == SILVERBELL) spr_tile = mode == LEAPING ? SPR_BELLBOT2 : SPR_BELLBOT1;
    else spr_tile = (mode == MARCHING && (wait & 8)) ? SPR_BAUBBOT2 : SPR_BAUBBOT1;
    draw16();
}

void update_boss(void) {
    if (boss_state == NO_BOSS || boss_state == BEATEN) return;
    if (boss_state == FALLING_DOWN) {
        --wait;
        if (!wait) {
            boss_state = BEATEN;
            return;
        }
        if (fine_y < floor_y) {
            fine_y += 32;
            boss_y = (u8)(fine_y >> 4);
        }
        if (wait & 2) draw_boss();
        return;
    }
    if (kind == SILVERBELL) silverbell();
    else bauble();
    if (state == PLAYING) touch_boss();
    draw_boss();
}
