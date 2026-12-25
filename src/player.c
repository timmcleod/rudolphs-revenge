/* In the GAME bank, except what bosses and bullets call. */
#include "game.h"
#pragma code-name ("GAME")
#pragma rodata-name ("GAME")

/* Rudolph's hitbox is 12x16. His antlers stick out above it. */
#define BOX_LEFT   2
#define BOX_RIGHT  13

u16 pos_x, px;
int pos_y, py;
int vel_x, vel_y;
u8 grounded, facing, boxed, health, glow, hurt, strike;
static u8 coyote, buffer, anim;

void reset_player(void) {
    static const u8 *info;
    static u16 col;

    info = area_info + (area << 3);
    if (at_boss) {
        col = level_cols - 15;
        py = info[4];
    } else if (checkpoint) {
        col = checkpoint + 1;
        py = gate_rows[area * MAX_GATES];
        if (checkpoint != gate_cols[area * MAX_GATES]) py = gate_rows[area * MAX_GATES + 1];
    } else {
        col = info[1];
        py = info[2];
    }
    px = col << 4;
    py <<= 4;
    pos_x = px << 4;
    pos_y = py << 4;
    vel_x = vel_y = 0;
    grounded = coyote = buffer = facing = anim = boxed = hurt = strike = 0;
    fill_health();
    glow = GLOW_MAX;
}

static void move_x(void) {
    static u16 edge, limit;
    static u8 under;
    static int move;

    if (pad & PAD_RIGHT) {
        facing = 0;
        vel_x += vel_x < 0 ? SKID : ACCEL;
        if (vel_x > MAX_SPEED) vel_x = MAX_SPEED;
    } else if (pad & PAD_LEFT) {
        facing = FLIP_X;
        vel_x -= vel_x > 0 ? SKID : ACCEL;
        if (vel_x < -MAX_SPEED) vel_x = -MAX_SPEED;
    } else if (vel_x > 0) {
        vel_x -= FRICTION;
        if (vel_x < 0) vel_x = 0;
    } else if (vel_x < 0) {
        vel_x += FRICTION;
        if (vel_x > 0) vel_x = 0;
    }
    if (boxed) {
        if (vel_x > BOX_SPEED) vel_x = BOX_SPEED;
        else if (vel_x < -BOX_SPEED) vel_x = -BOX_SPEED;
    }
    move = vel_x;
    if (grounded) {
        under = tile_at(px + 8, py + 16);
        if (under == META_BELTRIGHT) move += BELT_SPEED;
        else if (under == META_BELTLEFT) move -= BELT_SPEED;
    }
    if (!move) return;

    if (move < 0 && pos_x < (u16)(-move)) {
        pos_x = 0;
        vel_x = 0;
    } else {
        pos_x += move;
    }
    limit = level_cols - 1;
    limit <<= 8;
    if (pos_x > limit) {
        pos_x = limit;
        vel_x = 0;
    }
    px = pos_x >> 4;

    /* Gates are shut during an alert. */
    if (alert && gate_ahead && (u16)(px + 10) > gate_ahead) {
        px = gate_ahead - 10;
        pos_x = px << 4;
        vel_x = 0;
    }

    /* No running away from a boss. */
    limit = cam_max + 8;
    if (boss_state != NO_BOSS && px < limit) {
        px = limit;
        pos_x = px << 4;
        vel_x = 0;
        return;
    }

    if (move > 0) {
        edge = px + BOX_RIGHT;
        if (SOLID(edge, py) || SOLID(edge, py + 15)) {
            px = (edge & 0xFFF0) - BOX_RIGHT - 1;
            pos_x = px << 4;
            vel_x = 0;
        }
    } else {
        edge = px + BOX_LEFT;
        if (SOLID(edge, py) || SOLID(edge, py + 15)) {
            px = (edge | 15) + 1 - BOX_LEFT;
            pos_x = px << 4;
            vel_x = 0;
        }
    }
}

