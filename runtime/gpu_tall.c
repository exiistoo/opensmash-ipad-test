/* picture = full (gpu_tall.h). Camera fields and the scene's place as in docs/ULTRAWIDE.md. */
#include <math.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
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

/* Training's flat camera: a box (left, right, top, bottom) in place of a view. Written and checked as above: what the projection was built
 * from is one frame old, so a box the game moves or zooms is a little off for a frame, and only its shape is asked for. */
int tall_box(TallState *s, float box[4], float px, float py, int want, float shape) {
    if (shape < 1 || shape > WIDE * 0.99f) want = 0;
    int mine = s->on && box[2] == s->wrote[0] && box[3] == s->wrote[1];
    if (s->on && !mine) { s->game[0] = box[2]; s->game[1] = box[3]; }
    if (!want) {
        if (mine) { box[2] = s->game[0]; box[3] = s->game[1]; }
        s->on = s->missed = s->held = s->wait = s->back = 0;
        return 0;
    }
    if (s->on) {
        s->frames++;
        if (px > 0 && near_(py / px, shape, 0.02f)) { s->missed = 0; if (++s->held > 600) s->back = 0; }
        else {
            s->misses++;
            if (++s->missed > 2) {
                if (mine) { box[2] = s->game[0]; box[3] = s->game[1]; }
                s->on = s->missed = s->held = 0;
                s->wait = s->back = s->back ? (s->back < 1920 ? s->back * 2 : s->back) : 60;
                return 0;
            }
        }
    } else {
        if (s->wait > 0) { s->wait--; return 0; }
        float w = box[1] - box[0], h = box[2] - box[3];
        if (!(w > 1 && h > 0.5f && px > 0) || !near_(w / h, WIDE, 0.01f) || !near_(py / px, WIDE, 0.01f) || !near_(px, 2 / w, 0.05f)) return 0;
        s->game[0] = box[2]; s->game[1] = box[3];
        s->on = 1; s->missed = s->held = 0;
    }
    const float mid = (s->game[0] + s->game[1]) / 2, half = (s->game[0] - s->game[1]) / 2 * (WIDE / shape);
    s->wrote[0] = box[2] = mid + half; s->wrote[1] = box[3] = mid - half;
    return 1;
}

int tall_scene(TallScene *s, u64 scene, int fight, int line) {
    if (scene != s->scene) { s->scene = scene; s->fought = s->over = 0; }
    if (fight) s->fought = 1;
    else if (s->fought && !line) s->over = 1;
    return scene && !s->over;
}

/* A panel's box (width, height, x and y offset at +0x210; y down in the box, up on the screen) through its place (+0x40, +0x50), in the
 * screen's 1920 x 1080 from the middle: over all of it (or, in a menu, all of its height and half its width: a page's background beside the side bar)? */
static volatile int in_menu, results_on;
/* The results' black band and the losers' panels on it: they slide in together from below, and the panels run off the bottom. Through the
 * menus' view, where a unit is a pixel. The winner's name and place are above. */
static int results_low(const float *b) {
    return b[10] < -0.5f && fabsf(b[5] - 2.41421f) < 1e-3f && fabsf(b[27] + 1303.675f) < 0.1f && b[23] + b[21] * (b[135] - b[133] / 2) < -200;
}
/* Training's pause menu: its panes stay where they are (the cursor goes by their place: host.c), and only what is drawn is moved, its
 * top row to the top of the screen and the bar that explains the chosen line, with its words, to the bottom. */
u64 rt_now_ns(void);   /* (host.h) */
static volatile u64 training_menu;   /* (when its pane was last seen open) */
static int training_edge(const char *ps, const float *b, float *up, float more) {
    const float edge = 540 * (1 - 1 / more), z = TALL_MARK - 1;
    if (!training_menu || rt_now_ns() - training_menu > 100000000ull) return 0;
    if (fabsf(b[27] - z) < 1e-3f || (b[10] < 0 && fabsf(b[11] / b[10] - z) < 1e-3f)) return 0;   /* (a player's tag) */
    float at, mid, w = 0, h = 0;
    if (b[5] < 0) { at = b[3] * 960; mid = b[7] * 540; }   /* (words: where they begin) */
    else {
        const float *m = b + 16, *s = b + 132;
        w = fabsf(s[0] * m[0]); h = fabsf(s[1] * m[5]); mid = m[7] + (s[3] - s[1] / 2) * m[5]; at = m[3] + (s[2] + s[0] / 2) * m[0];
    }
    static int on = -1, said;
    if (on < 0) on = getenv("SSBU_TEST_UNMOVED") != NULL;
    if (on && said < 400) { said++; fprintf(stderr, "[full-training] %.12s %s at %.0f %.0f, %.0f x %.0f\n", ps ? ps : "-", b[5] < 0 ? "words" : "box", at, mid, w, h); }
    if (mid > 430 && mid < 700 && at < 560 && h < 260) { *up = edge; return 1; }
    if (b[5] < 0 ? mid < -380 && mid > -540 && at < -700 : w > 1800 && h > 90 && h < 260 && mid < -330) { *up = -edge; return 1; }
    return 0;
}
static int over_screen(const float *b) {
    const float *m = b + 16, *s = b + 132;
    float lo[2] = {1e9f, 1e9f}, hi[2] = {-1e9f, -1e9f};
    if (fabsf(m[1]) > 1e-3f || fabsf(m[4]) > 1e-3f) return 0;   /* (turned) */
    for (int k = 0; k < 4; k++) {
        float x = (float)(k & 1) * s[0] + s[2], y = s[3] - (float)(k >> 1) * s[1];
        float p[2] = {m[0] * x + m[3], m[5] * y + m[7]};
        for (int i = 0; i < 2; i++) { lo[i] = fminf(lo[i], p[i]); hi[i] = fmaxf(hi[i], p[i]); }
    }
    return (in_menu ? hi[0] - lo[0] > 960 : lo[0] < -959 && hi[0] > 959) && lo[1] < -539 && hi[1] > 539;
}

/* A filled fight or its loading: a pane that covers all but the edge of the screen, moved a little or on its side (a flash) */
static int nearly_over_screen(const float *b) {
    const float *m = b + 16, *s = b + 132;
    float lo[2] = {1e9f, 1e9f}, hi[2] = {-1e9f, -1e9f};
    int flat = fabsf(m[1]) < 1e-3f && fabsf(m[4]) < 1e-3f, side = fabsf(m[0]) < 1e-3f && fabsf(m[5]) < 1e-3f;
    if (!flat && !side) return 0;
    for (int k = 0; k < 4; k++) {
        float x = (float)(k & 1) * s[0] + s[2], y = s[3] - (float)(k >> 1) * s[1];
        float p[2] = {m[0] * x + m[1] * y + m[3], m[4] * x + m[5] * y + m[7]};
        for (int i = 0; i < 2; i++) { lo[i] = fminf(lo[i], p[i]); hi[i] = fmaxf(hi[i], p[i]); }
    }
    int near_ = lo[0] < -900 && hi[0] > 900 && lo[1] < -500 && hi[1] > 500;
    static int on = -1, said;
    if (on < 0) on = getenv("SSBU_TEST_UNMOVED") != NULL;
    if (on && said < 400 && hi[0] - lo[0] > 1500 && hi[1] - lo[1] > 700) {
        said++;
        fprintf(stderr, "[full-pane] x %.1f to %.1f y %.1f to %.1f side %d near %d\n", lo[0], hi[0], lo[1], hi[1], side, near_);
    }
    return near_;
}

/* A menu made for the taller screen: everything stays at its place on the stretched page (so a cursor still meets what it points at), plates and
 * backgrounds grow with it, and text, icons and pictures keep their own shape round their own middle. *up: as a bubble's. */
