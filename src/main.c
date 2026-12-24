#include "tuning.h"
#include "../build/assets.h"

typedef unsigned char u8;
typedef unsigned int u16;

#define PPU_CTRL   (*(volatile u8 *)0x2000)
#define PPU_MASK   (*(volatile u8 *)0x2001)
#define PPU_STATUS (*(volatile u8 *)0x2002)
#define PPU_ADDR   (*(volatile u8 *)0x2006)
#define PPU_DATA   (*(volatile u8 *)0x2007)
#define PULSE1     ((volatile u8 *)0x4000)
#define PULSE2     ((volatile u8 *)0x4004)
#define NOISE      ((volatile u8 *)0x400C)
#define OAM        ((u8 *)0x0200)

#define PAD_A      0x80
#define PAD_B      0x40
#define PAD_START  0x10
#define PAD_LEFT   0x02
#define PAD_RIGHT  0x01

#define CTRL_BASE  0x88  /* NMI on, sprites from the second pattern table */
#define MASK_ON    0x18  /* left 8 pixels hidden, so sprites slide off cleanly */

#define FLIP_X     0x40
#define FLIP_Y     0x80

/* Where each thing lives in the sprite list, in bytes. */
#define OAM_PLAYER 0
#define OAM_TEXT   16
#define OAM_HUD    40
#define OAM_SHOTS  64
#define OAM_ENEMY  72   /* 16 each, so up to 11 soldiers fit */

/* Rudolph's hitbox is 12x16 inside a 16x16 sprite. */
#define BOX_LEFT   2
#define BOX_RIGHT  13

#define PLAYING    0
#define DEAD       1
#define CLEARED    2

/* Soldier states */
#define GONE       0
#define WALKING    1
#define SQUASHED   2
#define FALLING    3

#define MAX_SHOTS  2

/* Shared with crt0.s */
extern u8 nmi_count, frame_ready, col_ready, col_hi, col_lo;
extern u8 scroll_lo, ppu_ctrl, ppu_mask;
#pragma zpsym("nmi_count")
#pragma zpsym("frame_ready")
#pragma zpsym("col_ready")
#pragma zpsym("col_hi")
#pragma zpsym("col_lo")
#pragma zpsym("scroll_lo")
#pragma zpsym("ppu_ctrl")
#pragma zpsym("ppu_mask")
extern u8 col_tiles[60];
extern u8 col_attrs[8];
void upload_column(void);
u8 __fastcall__ read_pad(void);

/* Not static, so the test can find them in the label file. */
u8 state, timer, grounded, deaths;
u16 pos_x;           /* 1/16 pixels */
int pos_y;           /* 1/16 pixels, negative above the screen */
int vel_x, vel_y;
u16 px;              /* whole pixels */
int py;
u16 cam;

u8 health, glow, hurt;  /* hurt counts down while flashing */
u8 enemy_state[ENEMY_COUNT];
u16 enemy_x[ENEMY_COUNT];
u8 shot_on[MAX_SHOTS];

static u8 enemy_y[ENEMY_COUNT], enemy_right[ENEMY_COUNT], enemy_timer[ENEMY_COUNT];
static u16 shot_x[MAX_SHOTS];
static u8 shot_y[MAX_SHOTS], shot_left[MAX_SHOTS];
static u8 frame;
static u8 pad, pad_new, coyote, buffer, facing, anim;
static u8 cam_col;

static const u8 palettes[32] = {
    0x01, 0x07, 0x21, 0x30,  /* ground: soil, ice, snow */
    0x01, 0x0F, 0x11, 0x31,  /* ice bricks */
    0x01, 0x06, 0x16, 0x30,  /* candy-cane goal */
    0x01, 0x0B, 0x1A, 0x30,  /* trees and stars */
    0x01, 0x38, 0x17, 0x16,  /* Rudolph: antlers, fur, nose */
    0x01, 0x30, 0x30, 0x30,  /* text */
    0x01, 0x0F, 0x16, 0x36,  /* toy soldier: boots and hat, coat, face */
    0x01, 0x30, 0x30, 0x30
};

