/* Rudolph's nose beams, and everything thrown at him. */
#include "game.h"

u8 shot_on[MAX_SHOTS];
u16 shot_x[MAX_SHOTS];
static u8 shot_y[MAX_SHOTS], shot_left[MAX_SHOTS];

u8 bul_kind[MAX_BULLETS];
static u16 bul_x[MAX_BULLETS];
static int bul_y[MAX_BULLETS];           /* 1/16 pixels */
static int bul_vx[MAX_BULLETS];          /* whole pixels per frame */
static int bul_vy[MAX_BULLETS];          /* 1/16 pixels per frame */
static u8 bul_timer[MAX_BULLETS];

void clear_bullets(void) {
    static u8 i;
    for (i = 0; i < MAX_BULLETS; ++i) bul_kind[i] = 0;
}

void reset_shots(void) {
    shot_on[0] = shot_on[1] = 0;
    clear_bullets();
}

u8 beam_coming(u16 x) {
    static u8 i;
    for (i = 0; i < MAX_SHOTS; ++i)
        if (shot_on[i] && (u16)(shot_x[i] + 44 - x) < 96) return 1;
    return 0;
}

void fire_beam(void) {
    static u8 i;

    if (glow < GLOW_SHOT || py < 0 || py > 220) return;
    for (i = 0; i < MAX_SHOTS; ++i) {
        if (shot_on[i]) continue;
        shot_on[i] = 1;
        shot_left[i] = facing;
        shot_x[i] = facing ? px : px + 8;
        shot_y[i] = (u8)py;
        glow -= GLOW_SHOT;
        beam_sound();
        hear_shot();
        return;
    }
}

void update_shots(void) {
    static u8 i;
    static u16 x;

    for (i = 0; i < MAX_SHOTS; ++i) {
        if (!shot_on[i]) continue;
        x = shot_x[i];
        if (shot_left[i]) x -= BEAM_SPEED;
        else x += BEAM_SPEED;
        shot_x[i] = x;
        spr_x = x - cam;
        /* Also true when x is left of the camera: the result wraps. */
        if (spr_x >= 248 || SOLID(x + 4, shot_y[i] + 4)) {
            shot_on[i] = 0;
            continue;
        }
        spr_y = shot_y[i];
        spr_tile = SPR_BEAM;
        spr_attr = PAL_RUDOLPH;
        draw8();
    }
}

u8 shot_hits(u16 x, u8 y, u8 height) {
    static u8 j, top, tall;
    static u16 left;

    left = x;
    top = y;
    tall = height + 6;
    for (j = 0; j < MAX_SHOTS; ++j) {
        if (!shot_on[j]) continue;
        if ((u16)(shot_x[j] + 6 - left) >= 20) continue;
        if ((u8)(shot_y[j] + 6 - top) >= tall) continue;
        shot_on[j] = 0;
        return 1;
    }
    return 0;
}

void add_bullet(u8 kind, u16 x, u8 y, int vx, int vy) {
    static u8 i;
    for (i = 0; i < MAX_BULLETS; ++i) {
        if (bul_kind[i]) continue;
        bul_kind[i] = kind;
        bul_x[i] = x;
        bul_y[i] = (int)y << 4;
        bul_vx[i] = vx;
        bul_vy[i] = vy;
        bul_timer[i] = 170;              /* only orbs run out */
        return;
    }
}

void add_boom(u16 x, u8 y) {
    static u8 i;
    for (i = 0; i < MAX_BULLETS; ++i) {
        if (bul_kind[i]) continue;
        bul_kind[i] = BOOM;
        bul_x[i] = x;
        bul_y[i] = (int)y << 4;
        bul_timer[i] = 24;
        boom_sound();
        return;
    }
}

