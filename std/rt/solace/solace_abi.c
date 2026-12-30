/*
 * Solace (Haiku-derived) B2b runtime shim for Blood's `solace-x64` target.
 *
 * Blood's `std.os` carries a real Solace tag (B2b), so `std`'s Solace arms
 * pass native Haiku open/fcntl/at/stat/clock constants and Haiku `struct stat`
 * layouts straight through. This shim provides only what libroot itself lacks:
 *
 *   1. `_gSharedObjectHaikuVersion` = 0x00000a01 and `_gSharedObjectHaikuABI` =
 *      0x00040000, the two runtime_loader ABI marker globals exported by the
 *      Solace link recipe.
 *   2. `__emutls_get_address` over clang's 32-byte control block
 *      `{size, align, address, init_image}`, with one block per control object
 *      per thread (owned by a pthread key destructor). Solace's runtime_loader
 *      has no TPOFF/local-exec ELF TLS, so `-femulated-tls` plus this hook is
 *      Blood's TLS story on Solace.
 *   3. `open` / `openat`: both route through `solace_open_at(dfd, path, flags,
 *      perms)` (`open` passes `dfd = -100`, Haiku `AT_FDCWD`). Checks `path ==
 *      NULL` (`B_BAD_ADDRESS`), applies libroot's `__gUmask` when `O_CREAT` is
 *      set, and tries `_kern_open_dir` only for plain read-only opens (never
 *      for `O_WRONLY`/`O_RDWR`/`O_CREAT`/`O_EXCL`/`O_TRUNC`, so
 *      `O_DIRECTORY | O_WRONLY` goes to `_kern_open` and fails with
 *      `B_IS_A_DIRECTORY`). Because `_kern_open_dir` ignores flags, follows
 *      symlinks, and sets `FD_CLOEXEC` unconditionally, we enforce `O_NOFOLLOW`
 *      via `_kern_read_stat(dfd, path, 0, &st, 128)` (`B_LINK_LIMIT` on
 *      `S_IFLNK`) and clear `FD_CLOEXEC` when `O_CLOEXEC` is absent.
 *   4. `stat`/`lstat`/`fstat`/`fstatat`: thin wrappers over `_kern_read_stat`
 *      writing exactly 128 bytes (never touching bytes past Haiku's 128-byte
 *      `struct stat`). Libroot's own `fcntl` and `clock_gettime` are NOT
 *      overridden so 64-bit `struct flock *` / `F_DUPFD` / CPU clocks work
 *      natively.
 *   5. `syscall(SYS_getdents64 = 217)`: variadic `syscall(long number, ...)`
 *      packing Linux `dirent64` records from `_kern_read_dir` (Haiku `dirent`
 *      has no `d_type`; entries report `DT_UNKNOWN`). All other numbers fail
 *      with `-1` and `ENOSYS` (`-2147454967`).
 *   6. `__errno_location` -> `_errnop`.
 *   7. Park/wake: `__blood_solace_park_wait` /
 *      `__blood_solace_park_wait_timeout` (returns `int`: `0` woken, non-zero
 *      timed out) / `__blood_solace_park_wake` over a 64-slot pthread
 *      mutex/cond table using C11 acquire loads and unconditional broadcast
 *      (preventing lost wakes across hash collisions).
 *   8. `getauxval` returns 0 (no auxv on Solace).
 */
unsigned int _gSharedObjectHaikuVersion = 0x00000a01u;
unsigned int _gSharedObjectHaikuABI = 0x00040000u;

typedef unsigned long usize;
typedef long long ll64;

void *malloc(usize);
void *realloc(void *, usize);
void free(void *);
int posix_memalign(void **, usize, usize);
void *memset(void *, int, usize);
int _kern_fcntl(int fd, int op, usize argument);

