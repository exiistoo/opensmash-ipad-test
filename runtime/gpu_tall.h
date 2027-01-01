/* picture = full: offline fights over the whole of a screen taller than 16:9 (the iPad), in true shape. The render camera sees more
 * above and below (gpu_tall.c, tall_step), the finished 16:9 picture is stretched over the screen (display_fit), and the HUD's draws
 * are made lower by as much first, so they come out in their own shape (gpu_metal.m, tall_squeezes and tall_place). Wherever the
 * camera does not follow, and online, the picture is `fit`'s. */
#pragma once
#include "recomp.h"

typedef struct TallCam { float fov[2], size[3], px, py; } TallCam;   /* view (degrees, radians); width, height, shape; the projection built from them */
typedef struct TallState { int on, missed, wait, back, held; float wrote[2], game[2]; u64 frames, misses; } TallState;
typedef struct TallScene { u64 scene; int fought, over; } TallScene;

/* One frame of a camera: its view and size made tall, or given back. 1: the picture is the whole screen's now. */
int tall_step(TallState *s, TallCam *c, int want, float shape);
/* Whether a fight's scene is on, from its loading to the finish after GAME! (not the results, which come in the same scene). */
int tall_scene(TallScene *s, u64 scene, int fight, int line);
/* Whether a draw is 2D to be made lower: on a screen-shaped target, no depth test, no picture of the scene read, not a fill of the screen. */
int tall_squeezes(float more, u32 w, u32 h, int depth_on, int reads_screen, int covers);
/* ... and where: its viewport and scissor (host pixels, the target h of them high), towards the middle. */
void tall_place(float more, float h, double *y, double *height, i32 *top, i32 *bottom);

void tall_install(void);                  /* (host.c, at the start) */
void tall_screen(unsigned w, unsigned h); /* (the renderer, at each present: the screen's size; the choice for the draws up to the next) */
float tall_more(void);                    /* how much more of the height is seen now; 1: not in use */
int display_picture_full(void);           /* (gpu_display.c: picture = full) */
