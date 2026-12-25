/* How the game feels. Speeds are in 1/16 pixel per frame, at 60 frames/s. */
#ifndef TUNING_H
#define TUNING_H

#define MAX_SPEED     30  /* top running speed */
#define ACCEL          2  /* speeding up */
#define FRICTION       2  /* slowing down with nothing held */
#define SKID           4  /* slowing down while holding the other way */

#define JUMP_SPEED    80  /* takeoff speed: about 4 tiles high */
#define GRAVITY_RISE   3  /* going up with jump held */
#define GRAVITY_CUT    9  /* going up with jump released: short hop */
#define GRAVITY_FALL   6
#define MAX_FALL      64

#define COYOTE_FRAMES  6  /* can still jump this long after leaving a ledge */
#define BUFFER_FRAMES  6  /* a jump pressed this early still counts on landing */

/* Health is counted in half hearts. A hit costs a whole heart, or half of one
   that body armor covers. Beating a boss adds a heart. */
#define HEART          2
#define START_HEARTS   3
#define TOUGH_HEARTS  15  /* all armored: 30 hits, for the title screen's code */
#define HURT_FRAMES   90  /* flashing and safe after a hit */
#define HURT_SPEED    30  /* knocked back this fast */
#define HURT_HOP      40
#define STOMP_BOUNCE  52  /* hold jump to bounce higher */

/* Hits marked with a "!" beforehand cost more, to keep up with the hearts. So
   does any hit during an alert, from PATCH_AREA on. */
#define HEAVY_HIT      1  /* this many hearts on top of the usual one */
#define HEAVY_LATER    2  /* the same, from PATCH_AREA on */

#define GLOW_SHOT     32  /* glow used by one nose beam */
#define GLOW_MAX      96  /* three shots; refills one every 64 frames */
#define BEAM_SPEED     4  /* whole pixels per frame */

/* Stealth. Distances are in pixels. */
#define SIGHT         96  /* how far a calm guard sees; the dashes show it */
#define SIGHT_ALERT  128  /* at most 128 */
#define SIGHT_DARK   128  /* a red nose carries a long way in the dark */
#define REACH         30  /* how close to sneak up for a takedown */
#define STRIKE_FRAMES 16
#define STARE_FRAMES  80  /* how long a guard puzzles over the gift box */
#define SHRUG_FRAMES 150  /* and then stands with his back to it */
#define HEARING      120  /* guards this close turn toward a nose beam */
#define ALERT_TICK     5  /* the alert counts 99 to 0, one step per 5 frames */
#define HUNT_ABOVE    60  /* above this guards chase; below, they only search */
#define RELOAD_FRAMES 70
#define BOX_SPEED     10  /* creeping along inside the gift box */
#define FREEZE_FRAMES 14  /* time to stop when a guard notices the box move */
#define SQUAD          4  /* reinforcements per alert, and one more from level 3 on */
#define SQUAD_AT_ONCE  2  /* this many attack together */
#define SQUAD_DELAY   70  /* frames between them */
#define NOISY         18  /* wind-up mice hear hooves faster than this */
#define CORK_SPEED     2

#define BELT_SPEED    14  /* conveyor belts, in 1/16 pixel per frame */

#define PATCH_AREA     4  /* Rudolph wears the eye patch from here on */

#define BOSS_HP        8

/* Punchline can only be hurt while he is out of the box, so he has less. */
#define JACK_HP        6
#define JACK_SHAKE    50  /* warning before he pops up */
#define JACK_OPEN    120  /* how long he stays up */
#define JACK_THROW    88  /* throws when this much of that time is left */
#define JACK_THROW2   40  /* and again, once he is angry */

#endif
