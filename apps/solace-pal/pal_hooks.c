/*
 * B2b PAL smoke-test hooks for `solace-x64`: async-signal-safe counters that a
 * `@c_fn(..., signal_safe: true)` Blood handler bumps, so the signal section can
 * prove a libroot-delivered signal reached Blood code without touching TLS,
 * arena or trap paths.
 */
static volatile int g_sig_count = 0;
static volatile int g_sig_last = 0;

void solace_sig_mark(int signo) {
    g_sig_count = g_sig_count + 1;
    g_sig_last = signo;
}

int solace_sig_count(void) { return g_sig_count; }
int solace_sig_last(void) { return g_sig_last; }

