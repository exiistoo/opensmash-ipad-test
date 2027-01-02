/* The game's window on an iPad: macos/window.m's, for UIKit. SDL3 makes one window, the whole screen, and the main thread runs its
 * events for good; the renderer draws into its CAMetalLayer (rt_metal_layer) at the screen's own pixels, the 16:9 picture fitted
 * inside (display_fit). Touches come as SDL's mouse events, for the settings menu; a keyboard works as on a Mac. Waiting for the
 * display's refreshes is a CADisplayLink on a thread of its own, and asking for a line of text is an alert. The app stops being
 * drawn when it is left (the system stops it): `focused` is off meanwhile. */
#import <UIKit/UIKit.h>
#import <Metal/MTLPixelFormat.h>
#import <QuartzCore/CAMetalLayer.h>
#include <SDL3/SDL.h>
#include <SDL3/SDL_metal.h>
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#include "../display.h"
#include "../gpu_menu.h"

/* (the Win32 shim's, runtime/linux/include/windows.h, whose BOOL is not Objective-C's) */
__attribute__((noreturn)) void ExitProcess(unsigned code);
enum { VK_BACK = 0x08, VK_TAB = 0x09, VK_RETURN = 0x0D, VK_SHIFT = 0x10, VK_CONTROL = 0x11, VK_MENU = 0x12,
       VK_ESCAPE = 0x1B, VK_SPACE = 0x20, VK_LEFT = 0x25, VK_UP = 0x26, VK_RIGHT = 0x27, VK_DOWN = 0x28,
       VK_DELETE = 0x2E, VK_LWIN = 0x5B, VK_RWIN = 0x5C, VK_F1 = 0x70 };

void gfx_hotkey(int n);   /* (the renderer) F1 + n, or Cmd+1 + n, was pressed */
void rt_upnp_remove(void);   /* (linux/upnp.c: the netplay relay's port mapping, if it made one) */

static SDL_Window *window;
static SDL_MetalView view;
static CAMetalLayer *layer;
static volatile int focused;
static const bool *keys;
static int nkeys;
static volatile float headroom = 1;   /* how much brighter than white the screen can be now (UIScreen.currentEDRHeadroom; color = hdr) */
static int full;                    /* full screen, or on the way there */
static int cursor_hidden;
static Uint64 mouse_moved_at;

/* ---- display.ini's window ----------------------------------------------------------------- */
/* The window's inside in pixels: the layer's drawables are made that size, and the renderer's
 * swap chain follows it (display.h). */
static void note_size(void) {
    int w = 0, h = 0;
    SDL_GetWindowSizeInPixels(window, &w, &h);
    float density = SDL_GetWindowPixelDensity(window);   /* (pixels a point: the backing scale) */
    if (w <= 0 || h <= 0) return;
    if (density > 0) layer.contentsScale = density;
    layer.drawableSize = CGSizeMake(w, h);
    display_note_size((unsigned)w, (unsigned)h);
}

static void note_refresh(void) { display_note_refresh((int)UIScreen.mainScreen.maximumFramesPerSecond); }

static void show_pointer(void) {
    if (cursor_hidden) { SDL_ShowCursor(); cursor_hidden = 0; }
}

/* (every turn of the event loop) the pointer hides over the focused window after 2 s still */
static void idle_pointer(Uint64 now) {
    if (display_hide_cursor() && !cursor_hidden && focused && SDL_GetMouseFocus() == window && now - mouse_moved_at > 2000) {
        SDL_HideCursor();
        cursor_hidden = 1;
    }
}