void update_bullets(void) {
    static u8 i, kind, y;
    static u16 x;
    static int fine;

    for (i = 0; i < MAX_BULLETS; ++i) {
        kind = bul_kind[i];
        if (!kind) continue;
        x = bul_x[i];

        if (kind == BOOM) {
            y = (u8)(bul_y[i] >> 4);
            if (!--bul_timer[i]) {
                bul_kind[i] = 0;
                continue;
            }
            if ((u16)(px + 18 - x) < 32 && (u16)(py + 18 - y) < 32) hurt_player(x);
            spr_x = x - cam - 4;
            spr_y = y - 4;
            spr_tile = SPR_BOOM;
            spr_attr = (bul_timer[i] & 4) ? PAL_WHITE : PAL_RUDOLPH;
            draw16();
            continue;
        }
        if (kind == BIGBOOM) {
            y = (u8)(bul_y[i] >> 4);
            if (!--bul_timer[i]) {
                bul_kind[i] = 0;
                continue;
            }
            if ((u16)(px + 34 - x) < 64 && (u16)(py + 34 - y) < 56) hurt_hard(x);
            spr_y = y - 12;
            spr_tile = SPR_BOOM;
            spr_attr = (bul_timer[i] & 4) ? PAL_WHITE : PAL_RUDOLPH;
            spr_x = x - cam - 4;
            draw16();
            spr_y += 14;
            spr_x -= 16;
            draw16();
            spr_x += 32;
            draw16();
            continue;
        }

        x += bul_vx[i];
        bul_x[i] = x;
        fine = bul_y[i];
        if (kind == BOMB || kind == SNOW || kind == BIGBOMB) bul_vy[i] += 3;
        else if (kind == ROCK) ++bul_vy[i];
        fine += bul_vy[i];
        bul_y[i] = fine;
        if (fine < 0) continue;          /* above the screen, on its way down */
        fine >>= 4;
        if (fine >= 224 || (u16)(x + 8 - cam) >= 272) {
            bul_kind[i] = 0;
            continue;
        }
        y = (u8)fine;
        if (SOLID(x + 4, fine + 4)) {
            if (kind == BOMB) {
                bul_kind[i] = BOOM;
                bul_timer[i] = 24;
                bul_y[i] -= 64;
                boom_sound();
            } else if (kind == BIGBOMB) {
                bul_kind[i] = BIGBOOM;
                bul_timer[i] = 28;
                bul_y[i] -= 64;
                boom_sound();
            } else {
                if (kind == ROCK) hit_sound();
                bul_kind[i] = 0;
            }
            continue;
        }
        if ((u16)(x + 3 - px) < 15 && (u16)(fine + 5 - py) < 17) {
            if (kind > BIGBOOM) hurt_hard(x);
            else if (kind != BIGBOMB) hurt_player(x);
            if (kind != BOMB && kind != BIGBOMB) {
                bul_kind[i] = 0;
                continue;
            }
        }
        if (kind == ORB) {
            /* Rises and turns after him, but only so fast. */
            if (!(frame & 7)) {
                if (px > x) { if (bul_vx[i] < 2) ++bul_vx[i]; }
                else if (bul_vx[i] > -2) --bul_vx[i];
            }
            if (!--bul_timer[i]) {
                bul_kind[i] = 0;
                continue;
            }
        }
        spr_x = x - cam;
        spr_y = y;
        spr_attr = PAL_WHITE;
        if (kind == BIGBOMB || kind == ROCK || kind == ORB) {
            spr_x -= 4;
            spr_y -= 6;
            spr_tile = kind == BIGBOMB ? SPR_BIGBOMB : kind == ROCK ? SPR_ROCK : SPR_ORB;
            if (kind != ROCK && (frame & 4)) spr_attr = PAL_RUDOLPH;
            draw16();
            continue;
        }
        if (kind == CORK) spr_tile = SPR_CORK;
        else if (kind == BOMB) spr_tile = boss_kind == SANTA ? SPR_PRESENT : SPR_BOMB;
        else if (kind == WAVE) {
            spr_tile = SPR_LAMP;
            if (frame & 2) spr_attr = PAL_RUDOLPH;
        } else if (kind == SNOW) {
            spr_tile = SPR_SNOWBALL;
        } else if (kind == LASER || kind == SLUG) {
            spr_tile = SPR_BEAM;
            spr_attr = PAL_RUDOLPH;
        }
        else spr_tile = SPR_KNIFE;
        if (bul_vx[i] < 0) spr_attr = PAL_WHITE | FLIP_X;
        draw8();
    }
}