static void wait_frame(void) {
    u8 n = nmi_count;
    frame_ready = 1;
    while (n == nmi_count) {}
}

/* ---- Level drawing ---------------------------------------------------- */

static void build_column(u8 col) {
    static const u8 *p;
    static const u8 *left;
    static const u8 *right;
    static u8 row, m, i, a;

    p = level + ((u16)col << 4);
    i = 0;
    for (row = 0; row < 15; ++row) {
        m = p[row] << 2;
        col_tiles[i] = meta_tiles[m];
        col_tiles[i + 30] = meta_tiles[(u8)(m + 1)];
        ++i;
        col_tiles[i] = meta_tiles[(u8)(m + 2)];
        col_tiles[i + 30] = meta_tiles[(u8)(m + 3)];
        ++i;
    }

    /* One attribute byte colors a 2x2 block of 16-pixel tiles. */
    left = level + ((u16)(col & 0xFE) << 4);
    right = left + 16;
    row = 0;
    for (i = 0; i < 8; ++i) {
        a = meta_palette[left[row]];
        a |= meta_palette[right[row]] << 2;
        ++row;
        a |= meta_palette[left[row]] << 4;
        a |= meta_palette[right[row]] << 6;
        ++row;
        col_attrs[i] = a;
    }

    col_hi = (col & 16) ? 0x24 : 0x20;
    col_lo = (col & 15) << 1;
}

static void hide_sprites(void) {
    static u8 i;
    i = 0;
    do {
        OAM[i] = 0xFF;
    } while (++i);
}

static void start_level(void) {
    static u8 i;

    ppu_mask = 0;
    wait_frame();
    PPU_CTRL = 0;

    i = PPU_STATUS;
    PPU_ADDR = 0x3F;
    PPU_ADDR = 0x00;
    for (i = 0; i < 32; ++i) PPU_DATA = palettes[i];
    for (i = 0; i < 32; ++i) {
        build_column(i);
        upload_column();
    }
    col_ready = 0;
    hide_sprites();

    pos_x = START_COL * 256;
    pos_y = START_ROW * 256;
    px = START_COL * 16;
    py = START_ROW * 16;
    vel_x = vel_y = 0;
    cam = 0;
    cam_col = 0;
    scroll_lo = 0;
    grounded = coyote = buffer = facing = anim = 0;
    hurt = 0;
    health = MAX_HEALTH;
    glow = GLOW_MAX;
    for (i = 0; i < MAX_SHOTS; ++i) shot_on[i] = 0;
    for (i = 0; i < ENEMY_COUNT; ++i) {
        enemy_state[i] = WALKING;
        enemy_x[i] = (u16)enemy_cols[i] << 4;
        enemy_y[i] = enemy_rows[i] << 4;
        enemy_right[i] = 0;
    }
    state = PLAYING;

    ppu_ctrl = CTRL_BASE;
    ppu_mask = MASK_ON;
    i = PPU_STATUS;      /* clear a stale vblank flag before enabling NMI */
    PPU_CTRL = CTRL_BASE;
}

static void update_camera(void) {
    static u8 col;

    cam = px < 120 ? 0 : px - 120;
    if (cam > LEVEL_COLS * 16 - 256) cam = LEVEL_COLS * 16 - 256;
    scroll_lo = (u8)cam;
    ppu_ctrl = CTRL_BASE | ((u8)(cam >> 8) & 1);

    /* Two nametables hold 32 columns, and 17 are visible. Keep a margin
       drawn on both sides, one column per frame. */
    col = (u8)(cam >> 4);
    if (col == cam_col) return;
    if (col > cam_col) {
        ++cam_col;
        col = cam_col + 18;
    } else {
        --cam_col;
        col = cam_col - 2;   /* wraps past LEVEL_COLS when off the left end */
    }
    if (col < LEVEL_COLS) {
        build_column(col);
        col_ready = 1;
    }
}

/* ---- Player ----------------------------------------------------------- */

/* Written in small steps on purpose: as a single expression, cc65 2.19's
   optimizer drops the low byte of x and Rudolph runs through walls. */