/* ---- the keyboard --------------------------------------------------------------------------- */
static SDL_Scancode scancode_of(int vk) {
    if (vk >= 'A' && vk <= 'Z') return (SDL_Scancode)(SDL_SCANCODE_A + (vk - 'A'));
    if (vk >= '1' && vk <= '9') return (SDL_Scancode)(SDL_SCANCODE_1 + (vk - '1'));
    if (vk == '0') return SDL_SCANCODE_0;
    if (vk >= VK_F1 && vk <= VK_F1 + 11) return (SDL_Scancode)(SDL_SCANCODE_F1 + (vk - VK_F1));
    if (vk == 0x60) return SDL_SCANCODE_KP_0;   /* (VK_NUMPAD0..9: controllers.ini's Num0..Num9) */
    if (vk > 0x60 && vk <= 0x69) return (SDL_Scancode)(SDL_SCANCODE_KP_1 + (vk - 0x61));
    switch (vk) {
    case VK_RETURN: return SDL_SCANCODE_RETURN;
    case VK_BACK: return SDL_SCANCODE_BACKSPACE;   /* (the Mac's delete key) */
    case VK_DELETE: return SDL_SCANCODE_DELETE;    /* (fn+delete) */
    case VK_TAB: return SDL_SCANCODE_TAB;
    case VK_ESCAPE: return SDL_SCANCODE_ESCAPE;
    case VK_SPACE: return SDL_SCANCODE_SPACE;
    case VK_LEFT: return SDL_SCANCODE_LEFT;
    case VK_RIGHT: return SDL_SCANCODE_RIGHT;
    case VK_UP: return SDL_SCANCODE_UP;
    case VK_DOWN: return SDL_SCANCODE_DOWN;
    case VK_SHIFT: return SDL_SCANCODE_LSHIFT;
    case VK_CONTROL: return SDL_SCANCODE_LCTRL;
    case VK_MENU: return SDL_SCANCODE_LALT;        /* (Option) */
    case VK_LWIN: return SDL_SCANCODE_LGUI;        /* (Command) */
    case VK_RWIN: return SDL_SCANCODE_RGUI;
    case 0xBA: return SDL_SCANCODE_SEMICOLON;   /* (VK_OEM_*: controllers.ini's Semicolon, Equals, Comma ...) */
    case 0xBB: return SDL_SCANCODE_EQUALS;
    case 0xBC: return SDL_SCANCODE_COMMA;
    case 0xBD: return SDL_SCANCODE_MINUS;
    case 0xBE: return SDL_SCANCODE_PERIOD;
    case 0xBF: return SDL_SCANCODE_SLASH;
    case 0xC0: return SDL_SCANCODE_GRAVE;
    case 0xDB: return SDL_SCANCODE_LEFTBRACKET;
    case 0xDC: return SDL_SCANCODE_BACKSLASH;
    case 0xDD: return SDL_SCANCODE_RIGHTBRACKET;
    case 0xDE: return SDL_SCANCODE_APOSTROPHE;
    }
    return SDL_SCANCODE_UNKNOWN;
}

short GetAsyncKeyState(int vk) {
    if (!keys) return 0;
    SDL_Scancode s = scancode_of(vk);
    int down = s != SDL_SCANCODE_UNKNOWN && (int)s < nkeys && keys[s];
    if (vk == VK_RETURN) down |= keys[SDL_SCANCODE_KP_ENTER];   /* (as on Windows: Enter on a keypad too) */
    if (vk == VK_SHIFT) down |= keys[SDL_SCANCODE_RSHIFT];
    if (vk == VK_CONTROL) down |= keys[SDL_SCANCODE_RCTRL];
    if (vk == VK_MENU) down |= keys[SDL_SCANCODE_RALT];
    return down ? (short)0x8000 : 0;
}

void *GetForegroundWindow(void) { return focused ? (void *)window : NULL; }
void *rt_window(void) { return window; }
void *rt_metal_layer(void) { return (__bridge void *)layer; }

/* The debug keys: F1-F6, or Cmd+1 - Cmd+6. */
static void key_down(const SDL_KeyboardEvent *k) {
    SDL_Scancode s = k->scancode;
    int cmd = (k->mod & SDL_KMOD_GUI) != 0, ctrl = (k->mod & SDL_KMOD_CTRL) != 0;
    if (s >= SDL_SCANCODE_F1 && s <= SDL_SCANCODE_F6) gfx_hotkey(s - SDL_SCANCODE_F1);
    else if (cmd && !ctrl && s >= SDL_SCANCODE_1 && s <= SDL_SCANCODE_6) gfx_hotkey(s - SDL_SCANCODE_1);
}