static volatile int spread;
static volatile unsigned pages_drawn;   /* (the main menu's pages: each draw that covers one) */
/* Plates drawn lately, grown with the page: what is as high, at the same height and touches one is an end piece of it and grows too */
static struct { float l, r, mid, h; } plates[512];
static unsigned plate_n;
static int plate(float l, float r, float mid, float h) {
    if (h > 1 && r - l > 1) plates[plate_n++ % 512] = (typeof(plates[0])){l, r, mid, h};   /* (not the hidden ones, drawn at no size: they filled it) */
    return TALL_LEAVE;
}
static int end_of_plate(float l, float r, float mid, float h) {
    for (int i = 0; i < 512; i++)
        if (plates[i].h > 0 && fabsf(plates[i].h - h) < 3 && fabsf(plates[i].mid - mid) < 2 && (fabsf(plates[i].l - r) < 3 || fabsf(plates[i].r - l) < 3 || (l > plates[i].l - 3 && r < plates[i].r + 3))) return 1;
    return 0;
}
static int off_origin(float at, float size) {   /* (a panel lies round its place, or from it; a piece of a framed one does not) */
    return fabsf(at) > 0.6f && fabsf(fabsf(at) - size / 2) > 0.6f && fabsf(fabsf(at) - size) > 0.6f;
}
/* The chosen fighter's picture on the fighter select (ps_568666b7bc8b5e3c, cut to the panel's shape by the stencil) and its shadow, drawn
 * before it in the same box: as tall as the panel makes them, and wider by as much. The boxes are the last frames' pictures'. */
static float pictures[16][6];
static unsigned picture_n;
static int picture(const char *ps, const float *b) {
    const float at[6] = {b[19], b[23], b[132], b[133], b[134], b[135]};
    for (int i = 0; i < 16; i++) {
        int same = pictures[i][2] > 0;
        for (int k = 0; k < 6 && same; k++) same = fabsf(pictures[i][k] - at[k]) < 1;
        if (same) return 1;
    }
    if (!ps || strncmp(ps, "ps_568666b7bc8b5e3c", 19) || b[10] < -0.5f || !(b[132] > 0) || b[132] > 1300 || b[133] < 150) return 0;   /* (1400 x 320: the shimmer on READY TO FIGHT!; 32 to 80 high: the pieces of Classic Mode's score plates) */
    static int on = -1, said;
    if (on < 0) on = getenv("SSBU_TEST_UNMOVED") != NULL;
    if (on && said < 40) { said++; fprintf(stderr, "[spread-picture] at %.0f %.0f box %.0f %.0f %.0f %.0f\n", at[0], at[1], at[2], at[3], at[4], at[5]); }
    memcpy(pictures[picture_n++ % 16], at, sizeof at);
    return 1;
}
static int titled;   /* (the start screen is drawn: its wide bars, lately) */
/* The main menu's tiles end in a hole round the picture in the middle, which is part of how they are painted: on a taller page it is taller, and
 * too narrow for the ring, which stays a circle. So the hole is made round again in the picture's size: a black disc, after the tiles and before the
 * first piece of the ring (gpu_metal.m draws it). */
#define RING 1.14f         /* (the picture and its rings, larger than made: as far as the hole's gap leaves the word Smash whole) */
#define SMASH_LEFT -46     /* (the word Smash and the sign over it: clear of the larger ring) */
static int tiles_seen;     /* (since the last disc) */
static float disc[3];      /* its middle and radius, in the page's 1920 x 1080; 0: none now */
int tall_disc(float at[3]) {
    if (!(disc[2] > 0)) return 0;
    memcpy(at, disc, sizeof disc);
    disc[2] = 0;
    return 1;
}
/* A piece of a frame (two long strips and two short ones, or its middle and a strip) lies off its panel's middle, and reaches two of the panel's
 * edges: the panel is as large on the other sides. Whether what it frames keeps its own shape: then the frame does too, round the same middle. */
