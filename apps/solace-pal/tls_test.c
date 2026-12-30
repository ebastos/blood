/*
 * B2 two-thread TLS test hooks for `solace-x64` (used by apps/solace-pal).
 *
 * `solace_run_tls_threads` spawns two pthreads that (a) check the shim's
 * `__emutls_get_address` gives distinct blocks to distinct threads for one
 * synthetic control object, and (b) call Blood's `solace_thread_body` (an
 * `@c_fn` export) so the emitted thread-local runtime roots (arena,
 * allocator counters) run on both threads and must stay per-thread.
 */
typedef unsigned long usize;
typedef long long ll64;

extern unsigned long solace_thread_body(unsigned long id);
extern void *__emutls_get_address(void *control);

/* Same 32-byte control block layout as `solace_abi.c` (clang `-femulated-tls`). */
struct __blood_emutls_control {
    unsigned long size;
    unsigned long align;
    void *address;
    const void *init_image;
};

int pthread_create(unsigned long *thread, const void *attr,
                   void *(*start)(void *), void *arg);
int pthread_join(unsigned long thread, void **value);
int sched_yield(void);

/* ------------------------------------------------------------------ */
/* B2 two-thread TLS test hooks                                         */
/* ------------------------------------------------------------------ */

static volatile int g_thread_ok[2];
static volatile long g_tls_seen[2];

void solace_thread_report(int id, int ok) {
    if (id >= 0 && id < 2) g_thread_ok[id] = ok != 0 ? 1 : -1;
}

static struct __blood_emutls_control g_test_control = {8, 8, 0, 0};

static void *thread_trampoline(void *arg) {
    long id = (long)arg;
    /* One synthetic control object must give each thread its own block. */
    long *slot = (long *)__emutls_get_address(&g_test_control);
    if (slot == 0) {
        g_thread_ok[id] = -1;
        return 0;
    }
    *slot = 1000 + id;
    for (int i = 0; i < 50; i++) sched_yield();
    g_tls_seen[id] = *slot;
    /* Run Blood runtime code on this thread: the emitted thread-local roots
     * (arena base/watermark, heap-budget counters) go through
     * `__emutls_get_address` too. `solace_thread_body` reports via
     * `solace_thread_report`. */
    unsigned long ok = solace_thread_body((unsigned long)id);
    if (ok == 0) g_thread_ok[id] = -1;
    return 0;
}

int solace_yield_now(void) { return sched_yield(); }

int solace_run_tls_threads(void) {
    unsigned long tid[2];
    g_thread_ok[0] = 0;
    g_thread_ok[1] = 0;
    g_tls_seen[0] = -1;
    g_tls_seen[1] = -1;
    for (long i = 0; i < 2; i++) {
        if (pthread_create(&tid[i], 0, thread_trampoline, (void *)i) != 0)
            return 10;
    }
    for (long i = 0; i < 2; i++) pthread_join(tid[i], 0);
    /* Main thread's block for the same control must be its own and untouched. */
    long *mslot = (long *)__emutls_get_address(&g_test_control);
    if (mslot == 0) return 11;
    if (*mslot == 1000 || *mslot == 1001) return 12;
    if (g_tls_seen[0] != 1000 || g_tls_seen[1] != 1001) return 13;
    if (g_thread_ok[0] != 1 || g_thread_ok[1] != 1) return 14;
    return 0;
}
