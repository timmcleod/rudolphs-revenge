/* The Naughty List, part one: the bosses of levels 1 and 2. */
#include "game.h"
#pragma code-name ("BOSSES1")
#pragma rodata-name ("BOSSES1")

static u8 angry, drift;                  /* pixels per frame sideways in a leap */
static u16 gap;

static void measure(void) {
    face_player();
    gap = faces_right ? px - boss_x : boss_x - px;
}

/* Away from the nearer edge of the arena. */
static void leap_across(int speed) {
    boss_mode = LEAPING;
    leap_right = boss_x < cam_max + 100;
    rise = speed;
    drift = 2;
    thrown = 0;
    jump_sound();
}

/* Away from Rudolph, or high over his head, or straight up. Up close with
   his back to the wall he is stuck: 0. */
static u8 leap_back(void) {
    static u8 cornered;

    cornered = faces_right ? boss_x < cam_max + 70 : boss_x > cam_max + 146;
    if (cornered && gap < 56) return 0;
    leap_across(cornered ? -88 : -66);
    leap_right = cornered ? faces_right : !faces_right;
    if (cornered && gap > 92) drift = 0;
    thrown = 1;                          /* too hurried to throw */
    return 1;
}

/* ---- Silverbell: blades. Dodges beams, and answers with a dash. --------- */

static void throw_knife(void) {
    static int vx;
    vx = faces_right ? 3 : -3;
    /* Low knives must be jumped. A deer already in the air gets a high one. */
    low_next = grounded;
    add_bullet(KNIFE, boss_x + 4, boss_y + (low_next ? 21 : 3), vx, 0);
    beam_sound();
}

static void silverbell(void) {
    if (boss_mode == CHARGING) {
        if (boss_step(leap_right, 4)) return;
        boss_mode = STUNNED;             /* blade stuck in the wall */
        wait = 70;
        clang_sound();
        return;
    }
    if (boss_mode == LEAPING) {
        boss_step(leap_right, drift);
        if (rise >= 0 && !thrown) {
            thrown = 1;
            if (angry) {
                face_player();
                add_bullet(KNIFE, boss_x + 4, boss_y + 10, faces_right ? 2 : -2, 32);
            }
        }
        if (!boss_fall()) return;
        boss_mode = WAITING;
        wait = angry ? 44 : 64;
        return;
    }
    --wait;
    if (boss_mode == STUNNED) {
        if (wait) return;
        boss_mode = WAITING;
        wait = 40;
        return;
    }
    if (boss_mode == WINDUP) {
        if (wait > 14) face_player();
        if (wait) return;
        boss_mode = CHARGING;
        leap_right = faces_right;
        hurt_sound();
        return;
    }
    measure();
    if (dodging(angry ? 110 : 140) || (gap < 34 && wait > 24)) {
        if (leap_back()) return;
    }
    if (wait == 20 || (angry && wait == 6)) throw_knife();
    if (wait) return;
    ++turns;
    if (turns == 3) {
        turns = 0;
        wind_up(50);
    } else {
        leap_across(-78);
    }
}

/* ---- Bauble: bombs. Get close and he hops off, leaving one behind. ------ */

static void bauble(void) {
    if (boss_mode == LEAPING) {
        boss_step(leap_right, drift);
        if (!boss_fall()) return;
        boss_mode = WAITING;
        wait = angry ? 44 : 56;
        return;
    }
    --wait;
    if (boss_mode == MARCHING) {
        /* Toward a deer who hangs back, and away from one who doesn't. */
        boss_step(leap_right, 1);
        if (wait) return;
        boss_mode = WAITING;
        wait = angry ? 48 : 60;
        return;
    }
    measure();
    if (boss_mode == WINDUP) {
        if (wait) return;
        lob(BIGBOMB, boss_x);
        boss_mode = WAITING;
        wait = 100;
        return;
    }
    if (dodging(angry ? 120 : 150) && leap_back()) return;
    if (gap < 40 && wait > 20 && leap_back()) {
        if (angry) add_bullet(BOMB, boss_x + 4, boss_y + 6, 0, -46);
        return;
    }
    if (wait == 16) {
        lob(BOMB, boss_x);
        if (angry) add_bullet(BOMB, boss_x + 4, boss_y, faces_right ? 4 : -4, -46);
    }
    if (wait) return;
    ++turns;
    if (turns == 3) {
        turns = 0;
        wind_up(50);
        return;
    }
    boss_mode = MARCHING;
    leap_right = gap > 90 ? faces_right : !faces_right;
    wait = 40;
}

/* ---- Punchline: the box. Every third time, the box itself jumps. -------- */