static int frames_picture(const float *m, const float *s) {
    const int end = fabsf(s[3] - s[1] / 2) < 0.6f || fabsf(s[2] + s[0] / 2) < 0.6f;   /* (a plate's end, as long as its side: no border round it) */
    const float t = !end && fminf(s[0], s[1]) <= 40 ? fminf(s[0], s[1]) : 0;
    const float w = (2 * fmaxf(fabsf(s[2]), fabsf(s[2] + s[0])) - 2 * t) * fabsf(m[0]), h = (2 * fmaxf(fabsf(s[3]), fabsf(s[3] - s[1])) - 2 * t) * fabsf(m[5]);
    if (fabsf(m[1]) > 1e-3f || !(w > 24 && h > 24) || w > 2.6f * h) return 0;
    if (w > 104 && w < 185 && h > 66 && h < 112 && w > 1.25f * h && w < 2.1f * h) return 0;   /* (a tile: as tall as the page makes it) */
    return w <= 330 && (h <= 260 || (w > 0.74f * h && w < 1.35f * h && h <= 330));
}
static int spread_piece(float more, const char *ps, const float *b, float fit[TALL_FIT]) {
    const float *m = b + 16, *s = b + 132;
    int pages = b[10] < -0.5f;   /* (the main menu's pages: through a view of 45 degrees, 1303.7 away, where a unit is a pixel) */
    if (fabsf(b[7]) > 1e-6f || b[5] < 0) {   /* (text: its own place is in the first matrix, its own y goes down) */
        float w = pages ? b[11] : 1;
        if (!(w > 1e-3f)) return TALL_LEAVE;
        fit[1] = 1 / more; fit[0] = b[7] / w * 540 * (1 - fit[1]);
        if (pages && b[0] > 1e-3f && b[5] < 0 && fabsf(b[3] / b[0] + 547.7f) < 9 && fabsf(b[7] / -b[5] - 66.8f) < 9) fit[6] = SMASH_LEFT * 1303.7f / (w + 1);   /* (the word Smash) */
        return TALL_LOWER_FREE;
    }
    float unit = 1;
    if (pages) {
        if (!(b[27] < -1) || fabsf(b[5] - 2.41421f) > 0.2f) return TALL_LEAVE;
        unit = b[5] * 540 / -b[27];
    }
    float lo[2] = {1e9f, 1e9f}, hi[2] = {-1e9f, -1e9f};
    for (int k = 0; k < 4; k++) {
        float x = (float)(k & 1) * s[0] + s[2], y = s[3] - (float)(k >> 1) * s[1];
        float p[2] = {(m[0] * x + m[1] * y + m[3]) * unit, (m[4] * x + m[5] * y + m[7]) * unit};
        for (int i = 0; i < 2; i++) { lo[i] = fminf(lo[i], p[i]); hi[i] = fmaxf(hi[i], p[i]); }
    }
    float w = hi[0] - lo[0], h = hi[1] - lo[1], mid = (lo[1] + hi[1]) / 2;
    fit[5] = (lo[0] + hi[0]) / 2;
    if (!pages && s[0] == 9960 && s[1] == 932) {   /* (Classic Mode's mural: as tall as its frame, wider by as much round the screen's middle) */
        fit[2] = more; fit[5] = 0;
        return TALL_LOWER_FREE;
    }
    if (!(w < 4000 && h < 4000)) return TALL_LEAVE;
    if (pages && s[2] == -s[0] / 2 && ((s[0] == 322 && (s[1] == 250 || s[1] == 286)) || (s[0] == 507 && s[1] == 425) || (s[0] == 484 && s[1] == 406) || (s[0] == 282 && s[1] == 292) || (s[0] == 476 && s[1] == 368))) return TALL_LEAVE;   /* (the middle of a glow or a frame in pieces, Collection's tiles and World of Light's files: no round picture, as tall as its corners make it) */
    if (pages && ((s[0] == 220 && s[1] == 316) || (s[0] == 1008 && s[1] == 298))) {   /* (the bird on a file of World of Light; Online's picture, which stands on the bar below it) */
        fit[1] = 1 / more; fit[0] = (s[0] == 1008 ? lo[1] : mid) * (1 - fit[1]);
        return TALL_LOWER_FREE;
    }
    if (pages && lo[0] < -950 && hi[0] < -350 && w > 250 && w < 700 && h > 800) {   /* (a page's picture at the left: wider by as much as it is taller, out past the screen's side; its inner edge stays) */
        fit[2] = more; fit[5] = hi[0];
        return TALL_LOWER_FREE;
    }
    if (pages && fabsf(fit[5]) < 2 && w > 940 && w < 948 && h > 130 && h < 530 && hi[1] < 420) {   /* (World of Light's name, in two pieces: round the middle of both) */
        fit[1] = 1 / more; fit[0] = 96 * (1 - fit[1]);
        return TALL_LOWER_FREE;
    }
    if (!pages && picture(ps, b)) {
        fit[2] = more;
        return TALL_LOWER_FREE;
    }
    if (!pages && hi[1] > 539 && lo[0] < -959 && hi[0] < -780 && h > 60 && h < 125) return plate(lo[0], hi[0], mid, h);   /* (the back button's plate, in the corner) */
    if (!pages && fabsf(s[0] - 512) < 1 && fabsf(s[1] - 258) < 1 && fabsf(m[1]) < 1e-3f) {   /* (the stage select's large picture: as a tile) */
        fit[2] = more; fit[3] = lo[0]; fit[4] = hi[0];
        return TALL_LOWER_FREE;
    }
    if (titled > 0) titled--;
    if (!pages && s[0] == 2040 && s[1] >= 50 && s[1] <= 200) titled = 600;
    else if (!pages && titled > 0 && w < 1400 && fabsf(mid) < 340 && mid > -260 && fabsf(fit[5]) < 700) {   /* (the start screen's logo: all its pieces round one middle) */
        fit[1] = 1 / more; fit[0] = 30 * (1 - fit[1]);
        return TALL_LOWER_FREE;
    }
    if (!pages && w > 1250 && h > 260 && h < 520 && fabsf(mid - 226) < 34) {   /* (READY TO FIGHT!: all its pieces round one middle; its words, 1400 x 320 at 212 and a little smaller or larger as they come, too) */
        fit[1] = 1 / more; fit[0] = 236 * (1 - fit[1]);
        return TALL_LOWER_FREE;
    }
    if (pages && ((s[0] == 1004 && s[1] == 460) || (s[0] == 724 && s[1] == 260))) tiles_seen = 1;
    if (pages && tiles_seen && s[0] == 250 && s[1] == 250 && s[2] == -250 && s[3] == 250) {
        tiles_seen = 0;
        disc[0] = m[3] * unit; disc[1] = m[7] * unit; disc[2] = 304 * RING / 1.035f * fabsf(m[0]) * unit;
    }
    if (pages && s[0] == 260 && s[1] == 412 && s[2] == -260 && s[3] == 412) {   /* (the white round the ring at the chosen tile Smash: wider with the ring, by its inner edge, which meets the tile's frame) */
        fit[2] = (306 * RING - 46) / 260; fit[1] = 1.19f / more; fit[5] = hi[0]; fit[0] = 29 * (1 - fit[1]);
        return TALL_LOWER_FREE;
    }
    if (pages && s[0] == 200 && s[1] == 260 && s[3] == 130) {   /* (the same at Vault, where it runs into the tile's frame above and below: as tall as the page) */
        fit[2] = RING; fit[5] = 9 * unit;
        return TALL_LOWER_FREE;
    }
    if (pages && s[0] == 132 && s[1] == 132 && s[2] == -132 && s[3] == 0) {   /* (and at Spirits: its right and upper edges meet the frame) */
        fit[2] = (270 * RING - 138) / 132; fit[5] = hi[0];
        return TALL_LOWER_FREE;
    }
    if (pages && ((s[0] == s[1] && ((s[0] == 452 || s[0] == 544 || s[0] == 500) ? s[2] == -s[0] / 2 : s[0] == 250 && (s[2] == -250 || s[2] == 0) && (s[3] == 250 || s[3] == 0)))   /* (the last: in four quarters) */
        || (s[0] == 300 && s[1] == 40 && s[2] == -300) || (s[0] == 0 && fabsf(fabsf(m[0]) - 1.034f) < .008f))) {
        /* (the round picture in the middle, its two rings, the arrow and the chosen tile's part round it: one size larger, all round one place, so that they stay a circle and as far from each other as they are made;
         * the tiles' hole is taller here, and made as wide by the disc) */
        fit[2] = RING; fit[1] = fit[2] / more; fit[5] = m[3] * unit; fit[0] = m[7] * unit * (1 - fit[1]);
        return TALL_LOWER_FREE;
    }
    if (!pages && s[1] == 796 && (s[0] == 512 || s[0] == 460)) {   /* (the picture at the left of a window, Replays, the spirits' inventory and the DLC spirits: wider by as much as it is taller; its slanted side stays, its left is cut) */
        fit[2] = more; fit[3] = lo[0]; fit[4] = hi[0]; fit[5] = hi[0];
        return TALL_LOWER_FREE;
    }
    if (!pages && s[0] == 498 && s[1] == 280) {   /* (a film's picture, Movies: as a tile) */
        fit[2] = more; fit[3] = lo[0]; fit[4] = hi[0];
        return TALL_LOWER_FREE;
    }
    if (!pages && ((s[0] == 420 && s[1] == 212) || (s[0] == 462 && s[1] == 92) || (s[0] == 632 && s[1] == 100))) {   /* (a picture of Tips, a strip of the DLC spirits with its mark at the left, a strip in a bar of the options: the same, its right cut, so that its slanted side stays off the tile's word) */
        fit[2] = more; fit[3] = lo[0]; fit[4] = hi[0]; fit[5] = lo[0];
        return TALL_LOWER_FREE;
    }
    if (!pages && s[0] == 512 && s[1] == 256 && s[2] == -256 && fabsf(m[3] + 1) < 1 && m[7] > 340) {   /* (Classic Mode's plate with the intensity) */
        fit[1] = 1 / more; fit[0] = mid * (1 - fit[1]);
        return TALL_LOWER_FREE;
    }
    if (!pages && s[0] == 512 && s[1] == 964) {   /* (the rules' picture at the right: wider by as much as it is taller, its left side under the page) */
        fit[2] = more;
        return TALL_LOWER_FREE;
    }
    if (!pages && s[0] == 160 && s[1] == 80 && s[2] == -160 && s[3] == 0) {   /* (the series' name on a stage's large picture: no tile, whatever its size) */
        fit[1] = 1 / more; fit[0] = mid * (1 - fit[1]);
        return TALL_LOWER_FREE;
    }
    if (off_origin(s[2], s[0]) || off_origin(s[3], s[1])) {
        if (pages || !frames_picture(m, s)) return plate(lo[0], hi[0], mid, h);
        fit[1] = 1 / more; fit[0] = m[7] * (1 - fit[1]);
        return TALL_LOWER_FREE;
    }
    if (!pages && s[0] == 250 && s[1] == 310) return TALL_LEAVE;   /* (the shop's snacks: the card's inner panel, with the price in it) */
    if (!pages && s[0] == 30 && (s[1] == 138 || (s[1] == 30 && fabsf(m[3] - 454) < 1 && (fabsf(m[7] + 328) < 1 || fabsf(m[7] + 495) < 1)))) return TALL_LEAVE;   /* (the right end of a challenge's plate, in three pieces) */
    if (!pages && s[0] == 144 && s[1] == 102) return plate(lo[0], hi[0], mid, h);   /* (a playlist's length: no tile, its left end is a piece of its own) */
    if (!pages && w > 104 && w < 185 && h > 66 && h < 112 && w > 1.25f * h && w < 2.1f * h && fabsf(m[1]) < 1e-3f) {   /* (a fighter's or a stage's tile: as tall as the page makes it, wider by as much, its sides cut) */
        fit[2] = more; fit[3] = lo[0]; fit[4] = hi[0];
        return TALL_LOWER_FREE;
    }
    if (pages && s[0] == 356 && (s[1] == 240 || s[1] == 204) && s[2] == -178) {   /* (the icons of Squad Strike and Smashdown) */
        fit[1] = 1 / more; fit[0] = mid * (1 - fit[1]);
        return TALL_LOWER_FREE;
    }
    if (pages && ((s[0] == 408 && s[1] == 332) || (s[0] == 396 && s[1] == 372))) return TALL_LEAVE;   /* (the black corner of the chosen tile Games & More, Spirits: no round picture, it lies along the frame) */
    const float own_w = s[0] * sqrtf(m[0] * m[0] + m[4] * m[4]), own_h = s[1] * sqrtf(m[1] * m[1] + m[5] * m[5]);   /* (its own sides: the box round a tilted one is squarer than it) */
    int round_ = w > 0.74f * h && w < 1.35f * h && own_w > 0.74f * own_h && own_w < 1.35f * own_h;
    if (pages && round_ && h > 260 && h < 700) {   /* (the round picture in the middle: larger, a circle over all of its tiles' taller hole and the line round it; what lies behind it a little larger) */
        fit[2] = s[0] > 530 ? sqrtf(more) : more * 1.035f; fit[1] = fit[2] / more;
        if (s[0] == 420 && s[1] == 420 && s[3] == 0 && m[3] > -620 && m[3] < -460) fit[6] = SMASH_LEFT * unit;   /* (the sign over the word Smash) */
    } else if (!pages && w > 2.6f * h && (h > 24 || w > 8 * h)) return plate(lo[0], hi[0], mid, h);   /* (a bar, or the thin middle of a framed one) */
    else if (h > 24 && end_of_plate(lo[0], hi[0], mid, h)) return TALL_LEAVE;
    else if (pages ? (w <= 260 && h <= 200) || (round_ && h <= 260) : w <= 330 && (h <= 260 || (round_ && h <= 330))) fit[1] = 1 / more;
    else return plate(lo[0], hi[0], mid, h);
    fit[0] = mid * (1 - fit[1]);
    return TALL_LOWER_FREE;
}

