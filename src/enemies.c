/* Each theme's special enemy, and the laser gates. What wakes them, and what
   doesn't, is the point: all of them ignore a gift box that sits still.

   Snowman (outdoors): a pile of snow until somebody runs past. Throws
     snowballs, and blows the whistle if he is left standing.
   Wind-up mouse (factory): blind, but hears running hooves. Races at them and
     blows up.
   Bat (tunnel): wakes when Rudolph's nose lights it up. Swoops and screeches.
   Drone (hq): looks straight down. Follows and shoots during an alert.
   Steel reindeer (assembly): beams bounce off its front. Gallops, then has to
     cool down. */
#include "game.h"
#pragma code-name ("ENEMIES")
#pragma rodata-name ("ENEMIES")

u8 foe_state[MAX_FOES], foe_y[MAX_FOES], foe_right[MAX_FOES], foe_grab[MAX_FOES];
u16 foe_x[MAX_FOES];
static u8 foe_timer[MAX_FOES], foe_hp[MAX_FOES], foe_home_y[MAX_FOES];
static u16 foe_home[MAX_FOES];
static u8 foe_count, kind;
u16 gate_ahead;

/* The one being updated, copied here because this is much faster. */
static u8 n, now, y, right, clock, grab;
static u16 x, gap;
static u8 level_with;                    /* at about Rudolph's height */
static u8 bang;

void reset_enemies(void) {
    static u8 i, at;

    kind = area_theme[area];
    foe_count = at_boss ? 0 : area_foes[area];
    at = area * MAX_FOES;
    for (i = 0; i < MAX_FOES; ++i) {
        foe_state[i] = i < foe_count ? FOE_IDLE : FOE_GONE;
        foe_x[i] = foe_home[i] = (u16)foe_cols[at] << 4;
        foe_y[i] = foe_home_y[i] = foe_rows[at] << 4;
        foe_right[i] = foe_timer[i] = foe_grab[i] = 0;
        foe_hp[i] = 2;
        ++at;
    }
    gate_ahead = 0;
}

static void face(void) {
    right = px > x;
}

/* Forward by a number of pixels that divides 16. 0 at walls and ledges. */
static u8 step(u8 pixels) {
    static u8 col, row, many;
    static const u8 *p;

    many = pixels;
    if (!((u8)x & 15)) {
        col = (u8)(x >> 4);
        if (right) ++col;
        else --col;
        row = y >> 4;
        if (col >= (u8)(level_cols - 17)) return 0;
        p = level + ((u16)col << 4);
        if (meta_solid[p[row]] || !meta_solid[p[(u8)(row + 1)]]) return 0;
    }
    if (right) x += many;
    else x -= many;
    return 1;
}

static void blow_up(void) {
    now = FOE_GONE;
    add_boom(x + 4, y + 4);
    raise_alert();
}

static void knock_out(void) {
    now = FOE_FALLING;
    hit_sound();
}

static u8 running(void) {
    return !boxed && (!grounded || vel_x > NOISY || vel_x < -NOISY);
}

static void snowman(void) {
    static int vx;

    if (now == FOE_IDLE) {
        if (gap < 56 && level_with && running()) {
            now = FOE_WAKING;
            clock = 30;
            puzzled_sound();
        }
        return;
    }
    face();
    if (now == FOE_WAKING) {
        if (!--clock) now = FOE_ACTIVE;
        return;
    }
    ++clock;
    /* Nothing here but a box, or nobody at all: back under the snow. */
    if (boxed || gap > 150) {
        if (clock > 100) now = FOE_IDLE;
        return;
    }
    if ((clock & 63) == 24) {
        vx = (gap >> 5) + 1;
        if (!right) vx = -vx;
        add_bullet(SNOW, x + 4, y, vx, -44);
        beam_sound();
    }
    if (clock > 100 && clock < 150) bang = 1;
    if (clock == 150) {
        raise_alert();
        clock = 0;
    }
}

static void mouse(void) {
    if (now == FOE_IDLE) {
        if (gap < 96 && level_with && running()) {
            ++clock;
            if (clock > 12) {
                now = FOE_WAKING;
                clock = 28;
                puzzled_sound();
            }
            return;
        }
        if (clock) --clock;
        if ((frame & 1) && !step(1)) right ^= 1;
        return;
    }
    if (now == FOE_WAKING) {
        face();
        bang = 1;
        if (--clock) return;
        now = FOE_ACTIVE;
        clock = 110;
        x &= 0xFFFE;                     /* so that it lines up with the tiles */
        beam_sound();
        return;
    }
    if (!--clock || !step(2) || (gap < 14 && level_with)) blow_up();
}