/* The settings menu's keys (gpu_menu.c): Esc always, the others while it is open. (Delete, the
 * Mac's backspace, is SDL's backspace; fn+Delete its delete.) */
static void menu_key_of(const SDL_KeyboardEvent *k) {
    int key = 0;
    switch (k->scancode) {
    case SDL_SCANCODE_ESCAPE: if (!k->repeat) key = MENU_KEY_ESC; break;
    case SDL_SCANCODE_UP: key = MENU_KEY_UP; break;
    case SDL_SCANCODE_DOWN: key = MENU_KEY_DOWN; break;
    case SDL_SCANCODE_LEFT: key = MENU_KEY_LEFT; break;
    case SDL_SCANCODE_RIGHT: key = MENU_KEY_RIGHT; break;
    case SDL_SCANCODE_RETURN: case SDL_SCANCODE_KP_ENTER: if (!k->repeat && !(k->mod & SDL_KMOD_ALT)) key = MENU_KEY_ENTER; break;
    case SDL_SCANCODE_BACKSPACE: key = MENU_KEY_BACKSPACE; break;
    case SDL_SCANCODE_DELETE: key = MENU_KEY_DELETE; break;
    case SDL_SCANCODE_TAB: if (!k->repeat) key = k->mod & SDL_KMOD_SHIFT ? MENU_KEY_SHIFT_TAB : MENU_KEY_TAB; break;
    case SDL_SCANCODE_PAGEUP: if (!k->repeat) key = MENU_KEY_PAGE_UP; break;   /* (the menu's pages, as L and R) */
    case SDL_SCANCODE_PAGEDOWN: if (!k->repeat) key = MENU_KEY_PAGE_DOWN; break;
    default: break;
    }
    if (key && (key == MENU_KEY_ESC || menu_is_open())) menu_key(key);
}

/* Typed letters for the menu: SDL3 sends text only while text input is on, so it is on while
 * the menu is open (not while playing: the input method would take keys such as a dead key). */
static void menu_text_input(void) {
    static int on;
    int want = menu_is_open();
    if (want == on || !window) return;
    if (want ? SDL_StartTextInput(window) : SDL_StopTextInput(window)) on = want;
}

