/* picture = full (gpu_tall.h). Camera fields and the scene's place as in docs/ULTRAWIDE.md. */
#include <math.h>
#include <stdio.h>
#include "gpu_tall.h"

#define WIDE (16.0f / 9)
#define RAD (3.14159265f / 180)
static int near_(float a, float b, float part) { return fabsf(a - b) <= part * fabsf(b); }

/* Ours out of the camera, the game's own back in: of the view only what is still ours. */
static void give_back(TallState *s, TallCam *c) {
    for (int i = 0; i < 2; i++) if (c->fov[i] == s->wrote[i]) c->fov[i] = s->game[i];
    c->size[0] = 1920.0f; c->size[2] = WIDE;
    s->on = s->missed = s->held = 0;
}

/* The view is written at a frame's end and the game builds the next frame's projection from it, so what was written last is
 * checked before it is written again. Off, nothing is written: the camera is taken once its projection is seen to come from
 * these fields, and after a try that failed only after a wait, longer each time. */
int tall_step(TallState *s, TallCam *c, int want, float shape) {
    if (c->size[1] != 1080.0f || shape < 1 || shape > WIDE * 0.99f) want = 0;
    if (!want) {
        if (s->on) give_back(s, c);
        s->wait = s->back = 0;
        return 0;
    }
    const float more = WIDE / shape;
    if (s->on) {
        float tall = 1 / (tanf(s->game[0] * RAD / 2) * more);   /* (by the view of a frame ago: a moving one is a little off) */
        int ok = c->px > 0 && near_(c->py / c->px, shape, 0.01f) && near_(c->py, tall, 0.1f);
        s->frames++;
        if (ok) { s->missed = 0; if (++s->held > 600) s->back = 0; }
        else {
            s->misses++;
            if (++s->missed > 2) {
                give_back(s, c);
                s->wait = s->back = s->back ? (s->back < 1920 ? s->back * 2 : s->back) : 60;
                return 0;
            }
        }
        for (int i = 0; i < 2; i++) if (c->fov[i] != s->wrote[i]) s->game[i] = c->fov[i];   /* (the game moved it: from its own, never from ours) */
    } else {
        if (s->wait > 0) { s->wait--; return 0; }
        int own = c->fov[0] > 1 && c->fov[0] < 120 && c->px > 0 && near_(c->size[2], WIDE, 0.001f) &&
                  near_(c->py, 1 / tanf(c->fov[0] * RAD / 2), 0.05f) && near_(c->py / c->px, WIDE, 0.01f);
        if (!own) return 0;
        s->game[0] = c->fov[0]; s->game[1] = c->fov[1];
        s->on = 1;
        s->missed = s->held = 0;
    }
    if (!(s->game[0] > 1 && s->game[0] < 120)) { give_back(s, c); return 0; }
    s->wrote[0] = 2 * atanf(tanf(s->game[0] * RAD / 2) * more) / RAD;
    s->wrote[1] = s->wrote[0] * RAD;
    c->fov[0] = s->wrote[0]; c->fov[1] = s->wrote[1];
    c->size[0] = 1080.0f * shape; c->size[2] = shape;
    return 1;
}

int tall_scene(TallScene *s, u64 scene, int fight, int line) {
    if (scene != s->scene) { s->scene = scene; s->fought = s->over = 0; }
    if (fight) s->fought = 1;
    else if (s->fought && !line) s->over = 1;
    return scene && !s->over;
}

int tall_squeezes(float more, u32 w, u32 h, int depth_on, int reads_screen, int covers) {
    return more > 1.001f && w >= 1280 && (u64)w * 9 == (u64)h * 16 && !depth_on && !reads_screen && !covers;
}

void tall_place(float more, float h, double *y, double *height, i32 *top, i32 *bottom) {
    float c = h / 2, t = *top < 0 ? 0 : (float)*top, b = (float)*bottom > h ? h : (float)*bottom;
    *y = c + (*y - c) / more;
    *height /= more;
    *top = (i32)floorf(c + (t - c) / more + 0.001f);
    *bottom = (i32)ceilf(c + (b - c) / more - 0.001f);
}

static volatile float screen_shape, more_next = 1, more_now = 1;
void tall_screen(unsigned w, unsigned h) { screen_shape = h ? (float)w / (float)h : 0; more_now = more_next; }
float tall_more(void) { return more_now; }

#ifdef RT_IOS
#include "frame_hooks.h"
#include "host.h"
int net_match_on(void);      /* (hle_rb_core.c) */
int game_fight_on(void);     /* (hle_fight_test.c) */
int game_fight_stale(void);
static u64 line_at;
static void line_seen(Cpu *c, const u64 args[8], void *ctx) { (void)c; (void)args; (void)ctx; line_at = rt_now_ns(); }

static void frame_end(Cpu *c, const u64 args[8], void *ctx) {
    (void)c; (void)args; (void)ctx;
    static struct { u64 at; TallState s; } cams[4];   /* (a camera left tall is given back when the game returns to it) */
    static unsigned turn;
    static TallScene scene;
    static int shown, said;
    int line = line_at && rt_now_ns() - line_at < 250000000ull, fight = game_fight_on() && !game_fight_stale();
    int want = tall_scene(&scene, *P(u64, 0x71052b8f00ull), fight, line) && display_picture_full() && !net_match_on();
    int full = 0;
    u64 a = *P(u64, 0x7105337ce8ull), cam = 0;
    if (a && (a = *P(u64, a + 0x490))) cam = *P(u64, a + 0xd8) ? *P(u64, a + 0xe0) : 0x7105334060ull;
    if (cam) {
        int k = 0;
        while (k < 4 && cams[k].at != cam) k++;
        if (k == 4) { k = (int)(turn++ & 3); cams[k].at = cam; cams[k].s = (TallState){0}; }
        TallState *s = &cams[k].s;
        float *fov = G2W(cam + 0x15c, 8), *size = G2W(cam + 0x164, 12), shape = screen_shape;
        TallCam t = {{fov[0], fov[1]}, {size[0], size[1], size[2]}, *P(float, cam + 0x290), *P(float, cam + 0x2a4)};
        const TallCam was = t;
        full = tall_step(s, &t, want && *P(u32, cam + 0x150) == 0, shape);   /* (kind 0: Training's flat camera has no view) */
        if (t.fov[0] != was.fov[0] || t.fov[1] != was.fov[1]) { fov[0] = t.fov[0]; fov[1] = t.fov[1]; }
        if (t.size[0] != was.size[0] || t.size[2] != was.size[2]) { size[0] = t.size[0]; size[2] = t.size[2]; }
        if (full != shown && said < 60) {
            said++;
            fprintf(stderr, "[full] %s (camera %llx, view %.2f, projection %.3f %.3f; wanted %d, fight %d; %llu frames full, %llu not followed)\n", full ? "on" : "off",
                    (unsigned long long)cam, was.fov[0], was.px, was.py, want, fight, (unsigned long long)s->frames, (unsigned long long)s->misses);
        }
    }
    shown = full;
    more_next = full ? WIDE / screen_shape : 1;
}

void tall_install(void) {
    int ok = frame_hook_add(FRAME_HOOK_END, 300, NULL, frame_end, NULL);
    ok &= frame_hook_add(FRAME_HOOK_LINE, 300, line_seen, NULL, NULL);
    if (!ok) fprintf(stderr, "[full] not in use: no room among the frame hooks\n");
}
#else
void tall_install(void) {}
#endif