/* libroot entry points (headers/private/system/syscalls.h, headers/posix). */
void *dlsym(void *handle, const char *symbol);
int *_errnop(void);
long long real_time_clock_usecs(void);
int _kern_open(int fd, const char *path, int openMode, int perms);
int _kern_open_dir(int fd, const char *path);
int _kern_read_stat(int fd, const char *path, int traverseLink, void *stat,
                    usize statSize);
long _kern_read_dir(int fd, void *buffer, usize bufferSize,
                    unsigned int maxCount);
int pthread_key_create(int *key, void (*destructor)(void *));
void *pthread_getspecific(int key);
int pthread_setspecific(int key, const void *value);
/* Haiku `pthread_mutex_t` is 20 bytes by value; `pthread_cond_t` is 24 bytes
 * by value (headers/posix/sys/types.h). */
int pthread_mutex_init(void *mutex, const void *attr);
int pthread_mutex_lock(void *mutex);
int pthread_mutex_unlock(void *mutex);
int pthread_cond_init(void *cond, const void *attr);
int pthread_cond_wait(void *cond, void *mutex);
int pthread_cond_timedwait(void *cond, void *mutex, const void *abstime);
int pthread_cond_broadcast(void *cond);
int pthread_once(void *once, void (*init)(void));

/* Haiku error codes (headers/os/support/Errors.h). */
#define HAIKU_B_BAD_VALUE (-2147483643)    /* B_GENERAL_ERROR_BASE + 5 (EINVAL) */
#define HAIKU_B_BAD_ADDRESS (-2147478783)  /* B_OS_ERROR_BASE + 0x301 (EFAULT) */
#define HAIKU_B_LINK_LIMIT (-2147459060)   /* B_STORAGE_ERROR_BASE + 12 (ELOOP) */
#define HAIKU_ENOSYS (-2147454967)         /* B_POSIX_ERROR_BASE + 9 (ENOSYS) */

/* ------------------------------------------------------------------ */
/* errno / auxv                                                         */
/* ------------------------------------------------------------------ */

int *__errno_location(void) { return _errnop(); }
unsigned long getauxval(unsigned long type) { (void)type; return 0; }

/* ------------------------------------------------------------------ */
/* Emulated TLS: one block per control object per thread                */
/* ------------------------------------------------------------------ */

struct __blood_emutls_control {
    usize size;
    usize align;
    void *address; /* lazily assigned 1-based slot id; 0 = unassigned */
    const void *init_image;
};

struct emutls_table {
    usize count;
    void **blocks;
};

struct haiku_mutex {
    unsigned int flags;
    int lock;
    int unused;
    int owner;
    int owner_count;
};

struct haiku_cond {
    unsigned int flags;
    int unused;
    void *mutex;
    int waiter_count;
    int lock;
};

_Static_assert(sizeof(struct haiku_mutex) == 20, "haiku_mutex must be 20 bytes");
_Static_assert(sizeof(struct haiku_cond) == 24, "haiku_cond must be 24 bytes");

static int g_emutls_key = -1;
static struct haiku_mutex g_emutls_mutex;
static usize g_emutls_next_id = 0;

static void emutls_thread_dtor(void *value) {
    struct emutls_table *t = (struct emutls_table *)value;
    if (t == 0) return;
    for (usize i = 0; i < t->count; i++) {
        if (t->blocks[i] != 0) free(t->blocks[i]);
    }
    if (t->blocks != 0) free(t->blocks);
    free(t);
}

/* `PTHREAD_ONCE_INIT` (`headers/posix/pthread.h`: `{ -1 }`). */
static struct {
    int state;
} g_emutls_once = {-1};

static void emutls_init(void) {
    if (pthread_mutex_init(&g_emutls_mutex, 0) == 0) {
        int key = -1;
        if (pthread_key_create(&key, emutls_thread_dtor) == 0) g_emutls_key = key;
    }
}