static void bat(void) {
    if (now == FOE_IDLE) {
        if (gap < 40 && !boxed) {
            now = FOE_WAKING;
            clock = 24;
            puzzled_sound();
        }
        return;
    }
    if (now == FOE_WAKING) {
        bang = 1;
        if (--clock) return;
        now = FOE_ACTIVE;
        clock = 180;
        if (!boxed) raise_alert();
        return;
    }
    if (clock) --clock;
    if (boxed && clock > 30) clock = 30;
    if (clock > 30) {
        face();
        if (gap > 2) {
            if (right) ++x;
            else --x;
            if (frame & 1) {
                if (right) ++x;
                else --x;
            }
        }
        if ((int)y < py) y += 2;
        else if ((int)y > py) --y;
        return;
    }
    /* Back up to a perch. */
    if (y > foe_home_y[n]) y -= 2;
    if (y <= foe_home_y[n]) {
        y = foe_home_y[n];
        if (!clock) now = FOE_IDLE;
    }
}

static void drone(void) {
    static u8 below;

    below = gap < 14 && py > (int)y && (!boxed || creeping) && !hurt;
    if (below) raise_alert();
    if (clock) --clock;
    if (alert > HUNT_ABOVE && !hidden && gap < 150) {
        face();
        if (gap > 4) {
            if (right) ++x;
            else --x;
        }
        if (gap < 24 && clock < 20) bang = 1;
        if (gap < 24 && !clock) {
            add_bullet(LASER, x + 4, y + 14, 0, 48);
            beam_sound();
            clock = 80;
        }
        return;
    }
    if (frame & 1) return;
    if (right) {
        ++x;
        if (x > foe_home[n] + 56) right = 0;
    } else {
        --x;
        if (x + 56 < foe_home[n]) right = 1;
    }
}

static u8 ahead(void) {
    return right ? px > x : px < x;
}

static void steel(void) {
    if (now == FOE_IDLE) {
        if (gap < 96 && level_with && ahead() && (!boxed || creeping)) {
            now = FOE_WAKING;
            clock = 34;
            raise_alert();
            return;
        }
        if ((frame & 1) && !step(1)) right ^= 1;
        return;
    }
    --clock;
    if (now == FOE_WAKING) {
        bang = 1;
        if (clock > 10) face();
        if (clock) return;
        now = FOE_ACTIVE;
        clock = 70;
        x &= 0xFFFC;
        hurt_sound();
        return;
    }
    if (now == FOE_ACTIVE) {
        if ((clock & 3) && clock && !step(4)) clock = 0;
        if (clock) return;
        now = FOE_TIRED;
        clock = 90;
        boom_sound();
        return;
    }
    if (clock) return;
    now = FOE_IDLE;
}

/* Beams, stomps, and bumping into things. */
static void touch_foe(void) {
    static u8 top;

    if (kind == THEME_OUTDOORS && now == FOE_IDLE) {
        /* Landing on the pile is the end of him. */
        if (vel_y > 0 && gap < 12 && (u16)(py + 16 - y) < 20) {
            knock_out();
            bounce_player();
        }
        return;
    }
    if ((shot_on[0] || shot_on[1]) && shot_hits(x, y, 16)) {
        raise_alert();
        if (kind == THEME_FACTORY) {
            blow_up();
            return;
        }
        if (kind == THEME_ASSEMBLY && now != FOE_TIRED && ahead()) {
            clang_sound();
            return;
        }
        hit_sound();
        --foe_hp[n];
        if (!foe_hp[n] || kind == THEME_TUNNEL || kind == THEME_HQ) knock_out();
        return;
    }
    if (gap >= 12 || (u16)(py + 13 - y) >= 27) return;
    top = y;
    if (vel_y > 0 && py < (int)top - 4) {
        bounce_player();
        if (kind == THEME_ASSEMBLY && now != FOE_TIRED) {
            now = FOE_TIRED;             /* dents it, but it takes two */
            clock = 90;
            hit_sound();
            return;
        }
        knock_out();
        return;
    }
    if (hidden || grab || now == FOE_TIRED || (kind == THEME_TUNNEL && now == FOE_IDLE)) return;
    if (kind == THEME_FACTORY && now == FOE_ACTIVE) return;  /* the blast will do */
    if (kind == THEME_ASSEMBLY && now == FOE_ACTIVE) hurt_hard(x);
    else hurt_player(x);
}

