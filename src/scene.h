#ifndef SCENE_H
#define SCENE_H

#include "../build/scene_ids.h"

/* Plays a cutscene from scenes/. A or B turns the page, holding A types
   faster, and Start skips. Leaves the screen showing the last page. */
void play_scene(unsigned char id);

#endif