/* ---- start-up and the event loop ------------------------------------------------------------ */
int rt_window_init(void) {
    if (window) return 1;   /* (ios/main.m's test made it) */
    if (!pthread_main_np()) { fprintf(stderr, "[gfx] the window must be made on the main thread\n"); return 0; }
    SDL_SetHint(SDL_HINT_APP_NAME, "OpenSmash");
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");   /* (controllers.ini's background = ... decides) */
    SDL_SetHint(SDL_HINT_AUTO_UPDATE_JOYSTICKS, "0");              /* hle_pad.c's input thread starts and reads the pads */
    SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
    SDL_SetHint(SDL_HINT_IOS_HIDE_HOME_INDICATOR, "2");
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS)) {
        fprintf(stderr, "[gfx] SDL could not start the video system: %s\n", SDL_GetError());
        return 0;
    }
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) fprintf(stderr, "[audio] SDL could not start audio: %s\n", SDL_GetError());
    window = SDL_CreateWindow("OpenSmash", 0, 0, SDL_WINDOW_METAL | SDL_WINDOW_HIGH_PIXEL_DENSITY | SDL_WINDOW_FULLSCREEN);
    if (!window) {
        fprintf(stderr, "[gfx] cannot create the window: %s\n", SDL_GetError());
        return 0;
    }
    view = SDL_Metal_CreateView(window);
    layer = view ? (__bridge CAMetalLayer *)SDL_Metal_GetLayer(view) : nil;
    if (!layer) {
        fprintf(stderr, "[gfx] cannot give the window a Metal layer: %s\n", SDL_GetError());
        SDL_DestroyWindow(window);
        window = NULL;
        return 0;
    }
    /* color (display.h): hdr keeps sRGB's curve past 1, so the overlay and the menu write the numbers they always did */
    const int color = display_color();
    layer.pixelFormat = color == COLOR_HDR ? MTLPixelFormatRGBA16Float : MTLPixelFormatBGRA8Unorm;
    CGColorSpaceRef space = CGColorSpaceCreateWithName(color == COLOR_HDR ? kCGColorSpaceExtendedSRGB : color == COLOR_VIVID ? kCGColorSpaceDisplayP3 : kCGColorSpaceSRGB);
    layer.colorspace = space;
    CGColorSpaceRelease(space);
    layer.wantsExtendedDynamicRangeContent = color == COLOR_HDR;
    if (color != COLOR_STANDARD)
        fprintf(stderr, "[gfx] color = %s, the screen's potential headroom %.2f\n", color == COLOR_HDR ? "hdr" : "vivid", UIScreen.mainScreen.potentialEDRHeadroom);
    layer.framebufferOnly = NO;
    layer.opaque = YES;
    full = 1;
    display_note_mode(DISPLAY_BORDERLESS);
    mouse_moved_at = SDL_GetTicks();
    note_size();
    note_refresh();
    keys = SDL_GetKeyboardState(&nkeys);
    focused = 1;
    int pw = 0, ph = 0;
    SDL_GetWindowSizeInPixels(window, &pw, &ph);
    fprintf(stderr, "[gfx] window ready (SDL %s video driver, %dx%d pixels, %d Hz)\n",
            SDL_GetCurrentVideoDriver() ? SDL_GetCurrentVideoDriver() : "?", pw, ph, (int)UIScreen.mainScreen.maximumFramesPerSecond);
    return 1;
}

/* The router's port mapping goes as the game quits, on a thread of its own: waited for 3 s at
 * most (a router slow to answer takes that again after connecting), so the window closes. */
static void upnp_remove_bounded(void) {
    dispatch_semaphore_t done = dispatch_semaphore_create(0);
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
        rt_upnp_remove();
        dispatch_semaphore_signal(done);
    });
    dispatch_semaphore_wait(done, dispatch_time(DISPATCH_TIME_NOW, 3 * (int64_t)NSEC_PER_SEC));
}

/* (gpu_metal.m, color = hdr) 1: white is the brightest there is now. */
float rt_window_headroom(void) { return headroom; }

/* (the main thread: UIScreen's own) It moves with the brightness, so it is asked for ten times a second; the log says larger changes. */
static void note_headroom(Uint64 now) {
    static Uint64 next, told;
    static float said;
    if (display_color() != COLOR_HDR || now < next) return;
    next = now + 100;
    float h = (float)UIScreen.mainScreen.currentEDRHeadroom;
    headroom = h > 1 ? h : 1;
    if (fabsf(h - said) > 0.1f && now - told >= 3000) {
        fprintf(stderr, "[gfx] hdr headroom %.2f (potential %.2f, brightness %.2f)\n", h, UIScreen.mainScreen.potentialEDRHeadroom, UIScreen.mainScreen.brightness);
        said = h; told = now;
    }
}