static u8 __fastcall__ tile_at(u16 x, int y) {
    static const u8 *column;
    static u16 offset;
    static u8 row;

    if ((u16)y >= 240) return 0;   /* also true when y is negative */
    row = (u8)y;
    row >>= 4;
    offset = x;
    offset &= 0xFFF0;
    column = level + offset;
    return column[row];
}

#define SOLID(x, y) (meta_solid[tile_at((x), (y))])

static void move_x(void) {
    static u16 edge;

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
    if (!vel_x) return;

    if (vel_x < 0 && pos_x < (u16)(-vel_x)) {
        pos_x = 0;
        vel_x = 0;
    } else {
        pos_x += vel_x;
    }
    if (pos_x > (LEVEL_COLS - 1) * 256U) {
        pos_x = (LEVEL_COLS - 1) * 256U;
        vel_x = 0;
    }
    px = pos_x >> 4;

    if (vel_x > 0) {
        edge = px + BOX_RIGHT;
        if (SOLID(edge, py) || SOLID(edge, py + 15)) {
            px = (edge & 0xFFF0) - BOX_RIGHT - 1;
            pos_x = px << 4;
            vel_x = 0;
        }
    } else if (vel_x < 0) {
        edge = px + BOX_LEFT;
        if (SOLID(edge, py) || SOLID(edge, py + 15)) {
            px = (edge | 15) + 1 - BOX_LEFT;
            pos_x = px << 4;
            vel_x = 0;
        }
    }
}

