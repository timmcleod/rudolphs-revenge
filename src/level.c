#include "game.h"
#include "../build/assets_data.h"

#define MASK_ON    0x18  /* left 8 pixels hidden, so sprites slide off cleanly */

const u8 *level;
u8 level_cols;
u16 cam, cam_max;
static u8 cam_col, sky;

static const u8 palettes[32] = {
    0x0F, 0x0C, 0x11, 0x30,  /* ground: rock, ice, snow */
    0x0F, 0x07, 0x17, 0x27,  /* rig: rust, orange steel */
    0x0F, 0x06, 0x16, 0x30,  /* candy-stripe hazard walls */
    0x0F, 0x00, 0x10, 0x28,  /* fences, cages, lamps, windows */
    0x0F, 0x38, 0x17, 0x16,  /* Rudolph: antlers, fur, nose */
    0x0F, 0x30, 0x10, 0x16,  /* white, gray, red */
    0x0F, 0x00, 0x16, 0x36,  /* guards: boots and hat, coat, face */
    0x0F, 0x1A, 0x16, 0x30   /* suits: green, red, white */
};

/* The factory theme replaces the first two: acid, and cold blue steel. */
static const u8 factory_palettes[8] = {
    0x0F, 0x0A, 0x1A, 0x2A,
    0x0F, 0x0C, 0x1C, 0x2C
};

void load_area(void) {
    static const u8 *info;
    info = area_info + (area << 3);
    set_level_bank(area_bank[area]);
    level = area_levels[area];
    level_cols = info[0];
    cam_max = level_cols - 16;
    cam_max <<= 4;
}

static void build_column(u8 number) {
    static const u8 *p;
    static const u8 *left;
    static const u8 *right;
    static u8 col, row, m, i, a;

    col = number;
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

static void place_camera(void) {
    cam = px < 120 ? 0 : px - 120;
    if (cam > cam_max) cam = cam_max;
    scroll_lo = (u8)cam;
    ppu_ctrl = CTRL_BASE | ((u8)(cam >> 8) & 1);
}

/* Draws everything around the player with the display off. */
void show_level(void) {
    static u8 i, col;

    screen_off();
    set_background_bank(0, 0);
    set_background_bank(1, 2);
    set_sprite_banks(4);
    load_palette(palettes, 32);
    if (area_theme[area]) load_palette(factory_palettes, 8);
    sky = 0x0F;
    hide_sprites();
    place_camera();
    cam_col = (u8)(cam >> 4);
    col = cam_col - 2;       /* wraps past the level's end at the left edge */
    for (i = 0; i < 32; ++i) {
        if (col < level_cols) {
            build_column(col);
            upload_column();
        }
        ++col;
    }
    screen_on(MASK_ON);
    place_camera();
}

void update_camera(void) {
    static u8 col;

    place_camera();
    /* Two nametables hold 32 columns, and 17 are visible. Keep a margin
       drawn on both sides, one column per frame. */
    col = (u8)(cam >> 4);
    if (col == cam_col) return;
    if (col > cam_col) {
        ++cam_col;
        col = cam_col + 18;
    } else {
        --cam_col;
        col = cam_col - 2;
    }
    if (col < level_cols) {
        build_column(col);
        col_ready = 1;
    }
}

void set_sky(u8 color) {
    if (color == sky) return;
    sky = color;
    fill_hi = 0x3F;
    fill_lo = 0;
    fill_tile = color;
    fill_count = 1;
}

/* Written in small steps on purpose: as a single expression, cc65 2.19's
   optimizer drops the low byte of x and Rudolph runs through walls. */
u8 __fastcall__ tile_at(u16 x, int y) {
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