/* The fighter select: its tiles (144 x 82, twelve across, black at both sides) reach the sides of the screen, and what belongs to them goes
 * with them: the names, the coins and the hand, whose tip then still meets what it points at. Below and above the tiles the hand is at its place. */
#define ROSTER 1.09f
static int roster;   /* (its tiles are drawn: for the draws of about a frame) */
static float on_roster(float y) { return y > 456 ? fmaxf(0, 1 - (y - 456) / 30) : y < -118 ? fmaxf(0, 1 - (-118 - y) / 70) : 1; }
static volatile int tip;   /* (loading's tip is drawn: for this frame and the next two, as its title is drawn before its box) */
/* The burst before loading's mark, drawn by programs no menu has: round, as the filled fight that follows draws it */
static int loading_burst(const char *vs) {
    static const char names[][13] = {"vs_049b880ef", "vs_5a5c8f97f", "vs_18b0457f0", "vs_f38754846", "vs_20f085a45", "vs_683d3b40d", "vs_4311d86d7", "vs_91bae0bad", "vs_eb06f1f7c", "vs_c45abd6d8", "vs_9a3da9824"};
    for (unsigned i = 0; vs && i < sizeof names / sizeof *names; i++) if (!strncmp(vs, names[i], 12)) return 1;
    return 0;
}
/* A card and all that lies on it (its picture, marks, stars, words, and the frame when it is chosen) are one thing: they keep its shape round the
 * card's middle, and do not each go their own way. Cards: Dismiss's (drawn before what is on them) and the Shop's, a little larger there, as there is
 * room. Challenges' wall, tiles that fit into each other, is one thing too. What a window over them shows is drawn after its panel: not theirs. */
static struct { float x, y, size, half, high; unsigned frame; } cards[64];
static unsigned card_n, cards_frame, window_frame, wall_frame;
static volatile unsigned frame_n = 8;   /* (frame_end counts) */
#define WALL_MID 69   /* (its white ground: 1656 x 726 round this height) */
static void card_seen(unsigned now, float x, float y, float size, float half, float high) {
    unsigned i = 0;
    cards_frame = now;
    while (i < 64 && !(cards[i].size == size && fabsf(cards[i].x - x) < 1 && fabsf(cards[i].y - y) < 1)) i++;
    if (i == 64) i = card_n++ % 64;
    cards[i].x = x; cards[i].y = y; cards[i].size = size; cards[i].half = half; cards[i].high = high; cards[i].frame = now;
}
static int on_card(float more, const char *ps, const float *b, float fit[TALL_FIT]) {
    const float *m = b + 16, *s = b + 132;
    const unsigned now = frame_n;
    const int words = b[5] < 0, flat = fabsf(m[1]) < 1e-3f && fabsf(m[4]) < 1e-3f;
    float x = b[3] * 960, y = b[7] * 540, w = 0, h = 0, by = y, bx = x;
    if (!words) {
        x = m[3] + m[0] * (s[2] + s[0] / 2) + m[1] * (s[3] - s[1] / 2); y = m[7] + m[4] * (s[2] + s[0] / 2) + m[5] * (s[3] - s[1] / 2);
        w = fabsf(s[0] * m[0]); h = fabsf(s[1] * m[5]);
        bx = m[3]; by = m[7];   /* (whose it is, by the point it is laid out from: the lower bar of a frame is nearer to the card below) */
        if (flat && s[0] == 156 && s[1] == 224 && s[2] == -78 && s[3] == 112) card_seen(now, m[3], m[7], 1, 96, 136);
        else if (flat && ((s[0] == 250 && s[1] == 310 && s[3] == 155) || (s[0] == 236 && s[1] == 20 && s[3] == 158) || (s[0] == 216 && s[1] == 276 && s[3] == 138))) card_seen(now, m[3], m[7], 1.1f, 158, 236);
        else if (s[0] == 1656 && s[1] == 726) { wall_frame = now; return 0; }
        else if (flat && w > 620 && w < 1500 && h > 150 && fabsf(x) < 250 && fabsf(y) < 250 && (cards_frame == now || wall_frame == now)) window_frame = now;
    }
    if (window_frame == now) return 0;
    float size = 0, at = 0, mid = 0;
    /* (Classic Mode's intensity goes with its plate, which keeps its shape; the sign above it does not) */
    static unsigned plate_frame;
    static float plate_y;
    if (flat && !words && s[0] == 512 && s[1] == 256 && s[2] == -256 && fabsf(m[3] + 1) < 1 && m[7] > 340) { plate_frame = now; plate_y = m[7]; }
    if (words && now - plate_frame < 2 && fabsf(x) < 1 && y < plate_y - 80 && y > plate_y - 140) { size = 1; mid = plate_y; }
    else
    if (now - wall_frame < 3 && !words && ((ps && (!strncmp(ps, "ps_fa7566232", 12) || !strncmp(ps, "ps_f8eb36ab2", 12))) || (s[0] == 160 && s[1] == 176) || (s[0] == 52 && s[1] == 52))) {   /* (tiles, the chosen one's frame, the hand, a mark on a tile) */
        if (fabsf(y - WALL_MID) > 400 || y < -345) return 0;   /* (the hand below the wall: where it is) */
        size = 1; mid = WALL_MID;
    } else if (w <= 620 && h <= 420) {
        float best = 1e9f;
        for (int i = 0; i < 64; i++) {
            if (!(cards[i].size > 0) || now - cards[i].frame > 2) continue;
            const float dx = fabsf(bx - cards[i].x), dy = fabsf(by - cards[i].y), d = dx + dy + 1000.0f * (now - cards[i].frame);
            if (dx <= cards[i].half && dy <= cards[i].high && d < best) { best = d; size = cards[i].size; at = cards[i].x; mid = cards[i].y; }
        }
    }
    if (!(size > 0)) return 0;
    fit[1] = size / more; fit[0] = mid * (1 - fit[1]); fit[2] = size; fit[3] = -1e9f; fit[4] = 1e9f; fit[5] = at; fit[6] = 0; fit[7] = 1;
    return 1;
}
static int spread_draw(float more, const char *ps, const float *b, float fit[TALL_FIT]) {
    if (b[10] >= -0.5f && on_card(more, ps, b, fit)) return TALL_LOWER_FREE;
    const int what = spread_piece(more, ps, b, fit);
    if (b[10] >= -0.5f && b[132] == 1700 && b[133] == 296 && b[134] == -850 && b[16] != 0) tip = 3;
    if (tip && b[10] >= -0.5f && fabsf(b[5] < 0 ? b[7] * 540 : b[23]) < 190 && b[132] < 1900) {   /* (as the fight that follows draws it: it is there before and after) */
        fit[0] = fit[6] = 0; fit[1] = 1 / more; fit[2] = 1; fit[3] = -1e9f; fit[4] = 1e9f;
        return TALL_LOWER_FREE;
    }
    if (roster > 0) roster--;
    if (b[10] < -0.5f) return what;
    if (b[5] < 0) {   /* (a tile's name, a coin's) */
        const float x = b[3] * 960, y = b[7] * 540, size = b[0] * 960;
        if (roster && what == TALL_LOWER_FREE && size < 0.85f && y > -160 && y < 440) fit[6] = x * (ROSTER - 1) * on_roster(y);
        return what;
    }
    const float *m = b + 16, *s = b + 132, x = m[3], y = m[7];
    if (fabsf(m[1]) > 1e-3f || fabsf(m[4]) > 1e-3f) return what;
    if (s[0] == 144 && s[1] == 82 && s[2] == -72 && s[3] == 41 && fabsf(x) < 796 && y > -124 && y < 462) {
        const float w = 72 * fabsf(m[0]);
        roster = 3000;
        fit[0] = 0; fit[1] = 1; fit[5] = x; fit[6] = x * (ROSTER - 1);
        fit[2] = ROSTER; fit[3] = -1e9f; fit[4] = 1e9f;   /* (its back, its border and the frame of the chosen one: whole) */
        if (fabsf(b[31]) > 0.1f) { fit[2] = more; fit[3] = x * ROSTER - w * ROSTER; fit[4] = x * ROSTER + w * ROSTER; }   /* (the picture, laid on round its middle: in its shape, its sides cut) */
        return TALL_LOWER_FREE;
    }
    if (!roster || what != TALL_LOWER_FREE) return what;
    if (s[0] == 84 && s[1] == 84) fit[6] = x * (ROSTER - 1) * on_roster(y);   /* (a coin) */
    else if (s[0] == 160 && s[1] == 176) fit[6] = (x - 48) * (ROSTER - 1) * on_roster(y + 46);   /* (the hand, by its tip) */
    else if (s[0] == 92 && s[1] == 48) fit[6] = (x - 58) * (ROSTER - 1) * on_roster(y + 42);     /* (and whose it is) */
    return what;
}

