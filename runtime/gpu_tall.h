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
/* The same for Training's flat camera: its box (left, right, top, bottom) and the projection built from it. */
int tall_box(TallState *s, float box[4], float px, float py, int want, float shape);
/* Whether a fight's scene is on, from its loading to the finish after GAME! (not the results, which come in the same scene). */
int tall_scene(TallScene *s, u64 scene, int fight, int line);
/* What a draw on a screen-shaped target needs: nothing (3D, a pass that reads the scene, a fade or panel over the whole screen), to be made
 * lower (the HUD), or that without the clip at the middle's edges: a screen effect (GO!), a player's tag
 * or a magnifying bubble, which go where their fighter is (*up: a bubble's way there, in the screen's 1080, up; else 0). */
enum { TALL_LEAVE, TALL_LOWER, TALL_LOWER_FREE };
#define TALL_BANK 0x220   /* the bytes of vertex bank 3 it looks at: a panel's place at +0x40, its size at +0x210 */
int tall_draw(float more, u32 w, u32 h, int depth_on, int reads_screen, const char *vs, const char *ps, const float *bank, float up[8]);
int tall_disc(float at[3]);   /* after a tall_draw: 1, a black disc belongs under this draw (its middle and radius of 1920 x 1080, from the middle, up) */
#define TALL_FIT 8        /* up: how far up (of 1080); its height and its width, times these round its own middle; cut left and right, and its middle (of 1920, from the middle); how far right; 1: a low cut of the game's goes with it */
/* bank: TALL_BANK bytes, zeros past its end; or NULL */
#define TALL_MARK 0.3125f /* a tag's panes are this much nearer, which shows nowhere but here (tall_tag) */
/* A pane as it is placed: its y and z for as long as the game works out where it goes. 1: a tag, changed. */
int tall_tag(float more, const char *name, float *y, float *z);
/* ... and where: its viewport and scissor (host pixels, the target h of them high), towards the middle. */
void tall_place(float more, float h, double *y, double *height, i32 *top, i32 *bottom);

void tall_install(void);                  /* (host.c, at the start) */
void tall_screen(unsigned w, unsigned h); /* (the renderer, at each present: the screen's size; the choice for the draws up to the next) */
int tall_film(unsigned draws);            /* picture = full, and a film fills the picture (few draws a frame): zoomed until it fills the screen, its sides cut (1); 2: 16:9 for a frame between two fits, drawn over the whole screen */
float tall_more(void);                    /* how much more of the height is seen now; 1: not in use */
int display_picture_full(void);           /* (gpu_display.c: picture = full) */
