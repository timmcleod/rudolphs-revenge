/* Toy soldiers, searchlights, steam, and the alert. */
#include "game.h"
#pragma code-name ("GAME")
#pragma rodata-name ("GAME")

#define GONE       0
#define WALKING    1
#define SQUASHED   2
#define FALLING    3
#define CHOKED     4   /* taken down from behind */

/* What a walking guard has on his mind */
#define PATROL     0
#define CURIOUS    1   /* walking up to the gift box */
#define STARING    2
#define SHRUGGING  3   /* turned his back on it */

u8 alert;
u8 guard_state[MAX_GUARDS], guard_right[MAX_GUARDS], guard_mood[MAX_GUARDS];
u16 guard_x[MAX_GUARDS];
u8 guard_y[MAX_GUARDS];
u8 guard_view[MAX_GUARDS];               /* clear distance ahead, in pixels */
static u8 guard_timer[MAX_GUARDS];       /* reloading, or lying down */
static u8 guard_wait[MAX_GUARDS];        /* staring or shrugging */
static u8 guard_bang[MAX_GUARDS];        /* "!" or "?" over the head */
static u8 guard_bored[MAX_GUARDS];       /* already checked this box */
static u8 guard_climb[MAX_GUARDS];       /* pixels climbed so far, or 0 */
static u8 guard_count, alert_tick;
u8 box_seen;                             /* someone watched him get in */
u8 hidden, creeping;
static u8 hunting;                       /* worked out once per frame */
u8 squad;
static u8 call_wait, call_left, hunters;

u16 light_x[MAX_LIGHTS];
static u16 light_home[MAX_LIGHTS];
static u8 light_y[MAX_LIGHTS], light_right[MAX_LIGHTS], light_count;

