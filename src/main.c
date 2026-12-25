/* Runs each area: opening scene, level, boss, rescue. */
#include "game.h"
#include "scene.h"
#include "../build/area_scenes.h"
#include "../build/songs.h"

/* Not static, so the test can find them in the label file. */
u8 state, timer, deaths, area, frame, pad, pad_new;
u8 checkpoint;
u8 at_boss;              /* reached the boss: restart from there */
static u8 mourned;       /* the boss's last words have been said */

static void draw_hud(void) {
    static u8 i, n, need, y;

    y = draw_hearts();
    spr_y = y;
    spr_attr = PAL_RUDOLPH;
    spr_x = 16;
    need = GLOW_SHOT;
    for (i = 0; i < 3; ++i) {
        spr_tile = glow >= need ? SPR_GLOW : SPR_NOGLOW;
        draw8();
        spr_x += 10;
        need += GLOW_SHOT;
    }
    if (boss_state == FIGHTING) {
        /* Beside and below the glow, never beside the hearts: only 8 sprites
           fit on a line. */
        spr_y = y;
        spr_x = 184;
        spr_attr = PAL_WHITE;
        spr_tile = SPR_BOSSPIP;
        for (i = 0; i < boss_hp; ++i) {
            if (i == 5) {
                spr_y = y + 11;
                spr_x = 184;
            }
            draw8();
            spr_x += 9;
        }
    } else if (alert) {
        spr_y = y + 13;
        spr_x = 16;
        spr_attr = PAL_WHITE;
        spr_tile = alert > HUNT_ABOVE ? SPR_ALERT : SPR_EVADE;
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
    mourned = 0;
    load_area();
    reset_player();
    reset_guards();
    set_program_bank(BANK_ENEMIES);
    reset_enemies();
    set_program_bank(BANK_GAME);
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

/* After the fight: last words, then back to the same spot in the arena. */
static void bury_boss(void) {
    mourned = 1;
    play_scene(area_defeat_scene[area]);
    set_program_bank(BANK_GAME);
    reset_shots();
    boxed = strike = 0;
    show_level();
    pad = 0xFF;
    if (boss_kind == SANTA) {
        set_program_bank(BANK_BOSSES);
        start_robot();
        set_program_bank(BANK_GAME);
        return;
    }
    add_heart();
}

/* The music follows the action. */
static void choose_song(void) {
    static u8 song;

    song = area_song[area];
    if (state == DEAD || boss_state == FALLING_DOWN) song = SONG_NONE;
    else if (boss_state == FIGHTING) song = hush ? SONG_NONE : boss_song[boss_kind];
    else if (boss_state == BEATEN) song = boss_kind == ROBOT ? SONG_NONE : SONG_ELEGY;
    else if (alert > HUNT_ABOVE) song = SONG_ALERT;
    else if (alert) song = SONG_EVADE;
    play_music(song);
}

/* The robot is in pieces. Rudolph walks over to Santa by himself. */
static void walk_to_santa(void) {
    static u8 beat;

    pad = pad_new = 0;
    boxed = 0;
    if (!timer) {
        timer = 255;
        beat = 110;
    }
    if (beat) {
        --beat;
        if (px + 40 >= santa_x && !beat) {
            state = RESCUED;
            timer = 1;
        }
        return;
    }
    if (px + 40 < santa_x) {
        /* Slowly. */
        pad = (frame & 1) || vel_x < 12 ? PAD_RIGHT : 0;
        if (px + 41 >= santa_x) beat = 100;
        return;
    }
    beat = 100;
}

static void draw_gun(void) {
    if (boss_kind != ROBOT || boss_state != BEATEN || px + 41 < santa_x) return;
    spr_x = px - cam + 13;
    spr_y = (u8)py + 1;
    spr_tile = SPR_CANDYGUN;
    spr_attr = PAL_WHITE | FLIP_X;
    draw8();
}

/* Returns once the hostage is rescued. */
static void play_area(void) {
    static u8 last;

    at_boss = checkpoint = 0;
    start_area();
    for (;;) {
        last = pad;
        pad = read_pad();
        pad_new = pad & ~last;
        ++frame;
        begin_sprites();

        if (state == PLAYING) {
            if (boss_state == BEATEN && boss_kind == ROBOT) walk_to_santa();
            update_player();
            if (py >= 240) {
                state = DEAD;
                timer = 30;
                ++deaths;
            } else if (boss_state == BEATEN && mourned && tile_at(px + 8, py + 8) >= META_GOAL) {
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
        if (state == PLAYING && boss_state == BEATEN && !mourned) {
            bury_boss();
            continue;
        }
        choose_song();
        draw_hud();
        draw_gun();
        draw_player();
        update_armor();
        update_shots();
        update_bullets();
        update_boss();
        if (!at_boss) {
            set_program_bank(BANK_ENEMIES);
            update_enemies();
            set_program_bank(BANK_GAME);
        }
        update_guards();
        draw_last_hearts();
        end_sprites();
        wait_frame();
    }
}

void main(void) {
    ppu_ctrl = CTRL_BASE;
    PPU_CTRL = CTRL_BASE;   /* wait_frame needs the vblank interrupt */

    for (;;) {
        if (tough) new_game();           /* hand back the armor */
        area = title_screen(AREA_COUNT / 2) << 1;
        if (!area) new_game();
        for (; area < AREA_COUNT; ++area) {
            if (area_intro_scene[area] != NO_SCENE) play_scene(area_intro_scene[area]);
            play_area();
            play_scene(area_outro_scene[area]);
            for (timer = 40; timer; --timer) wait_frame();
        }
        play_scene(SCENE_ID_CREDITS);
        play_scene(SCENE_ID_SILVER_GOLD);
        for (timer = 60; timer; --timer) wait_frame();
        play_scene(SCENE_ID_CHRISTMAS);
        set_program_bank(BANK_BOSSES);
        christmas_card();
    }
}
