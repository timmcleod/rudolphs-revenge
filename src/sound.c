#include "game.h"

void jump_sound(void) {
    sfx_lock[0] = 14;
    PULSE1[0] = 0x86;
    PULSE1[1] = 0x9A;    /* sweep upward */
    PULSE1[2] = 0xD0;
    PULSE1[3] = 0x09;
}

void beam_sound(void) {
    sfx_lock[1] = 14;
    PULSE2[0] = 0x46;
    PULSE2[1] = 0x82;    /* fast sweep downward */
    PULSE2[2] = 0x60;
    PULSE2[3] = 0x08;
}

void hit_sound(void) {
    sfx_lock[3] = 12;
    NOISE[0] = 0x03;
    NOISE[2] = 0x07;
    NOISE[3] = 0x08;
}

void hurt_sound(void) {
    sfx_lock[0] = 26;
    PULSE1[0] = 0x88;
    PULSE1[1] = 0x93;
    PULSE1[2] = 0x80;
    PULSE1[3] = 0x0A;
}

void alert_sound(void) {
    sfx_lock[0] = 32;
    sfx_lock[1] = 32;
    PULSE1[0] = 0xC9;
    PULSE1[1] = 0x8C;    /* bend up into a held note */
    PULSE1[2] = 0xB0;
    PULSE1[3] = 0x10;
    PULSE2[0] = 0xC9;
    PULSE2[1] = 0;
    PULSE2[2] = 0x5E;
    PULSE2[3] = 0x10;
}

void boom_sound(void) {
    sfx_lock[3] = 50;
    NOISE[0] = 0x0A;
    NOISE[2] = 0x0D;
    NOISE[3] = 0x18;
}

/* Hoof to hoof: a thud and a low crack. */
void takedown_sound(void) {
    sfx_lock[0] = 16;
    sfx_lock[3] = 14;
    PULSE1[0] = 0x44;
    PULSE1[1] = 0x82;
    PULSE1[2] = 0x40;
    PULSE1[3] = 0x0B;
    NOISE[0] = 0x04;
    NOISE[2] = 0x0C;
    NOISE[3] = 0x08;
}

void puzzled_sound(void) {
    sfx_lock[1] = 20;
    PULSE2[0] = 0x86;
    PULSE2[1] = 0x9B;
    PULSE2[2] = 0x40;
    PULSE2[3] = 0x09;
}

/* A beam bouncing off something it can't hurt. */
void clang_sound(void) {
    sfx_lock[1] = 14;
    PULSE2[0] = 0x03;
    PULSE2[1] = 0;
    PULSE2[2] = 0x2F;
    PULSE2[3] = 0x08;
}

/* A new heart, or body armor. */
void prize_sound(void) {
    sfx_lock[0] = 40;
    PULSE1[0] = 0x8A;
    PULSE1[1] = 0xBB;    /* slow sweep upward */
    PULSE1[2] = 0xA0;
    PULSE1[3] = 0x19;
}
