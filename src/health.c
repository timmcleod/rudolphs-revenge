/* Hearts, and the body armor that protects them. */
#include "game.h"

#define HEARTS_PER_ROW 5    /* leaves room for the boss's health */

u8 max_health, armor;       /* half hearts; pieces of armor worn */
u8 armor_found;             /* one bit per level */
static u8 blink;            /* draws attention to a heart that changed */
static u8 blink_heart;

void new_game(void) {
    armor = armor_found = 0;
}

/* One heart for each boss before this one, so it is right no matter which
   level the title screen started from. */
void fill_health(void) {
    max_health = (START_HEARTS + area) * HEART;
    if (tough) {
        max_health = TOUGH_HEARTS * HEART;
        armor = TOUGH_HEARTS;
    }
    health = max_health;
    blink = 0;
}

void add_heart(void) {
    blink_heart = max_health / HEART;
    blink = 120;
    if (!tough) max_health += HEART;
    heal();
    prize_sound();
}

void heal(void) {
    health += HEART;
    if ((health & 1) && health > armor * HEART) ++health;  /* no half hearts without armor */
    if (health > max_health) health = max_health;
}

void lose_health(void) {
    --health;
    if (health >= armor * HEART) --health;
}

/* Draws from heart i to the one that holds this much health. */
static u8 i, need;
static void draw_up_to(u8 most) {
    spr_x = 16;
    for (; need < most; ++i) {
        if (spr_x == 16 + HEARTS_PER_ROW * 10) {
            spr_x = 16;
            spr_y += 11;
        }
        need += HEART;
        if (i < armor) {
            spr_attr = PAL_WHITE;
            spr_tile = SPR_ARMORNONE;
            if (health >= need) spr_tile = SPR_ARMORFULL;
            else if (health == need - 1) spr_tile = SPR_ARMORHALF;
        } else {
            spr_attr = PAL_RUDOLPH;
            spr_tile = health >= need ? SPR_HEART : SPR_NOHEART;
        }
        if (!(blink & 8) || i != blink_heart) draw8();
        spr_x += 10;
    }
}

u8 draw_hearts(void) {
    if (blink) --blink;
    spr_y = 15;
    i = need = 0;
    if (tough) {
        draw_up_to(2 * HEARTS_PER_ROW * HEART);
        return 15 + 3 * 11;
    }
    draw_up_to(max_health);
    return spr_y + 11;
}

/* The third row of armor goes last: when the screen runs out of sprites, a
   heart may blink out, but never an enemy. */
void draw_last_hearts(void) {
    if (!tough) return;
    spr_y = 15 + 2 * 11;
    i = 2 * HEARTS_PER_ROW;
    need = 2 * HEARTS_PER_ROW * HEART;
    draw_up_to(max_health);
}

void update_armor(void) {
    static u8 bit, y;
    static u16 x;

    x = armor_cols[area];
    if (!x) return;
    bit = 1 << (area >> 1);
    if (tough || (armor_found & bit)) return;
    x <<= 4;
    y = armor_rows[area] << 4;
    if (state == PLAYING && (u16)(px + 12 - x) < 24 && (u16)(py + 14 - y) < 28) {
        armor_found |= bit;
        blink_heart = armor;
        blink = 120;
        ++armor;
        prize_sound();
        return;
    }
    if ((u16)(x + 16 - cam) >= 272) return;
    spr_x = x - cam;
    spr_y = y - 1;
    if (frame & 32) --spr_y;
    spr_tile = SPR_ARMOR;
    spr_attr = PAL_WHITE;
    draw16();
}