void reset_guards(void) {
    static u8 i, at;
    static const u8 *info;

    alert = alert_tick = box_seen = hidden = creeping = squad = hunters = 0;
    info = area_info + (area << 3);
    guard_count = at_boss ? 0 : info[5];   /* bosses fight alone */
    light_count = at_boss ? 0 : info[6];
    at = area * MAX_GUARDS;
    for (i = 0; i < guard_count; ++i) {
        guard_state[i] = WALKING;
        guard_x[i] = (u16)guard_cols[at] << 4;
        guard_y[i] = guard_rows[at] << 4;
        guard_right[i] = guard_timer[i] = guard_bang[i] = 0;
        guard_mood[i] = guard_bored[i] = guard_view[i] = guard_climb[i] = 0;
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

#pragma code-name (push, "CODE")
void raise_alert(void) {
    if (!alert) {
        alert_sound();
        squad = SQUAD + (area >> 2);
        call_wait = SQUAD_DELAY;
    }
    alert = 99;
    alert_tick = 0;
}
#pragma code-name (pop)

/* Reinforcements run in from the sides, onto the first floor at or below
   Rudolph's height. */
static void call_squad(void) {
    static u8 i, row, col;
    static const u8 *p;

    if (!hunting || !squad || hunters >= SQUAD_AT_ONCE || --call_wait) return;
    call_wait = 10;
    call_left ^= 1;
    col = (u8)(cam >> 4);
    if (call_left) {
        if (col < 2) return;
        --col;
    } else {
        col += 17;
    }
    if (col >= (u8)(level_cols - 17) || py < 16) return;
    row = (u8)(py >> 4);
    p = level + ((u16)col << 4);
    while (row < 13 && (meta_solid[p[row]] || !meta_solid[p[(u8)(row + 1)]])) ++row;
    if (row >= 13) return;
    for (i = 0; i < guard_count; ++i) if (guard_state[i] == GONE) break;
    if (i == MAX_GUARDS) return;
    if (i == guard_count) ++guard_count;
    guard_state[i] = WALKING;
    guard_x[i] = (u16)col << 4;
    guard_y[i] = row << 4;
    guard_right[i] = call_left;
    guard_timer[i] = 40;
    guard_bang[i] = guard_mood[i] = guard_bored[i] = guard_view[i] = guard_climb[i] = 0;
    --squad;
    call_wait = SQUAD_DELAY;
}

/* A nose beam is loud. Any guard near enough to hear it raises the alert. */
void hear_shot(void) {
    static u8 i;
    static u16 x;
    for (i = 0; i < guard_count; ++i) {
        if (guard_state[i] != WALKING) continue;
        x = guard_x[i];
        if ((u16)(px + HEARING - x) < 2 * HEARING) {
            guard_right[i] = px > x;
            guard_mood[i] = PATROL;
            raise_alert();
        }
    }
}

/* How far guard i can see before a wall. The dashes drawn on screen and the
   test for spotting Rudolph both use this, so what you see is what he sees. */
static void measure_view(u8 number) {
    static u8 i, range, col, clear;
    static u16 eye;
    static const u8 *p;

    i = number;
    range = SIGHT;
    if (dark) range = SIGHT_DARK;
    if (alert) range = SIGHT_ALERT;
    eye = guard_x[i] + 8;
    col = (u8)(eye >> 4);
    p = level + ((u16)col << 4);
    p += guard_y[i] >> 4;
    if (guard_right[i]) clear = 16 - ((u8)eye & 15);
    else clear = (u8)eye & 15;
    while (clear < range) {
        if (guard_right[i]) {
            ++col;
            p += 16;
            if (col >= level_cols) break;
        } else {
            if (!col) break;
            --col;
            p -= 16;
        }
        if (meta_solid[*p]) break;
        clear += 16;
    }
    if (clear > range) clear = range;
    guard_view[i] = clear;
}

/* Is Rudolph (or his box) inside the dashes? They spread with distance. */
static u8 in_view(u8 number) {
    static u8 i, spread;
    static u16 gap;
    static int eye;

    i = number;
    if (guard_right[i]) gap = px - guard_x[i];
    else gap = guard_x[i] - px;
    if (gap >= guard_view[i]) return 0;  /* wraps to a huge gap when behind */
    spread = (u8)gap >> 3;
    spread += (u8)gap >> 5;
    spread += 3;
    eye = guard_y[i] + 5;
    if (py + 15 < eye - spread) return 0;
    if (py > eye + spread) return 0;
    return 1;
}

/* Called as Rudolph gets into the box. It only works if nobody saw. */
void enter_box(void) {
    static u8 i;
    box_seen = 0;
    for (i = 0; i < guard_count; ++i) {
        guard_bored[i] = 0;
        if (guard_state[i] != WALKING) continue;
        measure_view(i);
        if (in_view(i)) box_seen = 1;
    }
}

/* Close behind him, on the same floor, and he suspects nothing. */
static u8 can_grab(u8 number) {
    static u8 i;
    static u16 gap;

    i = number;
    if (guard_state[i] != WALKING || hunting || !grounded) return 0;
    if (py != guard_y[i]) return 0;
    if (guard_right[i]) gap = guard_x[i] - px;
    else gap = px - guard_x[i];
    return gap < REACH;
}

u8 takedown(void) {
    static u8 i;
    for (i = 0; i < guard_count; ++i) {
        if (!can_grab(i)) continue;
        guard_state[i] = CHOKED;
        guard_timer[i] = 60;
        guard_bang[i] = 0;
        facing = guard_right[i] ? 0 : FLIP_X;
        heal();                  /* the reward for patience */
        takedown_sound();
        return 1;
    }
    for (i = 0; i < MAX_FOES; ++i) {
        if (!foe_grab[i]) continue;
        foe_state[i] = FOE_FALLING;
        foe_grab[i] = 0;
        facing = foe_right[i] ? 0 : FLIP_X;
        heal();
        takedown_sound();
        return 1;
    }
    return 0;
}

/* One pixel forward. Guards look at the map only when lined up with the tile
   grid: at the next tile, and the floor under it. Returns 0 if blocked. */
static u8 walk(u8 number) {
    static const u8 *p;
    static u8 i, col, row;
    static u16 x;

    i = number;
    x = guard_x[i];
    if (!((u8)x & 15)) {
        col = (u8)(x >> 4);
        if (guard_right[i]) ++col;
        else --col;
        row = guard_y[i] >> 4;
        p = level + ((u16)col << 4);
        if (col >= (u8)(level_cols - 16) ||   /* the arena is the boss's */
            meta_solid[p[row]] || !meta_solid[p[(u8)(row + 1)]]) return 0;
    }
    if (guard_right[i]) ++x;
    else --x;
    guard_x[i] = x;
    return 1;
}

#define CLIMB_LIMIT 52   /* three tiles, and a bit */

/* Only when lined up with the tiles: falls to the floor, or while hunting,
   climbs whatever is in the way. Returns 1 if that took the whole turn. */
static u8 climb(u8 number) {
    static const u8 *p;
    static const u8 *q;
    static u8 i, row, col;
    static u16 x;

    i = number;
    x = guard_x[i];
    col = (u8)(x >> 4);
    row = guard_y[i] >> 4;
    p = level + ((u16)col << 4);
    if (!hunting) guard_climb[i] = 0;
    if (!guard_climb[i] && ((guard_y[i] & 15) || !meta_solid[p[(u8)(row + 1)]])) {
        guard_y[i] += 4;
        if (guard_y[i] >= 224) guard_state[i] = GONE;
        return 1;
    }
    if (!hunting) return 0;
    if (guard_climb[i] && (guard_y[i] & 15)) {
        guard_y[i] -= 4;
        guard_climb[i] += 4;
        return 1;
    }
    q = p + 16;
    if (!guard_right[i]) q -= 32;
    if (meta_solid[q[row]]) {
        if (guard_climb[i] >= CLIMB_LIMIT - 4 || row < 3 || meta_solid[p[(u8)(row - 1)]]) {
            guard_climb[i] = 0;
            return 1;
        }
        guard_y[i] -= 4;
        guard_climb[i] += 4;
        return 1;
    }
    /* Not into a pit, nor into the arena. */
    ++row;
    while (row < 14 && !meta_solid[q[row]]) ++row;
    if (row >= 14 || (guard_right[i] && col >= (u8)(level_cols - 17)) || (!guard_right[i] && !col)) return 1;
    guard_climb[i] = 0;
    if (guard_right[i]) ++x;
    else --x;
    guard_x[i] = x;
    return 1;
}

static void think(u8 number) {
    static u8 i;
    static u16 gap;

    i = number;
    if (guard_bang[i]) return;           /* startled */
    if (hunting) {
        guard_mood[i] = PATROL;
        if (px + 8 < guard_x[i]) guard_right[i] = 0;
        else if (px > guard_x[i] + 8) guard_right[i] = 1;
        if (!((u8)guard_x[i] & 15)) climb(i);
        else walk(i);
        return;
    }
    if (!((u8)guard_x[i] & 15) && climb(i)) return;
    if (guard_mood[i] == SHRUGGING) {
        if (!--guard_wait[i]) guard_mood[i] = PATROL;
        return;
    }
    if (!hidden) guard_mood[i] = PATROL; /* the box is gone */
    if (guard_mood[i] == STARING) {
        if (--guard_wait[i]) return;
        guard_right[i] ^= 1;             /* "Must be nothing." */
        guard_mood[i] = SHRUGGING;
        guard_wait[i] = SHRUG_FRAMES;
        guard_bored[i] = 1;
        return;
    }
    if ((u8)(frame + i) & 1) return;     /* half speed when calm */
    if (guard_mood[i] == CURIOUS) {
        gap = guard_right[i] ? px - guard_x[i] : guard_x[i] - px;
        if (gap <= 20 || gap > 200 || !walk(i)) {
            guard_mood[i] = STARING;
            guard_wait[i] = STARE_FRAMES;
            guard_bang[i] = 40;
            puzzled_sound();
        }
        return;
    }
    if (!walk(i)) guard_right[i] ^= 1;
}

static void look(u8 number) {
    static u8 i;

    i = number;
    if (guard_timer[i]) --guard_timer[i];
    /* Take turns, and skip frames that are busy drawing a new column. */
    if (((u8)(frame + i) & (hunting ? 7 : 3)) || col_ready) return;
    measure_view(i);
    if (!in_view(i)) return;
    if (hidden) {
        if (creeping) {
            /* Did that box just move? There is a moment to freeze. */
            if (!guard_bang[i]) {
                guard_bang[i] = 40;
                if (!guard_bored[i]) guard_mood[i] = CURIOUS;
                puzzled_sound();
                return;
            }
            if (guard_bang[i] > 40 - FREEZE_FRAMES) return;
            box_seen = 1;
            hidden = 0;
            guard_bang[i] = 0;
            goto caught;
        }
        /* Just a gift box. Odd place for one, though. */
        if (guard_mood[i] == PATROL && !guard_bored[i]) {
            guard_mood[i] = CURIOUS;
            guard_bang[i] = 40;
            puzzled_sound();
        }
        return;
    }
caught:
    if (alert <= HUNT_ABOVE) guard_bang[i] = 45;
    guard_mood[i] = PATROL;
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
    if ((shot_on[0] || shot_on[1]) && shot_hits(x, y, 16)) {
        guard_state[i] = FALLING;
        hit_sound();
        raise_alert();           /* he goes down shouting */
        return;
    }
    if ((u16)(px + 11 - x) >= 23 || (u16)(py + 13 - y) >= 27) return;
    if (vel_y > 0 && py < y - 4) {
        guard_state[i] = SQUASHED;
        guard_timer[i] = 20;
        bounce_player();
        hit_sound();
        return;
    }
    /* Brushing against his back, or bumping the box, does no harm. */
    if (hidden || can_grab(i)) return;
    hurt_player(x);
}

static void draw_guard(u8 number) {
    static u8 i, icon;

    i = number;
    spr_x = guard_x[i] - cam;
    spr_y = guard_y[i] - 1;
    icon = 0;
    if (guard_bang[i]) {
        --guard_bang[i];
        icon = guard_mood[i] == PATROL ? SPR_BANGTOP : SPR_QUERYTOP;
    }
    if (guard_state[i] == WALKING && can_grab(i)) icon = SPR_HOOF;
    if (icon) {
        spr_x += 4;
        spr_y -= 18;
        spr_tile = icon;
        spr_attr = PAL_RUDOLPH;
        if (icon != SPR_HOOF) {
            draw8();
            spr_tile = icon + 1;
        }
        spr_y += 8;
        draw8();
        spr_x -= 4;
        spr_y += 10;
    }
    /* On the assembly line they are made of steel. */
    spr_attr = area_theme[area] == THEME_ASSEMBLY ? PAL_WHITE : PAL_GUARD;
    if (!guard_right[i]) spr_attr |= FLIP_X;
    spr_tile = SPR_SOLDIER1;
    if (guard_state[i] == SQUASHED) spr_tile = SPR_SQUASHED;
    else if (guard_state[i] == CHOKED) spr_tile = SPR_CHOKED;
    else if (guard_state[i] == FALLING) spr_attr |= FLIP_Y;
    else if ((u8)guard_x[i] & 8) spr_tile = SPR_SOLDIER2;
    if (guard_state[i] == CHOKED && guard_timer[i] < 20 && (guard_timer[i] & 2)) return;
    draw16();
}

static void draw_view(u8 number) {
    static u8 i;

    i = number;
    cone_steps = guard_view[i] >> 4;
    spr_x = guard_x[i] - cam;
    spr_y = guard_y[i];
    if (guard_right[i]) {
        cone_left = 0;
        spr_x += 16;
    } else {
        cone_left = 1;
        spr_x -= 8;
    }
    spr_attr = PAL_RUDOLPH;
    spr_tile = alert ? SPR_DASHRED : SPR_DASH;
    draw_cone();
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
        /* 32 pixels wide, and too tall to jump over. The box is safe. */
        if (!boxed && (u16)(px + 10 - x) < 36 && (u16)(py + 96 - light_y[i]) < 112) raise_alert();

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
        /* The edges of the beam. */
        spr_attr = PAL_RUDOLPH;
        spr_tile = alert ? SPR_DASHVRED : SPR_DASHV;
        for (attr = 0; attr < 5; ++attr) {
            spr_y -= 18;
            draw8();
            spr_x -= 24;
            draw8();
            spr_x += 24;
        }
    }
}

void update_guards(void) {
    static u8 i, s;

    hidden = boxed && !box_seen;
    if (alert) {
        ++alert_tick;
        if (hidden) ++alert_tick;        /* they give up sooner on a box */
        if (alert_tick >= ALERT_TICK) {
            alert_tick = 0;
            --alert;
        }
    }
    hunting = alert > HUNT_ABOVE && !hidden;
    call_squad();
    hunters = 0;
    for (i = 0; i < guard_count; ++i) {
        s = guard_state[i];
        /* Guards stand still until they are about to scroll into view. */
        if (s == GONE || (u16)(guard_x[i] + 32 - cam) >= 320) continue;
        if (s == WALKING) {
            ++hunters;
            think(i);
            if (state == PLAYING) {
                look(i);
                if (!col_ready) touch(i);    /* a busy frame */
            }
        } else if (s == FALLING) {
            guard_y[i] += 4;
            if (guard_y[i] >= 224) guard_state[i] = GONE;
        } else {
            if (!--guard_timer[i]) guard_state[i] = GONE;
        }
        if (guard_state[i] != GONE) draw_guard(i);
    }
    /* The whole squad is down: the alert is over, and the gates open. */
    if (hunting && !squad && !hunters && state == PLAYING) {
        alert = 0;
        heal();
        prize_sound();
    }
    update_lights();
    update_jets();
    /* Last, so that if sprites run out, it is only the dashes. There are none
       while they hunt: by then they know where he is. */
    for (i = 0; i < guard_count && !hunting; ++i) {
        if (guard_state[i] != WALKING || (u16)(guard_x[i] + 32 - cam) >= 320) continue;
        draw_view(i);
    }
    s = 0x0F;
    if (alert) s = alert > HUNT_ABOVE ? 0x06 : 0x07;
    set_sky(s);
}