/* SSBU_TEST_UNMOVED=1: a menu's draws, each kind and place once */
static int spread_said(const char *vs, const char *ps, const float *b, int what, float up, const char *why) {
    static int on = -1, lines;
    static u32 seen[4096];
    if (on < 0) on = getenv("SSBU_TEST_UNMOVED") != NULL;
    static int results_lines;
    if (!on || (results_on ? results_lines >= 600 : lines >= 9000)) return what;
    if (b && b[132] == 246 && b[133] == 421) return what;   /* (confetti) */
    u32 key = 2166136261u;
    for (const char *q = vs ? vs : ""; *q; q++) key = (key ^ (u8)*q) * 16777619u;
    if (b) {
        const int at[] = {0, 3, 5, 7, 19, 23, 132, 133};
        for (int i = 0; i < 8; i++) key = (key ^ (u32)(i32)(b[at[i]] * (i < 4 ? 50000 : 0.1f))) * 16777619u;
    }
    u32 *slot = &seen[key % 4096];
    if (*slot == key) return what;
    *slot = key;
    if (b) {   /* (no more than some of a size: a page that turns would fill the log) */
        static u8 sizes[1024];
        u8 *n = &sizes[(u32)(b[132] * 31 + b[133] * 7 + b[134]) % 1024];
        if (*n >= 40 && !results_on && b[5] > 0) return what;   /* (texts have no size: all) */
        ++*n;
    }
    if (results_on) results_lines++; else lines++;
    if (!b) fprintf(stderr, "[spread] %s %.12s %.12s no bank\n", why, vs ? vs : "-", ps ? ps : "-");
    else fprintf(stderr, "[spread] %s what %d up %.0f %.12s %.12s p %.5f %.5f %.5f %.5f | %.5f %.4f m %.3f %.3f %.1f / %.3f %.3f %.1f z %.3f box %.0f %.0f %.0f %.0f\n", why, what, up, vs ? vs : "-", ps ? ps : "-",
                 b[0], b[3], b[5], b[7], b[10], b[11], b[16], b[17], b[19], b[20], b[21], b[23], b[27], b[132], b[133], b[134], b[135]);
    return what;
}

/* Loading's picture of the fighters against each other: the bar with a name lies against the top of the screen and the mist against
 * its bottom, so they go there and not to the middle's edges. Known by the fighters' tiles, as tall as the screen, drawn just before. */
static int versus;   /* (for the draws of about a frame) */
static int versus_edge(const float *b, float *up, float more) {
    const float edge = 540 * (1 - 1 / more);
    if (fabsf(b[0] - 2 / 1920.0f) > 1e-5f || fabsf(fabsf(b[5]) - 2 / 1080.0f) > 1e-5f) return 0;
    if (b[5] < 0) {   /* (the name, and whose it is) */
        if (b[7] * 540 < 400 || b[7] * 540 > 540) return 0;
        *up = edge;
        return 1;
    }
    const float *m = b + 16, *s = b + 132, w = fabsf(s[0] * m[0]), h = fabsf(s[1] * m[5]), mid = m[7] + (s[3] - s[1] / 2) * m[5];
    if (fabsf(m[1]) > 1e-3f) return 0;
    if (w > 1900 && h > 480 && h < 540 && fabsf(mid + 285) < 4) *up = -edge;
    else if (w > 300 && w < 1400 && h > 100 && h < 260 && mid > 350 && mid < 600) *up = edge;
    else return 0;
    return 1;
}

