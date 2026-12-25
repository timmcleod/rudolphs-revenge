/* State shared by the gameplay files. Guards and the first bosses sit in the
   swappable GAME bank, which is in place whenever a level is running. The
   rest is in the fixed bank, so it can be called at any time. */
#ifndef GAME_H
#define GAME_H

#include "nes.h"
#include "tuning.h"
#include "../build/assets.h"

#define FLIP_X     0x40
#define FLIP_Y     0x80

/* Sprite palettes */
#define PAL_RUDOLPH 0
#define PAL_WHITE   1   /* white, gray, red: bullets, box, text */
#define PAL_GUARD   2
#define PAL_SUIT    3   /* green, red, white: sneaking suit and elves */

#define PLAYING    0
#define DEAD       1
#define RESCUED    2

/* main.c */
extern u8 checkpoint;       /* column of the last gate passed, or 0 */
extern u8 state, timer, deaths, area, frame, pad, pad_new, at_boss;

/* level.c */
extern const u8 *level;
extern u8 level_cols;
extern u16 cam, cam_max;
void load_area(void);
void show_level(void);
void update_camera(void);
extern u8 dark;             /* only what is near Rudolph can be seen */
void set_sky(u8 color);
u8 __fastcall__ tile_at(u16 x, int y);
#define SOLID(x, y) (meta_solid[tile_at((x), (y))])

/* player.c */
extern u16 pos_x, px;       /* 1/16 pixels, whole pixels */
extern int pos_y, py;       /* the same; negative above the screen */
extern int vel_x, vel_y;
extern u8 grounded, facing, boxed, health, glow, hurt, strike;
void reset_player(void);
void update_player(void);
void fall_dead(void);
void draw_player(void);
void hurt_player(u16 from_x);
void hurt_hard(u16 from_x);  /* costs extra hearts */
void bounce_player(void);

/* health.c. Body armor covers the first hearts, which are the last to go. */
extern u8 max_health, armor;
extern u8 tough;            /* scene.c: the title screen's code was entered */
void new_game(void);
void fill_health(void);     /* at the start of an area */
void add_heart(void);       /* for beating a boss */
void heal(void);
void lose_health(void);
u8 draw_hearts(void);       /* returns the y of the next line */
void draw_last_hearts(void);
void update_armor(void);    /* the piece lying in the level */

/* shots.c */
#define MAX_SHOTS  2
#define MAX_BULLETS 6
#define CORK   1
#define KNIFE  2
#define BOMB   3
#define BOOM   4
#define WAVE   5    /* runs along the floor */
#define LASER  6
#define SNOW   7
#define BIGBOMB 8   /* this and the rest hit hard */
#define BIGBOOM 9
#define ROCK   10
#define ORB    11   /* drifts after Rudolph */
#define SLUG   12
extern u8 shot_on[MAX_SHOTS];
extern u16 shot_x[MAX_SHOTS];
extern u8 bul_kind[MAX_BULLETS];
void reset_shots(void);
void fire_beam(void);
void update_shots(void);
u8 shot_hits(u16 x, u8 y, u8 height);   /* uses up a beam that hits */
void add_bullet(u8 kind, u16 x, u8 y, int vx, int vy);
void add_boom(u16 x, u8 y);
u8 beam_coming(u16 x);                  /* one is about to arrive */
void update_bullets(void);
void clear_bullets(void);

/* guards.c */
extern u8 alert;            /* 99 when spotted, then counts down */
extern u8 hidden;           /* in the box, and nobody saw him get in */
extern u8 creeping;         /* moving inside it */
extern u8 squad;            /* reinforcements still to come */
void raise_alert(void);
void enter_box(void);
u8 takedown(void);          /* 1 if a guard was close enough, facing away */
void reset_guards(void);
void hear_shot(void);
void update_guards(void);

/* enemies.c, in a bank of its own: each theme's special enemy, and the gates. */
#define FOE_GONE   0
#define FOE_IDLE   1
#define FOE_WAKING 2
#define FOE_ACTIVE 3
#define FOE_TIRED  4
#define FOE_FALLING 5
extern u8 foe_state[MAX_FOES], foe_y[MAX_FOES], foe_right[MAX_FOES];
extern u8 foe_grab[MAX_FOES];   /* close enough behind it for a takedown */
extern u16 foe_x[MAX_FOES];
extern u16 gate_ahead;          /* the next gate Rudolph has to pass, or 0 */
void reset_enemies(void);
void update_enemies(void);

/* bosses.c: what all bosses share. Their moves are in boss.c (levels 1 and 2)
   and boss2.c (the rest), in different banks. */
#define SILVERBELL 0
#define BAUBLE     1
#define PUNCHLINE  2
#define WALNUT     3
#define SOOT       4
#define WHISPER    5
#define TINSEL     6
#define KRAMPUS    7
#define SANTA      8    /* and a robot reindeer, who is the one to beat */
#define ROBOT      9    /* Robot Rudolph */

#define NO_BOSS    0
#define FIGHTING   1
#define FALLING_DOWN 2
#define BEATEN     3

/* boss_mode */
#define WAITING    0
#define LEAPING    1
#define MARCHING   2
#define HIDING     3    /* in the box, in the dark, or in smoke */
#define SHAKING    4
#define POPPED     5
#define CHARGING   6
#define STUNNED    7
#define WINDUP     8    /* a "!": something that hurts is coming */

extern u8 boss_state, boss_hp, boss_kind, boss_mode, boss_y;
extern u16 boss_x;
extern int fine_y, floor_y, rise;    /* 1/16 pixels */
extern u8 wait, safe, faces_right, leap_right, low_next, thrown, half_hp, second_wave;
extern u8 cool, turns;
void reset_boss(void);
void start_boss(void);
void update_boss(void);
void face_player(void);
u8 boss_step(u8 right, u8 pixels);   /* 0 when stopped by the arena's edge */
u8 boss_fall(void);                  /* 1 on landing */
void wind_up(u8 frames);
u8 dodging(u8 rest);                 /* 1 to dodge a beam, then not for a while */
void lob(u8 kind, u16 from);         /* lands near Rudolph 40 frames later */

/* boss.c and boss2.c */
void move_boss(void);
void draw_boss(void);
void start_boss2(void);
void move_boss2(void);
void draw_boss2(void);
void start_robot(void);
void christmas_card(void);
extern u16 santa_x;
extern u8 hush;                      /* the robot's music has cut out */

/* sound.c */
void jump_sound(void);
void beam_sound(void);
void hit_sound(void);
void hurt_sound(void);
void alert_sound(void);
void boom_sound(void);
void takedown_sound(void);
void puzzled_sound(void);
void clang_sound(void);
void prize_sound(void);

#endif
