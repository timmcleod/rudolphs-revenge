/* State shared by the gameplay files. Guards and bosses sit in the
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
extern u8 state, timer, deaths, area, frame, pad, pad_new, at_boss;

/* level.c */
extern const u8 *level;
extern u8 level_cols;
extern u16 cam, cam_max;
void load_area(void);
void show_level(void);
void update_camera(void);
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
void bounce_player(void);

/* health.c. Body armor covers the first hearts, which are the last to go. */
extern u8 max_health, armor;
void new_game(void);
void fill_health(void);     /* at the start of an area */
void add_heart(void);       /* for beating a boss */
void heal(void);
void lose_health(void);
u8 draw_hearts(void);       /* returns the y of the next line */
void update_armor(void);    /* the piece lying in the level */

/* shots.c */
#define MAX_SHOTS  2
#define MAX_BULLETS 6
#define CORK   1
#define KNIFE  2
#define BOMB   3
#define BOOM   4
extern u8 shot_on[MAX_SHOTS];
extern u8 bul_kind[MAX_BULLETS];
void reset_shots(void);
void fire_beam(void);
void update_shots(void);
u8 shot_hits(u16 x, u8 y, u8 height);   /* uses up a beam that hits */
void add_bullet(u8 kind, u16 x, u8 y, int vx, int vy);
void update_bullets(void);
void clear_bullets(void);

/* guards.c */
extern u8 alert;            /* 99 when spotted, then counts down */
void enter_box(void);
u8 takedown(void);          /* 1 if a guard was close enough, facing away */
void reset_guards(void);
void hear_shot(void);
void update_guards(void);

/* boss.c */
#define NO_BOSS    0
#define FIGHTING   1
#define FALLING_DOWN 2
#define BEATEN     3
extern u8 boss_state, boss_hp;
void reset_boss(void);
void start_boss(void);
void update_boss(void);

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