static struct emutls_table *emutls_thread_table(int key) {
    struct emutls_table *t = (struct emutls_table *)pthread_getspecific(key);
    if (t != 0) return t;
    t = (struct emutls_table *)malloc(sizeof(struct emutls_table));
    if (t == 0) return 0;
    t->count = 8;
    t->blocks = (void **)malloc(t->count * sizeof(void *));
    if (t->blocks == 0) {
        free(t);
        return 0;
    }
    for (usize i = 0; i < t->count; i++) t->blocks[i] = 0;
    if (pthread_setspecific(key, t) != 0) {
        free(t->blocks);
        free(t);
        return 0;
    }
    return t;
}

static void *emutls_alloc_block(struct __blood_emutls_control *control) {
    usize size = control->size == 0 ? 1 : control->size;
    usize align = control->align == 0 ? 1 : control->align;
    void *block = 0;
    if (align <= 16) {
        block = malloc(size);
    } else if (posix_memalign(&block, align, size) != 0) {
        block = 0;
    }
    if (block == 0) return 0;
    if (control->init_image != 0 && control->size > 0)
        __builtin_memcpy(block, control->init_image, control->size);
    else
        memset(block, 0, size);
    return block;
}

void *__emutls_get_address(struct __blood_emutls_control *control) {
    if (pthread_once(&g_emutls_once, emutls_init) != 0) return 0;
    int key = g_emutls_key;
    if (key < 0) return 0;

    void *slot = __atomic_load_n(&control->address, __ATOMIC_ACQUIRE);
    if (slot == 0) {
        pthread_mutex_lock(&g_emutls_mutex);
        slot = __atomic_load_n(&control->address, __ATOMIC_RELAXED);
        if (slot == 0) {
            g_emutls_next_id += 1;
            slot = (void *)g_emutls_next_id;
            __atomic_store_n(&control->address, slot, __ATOMIC_RELEASE);
        }
        pthread_mutex_unlock(&g_emutls_mutex);
    }
    usize id = (usize)slot;
    struct emutls_table *t = emutls_thread_table(key);
    if (t == 0) return 0;
    if (t->count < id) {
        usize count = t->count;
        while (count < id) count *= 2;
        void **grown = (void **)realloc(t->blocks, count * sizeof(void *));
        if (grown == 0) return 0;
        for (usize i = t->count; i < count; i++) grown[i] = 0;
        t->blocks = grown;
        t->count = count;
    }
    if (t->blocks[id - 1] == 0) {
        void *block = emutls_alloc_block(control);
        if (block == 0) return 0;
        t->blocks[id - 1] = block;
    }
    return t->blocks[id - 1];
}

/* ------------------------------------------------------------------ */
/* open / openat / stat with Haiku-native arguments                     */
/* ------------------------------------------------------------------ */

/* Haiku `O_*` (headers/posix/fcntl.h) and `S_IF*` (headers/posix/sys/stat.h). */
#define HAIKU_AT_FDCWD (-100)
#define HAIKU_O_ACCMODE 3
#define HAIKU_O_CREAT 0x0200
#define HAIKU_O_EXCL 0x0100
#define HAIKU_O_TRUNC 0x0400
#define HAIKU_O_CLOEXEC 0x40
#define HAIKU_O_NOFOLLOW 0x80000
#define HAIKU_O_DIRECTORY 0x200000
#define HAIKU_S_IFMT 0170000u
#define HAIKU_S_IFLNK 0120000u

/* Haiku's 128-byte `struct stat` (headers/posix/sys/stat.h). */
struct haiku_timespec {
    ll64 sec;
    ll64 nsec;
};

struct haiku_stat {
    int st_dev;
    int pad0;
    ll64 st_ino;
    unsigned int st_mode;
    unsigned int st_nlink;
    unsigned int st_uid;
    unsigned int st_gid;
    ll64 st_size;
    int st_rdev;
    int st_blksize;
    struct haiku_timespec st_atim;
    struct haiku_timespec st_mtim;
    struct haiku_timespec st_ctim;
    struct haiku_timespec st_crtim;
    unsigned int st_type;
    unsigned int pad1;
    ll64 st_blocks;
};

