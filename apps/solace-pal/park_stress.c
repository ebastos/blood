/*
 * Contended Park/Wake stress for Blood's Solace pthread condvar shim.
 *
 * Four pthreads park on one wait word for 512 generations. The main thread
 * publishes each generation only after every worker has arrived, then wakes all
 * waiters. A separate timed wait checks that the timeout path returns without a
 * wake. The shim re-checks the word under its slot mutex, so this also exercises
 * the no-lost-wake handshake under contention.
 */
typedef unsigned long usize;
typedef long long ll64;

void __blood_solace_park_wait(usize addr, unsigned int expected);
int __blood_solace_park_wait_timeout(usize addr, unsigned int expected,
                                     usize timeout_ns);
void __blood_solace_park_wake(usize addr, int count);
int pthread_create(usize *thread, const void *attr,
                   void *(*start)(void *), void *arg);
int pthread_join(usize thread, void **value);
int sched_yield(void);
ll64 real_time_clock_usecs(void);

#define PARK_WORKERS 4
#define PARK_ROUNDS 512

static volatile unsigned g_park_generation;
static volatile int g_park_ready[PARK_ROUNDS + 1];
static volatile int g_park_failed;

static void *park_worker(void *arg) {
    (void)arg;
    unsigned seen = 0;
    for (unsigned round = 0; round < PARK_ROUNDS; round++) {
        __sync_fetch_and_add(&g_park_ready[round], 1);
        __blood_solace_park_wait((usize)&g_park_generation, seen);
        if (g_park_generation != seen + 1) {
            g_park_failed = 1;
            return 0;
        }
        seen++;
    }
    return 0;
}

int solace_run_park_stress(void) {
    usize threads[PARK_WORKERS];
    g_park_generation = 0;
    g_park_failed = 0;
    for (unsigned i = 0; i <= PARK_ROUNDS; i++) g_park_ready[i] = 0;
    for (usize i = 0; i < PARK_WORKERS; i++) {
        int rc = pthread_create(&threads[i], 0, park_worker, 0);
        if (rc != 0) return 20;
    }
    for (unsigned round = 0; round < PARK_ROUNDS; round++) {
        usize spins = 0;
        while (g_park_ready[round] != PARK_WORKERS) {
            if (g_park_failed) return 21;
            if (++spins > 100000000ul) return 22;
            sched_yield();
        }
        __sync_lock_test_and_set(&g_park_generation, round + 1);
        __blood_solace_park_wake((usize)&g_park_generation, 0x7fffffff);
    }
    for (usize i = 0; i < PARK_WORKERS; i++) {
        if (pthread_join(threads[i], 0) != 0) return 23;
    }
    if (g_park_failed) return 24;

    static volatile unsigned timeout_word = 7;
    ll64 before = real_time_clock_usecs();
    int timeout_rc = __blood_solace_park_wait_timeout((usize)&timeout_word, 7, 2000000ul);
    ll64 elapsed = real_time_clock_usecs() - before;
    if (timeout_rc == 0) return 27;
    if (elapsed < 1000) return 25;
    if (timeout_word != 7) return 26;
    return 0;
}