/* Runs on the main thread for good. `status` is called every `every` seconds (0: never). */
_Noreturn void rt_window_loop(int every, void (*status)(void)) {
    Uint64 last = SDL_GetTicks();
    for (;;) {
        SDL_Event e;
        int got = 0;
        if (window) got = SDL_WaitEventTimeout(&e, 8);
        else CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, false);   /* (no window: the main queue's work still runs) */
        while (got) {
            switch (e.type) {
            case SDL_EVENT_QUIT:   /* (the close button, Cmd+Q) */
                fprintf(stderr, "[gfx] window closed\n");
                { void perf_session_clean_exit(void), gfx_closing(void); perf_session_clean_exit(); gfx_closing(); }   /* (as gpu_menu.c's Quit: a clean end, and what Metal has compiled is noted) */
                upnp_remove_bounded();   /* (ExitProcess runs no atexit handlers: as svcExitProcess does) */
                ExitProcess(0);
            case SDL_EVENT_WINDOW_FOCUS_GAINED: focused = 1; break;
            case SDL_EVENT_WINDOW_FOCUS_LOST: focused = 0; show_pointer(); break;
            case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
            case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED: note_size(); break;
            case SDL_EVENT_WINDOW_MOVED:
            case SDL_EVENT_WINDOW_DISPLAY_CHANGED:
            case SDL_EVENT_DISPLAY_CURRENT_MODE_CHANGED: note_refresh(); break;
            case SDL_EVENT_WINDOW_MOUSE_LEAVE: show_pointer(); break;
            case SDL_EVENT_MOUSE_MOTION:
                mouse_moved_at = SDL_GetTicks();
                show_pointer();
                {   int w, h;
                    SDL_GetWindowSize(window, &w, &h);
                    menu_mouse_move((int)e.motion.x, (int)e.motion.y, w, h); }
                break;
            case SDL_EVENT_MOUSE_BUTTON_DOWN:
                if (menu_is_open() && (e.button.button == SDL_BUTTON_LEFT || e.button.button == SDL_BUTTON_RIGHT)) {
                    int w, h;
                    SDL_GetWindowSize(window, &w, &h);
                    menu_mouse_move((int)e.button.x, (int)e.button.y, w, h);
                    menu_key(e.button.button == SDL_BUTTON_LEFT ? MENU_MOUSE_LEFT : MENU_MOUSE_RIGHT);
                }
                break;
            case SDL_EVENT_MOUSE_WHEEL:
                if (menu_is_open()) {   /* (a trackpad sends fractions of a notch) */
                    static float wheel;
                    wheel += e.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -e.wheel.y : e.wheel.y;
                    for (; wheel >= 1.0f; wheel -= 1.0f) menu_key(MENU_WHEEL_UP);
                    for (; wheel <= -1.0f; wheel += 1.0f) menu_key(MENU_WHEEL_DOWN);
                }
                break;
            case SDL_EVENT_TEXT_INPUT:   /* (typed letters, for the settings menu) */
                if (menu_is_open())
                    for (const char *c = e.text.text; c && *c; c++) menu_char((unsigned char)*c);
                break;
            case SDL_EVENT_KEY_DOWN:
                menu_key_of(&e.key);
                if (!e.key.repeat) key_down(&e.key);
                break;
            }
            got = SDL_PollEvent(&e);
        }
        Uint64 now = SDL_GetTicks();
        (void)display_take_mode();   /* (always the whole screen) */
        if (window) {
            menu_text_input();
            idle_pointer(now);
            note_headroom(now);
        }
        if (every > 0 && status && now - last >= (Uint64)every * 1000) {
            last = now;
            status();
        }
    }
}

/* ---- the display's refreshes (display.ini's pacing = display) ------------------------------- */
static pthread_mutex_t vblank_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t vblank_cond = PTHREAD_COND_INITIALIZER;
static unsigned long long vblanks;

@interface VblankTicker : NSObject
@end
@implementation VblankTicker
- (void)tick:(CADisplayLink *)link {
    (void)link;
    pthread_mutex_lock(&vblank_lock);
    vblanks++;
    pthread_cond_broadcast(&vblank_cond);
    pthread_mutex_unlock(&vblank_lock);
}
- (void)run {
    CADisplayLink *link = [CADisplayLink displayLinkWithTarget:self selector:@selector(tick:)];
    float hz = (float)UIScreen.mainScreen.maximumFramesPerSecond;
    link.preferredFrameRateRange = CAFrameRateRangeMake(hz, hz, hz);
    [link addToRunLoop:NSRunLoop.currentRunLoop forMode:NSDefaultRunLoopMode];
    for (;;) @autoreleasepool { [NSRunLoop.currentRunLoop runMode:NSDefaultRunLoopMode beforeDate:NSDate.distantFuture]; }
}
@end