_Static_assert(sizeof(struct haiku_stat) == 128, "haiku_stat must be 128 bytes");

/* Look up libroot's `__gUmask` via `dlsym(RTLD_DEFAULT, "__gUmask")` rather
 * than a direct extern data reference: in `-fno-pic -no-pie` executables LLD
 * emits `R_X86_64_COPY`, which Haiku's runtime_loader rejects with B_BAD_DATA. */
static unsigned int *g_umask_ptr = 0;

static unsigned int solace_current_umask(void) {
    unsigned int *p = __atomic_load_n(&g_umask_ptr, __ATOMIC_ACQUIRE);
    if (p == 0) {
        p = (unsigned int *)dlsym((void *)0, "__gUmask");
        if (p == 0) return 022u;
        __atomic_store_n(&g_umask_ptr, p, __ATOMIC_RELEASE);
    }
    return __atomic_load_n(p, __ATOMIC_RELAXED);
}

static int solace_open_at(int dfd, const char *path, int flags, int perms) {
    if (path == 0) {
        *_errnop() = HAIKU_B_BAD_ADDRESS;
        return -1;
    }
    if (flags & HAIKU_O_CREAT) {
        perms &= ~(int)solace_current_umask();
    }
    int rc;
    /* Only try `_kern_open_dir` for plain read-only opens so
     * `O_DIRECTORY | O_WRONLY` reaches `_kern_open` and fails with
     * `B_IS_A_DIRECTORY` (`EISDIR`). */
    int read_only_plain =
        (flags & HAIKU_O_ACCMODE) == 0 &&
        (flags & (HAIKU_O_CREAT | HAIKU_O_EXCL | HAIKU_O_TRUNC)) == 0;
    if (read_only_plain) {
        /* `_kern_open_dir` takes no flags, follows symlinks, and opens with
         * `FD_CLOEXEC` already set. Enforce `O_NOFOLLOW` via lstat first. */
        if (flags & HAIKU_O_NOFOLLOW) {
            struct haiku_stat st;
            if (_kern_read_stat(dfd, path, 0, &st, 128) == 0 &&
                (st.st_mode & HAIKU_S_IFMT) == HAIKU_S_IFLNK) {
                *_errnop() = HAIKU_B_LINK_LIMIT;
                return -1;
            }
        }
        rc = _kern_open_dir(dfd, path);
        if (rc >= 0) {
            if (!(flags & HAIKU_O_CLOEXEC)) {
                _kern_fcntl(rc, 4, 0); /* F_SETFD, clear FD_CLOEXEC */
            }
            return rc;
        }
        if (!(flags & HAIKU_O_DIRECTORY)) {
            rc = _kern_open(dfd, path, flags, perms);
        }
    } else {
        rc = _kern_open(dfd, path, flags, perms);
    }
    if (rc < 0) {
        *_errnop() = rc;
        return -1;
    }
    return rc;
}

int open(const char *path, int flags, ...) {
    int perms = 0;
    if (flags & HAIKU_O_CREAT) {
        __builtin_va_list ap;
        __builtin_va_start(ap, flags);
        perms = __builtin_va_arg(ap, int);
        __builtin_va_end(ap);
    }
    return solace_open_at(HAIKU_AT_FDCWD, path, flags, perms);
}

int openat(int dfd, const char *path, int flags, ...) {
    int perms = 0;
    if (flags & HAIKU_O_CREAT) {
        __builtin_va_list ap;
        __builtin_va_start(ap, flags);
        perms = __builtin_va_arg(ap, int);
        __builtin_va_end(ap);
    }
    return solace_open_at(dfd, path, flags, perms);
}

static int read_stat_into(int fd, const char *path, int traverse, void *out) {
    int rc = _kern_read_stat(fd, path, traverse, out, 128);
    if (rc < 0) {
        *_errnop() = rc;
        return -1;
    }
    return 0;
}

