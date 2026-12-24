/* Toy soldiers, searchlights, and the alert they raise. */
#include "game.h"
#pragma code-name ("GAME")
#pragma rodata-name ("GAME")

#define GONE       0
#define WALKING    1
#define SQUASHED   2
#define FALLING    3

u8 alert;
u8 guard_state[MAX_GUARDS], guard_right[MAX_GUARDS];
u16 guard_x[MAX_GUARDS];
u8 guard_y[MAX_GUARDS];
static u8 guard_timer[MAX_GUARDS];       /* squash time, or time to reload */
static u8 guard_bang[MAX_GUARDS];        /* "!" over the head */
static u8 guard_count, alert_tick;

u16 light_x[MAX_LIGHTS];
static u16 light_home[MAX_LIGHTS];
static u8 light_y[MAX_LIGHTS], light_right[MAX_LIGHTS], light_count;

void reset_guards(void) {
    static u8 i, at;
    static const u8 *info;

    alert = alert_tick = 0;
    info = area_info + (area << 3);
    guard_count = at_boss ? 0 : info[5];   /* bosses fight alone */
    light_count = at_boss ? 0 : info[6];
    at = area * MAX_GUARDS;
    for (i = 0; i < guard_count; ++i) {
        guard_state[i] = WALKING;
        guard_x[i] = (u16)guard_cols[at] << 4;
        guard_y[i] = guard_rows[at] << 4;
        guard_right[i] = guard_timer[i] = guard_bang[i] = 0;
        ++at;
    }
    at = area * MAX_LIGHTS;
    for (i = 0; i < light_count; ++i) {
        light_home[i] = (u16)light_cols[at] << 4;
        light_x[i] = light_home[i] + 48;
        light_y[i] = light_rows[at] << 4;
        light_right[i] = 0;
        ++at;
    }
}

/* Steam comes up for 48 frames out of every 128, after a warning puff. */
static void update_jets(void) {
    static u8 i, clock, at, y, count;
    static u16 x;

    if (at_boss) return;
    count = area_jets[area];
    at = area * MAX_JETS;
    clock = frame;
    for (i = 0; i < count; ++i) {
        x = (u16)jet_cols[at] << 4;
        y = jet_rows[at] << 4;
        ++at;
        clock &= 127;
        if (clock < 64 && (u16)(x + 16 - cam) < 288) {
            spr_x = x - cam;
            spr_y = y - 5;
            spr_attr = PAL_WHITE;
            if (clock & 4) spr_attr = PAL_WHITE | FLIP_X;
            if (clock < 16) {
                spr_tile = SPR_STEAM + 2;
                spr_y += 4;
                draw16x8();
            } else {
                spr_tile = SPR_STEAM;
                draw16();
                spr_y -= 16;
                draw16();
                if ((u16)(px + 8 - x) < 16 && (u16)(py + 32 - y) < 48) hurt_player(x);
            }
        }
        clock += 48;
    }
}

static void raise_alert(void) {
    if (!alert) alert_sound();
    alert = 99;
    alert_tick = 0;
}

/* A nose beam is loud. Guards nearby turn to look. */
void hear_shot(void) {
    static u8 i;
    static u16 x;
    for (i = 0; i < guard_count; ++i) {
        if (guard_state[i] != WALKING) continue;
        x = guard_x[i];
        if ((u16)(px + HEARING - x) < 2 * HEARING) guard_right[i] = px > x;
    }
}

/* In front, at about the same height, close enough, and nothing between. */
static u8 sees_player(u8 number) {
    static u8 i, range, col, steps, row;
    static u16 gap;
    static int dy;
    static const u8 *p;

    i = number;
    dy = py - guard_y[i];
    if (dy < -20 || dy > 20) return 0;
    range = SIGHT;
    if (alert) range = SIGHT_ALERT;
    if (boxed) range = SIGHT_BOX;
    if (guard_right[i]) {
        gap = px - guard_x[i];
        col = (u8)(guard_x[i] >> 4);
    } else {
        gap = guard_x[i] - px;
        col = (u8)(px >> 4);
    }
    if (gap >= range) return 0;          /* wraps to a huge gap when behind */
    steps = (u8)gap >> 4;
    row = guard_y[i] >> 4;
    p = level + ((u16)col << 4);
    p += row;
    while (steps) {
        p += 16;
        if (meta_solid[*p]) return 0;
        --steps;
    }
    return 1;
}

/* Guards look at the map only when lined up with the tile grid: at the next
   tile, and at the floor under it. */
static void walk(u8 number) {
    static const u8 *p;
    static u8 i, col, row;
    static u16 x;

    i = number;
    x = guard_x[i];
    if (alert) {                         /* chase */
        if (px + 8 < x) guard_right[i] = 0;
        else if (px > x + 8) guard_right[i] = 1;
    }
    if (!((u8)x & 15)) {
        col = (u8)(x >> 4);
        if (guard_right[i]) ++col;
        else --col;
        row = guard_y[i] >> 4;
        p = level + ((u16)col << 4);
        if (col >= (u8)(level_cols - 16) ||   /* the arena is the boss's */
             meta_solid[p[row]] || !meta_solid[p[(u8)(row + 1)]]) {
            if (!alert) guard_right[i] ^= 1;
            return;
        }
    }
    if (guard_right[i]) ++x;
    else --x;
    guard_x[i] = x;
}

