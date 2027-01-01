/* Thread stacks for iPadOS. An app without extended addressing has only a gigabyte or two of ordinary address space left
 * beside the game's library, and the game's threads ask for 256 MiB of stack each (kernel.c HOST_STACK). Of the 4 GiB just
 * below the guest window, the system puts the game's library (1 GB in one piece, which fits nowhere else) in the lower half;
 * the big stacks live in the upper one, from 0x7080000000:
 * 512 places of 4 MiB, eight for a thread, one for a fiber, with a guard page at the foot of each stack. A place is used again once its thread is really gone (its
 * Mach port is dead: a thread still runs on its stack while it ends). */
#include <errno.h>
#include <mach/mach.h>
#include <mach/mach_error.h>
#include <mach/mach_vm.h>
#include <os/proc.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <sys/mman.h>

#define AT 0x7080000000ull
#define PLACE (4ull << 20)
#define PLACES 512
#define THREAD_PLACES 8
#define GUARD 16384ull
#define MAIN_PLACES 32   /* (the game's first thread: 128 MiB) */

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_key_t key;
static enum { FREE, TAKEN, ENDING, MORE } state[PLACES];   /* MORE: a part of the place before it */
static mach_port_t port[PLACES];
static int ready;

static void ending(void *place) {   /* (on the thread, as it ends) */
    int i = (int)(intptr_t)place - 1;
    pthread_mutex_lock(&lock);
    port[i] = mach_thread_self();   /* (a reference of ours, which outlives the thread) */
    state[i] = ENDING;
    pthread_mutex_unlock(&lock);
}

static void give(int i);

static void collect(void) {
    for (int i = 0; i < PLACES; i++) {
        mach_port_type_t type;
        if (state[i] != ENDING) continue;
        if (mach_port_type(mach_task_self(), port[i], &type) == KERN_SUCCESS && !(type & MACH_PORT_TYPE_DEAD_NAME)) continue;
        mach_port_deallocate(mach_task_self(), port[i]);
        give(i);
    }
}

/* The places reserved: first thing in main, before anything of the system's settles there (Metal or SDL does).
 * Only mach_vm_map may put something up here; over what it made, mmap may too. */
int rt_ios_stacks(void) {
    mach_vm_address_t a = AT;
    if (ready) return ready > 0;
    kern_return_t kr = mach_vm_map(mach_task_self(), &a, PLACES * PLACE, 0, VM_FLAGS_FIXED, MEMORY_OBJECT_NULL, 0, FALSE, VM_PROT_NONE,
                                   VM_PROT_READ | VM_PROT_WRITE, VM_INHERIT_DEFAULT);
    ready = kr != KERN_SUCCESS || pthread_key_create(&key, ending) ? -1 : 1;
    if (kr != KERN_SUCCESS) {
        fprintf(stderr, "[ios] the stacks' place: %s; there already:", mach_error_string(kr));
        for (int n = 0; n < 12; n++) {
            mach_vm_size_t size = 0;
            vm_region_basic_info_data_64_t vi;
            mach_msg_type_number_t count = VM_REGION_BASIC_INFO_COUNT_64;
            mach_port_t object;
            if (mach_vm_region(mach_task_self(), &a, &size, VM_REGION_BASIC_INFO_64, (vm_region_info_t)&vi, &count, &object) != KERN_SUCCESS || a >= AT + PLACES * PLACE) break;
            fprintf(stderr, " %#llx+%#llx", a, size);
            a += size;
        }
        fprintf(stderr, "\n");
    }
    return ready > 0;
}

