/* An iPad app around the runtime. The app's Documents folder is the game's tree, which the Files app and a computer over USB can see:
 *   dump/modules        the player's own game data, as the setup makes it on a computer (never in the app)
 *   config, save, ...   as on the other systems (the working folder is Documents)
 *   log.txt             stdout and stderr of this start (log.old.txt: the one before)
 *   env.txt             optional: NAME=VALUE lines, set before anything reads them
 * The game's library, when there is one, is Frameworks/ssbu_game.dylib in the app. Without game data, or started with --ios-test,
 * the app tests itself instead, a step at a time: "STEP <name> PASS" or FAIL in the log, then RESULT. */
#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>
#import <UIKit/UIKit.h>
#include <SDL3/SDL.h>
#define SDL_MAIN_HANDLED   /* (this file's main is the program's own, below) */
#include <SDL3/SDL_main.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <os/proc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

int ssbu_main(int argc, char **argv);   /* (host.c's main, renamed for this build) */
int rt_guest_window(void);
int rt_window_init(void);
void *rt_metal_layer(void);
void rt_ios_space(const char *when);
int rt_ios_stacks(void);

static char modules[1100];

static void read_env(const char *path) {
    FILE *f = fopen(path, "r");
    char line[1024];
    if (!f) return;
    while (fgets(line, sizeof line, f)) {
        line[strcspn(line, "\r\n")] = 0;
        char *eq = strchr(line, '=');
        if (line[0] == '#' || !eq || eq == line) continue;
        *eq = 0;
        setenv(line, eq + 1, 1);
        fprintf(stderr, "[ios] env.txt: %s=%s\n", line, eq + 1);
    }
    fclose(f);
}

/* Once, from the first constructor that reads a settings file or from main (host.c mac_folder): the log, the working folder and env.txt.
 * Returns the game data's folder. */