static void move_y(void) {
    if (grounded) coyote = COYOTE_FRAMES;
    else if (coyote) --coyote;

    if (pad_new & PAD_A) buffer = BUFFER_FRAMES;
    else if (buffer) --buffer;

    if (buffer && coyote) {
        vel_y = -JUMP_SPEED;
        buffer = coyote = 0;
        jump_sound();
    } else if (vel_y < 0) {
        vel_y += (pad & PAD_A) ? GRAVITY_RISE : GRAVITY_CUT;
    } else {
        vel_y += GRAVITY_FALL;
        if (vel_y > MAX_FALL) vel_y = MAX_FALL;
    }

    pos_y += vel_y;
    py = pos_y >> 4;
    grounded = 0;

    if (vel_y < 0) {
        if (SOLID(px + BOX_LEFT, py) || SOLID(px + BOX_RIGHT, py)) {
            py = (py | 15) + 1;
            pos_y = py << 4;
            vel_y = 0;
        }
    } else if (SOLID(px + BOX_LEFT, py + 16) || SOLID(px + BOX_RIGHT, py + 16)) {
        py &= 0xFFF0;
        pos_y = py << 4;
        vel_y = 0;
        grounded = 1;
    }
}

void update_player(void) {
    if (hurt) --hurt;
    if ((frame & 1) && glow < GLOW_MAX) ++glow;

    if (strike) {
        --strike;
        vel_x = 0;
        return;
    }
    /* Close behind a guard, B is a silent takedown, even from the box. */
    if ((pad_new & PAD_B) && grounded && takedown()) {
        strike = STRIKE_FRAMES;
        boxed = 0;
        vel_x = 0;
        return;
    }

    /* Inside the gift box, Rudolph can only creep along. */
    creeping = 0;
    if (grounded && (pad & PAD_DOWN)) {
        if (!boxed) enter_box();
        boxed = 1;
        pad &= PAD_DOWN | PAD_START | PAD_LEFT | PAD_RIGHT;
        if (pad & (PAD_LEFT | PAD_RIGHT)) creeping = 1;
        pad_new = 0;
    } else {
        boxed = 0;
    }
    move_x();
    move_y();
    if (pad_new & PAD_B) fire_beam();
}

void fall_dead(void) {
    if (py >= 240) return;
    vel_y += GRAVITY_RISE;
    pos_y += vel_y;
    py = pos_y >> 4;
}

#pragma code-name (push, "CODE")
static u8 extra;

void hurt_player(u16 from_x) {
    static u8 n;
    if (hurt || strike || state != PLAYING) return;
    hurt_sound();
    lose_health();
    n = extra;
    if (alert && area >= PATCH_AREA) ++n;
    if (tough) n = 0;
    for (; n && health; --n) lose_health();
    vel_y = -HURT_HOP;
    grounded = coyote = boxed = 0;
    if (!health) {
        state = DEAD;
        timer = 60;
        ++deaths;
        return;
    }
    hurt = HURT_FRAMES;
    vel_x = px < from_x ? -HURT_SPEED : HURT_SPEED;
}

void hurt_hard(u16 from_x) {
    extra = area >= PATCH_AREA ? HEAVY_LATER : HEAVY_HIT;
    hurt_player(from_x);
    extra = 0;
}

void bounce_player(void) {
    vel_y = -STOMP_BOUNCE;
}
#pragma code-name (pop)

void draw_player(void) {
    static u8 y;

    if (py < 1 || py > 223 || (hurt & 4)) return;
    y = (u8)py - 1;          /* the hardware draws sprites one line low */
    spr_x = px - cam;
    if (boxed) {
        spr_y = y;
        if (creeping && (frame & 8)) --spr_y;
        spr_tile = SPR_BOX;
        spr_attr = PAL_WHITE;
        draw16();
        return;
    }
    if (y >= 8) {
        spr_y = y - 8;
        spr_tile = area >= PATCH_AREA ? SPR_HEADPATCH : SPR_HEAD;
        spr_attr = facing;   /* palette 0 */
        draw16();
    }
    if (strike) {
        spr_tile = SPR_PUNCH1;
    } else if (!grounded) {
        spr_tile = SPR_BODY4;
    } else if (vel_x) {
        ++anim;
        spr_tile = (anim & 8) ? SPR_BODY2 : SPR_BODY3;
    } else {
        anim = 0;
        spr_tile = SPR_BODY1;
    }
    spr_y = y + 8;
    spr_attr = facing | PAL_SUIT;
    draw16x8();
}
