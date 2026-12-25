/* Hardware registers and helpers shared by the game and the cutscenes. */
#ifndef NES_H
#define NES_H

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
#define PAD_UP     0x08
#define PAD_DOWN   0x04
#define PAD_LEFT   0x02
#define PAD_RIGHT  0x01

#define CTRL_BASE  0x88  /* NMI on, sprites from the second pattern table */

/* Shared with crt0.s */
extern u8 nmi_count, frame_ready, col_ready, col_hi, col_lo;
extern u8 scroll_lo, ppu_ctrl, ppu_mask;
extern u8 fill_count, fill_hi, fill_lo, fill_tile;
#pragma zpsym("nmi_count")
#pragma zpsym("frame_ready")
#pragma zpsym("col_ready")
#pragma zpsym("col_hi")
#pragma zpsym("col_lo")
#pragma zpsym("scroll_lo")
#pragma zpsym("ppu_ctrl")
#pragma zpsym("ppu_mask")
#pragma zpsym("fill_count")
#pragma zpsym("fill_hi")
#pragma zpsym("fill_lo")
#pragma zpsym("fill_tile")
extern u16 spr_x;
extern u8 spr_y, spr_tile, spr_attr;
#pragma zpsym("spr_x")
#pragma zpsym("spr_y")
#pragma zpsym("spr_tile")
#pragma zpsym("spr_attr")
extern u8 cone_steps, cone_left;
#pragma zpsym("cone_steps")
#pragma zpsym("cone_left")
/* Smaller jobs for the next frame: line_count letters from col_tiles, or, if
   no column is due, the colors of one 32-pixel-wide strip. */
extern u8 scroll_y, line_count, line_hi, line_lo, light_ready, light_hi, light_lo;
#pragma zpsym("scroll_y")
#pragma zpsym("line_count")
#pragma zpsym("line_hi")
#pragma zpsym("line_lo")
#pragma zpsym("light_ready")
#pragma zpsym("light_hi")
#pragma zpsym("light_lo")
extern u8 light_attrs[8];
extern u8 col_tiles[60];
extern u8 col_attrs[8];
void upload_column(void);
u8 __fastcall__ read_pad(void);

/* Sprites are added to an empty list each frame; earlier ones are in front.
   Set spr_x (relative to the screen), spr_y, spr_tile, and spr_attr first.
   Parts that are off the sides are left out. spr_* keep their values. */
void begin_sprites(void);
void draw8(void);
void draw16(void);
void draw16x8(void);
void draw_cone(void);
void end_sprites(void);

/* nes.c */
void wait_frame(void);
void hide_sprites(void);
void screen_off(void);              /* then PPU memory can be written freely */
void screen_on(u8 mask);            /* also resets the scroll position */
void vram_address(u16 address);
void load_palette(const u8 *colors, u8 count);
/* Graphics banks are 1 KB each. Backgrounds have two 2 KB windows. */
void set_background_bank(u8 window, u8 bank);
void set_sprite_banks(u8 first);
void set_sprite_page(u8 bank);      /* just the last 64 sprite tiles */
/* Swaps the 8 KB at $A000. */
#define BANK_GAME   2
#define BANK_BOSSES 9
#define BANK_BOSSES1 10
#define BANK_ENEMIES 11
void set_program_bank(u8 bank);
/* Swaps the 8 KB at $8000, which holds level maps. */
void set_level_bank(u8 bank);

/* music.s. Song numbers are in build/songs.h. Sound effects take over a
   channel (0 and 1 pulse, 2 triangle, 3 noise) for some frames. */
void __fastcall__ play_music(u8 song);
void music_tick(void);
extern u8 music_song;
extern u8 sfx_lock[4];

#endif