int tall_draw(float more, u32 w, u32 h, int depth_on, int reads_screen, const char *vs, const char *ps, const float *bank, float up[TALL_FIT]) {
    up[0] = 0; up[1] = more > 1 ? 1 / more : 1; up[2] = 1; up[3] = -1e9f; up[4] = 1e9f; up[5] = up[6] = up[7] = 0;
    if (!(more > 1.001f) || w < 1280 || (u64)w * 9 != (u64)h * 16 || depth_on || reads_screen) return TALL_LEAVE;
    if (vs && !strncmp(vs, "vs_2faa5e329780086c", 19)) return TALL_LEAVE;   /* (the fades: "blck1", 1920 x 1080) */
    if (!spread && vs && ps && !strncmp(vs, "vs_29eabd95014ab12a", 19) && !strncmp(ps, "ps_aafbb4e22", 12)) return TALL_LEAVE;   /* (loading's white flash, 1920 x 1080) */
    /* The HUD's panels and text have the screen's own mapping first in the bank. What has not is an effect drawn flat on the screen (the
     * burst round GO!): lower too, but not cut where the middle ends. Effects in the scene test depth. */
    if (bank && bank[10] < -0.5f && fabsf(bank[5] - 2.41421f) < 1e-3f && bank[132] == 1920 && bank[133] == 1080 && fabsf(bank[27] + 1303.675f) < 0.1f && fabsf(bank[16] - 1) < 1e-3f) pages_drawn++;
    if (spread && bank && bank[10] < -0.5f) {
        up[1] = 1;
        int what = spread_draw(more, ps, bank, up);
        return spread_said(vs, ps, bank, what, *up, "page");
    }
    /* (whose card it is, CPU or P1: a text, its place in the view; its shadow and its letters are two programs; the winner's name slides up too, but tilted) */
    const int whose = results_on && !spread && bank && vs && !strncmp(vs, "vs_e0758c3ac", 12) && fabsf(bank[10] + 1) < 1e-3f && bank[11] > 1000 && bank[7] / bank[11] * 540 < -200;
    if (whose || (results_on && !spread && bank && results_low(bank))) {
        up[0] = -540 * (1 - 1 / more);
        return spread_said(vs, ps, bank, TALL_LOWER_FREE, *up, "results-low");
    }
    if (versus > 0) versus--;
    if (versus && !spread && !results_on && bank && versus_edge(bank, &up[0], more)) return TALL_LOWER_FREE;
    const int words = bank && vs && !strncmp(vs, "vs_e0758c3ac", 12) && bank[5] < 0 && bank[5] > -8 / 1080.0f && bank[0] > 0 && bank[0] < 8 / 1920.0f && fabsf(bank[1]) < 1e-5f;   /* (text a little larger or smaller than its own size: words with an outline) */
    if (!spread && !results_on && words && training_edge(ps, bank, &up[0], more)) return TALL_LOWER_FREE;
    if (!spread && !results_on && words && fabsf(bank[10]) > 1e-6f && fabsf(bank[11] / bank[10] - (TALL_MARK - 1)) > 1e-3f) return TALL_LOWER;   /* (in a fight, not a tag: the game's own cut goes with it) */
    if (spread && words) {
        up[1] = 1;
        int what = spread_draw(more, ps, bank, up);
        return spread_said(vs, ps, bank, what, *up, "own-text");
    }
    if (!spread && !results_on) {   /* (SSBU_TEST_UNMOVED=1: what is drawn flat in a filled fight or its loading without the HUD's mapping, each program once) */
        static int on = -1;
        static u32 seen[256];
        if (on < 0) on = getenv("SSBU_TEST_UNMOVED") != NULL;
        if (on && bank && (fabsf(bank[0] - 2 / 1920.0f) > 1e-5f || fabsf(fabsf(bank[5]) - 2 / 1080.0f) > 1e-5f || fabsf(bank[16] * bank[132]) > 1500)) {
            u32 key = 2166136261u;
            for (const char *q = vs ? vs : ""; *q; q++) key = (key ^ (u8)*q) * 16777619u;
            for (const char *q = ps ? ps : ""; *q; q++) key = (key ^ (u8)*q) * 16777619u;
            key = (key ^ (u32)(i32)(bank[132] + bank[133] * 3)) * 16777619u;
            if (seen[key % 256] != key) {
                seen[key % 256] = key;
                fprintf(stderr, "[full-flat] %.12s %.12s p %.5f %.5f %.5f %.5f | %.4f m %.3f %.3f %.1f / %.3f %.3f %.1f box %.0f %.0f %.0f %.0f\n", vs ? vs : "-", ps ? ps : "-", bank[0], bank[3], bank[5], bank[7], bank[10],
                        bank[16], bank[17], bank[19], bank[20], bank[21], bank[23], bank[132], bank[133], bank[134], bank[135]);
            }
        }
    }
    if (spread && bank && loading_burst(vs)) return spread_said(vs, ps, bank, TALL_LOWER_FREE, 0, "burst");
    if (!bank || fabsf(bank[0] - 2 / 1920.0f) > 1e-5f || fabsf(fabsf(bank[5]) - 2 / 1080.0f) > 1e-5f) return spread ? spread_said(vs, ps, bank, TALL_LEAVE, 0, "other") : results_on ? spread_said(vs, ps, bank, TALL_LOWER_FREE, 0, "results-other") : TALL_LOWER_FREE;
    if (over_screen(bank)) return spread ? spread_said(vs, ps, bank, TALL_LEAVE, 0, "screen") : TALL_LEAVE;
    if (spread) { up[1] = 1; int what = spread_draw(more, ps, bank, up); return spread_said(vs, ps, bank, what, *up, "own"); }
    if (!results_on && training_edge(ps, bank, &up[0], more)) return TALL_LOWER_FREE;
    if (!results_on && nearly_over_screen(bank)) return TALL_LEAVE;
    if (results_on) spread_said(vs, ps, bank, TALL_LOWER, 0, "results");
    /* Loading: each fighter's shadow picture is half the screen wide and just as tall as it: over its half of the screen, as a tile */
    {
        const float *m = bank + 16, *s = bank + 132, w = fabsf(s[0] * m[0]), h = fabsf(s[1] * m[5]), mid = m[7] + (s[3] - s[1] / 2) * m[5], at = m[3] + (s[2] + s[0] / 2) * m[0];
        static int on = -1, said;
        if (on < 0) on = getenv("SSBU_TEST_UNMOVED") != NULL;
        if (on && said < 300 && w > 400 && h > 700) { said++; fprintf(stderr, "[full-big] %.12s %.12s box %.0f %.0f middle %.0f %.0f turned %.3f\n", vs ? vs : "-", ps ? ps : "-", w, h, at, mid, m[1]); }
        if (!results_on && fabsf(m[1]) < 1e-3f && w > 470 && w < 1000 && h > 1075 && h < 1110 && fabsf(mid) < 8) {
            versus = 200;
            up[1] = 1; up[2] = more; up[3] = at - w / 2; up[4] = at + w / 2; up[5] = at;
            return TALL_LOWER_FREE;
        }
    }
    /* A magnifying bubble, as aspect_draw knows it (gpu_aspect.c): its portrait's two programs, then its backing, ring and arrow at the
     * same place: four draws in all */
    static int bubble_left;
    static float bubble[2], bubble_up;
    int portrait = vs && ps && !strncmp(vs, "vs_545fbedf170d65dd", 19) && !strncmp(ps, "ps_fa756623279bf8bb", 19);
    if (portrait) {
        bubble[0] = bank[19]; bubble[1] = bank[23];
        bubble_up = bank[23] * (1 - 1 / more);
        bubble_left = 4;
    }
    const int too_big = !portrait && (fabsf(bank[132] * bank[16]) > 240 || fabsf(bank[133] * bank[21]) > 240);   /* (not the bubble's: the frame of a large stage's map, beside it) */
    if (bubble_left > 0 && !too_big) {
        if (fabsf(bank[19] - bubble[0]) < 120 && fabsf(bank[23] - bubble[1]) < 120) {
            bubble_left--;
            *up = bubble_up;
            return TALL_LOWER_FREE;
        }
        bubble_left = 0;
    }
    /* (a panel's z is -1, and a text's that through the screen's -1/300) */
    const float z = TALL_MARK - 1;
    return fabsf(bank[27] - z) < 1e-3f || (bank[10] < 0 && fabsf(bank[11] / bank[10] - z) < 1e-3f) ? TALL_LOWER_FREE : TALL_LOWER;
}

/* The game puts a tag where its fighter is on the whole screen; the HUD is then drawn 1 / more as high. */
int tall_tag(float more, const char *name, float *y, float *z) {
    if (!(more > 1.001f) || strncmp(name, "set_cursor_", 11)) return 0;
    if (!(name[11] == 'p' || (name[11] >= '0' && name[11] <= '9')) || name[12] < '0' || name[12] > '9') return 0;   /* (p1.., items' 00..; not a menu's set_cursor_area) */
    *y *= more;
    *z += TALL_MARK;
    return 1;
}

void tall_place(float more, float h, double *y, double *height, i32 *top, i32 *bottom) {
    float c = h / 2, t = *top < 0 ? 0 : (float)*top, b = (float)*bottom > h ? h : (float)*bottom;
    *y = c + (*y - c) / more;
    *height /= more;
    *top = (i32)floorf(c + (t - c) / more + 0.001f);
    *bottom = (i32)ceilf(c + (b - c) / more - 0.001f);
}

