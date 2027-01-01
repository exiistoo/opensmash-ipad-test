/* OpenSmash's memory layout on an iPad: the runtime's own memory code (runtime/macos/memory.c) at the guest places of
 * runtime/host.h, with no game. Each line of the report is a check. */
#include <mach/mach_vm.h>
#include <os/proc.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <sys/sysctl.h>
#include <sys/ucontext.h>
#include <windows.h>
#include "host.h"
#include "rt_marks.h"
#include "layouttest.h"

int rt_marks_on = 1;
u8 rt_held[1u << 16];
volatile int rt_held_any;
int rt_ww_fault(void *address);
int rt_marks_map(u64 at, u64 size);

static __thread DWORD last_error;
void SetLastError(DWORD e) { last_error = e; }
DWORD GetLastError(void) { return last_error; }
DWORD rt_win32_error(int e) { (void)e; return ERROR_INVALID_PARAMETER; }

static int failed;
static void check(int ok, const char *fmt, ...) {
    char s[400];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(s, sizeof s, fmt, ap);
    va_end(ap);
    if (!ok) failed++;
    lt_line("%s  %s", ok ? "PASS" : "FAIL", s);
}

static volatile int faults, bad_faults;
static struct sigaction before_segv, before_bus;
static void on_fault(int sig, siginfo_t *si, void *ucv) {
    ucontext_t *uc = ucv;
    int writing = uc->uc_mcontext->__es.__esr >> 6 & 1;
    if (writing && rt_ww_fault((void *)(uintptr_t)uc->uc_mcontext->__es.__far)) { faults++; return; }
    bad_faults++;
    sigaction(sig, sig == SIGSEGV ? &before_segv : &before_bus, NULL);   /* (and the access is made again: a crash, with a report) */
    (void)si;
}

/* What is mapped from `lo` on, and the largest gaps there. */
static void map_report(const char *when, u64 lo, u64 hi, int list) {
    u64 at = lo, biggest = 0, where = 0, used = 0;
    int n = 0;
    while (at < hi) {
        mach_vm_address_t a = at;
        mach_vm_size_t size = 0;
        vm_region_basic_info_data_64_t vi;
        mach_msg_type_number_t count = VM_REGION_BASIC_INFO_COUNT_64;
        mach_port_t object = MACH_PORT_NULL;
        int got = mach_vm_region(mach_task_self(), &a, &size, VM_REGION_BASIC_INFO_64, (vm_region_info_t)&vi, &count, &object) == KERN_SUCCESS;
        if (!got || a > hi) a = hi;
        if (a > at && a - at > biggest) { biggest = a - at; where = at; }
        if (!got || a >= hi) break;
        if (list && n < 12) lt_line("      used %#llx + %llu KB, protection %d", a, size >> 10, vi.protection);
        n++;
        used += size;
        at = a + size;
    }
    lt_line("INFO  %s: [%#llx, %#llx) has %d regions, %llu MB used, largest gap %llu MB at %#llx", when, lo, hi, n, used >> 20, biggest >> 20, where);
}

