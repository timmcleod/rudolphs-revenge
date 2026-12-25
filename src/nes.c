#include "nes.h"

#define BANK_SELECT (*(volatile u8 *)0x8000)
#define BANK_DATA   (*(volatile u8 *)0x8001)

void wait_frame(void) {
    static u8 n;
    n = nmi_count;
    frame_ready = 1;
    while (n == nmi_count) {}
    music_tick();
}

void hide_sprites(void) {
    static u8 i;
    i = 0;
    do {
        OAM[i] = 0xFF;
    } while (++i);
}

void screen_off(void) {
    ppu_mask = 0;
    wait_frame();
    PPU_CTRL = 0;
    col_ready = 0;
    fill_count = 0;
    line_count = light_ready = 0;
}

void screen_on(u8 mask) {
    static u8 stale;
    scroll_lo = scroll_y = 0;
    ppu_ctrl = CTRL_BASE;
    ppu_mask = mask;
    stale = PPU_STATUS;  /* clear an old vblank flag before enabling NMI */
    PPU_CTRL = CTRL_BASE;
}

void vram_address(u16 address) {
    static u8 reset;
    reset = PPU_STATUS;
    PPU_ADDR = (u8)(address >> 8);
    PPU_ADDR = (u8)address;
}

void load_palette(const u8 *colors, u8 count) {
    static u8 i;
    vram_address(0x3F00);
    for (i = 0; i < count; ++i) PPU_DATA = colors[i];
}

void set_background_bank(u8 window, u8 bank) {
    BANK_SELECT = window;
    BANK_DATA = bank;
}

void set_sprite_banks(u8 first) {
    static u8 i;
    for (i = 2; i < 6; ++i) {
        BANK_SELECT = i;
        BANK_DATA = first;
        ++first;
    }
}

void set_sprite_page(u8 bank) {
    BANK_SELECT = 5;
    BANK_DATA = bank;
}

void set_program_bank(u8 bank) {
    BANK_SELECT = 7;
    BANK_DATA = bank;
}

u8 level_bank;           /* music.s puts this back after each tick */

void set_level_bank(u8 bank) {
    level_bank = bank;
    BANK_SELECT = 6;
    BANK_DATA = bank;
}