/* (gpu_display.c's vsync thread) Waits until the display has refreshed n times, for at most timeout_ms: 1, or 0 if it did not. */
int rt_window_wait_vblank(int n, int timeout_ms) {
    static dispatch_once_t once;
    if (n <= 0) return 0;
    dispatch_once(&once, ^{
        NSThread *t = [[NSThread alloc] initWithTarget:[VblankTicker new] selector:@selector(run) object:nil];
        t.name = @"vblank";
        t.qualityOfService = NSQualityOfServiceUserInteractive;
        [t start];
    });
    unsigned long long end = clock_gettime_nsec_np(CLOCK_UPTIME_RAW) + (unsigned long long)timeout_ms * 1000000;
    int ok = 0;
    pthread_mutex_lock(&vblank_lock);
    for (unsigned long long until = vblanks + (unsigned)n;;) {
        if (vblanks >= until) { ok = 1; break; }
        unsigned long long t = clock_gettime_nsec_np(CLOCK_UPTIME_RAW);
        if (t >= end) break;
        struct timespec left = {(time_t)((end - t) / 1000000000), (long)((end - t) % 1000000000)};
        pthread_cond_timedwait_relative_np(&vblank_cond, &vblank_lock, &left);
    }
    pthread_mutex_unlock(&vblank_lock);
    return ok;
}

/* ---- the software keyboard (hle_applet.c) ---------------------------------------------------- */
/* Asks for a line of text in an alert over the game: 1 OK (the answer in text), 0 cancelled, -1 when it cannot. Not from the main
 * thread, which shows the alert meanwhile. */
int rt_window_ask_text(const char *prompt, const char *initial, char *text, size_t cap) {
    if (!window || pthread_main_np()) return -1;
    NSString *question = [NSString stringWithUTF8String:prompt] ?: @"Enter text", *start = [NSString stringWithUTF8String:initial] ?: @"";
    dispatch_semaphore_t done = dispatch_semaphore_create(0);
    __block int ok = 0;
    __block NSString *answer = nil;
    dispatch_async(dispatch_get_main_queue(), ^{
        UIWindow *w = (__bridge UIWindow *)SDL_GetPointerProperty(SDL_GetWindowProperties(window), SDL_PROP_WINDOW_UIKIT_WINDOW_POINTER, NULL);
        if (!w.rootViewController) { ok = -1; dispatch_semaphore_signal(done); return; }
        UIAlertController *a = [UIAlertController alertControllerWithTitle:question message:nil preferredStyle:UIAlertControllerStyleAlert];
        [a addTextFieldWithConfigurationHandler:^(UITextField *f) { f.text = start; }];
        __weak UIAlertController *shown = a;
        [a addAction:[UIAlertAction actionWithTitle:@"Cancel" style:UIAlertActionStyleCancel handler:^(UIAlertAction *x) { dispatch_semaphore_signal(done); }]];
        [a addAction:[UIAlertAction actionWithTitle:@"OK" style:UIAlertActionStyleDefault handler:^(UIAlertAction *x) {
            answer = shown.textFields.firstObject.text;
            ok = 1;
            dispatch_semaphore_signal(done);
        }]];
        [w.rootViewController presentViewController:a animated:YES completion:nil];
    });
    dispatch_semaphore_wait(done, DISPATCH_TIME_FOREVER);
    if (ok == 1) snprintf(text, cap, "%s", answer.UTF8String ? answer.UTF8String : "");
    return ok;
}

/* (gpu_window.h; hle_rb_core.c's net waits) A Mac's window title says the wait: there is none here. */
void gfx_set_status(const char *text) { (void)text; }

/* A hosted room's code, for the player to paste to a friend (gpu_display.c display_clipboard_copy; from the drawing thread). */
int ios_clipboard_copy(const char *text) {
    NSString *what = [NSString stringWithUTF8String:text];
    if (!what) return 0;
    dispatch_async(dispatch_get_main_queue(), ^{ UIPasteboard.generalPasteboard.string = what; });
    return 1;
}
