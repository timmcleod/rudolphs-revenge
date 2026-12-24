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

#endif