static volatile float screen_shape, more_next = 1, more_now = 1, more_drawn = 1;   /* (more_drawn: what the picture about to be shown was drawn with) */
void tall_screen(unsigned w, unsigned h) { screen_shape = h ? (float)w / (float)h : 0; more_drawn = more_now; more_now = more_next; }
float tall_more(void) { return more_now; }
static volatile int film_now, film_seen;   /* (a film and hardly anything else, by the renderer; and for a few frames running) */
int display_movie_playing(void);           /* (gpu_display.c) */
int tall_film(unsigned draws) {
    static int few;
    few = display_movie_playing() && draws < 60 ? few + 1 : 0;
    if ((few > 3) != film_seen) fprintf(stderr, "[full] film %s (%u draws)\n", few > 3 ? "on" : "off", draws);
    film_seen = few > 3;
    static int plain;   /* (frames in 16:9 in a row) */
    if (more_drawn > 1) { plain = 0; return 0; }
    if (film_now && !(more_now > 1)) { plain = 0; return 1; }
    if (!display_picture_full() || !(screen_shape >= 1 && screen_shape < WIDE * 0.99f)) return 0;
    return more_now > 1 || ++plain <= 6 ? 2 : 0;   /* (the fit changes a frame or a few after the game's page does: over the whole screen meanwhile, where the next one has it, and not in 16:9 for a blink) */
}
static volatile int tags_on;   /* (a fight's tags follow: not a menu's cursors, which have the same names) */

#ifdef RT_IOS
#include "frame_hooks.h"
#include "host.h"
int net_match_on(void);      /* (hle_rb_core.c) */
int net_private_play(void);
int game_fight_on(void);     /* (hle_fight_test.c) */
int game_fight_stale(void);
/* nn::ui2d's Pane::Calculate (main+0x58700), called through its classes' tables: there the runtime's own goes first, for the tags (docs/ULTRAWIDE.md
 * has the panes' fields; Windows hooks the function itself). Only once `full` is in use, and it does nothing outside it. */
#define CALCULATE 0x7100058700ull
static const u64 calculate_at[] = {0x7104f18ee0ull, 0x7104f3f8a8ull, 0x7104f3f9c0ull, 0x7104f40200ull, 0x7105240080ull};
/* The HUD's panels at the top and bottom go to the screen's edges, whole and in their own size (the damage meters, the timer): host.c's rules
 * for the sides of a wide picture (pane_place), turned upright. A panel laid out against the edge, under nothing but screen-sized panes. */
static int screen_like(u64 p) { float w = *P(float, p + 0x50), h = *P(float, p + 0x54); return w >= 1919.5f && w <= 2100 && h >= 1079.5f && h <= 1200; }
static int pane_reach(u64 p, float *lo, float *hi, int depth) {   /* (y up, in its parent's units) */
    float y = *P(float, p + 0x34), k = fabsf(*P(float, p + 0x4c));
    if (*P(u64, p) == 0x7104f3f810ull && *P(u64, p + 0x28) != p + 0x20 && depth < 8) {   /* (a plain group: what its visible ones reach) */
        float a = 1e9f, b = -1e9f;
        int n = 0;
        for (u64 node = *P(u64, p + 0x28); node != p + 0x20 && n < 256; node = *P(u64, node + 8), n++) {
            float l, h;
            if ((*P(u8, node - 8 + 0x58) & 1) && pane_reach(node - 8, &l, &h, depth + 1)) { a = fminf(a, l); b = fmaxf(b, h); }
        }
        if (a > b) return 0;
        *lo = y + k * a; *hi = y + k * b;
        return 1;
    }
    float h = *P(float, p + 0x54) * k;
    int origin = *P(u8, p + 0x5b) >> 2 & 3;   /* (1 top edge, 2 bottom edge, else the middle) */
    *hi = origin == 1 ? y : origin == 2 ? y + h : y + h / 2;
    *lo = *hi - h;
    return 1;
}
static int screen_group(u64 p) {
    float l, h;
    return *P(u64, p) == 0x7104f3f810ull && fabsf(*P(float, p + 0x34)) < 0.5f && fabsf(*P(float, p + 0x4c) - 1) < 1e-3f && pane_reach(p, &l, &h, 0) && l <= -420 && h >= 420;
}
static int screen_chain(u64 p) {
    for (int depth = 0; p && depth < 16; depth++, p = *P(u64, p + 0x18))
        if (!screen_like(p) && !(*P(u64, p + 0x18) && screen_group(p))) return 0;
    return p == 0;
}
static volatile int edges_on;
static int edge_panel(u64 pane, float more, const char *name, float *y) {
    u64 parent = *P(u64, pane + 0x18);
    if (!parent || !strncmp(name, "set_cursor_", 11) || !strcmp(name, "720p") || !strncmp(name, "set_parts_arrow_", 16) || !strncmp(name, "set_panel_bg_", 13) ||
        !strcmp(P(char, parent + 0xb0), "timeup") || !screen_chain(parent) || screen_like(pane) || screen_group(pane)) return 0;
    float lo, hi;
    if (!pane_reach(pane, &lo, &hi, 0)) return 0;
    if (lo >= 540 || hi <= -540) { *y *= more; return 1; }   /* (put away past the edge: past the screen's) */
    int top = hi >= 420, bottom = lo <= -420;
    if (in_menu) {   /* (a bar against the very edge: not a page's tiles and cards) */
        if (hi - lo > 200) return 0;
        top = hi >= 530; bottom = lo <= -530;
    }
    if (top == bottom) return 0;
    if (top && results_on) return 0;   /* (the winner's place stays by the name) */
    if (results_on && !strncmp(P(char, parent + 0xb0), "member_", 7)) return 0;   /* (the losers' cards: results_low moves them, with the band they lie on) */
    for (u64 q = pane; q; q = *P(u64, q + 0x18)) {   /* (lists a cursor walks by place: as host.c) */
        const char *n = P(char, q + 0xb0);
        if (!strcmp(n, "menu_L") || !strcmp(n, "anim_T_00") || !strcmp(n, "option_menu")) return 0;
    }
    *y += (top ? 540 : -540) * (more - 1);
    return 1;
}
static void pane_calculate(Cpu *c) {
    u64 pane = c->x[0];
    float *y = NULL, was[2], more = more_next;
    const char *name = P(char, pane + 0xb0);
    if (!strcmp(name, "menu_L") && (*P(u8, pane + 0x58) & 1) && fabsf(*P(float, pane + 0x30)) < 900) training_menu = rt_now_ns();
    if (!*P(u64, pane + 0x18)) {   /* (a layout's root: all of it is placed again for half a second when the picture changes) */
        static float placed;
        static u64 until;
        float now = edges_on ? more : 1;
        if (now != placed) { placed = now; until = rt_now_ns() + 500000000ull; }
        if (rt_now_ns() < until) c->x[3] |= 1;
    } else if (more > 1) {
        float now[2] = {was[0] = *P(float, pane + 0x34), was[1] = *P(float, pane + 0x38)};
        int tag = tags_on && tall_tag(more, name, &now[0], &now[1]);
        if (tag || (edges_on && edge_panel(pane, more, name, &now[0]))) {
            static char seen[4096];
            char key[40];
            snprintf(key, sizeof key, "|%.30s|", name);
            if (!strstr(seen, key) && strlen(seen) + strlen(key) < sizeof seen) {
                strcat(seen, key);
                fprintf(stderr, "[full] %s %.30s under %.30s at %.1f, put at %.1f\n", tag ? "tag" : "panel", name, P(char, *P(u64, pane + 0x18) + 0xb0), was[0], now[0]);
            }
            y = G2W(pane + 0x34, 8);
            y[0] = now[0]; y[1] = now[1];
        }
    }
    static int unmoved = -1;   /* SSBU_TEST_UNMOVED=1: the panes that reach the top or bottom and are left where they are, each once */
    if (unmoved < 0) unmoved = getenv("SSBU_TEST_UNMOVED") != NULL;
    if (unmoved && edges_on && !y && *P(u64, pane + 0x18) && (*P(u8, pane + 0x58) & 1)) {
        static char seen[16384];
        float lo, hi;
        char key[64];
        snprintf(key, sizeof key, "|%.24s/%.24s%d|", P(char, *P(u64, pane + 0x18) + 0xb0), name, results_on);
        if (pane_reach(pane, &lo, &hi, 99) && (lo <= -420 || hi >= 420) && !strstr(seen, key) && strlen(seen) + strlen(key) < sizeof seen) {
            strcat(seen, key);
            fprintf(stderr, "[full] unmoved%s %.30s under %.30s: x %.0f, width %.0f x %.2f, %.0f to %.0f, table %llx, chain %d\n", results_on ? " (results)" : "", name, P(char, *P(u64, pane + 0x18) + 0xb0),
                    *P(float, pane + 0x30), *P(float, pane + 0x50), *P(float, pane + 0x48), lo, hi, (unsigned long long)*P(u64, pane), screen_chain(*P(u64, pane + 0x18)));
        }
    }
    float *k = NULL, k0 = 0;   /* (the yellow frame just past the 16:9 screen's edges: hidden, as host.c does) */
    if (edges_on && (!strcmp(name, "edge_y") || !strncmp(name, "set_parts_edge", 14))) {   /* (edge_y may be of a class that has its own Calculate: what holds it goes too) */
        static int said;
        if (said < 4) { said++; fprintf(stderr, "[full] hidden: %.30s (table %llx)\n", name, (unsigned long long)*P(u64, pane)); }
        k = G2W(pane + 0x48, 4); k0 = *k; *k = 0; }
    rt_lookup(CALCULATE)(c);
    if (k) *k = k0;
    if (y) { y[0] = was[0]; y[1] = was[1]; }
}
static void tags_follow(void) {
    static int done;
    if (done) return;
    done = 1;
    u64 ours = rt_native(pane_calculate, "picture = full: player tags");
    int n = 0;
    for (u32 i = 0; i < sizeof calculate_at / sizeof *calculate_at; i++)
        if (*P(u64, calculate_at[i]) == CALCULATE) { *(u64 *)G2W(calculate_at[i], 8) = ours; n++; }
    fprintf(stderr, "[full] player tags: %d of %d tables\n", n, (int)(sizeof calculate_at / sizeof *calculate_at));
}