static void look(u8 number) {
    static u8 i;

    i = number;
    if (guard_timer[i]) --guard_timer[i];
    if ((u8)(frame + i) & 3) return;     /* take turns, to save time */
    if (!sees_player(i)) return;
    if (!alert) guard_bang[i] = 45;
    raise_alert();
    if (!guard_timer[i] && !guard_bang[i]) {
        guard_timer[i] = RELOAD_FRAMES;
        add_bullet(CORK, guard_x[i] + 4, guard_y[i] + 5, guard_right[i] ? CORK_SPEED : -CORK_SPEED, 0);
        hit_sound();
    }
}

static void touch(u8 number) {
    static u8 i, y;
    static u16 x;

    i = number;
    x = guard_x[i];
    y = guard_y[i];
    if (shot_hits(x, y, 16)) {
        guard_state[i] = FALLING;
        hit_sound();
        return;
    }
    if ((u16)(px + 11 - x) >= 23 || (u16)(py + 13 - y) >= 27) return;
    if (vel_y > 0 && py < y - 4) {
        guard_state[i] = SQUASHED;
        guard_timer[i] = 20;
        bounce_player();
        hit_sound();
    } else {
        hurt_player(x);
    }
}

static void draw_guard(u8 number) {
    static u8 i;

    i = number;
    spr_x = guard_x[i] - cam;
    spr_y = guard_y[i] - 1;
    if (guard_bang[i]) {
        --guard_bang[i];
        spr_x += 4;
        spr_y -= 18;
        spr_tile = SPR_BANGTOP;
        spr_attr = PAL_RUDOLPH;
        draw8();
        spr_y += 8;
        spr_tile = SPR_BANGBOT;
        draw8();
        spr_x -= 4;
        spr_y += 10;
    }
    spr_attr = PAL_GUARD;
    if (!guard_right[i]) spr_attr = PAL_GUARD | FLIP_X;
    spr_tile = SPR_SOLDIER1;
    if (guard_state[i] == SQUASHED) spr_tile = SPR_SQUASHED;
    else if (guard_state[i] == FALLING) spr_attr |= FLIP_Y;
    else if ((u8)guard_x[i] & 8) spr_tile = SPR_SOLDIER2;
    draw16();
}

static void update_lights(void) {
    static u8 i, attr;
    static u16 x;

    for (i = 0; i < light_count; ++i) {
        x = light_x[i];
        if ((u16)(x + 32 - cam) >= 320) continue;
        if (frame & 1) {
            if (light_right[i]) {
                ++x;
                if (x >= light_home[i] + 48) light_right[i] = 0;
            } else {
                --x;
                if (x + 48 <= light_home[i]) light_right[i] = 1;
            }
            light_x[i] = x;
        }
        /* Low enough to jump over. The pool of light is 32 pixels wide. */
        if (!boxed && (u16)(px + 10 - x) < 36 && (u16)(py + 12 - light_y[i]) < 28) raise_alert();

        spr_x = x - cam;
        spr_y = light_y[i] + 11;
        attr = alert ? PAL_WHITE : PAL_RUDOLPH;
        spr_attr = attr;
        spr_tile = SPR_LIGHTEND;
        draw8();
        spr_tile = SPR_LIGHTMID;
        spr_x += 8;
        draw8();
        spr_x += 8;
        draw8();
        spr_x += 8;
        spr_tile = SPR_LIGHTEND;
        spr_attr = attr | FLIP_X;
        draw8();
    }
}

void update_guards(void) {
    static u8 i, s;

    if (alert) {
        ++alert_tick;
        if (alert_tick >= ALERT_TICK) {
            alert_tick = 0;
            --alert;
        }
    }
    for (i = 0; i < guard_count; ++i) {
        s = guard_state[i];
        /* Guards stand still until they are about to scroll into view. */
        if (s == GONE || (u16)(guard_x[i] + 32 - cam) >= 320) continue;
        if (s == WALKING) {
            if (alert || ((u8)(frame + i) & 1)) {
                if (!guard_bang[i]) walk(i);
            }
            if (state == PLAYING) {
                look(i);
                touch(i);
            }
        } else if (s == SQUASHED) {
            if (!--guard_timer[i]) guard_state[i] = GONE;
        } else {
            guard_y[i] += 4;
            if (guard_y[i] >= 224) guard_state[i] = GONE;
        }
        if (guard_state[i] != GONE) draw_guard(i);
    }
    update_lights();
    update_jets();
    set_sky(alert ? 0x06 : 0x0F);
}
