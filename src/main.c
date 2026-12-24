/* Runs each area: opening scene, level, boss, rescue. */
#include "game.h"
#include "scene.h"
#include "../build/area_scenes.h"

/* Not static, so the test can find them in the label file. */
u8 state, timer, deaths, area, frame, pad, pad_new;
u8 at_boss;              /* reached the boss: restart from there */

static void draw_hud(void) {
    static u8 i, n, need;

    spr_attr = PAL_RUDOLPH;
    spr_x = 16;
    need = GLOW_SHOT;
    for (i = 0; i < 3; ++i) {
        spr_y = 15;
        spr_tile = i < health ? SPR_HEART : SPR_NOHEART;
        draw8();
        spr_y = 26;
        spr_tile = glow >= need ? SPR_GLOW : SPR_NOGLOW;
        draw8();
        spr_x += 10;
        need += GLOW_SHOT;
    }
    if (boss_state == FIGHTING) {
        spr_y = 15;
        spr_x = 184;
        spr_attr = PAL_WHITE;
        spr_tile = SPR_BOSSPIP;
        n = boss_hp;
        if (n > 5) {             /* two rows: 8 sprites fit on a line */
            for (i = 5; i < n; ++i) {
                draw8();
                spr_x += 9;
            }
            spr_x = 184;
            n = 5;
        }
        spr_y = 26;
        for (i = 0; i < n; ++i) {
            draw8();
            spr_x += 9;
        }
    } else if (alert) {
        spr_y = 39;
        spr_x = 16;
        spr_attr = PAL_WHITE;
        spr_tile = SPR_ALERT;
        for (i = 0; i < 5; ++i) {
            draw8();
            spr_x += 7;
            ++spr_tile;
        }
        n = alert;
        i = 0;
        while (n >= 10) {
            n -= 10;
            ++i;
        }
        spr_x += 5;
        spr_tile = SPR_DIGITS + i;
        draw8();
        spr_x += 7;
        spr_tile = SPR_DIGITS + n;
        draw8();
    }
}

static void start_area(void) {
    set_program_bank(BANK_GAME);
    state = PLAYING;
    load_area();
    reset_player();
    reset_guards();
    reset_shots();
    reset_boss();
    if (at_boss) start_boss();
    show_level();
    pad = 0xFF;          /* buttons already held are not new presses */
}

static void meet_boss(void) {
    play_scene(area_boss_scene[area]);
    at_boss = 1;
    start_area();
}

/* Returns once the hostage is rescued. */
static void play_area(void) {
    static u8 last;

    at_boss = 0;
    start_area();
    for (;;) {
        last = pad;
        pad = read_pad();
        pad_new = pad & ~last;
        ++frame;
        begin_sprites();

        if (state == PLAYING) {
            update_player();
            if (py >= 240) {
                state = DEAD;
                timer = 30;
                ++deaths;
            } else if (boss_state == BEATEN && tile_at(px + 8, py + 8) >= META_GOAL) {
                state = RESCUED;
                timer = 60;
                vel_x = 0;
                hurt = 0;
                jump_sound();
            }
        } else if (state == DEAD) {
            fall_dead();
            if (!--timer) {
                start_area();
                continue;
            }
        } else if (!--timer) {
            return;
        }

        update_camera();
        if (state == PLAYING && boss_state == NO_BOSS && cam == cam_max && grounded) {
            meet_boss();
            continue;
        }
        draw_hud();
        draw_player();
        update_shots();
        update_bullets();
        update_boss();
        update_guards();
        end_sprites();
        wait_frame();
    }
}

void main(void) {
    ppu_ctrl = CTRL_BASE;
    PPU_CTRL = CTRL_BASE;   /* wait_frame needs the vblank interrupt */

    for (;;) {
        if (area_intro_scene[area] != NO_SCENE) play_scene(area_intro_scene[area]);
        play_area();
        play_scene(area_outro_scene[area]);
        ++area;
        if (area == AREA_COUNT) {
            /* That's all so far: rest a moment, then start over. */
            area = 0;
            for (timer = 40; timer; --timer) wait_frame();
        }
    }
}