int lt_run(void) {
    char model[64] = "", os[64] = "";
    size_t n = sizeof model;
    sysctlbyname("hw.machine", model, &n, NULL, 0);
    n = sizeof os;
    sysctlbyname("kern.osversion", os, &n, NULL, 0);
    u64 ram = 0;
    n = sizeof ram;
    sysctlbyname("hw.memsize", &ram, &n, NULL, 0);
    task_vm_info_data_t ti;
    mach_msg_type_number_t c = TASK_VM_INFO_COUNT;
    memset(&ti, 0, sizeof ti);
    task_info(mach_task_self(), TASK_VM_INFO, (task_info_t)&ti, &c);
    lt_line("INFO  %s, build %s, %llu MB of memory, this app may use %llu MB", model, os, ram >> 20, (u64)os_proc_available_memory() >> 20);
    check(ti.max_address >= 0x8000000000ull, "addresses go up to %#llx", (u64)ti.max_address);
    map_report("low", 0x100000000ull, 0x1000000000ull, 0);
    map_report("high, before", 0x7000000000ull, 0x8000000000ull, 1);

    sigaction(SIGSEGV, NULL, &before_segv);
    sigaction(SIGBUS, NULL, &before_bus);
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_sigaction = on_fault;
    sa.sa_flags = SA_SIGINFO | SA_ONSTACK | SA_NODEFER;
    sigaction(SIGSEGV, &sa, NULL);
    sigaction(SIGBUS, &sa, NULL);

    int window = rt_guest_window();
    check(window, "the guest's whole window is reserved");
    if (!window) return failed;

    static const struct { const char *name; u64 at, size; } places[] = {
        {"modules", 0x7100000000ull, 0x8000000}, {"fighter modules", 0x7200000000ull, 0x80000000}, {"native functions", NATIVE_BASE, 0x100000},
        {"heap", HEAP_BASE, HEAP_LIMIT}, {"stacks", STACK_BASE, STACK_SIZE}, {"thread-local regions", KERNEL_BASE, 0x1000000}, {"fonts", SHARED_BASE, 0x1200000}};
    for (unsigned i = 0; i < sizeof places / sizeof *places; i++)
        check(VirtualAlloc(G2V(places[i].at), places[i].size, MEM_RESERVE, PAGE_READWRITE) == G2V(places[i].at), "%s at %#llx, %llu MB", places[i].name, places[i].at, places[i].size >> 20);
    int alias = VirtualAlloc(G2V(ALIAS_BASE), ALIAS_SIZE, MEM_RESERVE | MEM_WRITE_WATCH, PAGE_READWRITE) == G2V(ALIAS_BASE);
    check(alias, "the large area at %#llx, %llu MB, with the write watch", ALIAS_BASE, ALIAS_SIZE >> 20);
    int marks = rt_marks_map(RT_MARK_TABLE, RT_MARK_TABLE_BYTES);
    check(marks, "the store marks' table at %#llx, %llu MB", (u64)RT_MARK_TABLE, (u64)RT_MARK_TABLE_BYTES >> 20);

    /* the heap, as much as the game takes at most, written and read back */
    u64 heap = 1ull << 30;
    int ok = VirtualAlloc(G2V(HEAP_BASE), heap, MEM_COMMIT, PAGE_READWRITE) != NULL;
    if (ok) {
        for (u64 g = 0; g < heap; g += 0x4000) st64(HEAP_BASE + g, g ^ 0x5A5A);
        for (u64 g = 0; g < heap && ok; g += 0x4000) ok = ld64(HEAP_BASE + g) == (g ^ 0x5A5A);
    }
    check(ok, "1 GB of heap written and read back (%llu MB still to use)", (u64)os_proc_available_memory() >> 20);

    /* the write watch: the fault of a first write, and what it reports */
    if (alias) {
        u64 size = 64ull << 20, at = ALIAS_BASE + 0x10000000ull;
        ok = VirtualAlloc(G2V(at), size, MEM_COMMIT, PAGE_READWRITE) != NULL;
        check(ok, "64 MB of the large area committed");
        if (ok) {
            int f0 = faults;
            for (int i = 0; i < 100; i++) st32(at + (u64)i * 0x8000, 7);
            void *pages[1000];
            ULONG_PTR count = 1000;
            ULONG gran = 0;
            UINT r = GetWriteWatch(WRITE_WATCH_FLAG_RESET, G2V(at), size, pages, &count, &gran);
            check(faults - f0 == 100 && !r && count == 400, "100 first writes: %d faults taken, %llu pages reported (400 due)", faults - f0, (u64)count);
            f0 = faults;
            st32(at, 8);
            st32(at, 9);
            count = 1000;
            GetWriteWatch(0, G2V(at), size, pages, &count, &gran);
            check(faults - f0 == 1 && count == 4, "after a reset: %d fault, %llu pages (1 and 4 due)", faults - f0, (u64)count);
            u64 t0 = clock_gettime_nsec_np(CLOCK_UPTIME_RAW);
            f0 = faults;
            for (u64 g = 32ull << 20; g < size; g += 0x4000) st32(at + g, 1);
            u64 t = clock_gettime_nsec_np(CLOCK_UPTIME_RAW) - t0;
            lt_line("INFO  a watched first write takes %llu ns (%d of them)", faults > f0 ? t / (u64)(faults - f0) : 0, faults - f0);
        }
        /* its far end */
        at = ALIAS_BASE + ALIAS_SIZE - 0x10000;
        ok = VirtualAlloc(G2V(at), 0x10000, MEM_COMMIT, PAGE_READWRITE) != NULL;
        if (ok) { st64(at + 0xFFF8, 42); ok = ld64(at + 0xFFF8) == 42; }
        check(ok, "the last page of the large area works (%#llx)", at);
    }
    if (marks) {
        /* (st64 marks too, and the heap was written every 16 KB from its start: the places here lie between those) */
        u64 near = HEAP_BASE + 0x123456, far = ALIAS_BASE + ALIAS_SIZE - 0x2008, by_store = HEAP_BASE + 0x40002000, none = HEAP_BASE + 0x2000;
        int clear = !*RT_MARK_OF(near) && !*RT_MARK_OF(far) && !*RT_MARK_OF(by_store) && !*RT_MARK_OF(none);
        rt_wrote(near, 4);
        rt_wrote(far, 8);
        VirtualAlloc(G2V(HEAP_BASE + 0x40000000), 0x4000, MEM_COMMIT, PAGE_READWRITE);
        st64(by_store, 1);
        check(clear, "no store marks before the writes");
        check(*RT_MARK_OF(near) == 1 && *RT_MARK_OF(far) == 1 && *RT_MARK_OF(by_store) == 1, "store marks are set by the runtime's writes (%d, %d) and the game's (%d)", *RT_MARK_OF(near), *RT_MARK_OF(far), *RT_MARK_OF(by_store));
        check(!*RT_MARK_OF(none), "and nowhere else");
    }
    /* decommitted memory reads as zeros when it comes back */
    VirtualFree((void *)G2V(HEAP_BASE), heap, MEM_DECOMMIT);
    ok = VirtualAlloc(G2V(HEAP_BASE), heap, MEM_COMMIT, PAGE_READWRITE) != NULL && !ld64(HEAP_BASE + 0x4000);
    check(ok, "heap given back and taken again is empty");

    check(lt_metal(G2V(ALIAS_BASE + 0x10000000ull), 16u << 20), "data from the large area goes through the graphics chip and back");
    map_report("high, after", 0x7000000000ull, 0x8000000000ull, 0);
    map_report("system's part", 0x7000000000ull, 0x7100000000ull, 0);
    check(!bad_faults, "no unexpected faults");
    return failed;
}