static void punchline(void) {
    static u8 side;

    if (boss_mode == LEAPING) {
        measure();
        if (gap > 4) boss_step(faces_right, 1);
        if (!boss_fall()) return;
        boom_sound();
        boss_mode = SHAKING;             /* the landing jars him loose */
        wait = 46;
        thrown = 1;                      /* and he has dropped a knife */
        return;
    }
    --wait;
    if (boss_mode == HIDING) {
        measure();
        /* Always slower than a running Rudolph. */
        if (gap > 6) boss_step(faces_right, angry && (wait & 1) ? 2 : 1);
        if (wait && (gap > 10 || wait > 50)) return;
        ++turns;
        if (turns == 3) {
            turns = 0;
            wind_up(50);
            return;
        }
        boss_mode = SHAKING;
        wait = JACK_SHAKE;
        hit_sound();
    } else if (boss_mode == WINDUP) {
        if (wait) return;
        boss_mode = LEAPING;
        rise = -78;
        jump_sound();
    } else if (boss_mode == SHAKING) {
        if (wait) return;
        boss_mode = POPPED;
        wait = JACK_OPEN;
        cool = angry && !thrown ? 0 : 255;   /* once angry, he ducks the first beam */
        jump_sound();
    } else {
        face_player();
        if (dodging(255)) {
            boss_mode = SHAKING;
            wait = 40;
            thrown = 2;                  /* no knives at all after that */
            clang_sound();
            return;
        }
        if ((wait == JACK_THROW && !thrown) || (angry && wait == JACK_THROW2 && thrown != 2)) {
            for (side = 0; side < 2; ++side)
                add_bullet(KNIFE, boss_x + 4, boss_y + 20, side ? 2 : -2, 0);
            beam_sound();
        }
        if (wait) return;
        boss_mode = HIDING;
        thrown = 0;
        wait = 90;
    }
}

/* ---- Colonel Walnut: aims by stance, and once angry, turns around. ------ */

static void walnut(void) {
    if (boss_mode == CHARGING) {
        if (angry && !thrown) {
            measure();
            if (faces_right != leap_right && gap > 40) {
                thrown = 1;              /* jumped over: skid and come back */
                leap_right = faces_right;
                clang_sound();
            }
        }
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
        wait = angry ? 70 : 90;
        return;
    }
    measure();
    if (boss_mode == WINDUP) {
        if (wait) return;
        boss_mode = CHARGING;
        leap_right = faces_right;
        thrown = 0;
        hurt_sound();
        return;
    }
    if (gap < 40 && wait > 30) wait = 1;     /* too close: straight to it */
    if (wait == 40 || (wait == 28 && angry)) {
        add_bullet(CORK, boss_x + 4, boss_y + (grounded ? 20 : 4), faces_right ? 3 : -3, 0);
        hit_sound();
    }
    if (wait == 60 && angry && (++turns & 1)) lob(BIGBOMB, boss_x);
    if (!wait) wind_up(40);
}

static void draw_jack(void) {
    spr_attr = (safe & 4) ? PAL_WHITE : PAL_SUIT;
    spr_x = boss_x - cam;
    spr_y = boss_y + 15;
    if ((boss_mode == SHAKING || boss_mode == WINDUP) && (wait & 2)) ++spr_x;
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
    throwing = (boss_mode == WAITING && wait <= 26) || boss_mode == WINDUP || boss_mode == CHARGING;
    spr_attr = PAL_SUIT;
    if (safe & 4) spr_attr = PAL_WHITE;
    if (boss_kind != SILVERBELL) spr_attr = (safe & 4) ? PAL_WHITE : PAL_GUARD;
    if (!faces_right) spr_attr |= FLIP_X;
    spr_x = boss_x - cam;
    spr_y = boss_y - 1;
    if (boss_mode == STUNNED && boss_kind == SILVERBELL) spr_y += 2;
    if (boss_kind == SILVERBELL) spr_tile = throwing ? SPR_BELLTOP2 : SPR_BELLTOP1;
    else if (boss_kind == WALNUT) spr_tile = boss_mode == STUNNED ? SPR_NUTTOP2 : SPR_NUTTOP1;
    else spr_tile = throwing ? SPR_BAUBTOP2 : SPR_BAUBTOP1;
    draw16();
    spr_y += 16;
    if (boss_kind == SILVERBELL) spr_tile = (boss_mode == LEAPING || boss_mode == CHARGING) ? SPR_BELLBOT2 : SPR_BELLBOT1;
    else if (boss_kind == WALNUT) spr_tile = (boss_mode == CHARGING && ((u8)boss_x & 16)) ? SPR_NUTBOT2 : SPR_NUTBOT1;
    else spr_tile = (boss_mode == LEAPING || (boss_mode == MARCHING && (wait & 8))) ? SPR_BAUBBOT2 : SPR_BAUBBOT1;
    draw16();
}

void move_boss(void) {
    angry = boss_hp <= half_hp;
    if (boss_kind == SILVERBELL) silverbell();
    else if (boss_kind == BAUBLE) bauble();
    else if (boss_kind == PUNCHLINE) punchline();
    else walnut();
}