int stat(const char *path, void *out) {
    return read_stat_into(HAIKU_AT_FDCWD, path, 1, out);
}

int lstat(const char *path, void *out) {
    return read_stat_into(HAIKU_AT_FDCWD, path, 0, out);
}

int fstat(int fd, void *out) {
    return read_stat_into(fd, 0, 0, out);
}

int fstatat(int fd, const char *path, void *out, int flag) {
    /* Haiku `AT_SYMLINK_NOFOLLOW` is 0x01. */
    int traverse = (flag & 0x01) ? 0 : 1;
    return read_stat_into(fd, path, traverse, out);
}

/* ------------------------------------------------------------------ */
/* Park / Wake: pthread mutex+cond table                                */
/* ------------------------------------------------------------------ */

struct blood_abstime {
    ll64 sec;
    ll64 nsec;
};

#define BLOOD_PARK_SLOTS 64

static struct haiku_cond g_park_conds[BLOOD_PARK_SLOTS];
static struct haiku_mutex g_park_locks[BLOOD_PARK_SLOTS];
static struct {
    int state;
} g_park_once = {-1};

static unsigned park_slot(unsigned long addr) {
    unsigned long h = addr >> 3;
    h ^= h >> 17;
    h *= 2654435761ul;
    h ^= h >> 13;
    return (unsigned)(h & (BLOOD_PARK_SLOTS - 1));
}

static void park_init(void) {
    for (unsigned i = 0; i < BLOOD_PARK_SLOTS; i++) {
        if (pthread_mutex_init(&g_park_locks[i], 0) != 0) return;
        if (pthread_cond_init(&g_park_conds[i], 0) != 0) return;
    }
}

static void park_ensure(void) {
    pthread_once(&g_park_once, park_init);
}

/* Blocks while `*(const _Atomic unsigned *)addr == expected`. */
void __blood_solace_park_wait(unsigned long addr, unsigned int expected) {
    park_ensure();
    unsigned i = park_slot(addr);
    const unsigned int *word = (const unsigned int *)addr;
    pthread_mutex_lock(&g_park_locks[i]);
    while (__atomic_load_n(word, __ATOMIC_ACQUIRE) == expected) {
        pthread_cond_wait(&g_park_conds[i], &g_park_locks[i]);
    }
    pthread_mutex_unlock(&g_park_locks[i]);
}

/* Blocks while `*word == expected` up to `timeout_ns` nanoseconds.
 * Returns 0 when woken (value changed) and non-zero on timeout. */
int __blood_solace_park_wait_timeout(unsigned long addr, unsigned int expected,
                                     unsigned long timeout_ns) {
    park_ensure();
    unsigned i = park_slot(addr);
    const unsigned int *word = (const unsigned int *)addr;
    ll64 now_us = real_time_clock_usecs();
    unsigned long add_us = timeout_ns > (~0ul - 999ul)
                               ? (~0ul / 1000ul)
                               : (timeout_ns + 999ul) / 1000ul;
    const ll64 max_ll = 0x7fffffffffffffffLL;
    ll64 deadline_us;
    if (now_us >= 0) {
        deadline_us = add_us > (unsigned long)(max_ll - now_us)
                          ? max_ll
                          : now_us + (ll64)add_us;
    } else {
        deadline_us = add_us > (unsigned long)max_ll
                          ? max_ll
                          : now_us + (ll64)add_us;
    }
    struct blood_abstime ts;
    ts.sec = deadline_us / 1000000;
    ts.nsec = (deadline_us % 1000000) * 1000;

    int timed_out = 0;
    pthread_mutex_lock(&g_park_locks[i]);
    while (__atomic_load_n(word, __ATOMIC_ACQUIRE) == expected) {
        if (pthread_cond_timedwait(&g_park_conds[i], &g_park_locks[i], &ts) != 0) {
            timed_out = (__atomic_load_n(word, __ATOMIC_ACQUIRE) == expected) ? 1 : 0;
            break;
        }
    }
    pthread_mutex_unlock(&g_park_locks[i]);
    return timed_out;
}

