#include "game.h"

void jump_sound(void) {
    PULSE1[0] = 0x86;
    PULSE1[1] = 0x9A;    /* sweep upward */
    PULSE1[2] = 0xD0;
    PULSE1[3] = 0x09;
}

void beam_sound(void) {
    PULSE2[0] = 0x46;
    PULSE2[1] = 0x82;    /* fast sweep downward */
    PULSE2[2] = 0x60;
    PULSE2[3] = 0x08;
}

void hit_sound(void) {
    NOISE[0] = 0x03;
    NOISE[2] = 0x07;
    NOISE[3] = 0x08;
}

void hurt_sound(void) {
    PULSE1[0] = 0x88;
    PULSE1[1] = 0x93;
    PULSE1[2] = 0x80;
    PULSE1[3] = 0x0A;
}

void alert_sound(void) {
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
    NOISE[0] = 0x0A;
    NOISE[2] = 0x0D;
    NOISE[3] = 0x18;
}