const char *rt_ios_folder(void) {
    static int done;
    if (done) return modules;
    done = 1;
    const char *home = getenv("HOME");
    char docs[1000];
    snprintf(docs, sizeof docs, "%s/Documents", home ? home : "");
    mkdir(docs, 0755);
    if (chdir(docs)) return modules;
    rename("log.txt", "log.old.txt");
    int fd = open("log.txt", O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (fd >= 0) { dup2(fd, 1); dup2(fd, 2); close(fd); }
    setvbuf(stderr, NULL, _IONBF, 0);
    setvbuf(stdout, NULL, _IOLBF, 0);
    snprintf(modules, sizeof modules, "%s/dump/modules", docs);
    read_env("env.txt");
    return modules;
}

static int step(const char *name, int ok) {
    fprintf(stderr, "STEP %s %s (%.0f MB more allowed)\n", name, ok ? "PASS" : "FAIL", os_proc_available_memory() / 1048576.0);
    return ok;
}

/* The window, cleared to changing colours for two seconds through a shader made from source, as the renderer makes its own. */
static int test_metal(void) {
    if (!rt_window_init()) return 0;
    CAMetalLayer *layer = (__bridge CAMetalLayer *)rt_metal_layer();
    id<MTLDevice> dev = MTLCreateSystemDefaultDevice();
    if (!layer || !dev) return 0;
    fprintf(stderr, "[ios] %s, Metal 3 %d, BC textures %d, 32-bit float filtering %d\n", dev.name.UTF8String, [dev supportsFamily:MTLGPUFamilyMetal3],
            dev.supportsBCTextureCompression, dev.supports32BitFloatFiltering);
    layer.device = dev;
    NSError *err = nil;
    id<MTLLibrary> lib = [dev newLibraryWithSource:@"#include <metal_stdlib>\nusing namespace metal;\n"
                          "vertex float4 v(uint i [[vertex_id]]) { return float4(i == 1 ? 3 : -1, i == 2 ? 3 : -1, 0, 1); }\n"
                          "fragment float4 f(float4 p [[position]], constant float &t [[buffer(0)]]) { return float4(p.x / 2420, t, p.y / 1668, 1); }"
                                           options:nil error:&err];
    if (!lib) { fprintf(stderr, "[ios] shader: %s\n", err.localizedDescription.UTF8String); return 0; }
    MTLRenderPipelineDescriptor *d = [MTLRenderPipelineDescriptor new];
    d.vertexFunction = [lib newFunctionWithName:@"v"];
    d.fragmentFunction = [lib newFunctionWithName:@"f"];
    d.colorAttachments[0].pixelFormat = layer.pixelFormat;
    id<MTLRenderPipelineState> pipe = [dev newRenderPipelineStateWithDescriptor:d error:&err];
    if (!pipe) { fprintf(stderr, "[ios] pipeline: %s\n", err.localizedDescription.UTF8String); return 0; }
    id<MTLCommandQueue> queue = [dev newCommandQueue];
    int shown = 0;
    Uint64 t0 = SDL_GetTicks();
    while (SDL_GetTicks() - t0 < 2000) @autoreleasepool {
        SDL_PumpEvents();
        id<CAMetalDrawable> to = [layer nextDrawable];
        if (!to) continue;
        MTLRenderPassDescriptor *p = [MTLRenderPassDescriptor renderPassDescriptor];
        p.colorAttachments[0].texture = to.texture;
        p.colorAttachments[0].loadAction = MTLLoadActionClear;
        p.colorAttachments[0].storeAction = MTLStoreActionStore;
        id<MTLCommandBuffer> c = [queue commandBuffer];
        id<MTLRenderCommandEncoder> e = [c renderCommandEncoderWithDescriptor:p];
        float t = (SDL_GetTicks() - t0) / 2000.0f;
        [e setRenderPipelineState:pipe];
        [e setFragmentBytes:&t length:sizeof t atIndex:0];
        [e drawPrimitives:MTLPrimitiveTypeTriangle vertexStart:0 vertexCount:3];
        [e endEncoding];
        [c presentDrawable:to];
        [c commit];
        shown++;
        if (shown == 1) { [c waitUntilCompleted]; if (c.error) { fprintf(stderr, "[ios] %s\n", c.error.localizedDescription.UTF8String); return 0; } }
    }
    fprintf(stderr, "[ios] %d frames shown in 2 s, %dx%d\n", shown, (int)layer.drawableSize.width, (int)layer.drawableSize.height);
    return shown > 30;
}

static int in_app(const char *name, char *path, size_t n) {
    snprintf(path, n, "%s/Frameworks/%s", NSBundle.mainBundle.bundlePath.UTF8String, name);
    return !access(path, R_OK);
}

static int run_tests(char **argv) {
    char path[1200];
    int ok = step("metal-window", test_metal());
    if (in_app("probe.dylib", path, sizeof path)) {   /* (a tiny library linked on the laptop as the game's is) */
        void *lib = dlopen(path, RTLD_NOW | RTLD_LOCAL);
        int (*probe)(int) = lib ? (int (*)(int))dlsym(lib, "ssbu_probe") : NULL;
        if (!probe) fprintf(stderr, "[ios] %s\n", dlerror());
        ok &= step("laptop-library", probe && probe(20) == 42);
    } else fprintf(stderr, "STEP laptop-library SKIPPED: not in this app\n");
    if (in_app("ssbu_game.dylib", path, sizeof path)) {
        char *args[] = {argv[0], "--game-library", NULL};
        Uint64 t0 = SDL_GetTicks();
        int code = ssbu_main(2, args);
        fprintf(stderr, "[ios] the game library: %llu ms\n", (unsigned long long)(SDL_GetTicks() - t0));
        ok &= step("game-library", code == 0);
    } else fprintf(stderr, "STEP game-library SKIPPED: not in this app\n");
    fprintf(stderr, "RESULT %s\n", ok ? "PASS" : "FAIL");
    return ok;
}

static int SDLCALL app_main(int argc, char **argv) {
    char cfg[1200];
    snprintf(cfg, sizeof cfg, "%s/romfs.cfg", modules);
    int test = access(cfg, R_OK) != 0;
    if (test) fprintf(stderr, "[ios] no game data in Documents/dump/modules: the tests\n");
    for (int i = 1; i < argc; i++) if (!strcmp(argv[i], "--ios-test")) test = 1;
    if (test) {
        run_tests(argv);
        for (;;) SDL_WaitEventTimeout(NULL, 100);
    }
    rt_ios_space("before the game");
    return ssbu_main(argc, argv);
}

/* The same from the launcher's Play (play.m), on the main thread with UIKit running: no SDL_RunApp, which would start UIKit. */
__attribute__((visibility("default"))) int ssbu_ios_start(void (*let_go)(void)) {
    static char *argv[] = {"SmashTest", "--status", "10", "--online", NULL};   /* (--online: as the other systems' launchers start it) */
    rt_ios_folder();
    fprintf(stderr, "[ios] started by the launcher, %.0f MB allowed\n", os_proc_available_memory() / 1048576.0);
    rt_ios_space("with the launcher");
    let_go();
    step("stacks", rt_ios_stacks());
    step("address-window", rt_guest_window());
    SDL_SetMainReady();
    SDL_SetiOSEventPump(true);
    return app_main(4, argv);
}

int main(int argc, char **argv) {
    rt_ios_folder();
    NSOperatingSystemVersion v = NSProcessInfo.processInfo.operatingSystemVersion;
    fprintf(stderr, "[ios] OpenSmash iPad test, iPadOS %ld.%ld.%ld, %.0f MB allowed\n", (long)v.majorVersion, (long)v.minorVersion, (long)v.patchVersion,
            os_proc_available_memory() / 1048576.0);
    step("stacks", rt_ios_stacks());
    step("address-window", rt_guest_window());   /* (now, before UIKit and Metal can take any of it) */
    return SDL_RunApp(argc, argv, app_main, NULL);
}