/* Unconditionally broadcasts on the hashed slot so colliding addresses never
 * steal a wake from one another. */
void __blood_solace_park_wake(unsigned long addr, int count) {
    if (count <= 0) return;
    park_ensure();
    unsigned i = park_slot(addr);
    pthread_mutex_lock(&g_park_locks[i]);
    pthread_cond_broadcast(&g_park_conds[i]);
    pthread_mutex_unlock(&g_park_locks[i]);
}

/* ------------------------------------------------------------------ */
/* Linux `syscall(2)` stand-in                                          */
/* ------------------------------------------------------------------ */

/* Haiku's `struct dirent` (headers/posix/dirent.h): no `d_type`. */
struct haiku_dirent {
    int d_dev;
    int d_pdev;
    ll64 d_ino;
    ll64 d_pino;
    unsigned short d_reclen;
    char d_name[1];
};

_Static_assert(__builtin_offsetof(struct haiku_dirent, d_name) == 26,
               "haiku_dirent d_name offset must be 26");

/* Linux's packed `struct dirent64`: what `std.sys.dirent_layout()` decodes. */
struct linux_dirent64 {
    unsigned long d_ino;
    ll64 d_off;
    unsigned short d_reclen;
    unsigned char d_type;
    char d_name[1];
};

long syscall(long number, ...) {
    if (number == 217) { /* SYS_getdents64 */
        __builtin_va_list ap;
        __builtin_va_start(ap, number);
        int fd = (int)__builtin_va_arg(ap, long);
        unsigned char *out = __builtin_va_arg(ap, unsigned char *);
        usize cap = __builtin_va_arg(ap, usize);
        __builtin_va_end(ap);

        if (out == 0) {
            *_errnop() = HAIKU_B_BAD_ADDRESS;
            return -1;
        }
        if (cap < 288) {
            *_errnop() = HAIKU_B_BAD_VALUE;
            return -1;
        }

        usize used = 0;
        /* max nlen = 288 - 27 = 261; max rlen = (19 + 261 + 1 + 7) & ~7 = 288. */
        _Alignas(8) unsigned char hbuf[288];
        while (cap - used >= 288) {
            /* One entry per call: `_kern_read_dir` advances the directory's own
             * offset, and stopping early would drop buffered entries. */
            long n = _kern_read_dir(fd, hbuf, sizeof(hbuf), 1);
            if (n < 0) {
                if (used > 0) return (long)used;
                *_errnop() = (int)n;
                return -1;
            }
            if (n == 0) break;
            struct haiku_dirent *he = (struct haiku_dirent *)hbuf;
            if (he->d_reclen < 26 || he->d_reclen > sizeof(hbuf)) {
                if (used > 0) return (long)used;
                *_errnop() = HAIKU_B_BAD_VALUE;
                return -1;
            }
            usize max_name = (usize)he->d_reclen - 26;
            if (max_name > sizeof(hbuf) - 27) max_name = sizeof(hbuf) - 27;
            usize nlen = 0;
            while (nlen < max_name && he->d_name[nlen] != 0) nlen++;
            usize rlen = (19 + nlen + 1 + 7) & ~(usize)7;
            struct linux_dirent64 *le = (struct linux_dirent64 *)(out + used);
            le->d_ino = (unsigned long)he->d_ino;
            le->d_off = 0;
            le->d_reclen = (unsigned short)rlen;
            le->d_type = 0; /* DT_UNKNOWN: Haiku dirents carry no type */
            for (usize i = 0; i < nlen; i++) le->d_name[i] = he->d_name[i];
            le->d_name[nlen] = 0;
            for (usize i = 19 + nlen + 1; i < rlen; i++)
                ((unsigned char *)le)[i] = 0;
            used += rlen;
        }
        return (long)used;
    }
    *_errnop() = HAIKU_ENOSYS;
    return -1;
}
