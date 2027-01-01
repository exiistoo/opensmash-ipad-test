/* SPDX-License-Identifier: GPL-3.0-or-later
 * The small library that is linked to the launcher, and so there before .NET. It keeps the addresses that the game needs: its library
 * (1 GB) and stacks from 0x7000000000, the guest's from 0x7100000000. Play gives them back and loads the game's library at once.
 * Documents/launcher-test.txt says whether it got them, and how much is left at the start and when Play is pressed. */
#include "opensmash_play.h"
#include <crt_externs.h>
#include <dlfcn.h>
#include <mach/mach.h>
#include <os/proc.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

/* (<mach/mach_vm.h> is not in the iPad's SDK; the functions are in its libSystem) */
kern_return_t mach_vm_region(vm_map_read_t, mach_vm_address_t *, mach_vm_size_t *, vm_region_flavor_t, vm_region_info_t, mach_msg_type_number_t *, mach_port_t *);
kern_return_t mach_vm_map(vm_map_t, mach_vm_address_t *, mach_vm_size_t, mach_vm_offset_t, int, mem_entry_name_port_t, memory_object_offset_t, boolean_t, vm_prot_t, vm_prot_t, vm_inherit_t);
kern_return_t mach_vm_deallocate(vm_map_t, mach_vm_address_t, mach_vm_size_t);

#define LOW 0x7000000000ull
#define LOW_SIZE (4ull << 30)
#define GUEST 0x7100000000ull
#define GUEST_SIZE (0x7FFFFF0000ull - GUEST)

static int low, guest;   /* (kept) */

static void say(const char *mode, const char *what) {
    char path[1100];
    const char *home = getenv("HOME");
    snprintf(path, sizeof path, "%s/Documents/launcher-test.txt", home ? home : "");
    FILE *f = fopen(path, mode);
    if (!f) return;
    mach_vm_address_t a = 0x100000000ull, end = 0x1000000000ull, last = a;
    unsigned long long total = 0, most = 0;
    while (last < end) {
        mach_vm_size_t size = 0;
        vm_region_basic_info_data_64_t vi;
        mach_msg_type_number_t count = VM_REGION_BASIC_INFO_COUNT_64;
        mach_port_t object;
        if (mach_vm_region(mach_task_self(), &a, &size, VM_REGION_BASIC_INFO_64, (vm_region_info_t)&vi, &count, &object) != KERN_SUCCESS || a > end) a = end;
        if (a > last) { total += a - last; if (a - last > most) most = a - last; }
        last = a += size;
        if (!size) break;
    }
    fprintf(f, "%s: %llu MB of ordinary addresses free, %llu MB in one piece; %.0f MB of memory still allowed\n", what, total >> 20, most >> 20, os_proc_available_memory() / 1048576.0);
    fclose(f);
}

static int take(mach_vm_address_t at, mach_vm_size_t size) {
    return mach_vm_map(mach_task_self(), &at, size, 0, VM_FLAGS_FIXED, MEMORY_OBJECT_NULL, 0, FALSE, VM_PROT_NONE, VM_PROT_READ | VM_PROT_WRITE, VM_INHERIT_DEFAULT);
}

__attribute__((constructor)) static void first(void) {
    char line[200];
    say("w", "before the addresses are taken");
    int a = take(LOW, LOW_SIZE), b = take(GUEST, GUEST_SIZE);
    low = !a, guest = !b;
    snprintf(line, sizeof line, "STEP low-addresses %s (%d)  STEP address-window %s (%d)", a ? "FAIL" : "PASS", a, b ? "FAIL" : "PASS", b);
    say("a", line);
}

int opensmash_play_game(const char *documents, const char *arguments, const char *environment) {
    char line[1500], *argv[34];
    int argc = 1, lines = 0;
    argv[0] = (*_NSGetArgv())[0];
    for (char *next = strdup(arguments ? arguments : ""), *word; (word = strsep(&next, "\n")) && argc < 32;) if (*word) argv[argc++] = word;
    argv[argc] = NULL;
    for (char *next = strdup(environment ? environment : ""), *word; (word = strsep(&next, "\n"));) {
        char *eq = strchr(word, '=');
        if (!eq || eq == word) continue;
        *eq = 0;
        setenv(word, eq + 1, 1);
        lines++;
    }
    int there = documents && !chdir(documents);
    snprintf(line, sizeof line, "STEP play %s, %d words, %d variables", pthread_main_np() && there ? "PASS" : "FAIL", argc - 1, lines);
    say("a", line);
    char **kept = malloc((size_t)(argc + 1) * sizeof *kept);
    memcpy(kept, argv, (size_t)(argc + 1) * sizeof *kept);
    *_NSGetArgc() = argc;      /* (the runtime's constructors look for --online there) */
    *_NSGetArgv() = kept;

    char path[1200];
    snprintf(path, sizeof path, "%.*s/Frameworks/OpenSmashRuntime.framework/OpenSmashRuntime", (int)(strrchr(argv[0], '/') ? strrchr(argv[0], '/') - argv[0] : 0), argv[0]);
    if (access(path, R_OK)) { say("a", "STEP game SKIPPED: no OpenSmashRuntime.framework in this app"); return 99; }
    if (low) mach_vm_deallocate(mach_task_self(), LOW, LOW_SIZE);
    if (guest) mach_vm_deallocate(mach_task_self(), GUEST, GUEST_SIZE);
    low = guest = 0;
    void *lib = dlopen(path, RTLD_NOW | RTLD_GLOBAL);
    int (*game)(int, char **) = lib ? (int (*)(int, char **))dlsym(lib, "opensmash_game") : NULL;
    if (!game) { snprintf(line, sizeof line, "STEP game FAIL: %.1300s", dlerror()); say("a", line); return 98; }
    say("a", "STEP game PASS: loaded");
    return game(argc, kept);
}