/* (lock held) n places in a row with fresh pages, or -1. */
static int take(int n) {
    int at = -1;
    if (!ready) rt_ios_stacks();
    if (ready < 0) return -1;
    collect();
    for (int i = 0, run = 0; i < PLACES && at < 0; i++) {
        run = state[i] == FREE ? run + 1 : 0;
        if (run == n) at = i - n + 1;
    }
    if (at < 0) return -1;
    void *p = (void *)(uintptr_t)(AT + at * PLACE);
    if (mmap(p, n * PLACE, PROT_READ | PROT_WRITE, MAP_FIXED | MAP_PRIVATE | MAP_ANON, -1, 0) == MAP_FAILED) { perror("[ios] stack"); return -1; }   /* (the last one's pages go) */
    mprotect(p, GUARD, PROT_NONE);
    state[at] = TAKEN;
    for (int k = 1; k < n; k++) state[at + k] = MORE;
    return at;
}

static void give(int i) {   /* (lock held) */
    state[i] = FREE;
    for (int k = i + 1; k < PLACES && state[k] == MORE; k++) state[k] = FREE;
}

/* A fiber's stack (macos/fiber.c): its foot, guard page and all, and its size. An ordinary 1 MB one when no place is left. */
void *rt_ios_fiber_stack(size_t *size) {
    pthread_mutex_lock(&lock);
    int at = take(1);
    pthread_mutex_unlock(&lock);
    *size = at >= 0 ? PLACE : 1u << 20;
    if (at >= 0) return (void *)(uintptr_t)(AT + at * PLACE);
    void *p = mmap(NULL, *size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);
    if (p != MAP_FAILED) mprotect(p, GUARD, PROT_NONE);
    return p;
}

void rt_ios_fiber_stack_free(void *p, size_t size) {
    uint64_t a = (uintptr_t)p;
    if (a < AT || a >= AT + PLACES * PLACE) { munmap(p, size); return; }
    mmap(p, size, PROT_NONE, MAP_FIXED | MAP_PRIVATE | MAP_ANON, -1, 0);   /* (its memory goes now) */
    pthread_mutex_lock(&lock);
    give((int)((a - AT) / PLACE));
    pthread_mutex_unlock(&lock);
}

/* A place for a stack of `size` bytes asked for, set in the attributes. Returns it (rt_ios_stack_mine, rt_ios_stack_drop), or 0
 * for an ordinary stack: a small one, or no place left. */
int rt_ios_stack(pthread_attr_t *a, size_t size) {
    if (size <= 16u << 20) return 0;
    int n = size >= 512u << 20 ? MAIN_PLACES : THREAD_PLACES;
    pthread_mutex_lock(&lock);
    int at = take(n);
    if (at >= 0 && pthread_attr_setstack(a, (char *)(uintptr_t)(AT + at * PLACE) + GUARD, n * PLACE - GUARD)) { give(at); at = -1; }
    pthread_mutex_unlock(&lock);
    if (at < 0) fprintf(stderr, "[ios] no place for a %zu MB stack: an ordinary one of 8 MB\n", size >> 20);
    if (at < 0) pthread_attr_setstacksize(a, 8u << 20);
    return at + 1;
}

void rt_ios_stack_mine(int place) { if (place) pthread_setspecific(key, (void *)(intptr_t)place); }

void rt_ios_stack_drop(int place) {   /* (its thread never started) */
    if (!place) return;
    pthread_mutex_lock(&lock);
    give(place - 1);
    pthread_mutex_unlock(&lock);
}

/* How much ordinary address space is left: for the log. */
void rt_ios_space(const char *when) {
    mach_vm_address_t a = 0x100000000ull, end = 0x1000000000ull, last = a;
    uint64_t total = 0, most = 0;
    int used = 0;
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
    pthread_mutex_lock(&lock);
    for (int i = 0; i < PLACES; i++) used += state[i] != FREE;
    pthread_mutex_unlock(&lock);
    fprintf(stderr, "[ios] address space %s: %llu MB free, %llu MB in one piece; %d of %d stack places used; %.0f MB of memory still allowed\n", when,
            total >> 20, most >> 20, used, PLACES, os_proc_available_memory() / 1048576.0);
}