static void jump_sound(void) {
    PULSE1[0] = 0x86;    /* 50% duty, decaying */
    PULSE1[1] = 0x9A;    /* sweep upward */
    PULSE1[2] = 0xD0;
    PULSE1[3] = 0x09;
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

static void draw_player(void) {
    static u8 x, y, left, right, tile;

    if (py < 1 || py > 223 || (hurt & 4)) {
        OAM[0] = OAM[4] = OAM[8] = OAM[12] = 0xFF;
        return;
    }
    if (!grounded) {
        tile = SPR_JUMP;
    } else if (vel_x) {
        ++anim;
        tile = (anim & 8) ? SPR_RUN : SPR_STAND;
    } else {
        anim = 0;
        tile = SPR_STAND;
    }

    x = (u8)(px - cam);
    y = (u8)py - 1;      /* the hardware draws sprites one line low */
    if (facing) {
        left = tile + 1;
        right = tile;
    } else {
        left = tile;
        right = tile + 1;
    }
    OAM[0] = y;      OAM[1] = left;       OAM[2] = facing;  OAM[3] = x;
    OAM[4] = y;      OAM[5] = right;      OAM[6] = facing;  OAM[7] = x + 8;
    OAM[8] = y + 8;  OAM[9] = left + 2;   OAM[10] = facing; OAM[11] = x;
    OAM[12] = y + 8; OAM[13] = right + 2; OAM[14] = facing; OAM[15] = x + 8;
}

/* ---- Sounds ----------------------------------------------------------- */

static void beam_sound(void) {
    PULSE2[0] = 0x46;
    PULSE2[1] = 0x82;    /* fast sweep downward */
    PULSE2[2] = 0x60;
    PULSE2[3] = 0x08;
}

static void hit_sound(void) {
    NOISE[0] = 0x03;
    NOISE[2] = 0x07;
    NOISE[3] = 0x08;
}

static void hurt_sound(void) {
    PULSE1[0] = 0x88;
    PULSE1[1] = 0x93;
    PULSE1[2] = 0x80;
    PULSE1[3] = 0x0A;
}

/* ---- Fighting --------------------------------------------------------- */

static void die(void) {
    state = DEAD;
    timer = 60;
    ++deaths;
}

static void hurt_player(u16 from_x) {
    if (hurt) return;
    hurt_sound();
    --health;
    vel_y = -HURT_HOP;
    grounded = coyote = 0;
    if (!health) {
        die();
        return;
    }
    hurt = HURT_FRAMES;
    vel_x = px < from_x ? -HURT_SPEED : HURT_SPEED;
}

static void fire_beam(void) {
    static u8 i;

    if (glow < GLOW_SHOT) return;
    for (i = 0; i < MAX_SHOTS; ++i) {
        if (shot_on[i]) continue;
        if (py < 0) return;
        shot_on[i] = 1;
        shot_left[i] = facing;
        shot_x[i] = facing ? px : px + 8;
        shot_y[i] = (u8)py + 5;
        glow -= GLOW_SHOT;
        beam_sound();
        return;
    }
}

static void update_shots(void) {
    static u8 i, o;
    static u16 x;

    o = OAM_SHOTS;
    for (i = 0; i < MAX_SHOTS; ++i) {
        OAM[o] = 0xFF;
        if (shot_on[i]) {
            x = shot_x[i];
            if (shot_left[i]) x -= BEAM_SPEED;
            else x += BEAM_SPEED;
            shot_x[i] = x;
            /* Also true when x is left of the camera: the result wraps. */
            if (x - cam >= 248 || SOLID(x + 4, shot_y[i] + 4)) {
                shot_on[i] = 0;
            } else {
                OAM[o] = shot_y[i] - 1;
                OAM[o + 1] = SPR_BEAM;
                OAM[o + 2] = shot_left[i];
                OAM[o + 3] = (u8)(x - cam);
            }
        }
        o += 4;
    }
}

/* Soldiers only turn when lined up with the tile grid, so they only need to
   look at the map then: at the next tile, and at the floor under it. */
static void walk_enemy(u8 i) {
    static const u8 *column;
    static u8 col, row;
    static u16 x;

    x = enemy_x[i];
    if (!((u8)x & 15)) {
        col = (u8)(x >> 4);
        if (enemy_right[i]) ++col;
        else --col;
        row = enemy_y[i] >> 4;
        column = level + ((u16)col << 4);
        if (col >= LEVEL_COLS || meta_solid[column[row]] || !meta_solid[column[(u8)(row + 1)]]) {
            enemy_right[i] ^= 1;
            return;
        }
    }
    if (enemy_right[i]) ++x;
    else --x;
    enemy_x[i] = x;
}

static void touch_enemy(u8 i) {
    static u8 j;
    static u16 x;
    static int y;

    x = enemy_x[i];
    y = enemy_y[i];
    for (j = 0; j < MAX_SHOTS; ++j) {
        if (!shot_on[j]) continue;
        if ((u16)(shot_x[j] + 6 - x) < 20 && (u16)(shot_y[j] + 6 - y) < 20) {
            shot_on[j] = 0;
            OAM[(u8)(OAM_SHOTS + (j << 2))] = 0xFF;
            enemy_state[i] = FALLING;
            hit_sound();
            return;
        }
    }

    if ((u16)(px + 11 - x) >= 23 || (u16)(py + 13 - y) >= 27) return;
    if (vel_y > 0 && py < y - 4) {
        enemy_state[i] = SQUASHED;
        enemy_timer[i] = 20;
        vel_y = -STOMP_BOUNCE;
        hit_sound();
    } else {
        hurt_player(x);
    }
}

static void draw_enemy(u8 i, u8 o) {
    static u8 y, top, bottom, left, right, attr;
    static u16 x;

    y = enemy_y[i] - 1;
    top = SPR_SOLDIER1;
    if (enemy_state[i] == SQUASHED) top = SPR_SQUASHED;
    else if ((u8)enemy_x[i] & 8) top = SPR_SOLDIER2;
    bottom = top + 2;
    left = 0;
    right = 1;
    attr = 2;
    if (!enemy_right[i]) {
        attr = 2 | FLIP_X;
        left = 1;
        right = 0;
    }
    if (enemy_state[i] == FALLING) {
        attr |= FLIP_Y;
        bottom = top;
        top += 2;
    }
    x = enemy_x[i] - cam;
    if (x < 256) {
        OAM[o] = y;
        OAM[(u8)(o + 1)] = top + left;
        OAM[(u8)(o + 2)] = attr;
        OAM[(u8)(o + 3)] = (u8)x;
        OAM[(u8)(o + 8)] = y + 8;
        OAM[(u8)(o + 9)] = bottom + left;
        OAM[(u8)(o + 10)] = attr;
        OAM[(u8)(o + 11)] = (u8)x;
    }
    x += 8;
    if (x < 256) {
        OAM[(u8)(o + 4)] = y;
        OAM[(u8)(o + 5)] = top + right;
        OAM[(u8)(o + 6)] = attr;
        OAM[(u8)(o + 7)] = (u8)x;
        OAM[(u8)(o + 12)] = y + 8;
        OAM[(u8)(o + 13)] = bottom + right;
        OAM[(u8)(o + 14)] = attr;
        OAM[(u8)(o + 15)] = (u8)x;
    }
}

static void update_enemies(void) {
    static u8 i, o, s;

    o = OAM_ENEMY;
    for (i = 0; i < ENEMY_COUNT; ++i) {
        OAM[o] = 0xFF;
        OAM[(u8)(o + 4)] = 0xFF;
        OAM[(u8)(o + 8)] = 0xFF;
        OAM[(u8)(o + 12)] = 0xFF;
        s = enemy_state[i];
        /* Soldiers stand still until they are about to scroll into view. */
        if (s != GONE && (u16)(enemy_x[i] + 32 - cam) < 320) {
            if (s == WALKING) {
                if ((u8)(frame + i) & 1) walk_enemy(i);
                if (state == PLAYING) touch_enemy(i);
            } else if (s == SQUASHED) {
                if (!--enemy_timer[i]) enemy_state[i] = GONE;
            } else {
                enemy_y[i] += 4;
                if (enemy_y[i] >= 224) enemy_state[i] = GONE;
            }
            if (enemy_state[i] != GONE) draw_enemy(i, o);
        }
        o += 16;
    }
}

/* ---- Heads-up display ------------------------------------------------- */

static void draw_hud(void) {
    static u8 i, o, x, need;

    o = OAM_HUD;
    x = 16;
    need = GLOW_SHOT;
    for (i = 0; i < 3; ++i) {
        OAM[o] = 15;
        OAM[o + 1] = i < health ? SPR_HEART : SPR_NOHEART;
        OAM[o + 2] = 0;
        OAM[o + 3] = x;
        o += 4;
        OAM[o] = 26;
        OAM[o + 1] = glow >= need ? SPR_GLOW : SPR_NOGLOW;
        OAM[o + 2] = 0;
        OAM[o + 3] = x;
        o += 4;
        x += 10;
        need += GLOW_SHOT;
    }
}

static void draw_clear_text(void) {
    static u8 i, o;
    o = OAM_TEXT;
    for (i = 0; i < 6; ++i) {
        OAM[o] = 80;
        OAM[o + 1] = SPR_TEXT + i;
        OAM[o + 2] = 1;
        OAM[o + 3] = 100 + (i << 3) + i;
        o += 4;
    }
}

void main(void) {
    static u8 last;

    ppu_ctrl = CTRL_BASE;
    PPU_CTRL = CTRL_BASE;   /* wait_frame needs the vblank interrupt */
    start_level();
    for (;;) {
        last = pad;
        pad = read_pad();
        pad_new = pad & ~last;
        ++frame;

        if (state == PLAYING) {
            move_x();
            move_y();
            if (hurt) --hurt;
            if ((frame & 1) && glow < GLOW_MAX) ++glow;
            if (pad_new & PAD_B) fire_beam();
            if (py >= 240) {
                die();
                timer = 30;
            } else if (tile_at(px + 8, py + 8) >= META_GOAL) {
                state = CLEARED;
                vel_x = 0;
                hurt = 0;
                draw_clear_text();
            }
            update_camera();
            update_shots();
            update_enemies();
            draw_player();
            draw_hud();
        } else if (state == DEAD) {
            if (py < 240) {      /* out of health: tumble off the screen */
                vel_y += GRAVITY_RISE;
                pos_y += vel_y;
                py = pos_y >> 4;
                draw_player();
            }
            if (!--timer) start_level();
        } else {
            pad = 0;             /* let Rudolph fall to the ground */
            move_y();
            draw_player();
            pad = read_pad();
            if (pad & ~last & PAD_START) start_level();
        }
        wait_frame();
    }
}
