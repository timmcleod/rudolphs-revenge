/* The Naughty List, part one: the bosses of levels 1 and 2. */
#include "game.h"
#pragma code-name ("GAME")
#pragma rodata-name ("GAME")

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
    boss_step(leap_right, 2);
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
    boss_step(faces_right, 1);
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
        if (gap > 6) boss_step(faces_right, angry && (wait & 1) ? 2 : 1);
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
        if (boss_step(leap_right, 3)) return;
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

void draw_boss(void) {
    static u8 throwing;

    if (boss_kind == PUNCHLINE) {
        draw_jack();
        return;
    }
    throwing = boss_mode == WAITING && wait <= 26;
    spr_attr = PAL_SUIT;
    if (safe & 4) spr_attr = PAL_WHITE;
    if (boss_kind != SILVERBELL) spr_attr = (safe & 4) ? PAL_WHITE : PAL_GUARD;
    if (!faces_right) spr_attr |= FLIP_X;
    spr_x = boss_x - cam;
    spr_y = boss_y - 1;
    if (boss_kind == SILVERBELL) spr_tile = throwing ? SPR_BELLTOP2 : SPR_BELLTOP1;
    else if (boss_kind == WALNUT) spr_tile = boss_mode == STUNNED ? SPR_NUTTOP2 : SPR_NUTTOP1;
    else spr_tile = throwing ? SPR_BAUBTOP2 : SPR_BAUBTOP1;
    draw16();
    spr_y += 16;
    if (boss_kind == SILVERBELL) spr_tile = boss_mode == LEAPING ? SPR_BELLBOT2 : SPR_BELLBOT1;
    else if (boss_kind == WALNUT) spr_tile = (boss_mode == CHARGING && ((u8)boss_x & 16)) ? SPR_NUTBOT2 : SPR_NUTBOT1;
    else spr_tile = (boss_mode == MARCHING && (wait & 8)) ? SPR_BAUBBOT2 : SPR_BAUBBOT1;
    draw16();
}

void move_boss(void) {
    if (boss_kind == SILVERBELL) silverbell();
    else if (boss_kind == BAUBLE) bauble();
    else if (boss_kind == PUNCHLINE) punchline();
    else walnut();
}