static void draw_foe(void) {
    static u8 i, look;

    spr_x = x - cam;
    spr_y = y - 1;
    spr_attr = right ? PAL_WHITE : PAL_WHITE | FLIP_X;
    if (now == FOE_FALLING) spr_attr |= FLIP_Y;
    look = (u8)(clock + n) & 8;
    if (kind == THEME_OUTDOORS) {
        if (now == FOE_IDLE || (now == FOE_WAKING && clock > 12)) {
            spr_y += 8;
            if (now == FOE_WAKING && (clock & 2)) ++spr_x;
            spr_tile = SPR_PILE;
            draw16x8();
            return;
        }
        spr_tile = (clock & 63) > 8 && (clock & 63) < 24 ? SPR_FROST2 : SPR_FROST1;
    } else if (kind == THEME_FACTORY) {
        spr_attr ^= PAL_WHITE ^ PAL_GUARD;
        if (now == FOE_WAKING && (clock & 2)) ++spr_x;
        spr_tile = (now == FOE_ACTIVE ? (u8)(clock << 1) : (u8)x) & 4 ? SPR_WIND1 : SPR_WIND2;
    } else if (kind == THEME_TUNNEL) {
        spr_tile = SPR_BATHANG;
        if (now == FOE_WAKING && (clock & 2)) ++spr_x;
        if (now == FOE_ACTIVE) spr_tile = (clock & 8) ? SPR_BATFLY1 : SPR_BATFLY2;
    } else if (kind == THEME_HQ) {
        spr_tile = SPR_DRONE;
    } else {
        spr_y -= 8;
        if (now == FOE_FALLING) spr_y += 8;
        if (now == FOE_WAKING && (clock & 4)) --spr_y;
        if (now == FOE_TIRED) ++spr_y;
        spr_tile = SPR_STEELHEAD;
        draw16();
        if (now == FOE_FALLING) spr_y -= 8;
        else spr_y += 16;
        spr_tile = (u8)x & 8 ? SPR_BODY2 : SPR_BODY1;
        if (now == FOE_ACTIVE && ((u8)x & 8)) spr_tile = SPR_BODY4;
        draw16x8();
        if (now == FOE_TIRED && look) {
            spr_y = y - 22;
            spr_tile = SPR_STEAM + 2;
            draw16x8();
        }
        spr_tile = 0;
    }
    if (spr_tile) draw16();
    if (now == FOE_FALLING) return;

    /* What it is thinking. */
    spr_attr = PAL_RUDOLPH;
    if (bang || grab) {
        spr_x = x - cam + 4;
        spr_y = y - 24;
        if (kind == THEME_TUNNEL) spr_y = y + 15;
        if (grab) {
            spr_y = y - 18;
            spr_tile = SPR_HOOF;
            draw8();
        } else if (clock & 4) {
            spr_tile = SPR_BANGTOP;
            draw8();
            spr_y += 8;
            ++spr_tile;
            draw8();
        }
    }
    if (kind == THEME_HQ) {
        spr_tile = alert ? SPR_DASHVRED : SPR_DASHV;
        spr_y = y + 18;
        for (i = 0; i < 3; ++i) {
            spr_x = x - cam - 6;
            draw8();
            spr_x += 20;
            draw8();
            spr_y += 18;
        }
    }
}

/* Shut during an alert, floor to ceiling. Guards have the badge. */
static void update_gates(void) {
    static u8 i, at, row;
    static u16 gx;

    at = area * MAX_GATES;
    gate_ahead = 0;
    for (i = 0; i < MAX_GATES; ++i) {
        gx = gate_cols[at];
        row = gate_rows[at];
        ++at;
        if (!gx) continue;
        if (px + 10 <= (gx << 4)) {
            if (!gate_ahead) gate_ahead = gx << 4;
        } else if (px > (gx << 4) + 8 && (u8)gx > checkpoint) {
            checkpoint = (u8)gx;
        }
        gx <<= 4;
        if ((u16)(gx + 8 - cam) >= 272) continue;
        spr_x = gx - cam + 4;
        spr_y = (row << 4) + 7;
        spr_attr = PAL_WHITE;
        spr_tile = SPR_GATEPOST;
        draw8();
        if (!alert) continue;
        spr_tile = SPR_GATEBEAM;
        spr_attr = (frame & 4) ? PAL_WHITE : PAL_RUDOLPH;
        while (spr_y > 40) {
            spr_y -= 16;
            draw8();
        }
    }
}

void update_enemies(void) {
    update_gates();
    for (n = 0; n < foe_count; ++n) {
        foe_grab[n] = 0;
        now = foe_state[n];
        x = foe_x[n];
        if (now == FOE_GONE || (u16)(x + 32 - cam) >= 320) continue;
        y = foe_y[n];
        right = foe_right[n];
        clock = foe_timer[n];
        bang = grab = 0;
        gap = px > x ? px - x : x - px;
        level_with = (u16)(py + 40 - y) < 60;
        if (now == FOE_FALLING) {
            y += 4;
            if (y >= 224) now = FOE_GONE;
        } else if (state == PLAYING) {
            if (kind == THEME_OUTDOORS) snowman();
            else if (kind == THEME_FACTORY) mouse();
            else if (kind == THEME_TUNNEL) bat();
            else if (kind == THEME_HQ) drone();
            else steel();
            /* Close behind it, and it suspects nothing. */
            if (now == FOE_IDLE && (kind == THEME_FACTORY || kind == THEME_ASSEMBLY)
                && gap < REACH && grounded && py == (int)y && !ahead() && !strike) grab = 1;
            foe_grab[n] = grab;
            if (now != FOE_GONE) touch_foe();
        }
        foe_state[n] = now;
        foe_x[n] = x;
        foe_y[n] = y;
        foe_right[n] = right;
        foe_timer[n] = clock;
        if (now != FOE_GONE) draw_foe();
    }
}