static u64 line_at;
static void line_seen(Cpu *c, const u64 args[8], void *ctx) { (void)c; (void)args; (void)ctx; line_at = rt_now_ns(); }

static void frame_end(Cpu *c, const u64 args[8], void *ctx) {
    (void)c; (void)args; (void)ctx;
    static struct { u64 at; TallState s, flat; } cams[4];   /* (a camera left tall is given back when the game returns to it) */
    static unsigned turn;
    static TallScene scene;
    static int shown, said;
    frame_n++;
    int line = line_at && rt_now_ns() - line_at < 250000000ull, fight = game_fight_on() && !game_fight_stale();
    /* before the fighters are there (the fighter select, loading) it is a menu; so is World of Light's title, which counts as a fight without them */
    static u64 lined_scene;
    static int lined;
    if (*P(u64, 0x71052b8f00ull) != lined_scene) { lined_scene = *P(u64, 0x71052b8f00ull); lined = 0; }
    if (line) lined = 1;
    fight = fight && lined;
    int inside = tall_scene(&scene, *P(u64, 0x71052b8f00ull), fight, line), online = net_match_on() && !net_private_play();
    int fighting = fight || (scene.fought && !scene.over), on = display_picture_full();   /* (a friend's room fills; a match with anyone else is 16:9, as the developers hold it: docs/adr/0002) */
    static int results = -1;
    if (results < 0) { const char *e = getenv("SSBU_TEST_RESULTS"); results = e ? atoi(e) : 1; }   /* (test: 0, the results' camera is left alone) */
    /* the main menu's pages are drawn (Spirits' after World of Light, whose opening counts as a fight): the fight is over and left */
    static unsigned pages_were;
    static u64 page_at;
    if (pages_drawn != pages_were) { pages_were = pages_drawn; page_at = rt_now_ns(); }
    const int paged = !fight && page_at && rt_now_ns() - page_at < 250000000ull;
    if (paged) { scene.fought = scene.over = 0; fighting = 0; }
    if (paged) lined = 0;
    int want = on && !online && (scene.over ? results : inside && (lined || fight || scene.fought));
    int full = 0;
    u64 a = *P(u64, 0x7105337ce8ull), cam = 0;
    if (a && (a = *P(u64, a + 0x490))) cam = *P(u64, a + 0xd8) ? *P(u64, a + 0xe0) : 0x7105334060ull;
    if (cam) {
        int k = 0;
        while (k < 4 && cams[k].at != cam) k++;
        if (k == 4) { k = (int)(turn++ & 3); cams[k].at = cam; cams[k].s = cams[k].flat = (TallState){0}; }
        TallState *s = &cams[k].s;
        float *fov = G2W(cam + 0x15c, 8), *size = G2W(cam + 0x164, 12), shape = screen_shape;
        TallCam t = {{fov[0], fov[1]}, {size[0], size[1], size[2]}, *P(float, cam + 0x290), *P(float, cam + 0x2a4)};
        const TallCam was = t;
        full = tall_step(s, &t, want && *P(u32, cam + 0x150) == 0, shape);   /* (kind 1: Training's flat camera has no view) */
        float *flat = G2W(cam + 0x140, 16), box[4] = {flat[0], flat[1], flat[2], flat[3]};
        if (tall_box(&cams[k].flat, box, was.px, was.py, want && *P(u32, cam + 0x150) == 1, shape)) { full = 1; s = &cams[k].flat; }
        if (box[2] != flat[2] || box[3] != flat[3]) { flat[2] = box[2]; flat[3] = box[3]; }
        if (t.fov[0] != was.fov[0] || t.fov[1] != was.fov[1]) { fov[0] = t.fov[0]; fov[1] = t.fov[1]; }
        if (t.size[0] != was.size[0] || t.size[2] != was.size[2]) { size[0] = t.size[0]; size[2] = t.size[2]; }
        if (full != shown && said < 60) {
            said++;
            fprintf(stderr, "[full] %s (camera %llx, view %.2f, projection %.3f %.3f; wanted %d, fight %d; %llu frames full, %llu not followed)\n", full ? "on" : "off",
                    (unsigned long long)cam, was.fov[0], was.px, was.py, want, fight, (unsigned long long)s->frames, (unsigned long long)s->misses);
        }
    }
    if (full || more_next > 1) tags_follow();
    shown = full;
    /* Menus and the results: the same for their 2D, so that the game's own backgrounds cover the screen and the rest keeps its shape */
    static int menus = -1;
    if (menus < 0) { const char *e = getenv("SSBU_TEST_MENUS"); menus = e ? atoi(e) : 3; }   /* (3: spread over the screen, spread_draw; test 0: in 16:9 as they are made; 1: over their backgrounds; 2: their bars at the edges too) */
    /* (loading's end, before the fight's camera moves: a flash over it covers the screen) */
    static u64 filled_at;
    const int between = !full && !online && !film_seen && filled_at && rt_now_ns() - filled_at < 1500000000ull;
    int menu = menus && !full && on && (between || (!fighting && !(inside && lined))) && !film_seen && screen_shape >= 1 && screen_shape < WIDE * 0.99f;
    film_now = film_seen && on && !full && !fighting && !(inside && lined) && screen_shape >= 1 && screen_shape < WIDE * 0.99f;
    in_menu = menu;
    if (full || (menu && !between)) filled_at = rt_now_ns();
    spread = menu && menus == 3;
    tags_on = full && inside;
    edges_on = (full && (lined || scene.fought)) || (menu && menus == 2);
    results_on = scene.over;
    if (tip > 0) tip--;
    more_next = full || menu ? WIDE / screen_shape : 1;
}

void tall_install(void) {
    int ok = frame_hook_add(FRAME_HOOK_END, 300, NULL, frame_end, NULL);
    ok &= frame_hook_add(FRAME_HOOK_LINE, 300, line_seen, NULL, NULL);
    if (!ok) fprintf(stderr, "[full] not in use: no room among the frame hooks\n");
}
#else
void tall_install(void) {}
#endif
