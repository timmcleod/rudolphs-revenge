#ifndef SCENE_H
#define SCENE_H

#include "../build/scene_ids.h"

/* Plays a cutscene from scenes/. A or B turns the page, holding A types
   faster, and Start skips. Leaves the screen showing the last page. */
void play_scene(unsigned char id);

/* Set when the famous code was entered at the title: 30 hits. */
extern unsigned char tough;

/* Shows the title and returns the chosen level, counting from 0. */
unsigned char title_screen(unsigned char levels);

#endif
