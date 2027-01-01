/* SPDX-License-Identifier: GPL-3.0-or-later
 * A stand-in for the game's OpenSmashRuntime.framework (runtime/ios/play.m, which has the same function), to link the launcher with and
 * to try it alone; the game's own takes its place in the app later. It holds the same addresses from before .NET starts, and writes to
 * Documents/launcher-test.txt whether it got them and how much is left: at the start, and again when Play is pressed. */
#include <mach/mach.h>
#include <os/proc.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>

/* (<mach/mach_vm.h> is not in the iPad's SDK; the functions are in its libSystem) */
kern_return_t mach_vm_region(vm_map_read_t, mach_vm_address_t *, mach_vm_size_t *, vm_region_flavor_t, vm_region_info_t, mach_msg_type_number_t *, mach_port_t *);
kern_return_t mach_vm_map(vm_map_t, mach_vm_address_t *, mach_vm_size_t, mach_vm_offset_t, int, mem_entry_name_port_t, memory_object_offset_t, boolean_t, vm_prot_t, vm_prot_t, vm_inherit_t);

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
    int low = take(0x7000000000ull, 4ull << 30), window = take(0x7100000000ull, 0x7FFFFF0000ull - 0x7100000000ull);
    snprintf(line, sizeof line, "STEP low-addresses %s (%d)  STEP address-window %s (%d)", low ? "FAIL" : "PASS", low, window ? "FAIL" : "PASS", window);
    say("a", line);
}

/* 99: there is no game here. (The game's own returns 0 and starts once the launcher is back in the run loop.) */
__attribute__((visibility("default"))) int opensmash_play_game(const char *documents, const char *environment) {
    char line[200];
    int lines = 0;
    for (const char *p = environment ? environment : ""; *p; p++) lines += *p == '\n';
    snprintf(line, sizeof line, "STEP play %s, %d variables", pthread_main_np() && documents && *documents ? "PASS" : "FAIL", lines);
    say("a", line);
    return 99;
}
