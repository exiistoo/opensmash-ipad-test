/* SPDX-License-Identifier: GPL-3.0-or-later
 * OpenSmashRuntime.framework: what the launcher's program links with. The launcher is a .NET program in the same process, and the game
 * needs fixed addresses, so this small library holds them from before .NET starts. The runtime itself (ssbu_runtime.dylib) is loaded
 * when Play is pressed and not before: its constructors read the settings files and the environment, which the launcher writes. */
#import <Foundation/Foundation.h>
#include <dlfcn.h>
#include <mach/mach.h>
#include <mach/mach_vm.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* (0x7000000000: where the system puts the game's library, and the stacks: stacks.c; then the guest window: macos/memory.c) */
static struct { mach_vm_address_t at; mach_vm_size_t size; int held; } place[] = {
    {0x7000000000ull, 2ull << 30, 0}, {0x7080000000ull, 2ull << 30, 0}, {0x7100000000ull, 0x7FFFFF0000ull - 0x7100000000ull, 0}};

__attribute__((constructor)) static void hold(void) {
    for (int i = 0; i < 3; i++) {
        mach_vm_address_t a = place[i].at;
        place[i].held = mach_vm_map(mach_task_self(), &a, place[i].size, 0, VM_FLAGS_FIXED, MEMORY_OBJECT_NULL, 0, FALSE, VM_PROT_NONE,
                                    VM_PROT_READ | VM_PROT_WRITE, VM_INHERIT_DEFAULT) == KERN_SUCCESS;
    }
}

static void let_go(void) {   /* (only what is ours; the runtime takes its part again at once) */
    for (int i = 0; i < 3; i++) {
        fprintf(stderr, "[ios] %#llx %s\n", place[i].at, place[i].held ? "was held for the game" : "was NOT free before the launcher started");
        if (place[i].held) mach_vm_deallocate(mach_task_self(), place[i].at, place[i].size);
        place[i].held = 0;
    }
}

/* Called once, on the main thread, with UIKit running. 0: the game starts as soon as the caller is back in the run loop, and the process
 * ends with it. Not from here: .NET calls this from a block of the main queue, which would run no other block until the game ended, and
 * game controllers and the keyboard's alert need them. Another number: the runtime could not be loaded (Documents/log-start.txt). */
__attribute__((visibility("default"))) int opensmash_play_game(const char *documents, const char *environment) {
    (void)documents;   /* (the runtime finds it itself) */
    char *lines = strdup(environment ? environment : ""), *rest = lines, *line;
    while ((line = strsep(&rest, "\n"))) {
        char *eq = strchr(line, '=');
        if (!eq || eq == line) continue;
        *eq = 0;
        setenv(line, eq + 1, 1);
    }
    free(lines);
    NSString *path = [NSBundle.mainBundle.bundlePath stringByAppendingPathComponent:@"Frameworks/ssbu_runtime.dylib"];
    void *lib = dlopen(path.fileSystemRepresentation, RTLD_NOW | RTLD_LOCAL);
    int (*start)(void (*)(void)) = lib ? (int (*)(void (*)(void)))dlsym(lib, "ssbu_ios_start") : NULL;
    if (!start) {
        NSString *why = [NSString stringWithUTF8String:dlerror() ?: "no start in it"];
        [why writeToFile:[NSHomeDirectory() stringByAppendingPathComponent:@"Documents/log-start.txt"] atomically:YES encoding:NSUTF8StringEncoding error:NULL];
        return 1;
    }
    CFRunLoopPerformBlock(CFRunLoopGetMain(), kCFRunLoopDefaultMode, ^{ exit(start(let_go)); });
    CFRunLoopWakeUp(CFRunLoopGetMain());
    return 0;
}
