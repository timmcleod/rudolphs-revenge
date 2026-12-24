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
#define OAM        ((u8 *)0x0200)

#define PAD_A      0x80
#define PAD_START  0x10
#define PAD_LEFT   0x02
#define PAD_RIGHT  0x01

#define CTRL_BASE  0x88  /* NMI on, sprites from the second pattern table */
#define MASK_ON    0x1E

#define FLIP_X     0x40

/* Rudolph's hitbox is 12x16 inside a 16x16 sprite. */
#define BOX_LEFT   2
#define BOX_RIGHT  13

#define PLAYING    0
#define DEAD       1
#define CLEARED    2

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

static u8 pad, pad_new, coyote, buffer, facing, anim;
static u8 cam_col;

static const u8 palettes[32] = {
    0x01, 0x07, 0x21, 0x30,  /* ground: soil, ice, snow */
    0x01, 0x0F, 0x11, 0x31,  /* ice bricks */
    0x01, 0x06, 0x16, 0x30,  /* candy-cane goal */
    0x01, 0x0B, 0x1A, 0x30,  /* trees and stars */
    0x01, 0x38, 0x17, 0x16,  /* Rudolph: antlers, fur, nose */
    0x01, 0x30, 0x30, 0x30,  /* text */
    0x01, 0x30, 0x30, 0x30,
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

    if (py < 1 || py > 223) {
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

static void draw_clear_text(void) {
    static u8 i, o;
    o = 16;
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

        if (state == PLAYING) {
            move_x();
            move_y();
            if (py >= 240) {
                state = DEAD;
                timer = 30;
                ++deaths;
            } else if (tile_at(px + 8, py + 8) >= META_GOAL) {
                state = CLEARED;
                vel_x = 0;
                draw_clear_text();
            }
            update_camera();
            draw_player();
        } else if (state == DEAD) {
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
