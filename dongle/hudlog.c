/* Add-on for the original firmware of the Calin Mini Ultra (sdDongle of 202610131040CA only).
 * Asks the iPhone for route guidance on the Wi-Fi iAP2 link and hands what comes back to the helper
 * hudlinkd, through a named pipe and without ever waiting for it. A few status lines go to
 * /usr/data/log/hud.log, which the dongle's own log download includes. */
#include "ident.h"

int snprintf(char *, u32, const char *, ...);
int open(const char *, int, ...);
int write(int, const void *, u32);
int close(int);
int readlink(const char *, char *, u32);
int lseek(int, int, int);
int mkfifo(const char *, u32);
int rename(const char *, const char *);
int unsetenv(const char *);
int mprotect(void *, u32, int);
void *mmap(void *, u32, int, int, int, int);
int cacheflush(void *, int, int);
int clock_gettime(int, int *);
int strcmp(const char *, const char *);

#define LOG "/usr/data/log/hud.log"
#define LOG_MAX (40 * 1024) /* flash memory: only a few lines per drive */
#define PIPE "/tmp/hudlink"
#define MAX_LEN 2048 /* same limit in hudlinkd.c */

typedef int (*recv_fn)(void *link, u8 *data, u32 len, u32 session);
typedef int (*stop_fn)(void);
typedef int (*send_fn)(void *link, const u8 *data, u32 len, u32 session, void *ctx, void *cb);
#define WIFI_RECV 0x00444568 /* the Wi-Fi link's callback for one message from the iPhone */
#define LINK_SEND 0x00456b5c /* iAP2LinkQueueSendData */
#define WIFI_STOP 0x0044512c /* iap2_wifi_stop: the iPhone is gone */

static recv_fn orig_recv;
static send_fn orig_send;
static stop_fn orig_stop;
static void *wifi_link;
static int asked;      /* our additions are in the identification that went out */
static int rejected;   /* the iPhone refused them once: stay out of the way until the next start */
static u8 plain[4096]; /* the identification without our additions */
static u32 plain_len;
static int log_fd = -1;
static int log_size;
static int pipe_fd = -1;
static int routes; /* messages passed on since the iPhone connected */
static int lost;   /* messages the helper did not take */

static void line(const char *what, u32 n) {
    char b[100];
    int t[2] = {0, 0}, len;
    clock_gettime(1, t);
    len = snprintf(b, sizeof b, "%d.%03d %s %u\n", t[0], t[1] / 1000000, what, n);
    if (log_fd >= 0 && log_size + len <= LOG_MAX && write(log_fd, b, len) == len) log_size += len;
}

/* One write of at most 4096 bytes: goes in whole or, if the pipe is full, not at all. */
static void to_helper(const u8 *data, u32 len) {
    u8 b[2 + MAX_LEN];
    u32 i;
    if (len > MAX_LEN) return;
    b[0] = len;
    b[1] = len >> 8;
    for (i = 0; i < len; i++) b[2 + i] = data[i];
    if (pipe_fd < 0 || write(pipe_fd, b, len + 2) != (int)len + 2) lost++;
}

/* 0x1D00 tells the display that the old route is over. */
static void forget_route(void) {
    static const u8 m[6] = {0x40, 0x40, 0, 6, 0x1d, 0x00};
    to_helper(m, sizeof m);
}

static int hook_send(void *link, const u8 *data, u32 len, u32 session, void *ctx, void *cb) {
    static u8 out[4096 + 64];
    if (link && link == wifi_link && data && len >= 6 && be16(data) == 0x4040 && be16(data + 4) == 0x1d01) {
        u32 n = rejected || len > sizeof plain ? 0 : add_route_guidance(data, len, out, sizeof out);
        line(n ? "ident-with-route" : "ident-unchanged", len);
        asked = n != 0;
        if (n) {
            u32 i;
            for (i = 0; i < len; i++) plain[i] = data[i];
            plain_len = len;
            return orig_send(link, out, n, session, 0, 0);
        }
    }
    return orig_send(link, data, len, session, ctx, cb);
}

static int hook_recv(void *link, u8 *data, u32 len, u32 session) {
    u32 id;
    int r;
    if (!data || len < 6 || be16(data) != 0x4040) return orig_recv(link, data, len, session);
    id = be16(data + 4);
    if (id == 0x1d00) {
        wifi_link = link;
        asked = 0;
        routes = 0;
        forget_route();
        line("iphone", 0);
    }
    if (id >= 0x5200 && id <= 0x5204) {
        if (!routes++) line("first-route-message", id);
        to_helper(data, len);
        if (asked) return 1; /* the car did not ask for these */
    } else if (id == 0x1d03) {
        line("iphone-refused", len);
        if (asked) { /* refused: identify again exactly like the original firmware */
            rejected = 1;
            asked = 0;
            return orig_send(link, plain, plain_len, session, 0, 0);
        }
    }
    r = orig_recv(link, data, len, session);
    if (id == 0xaa05 && asked) {
        orig_send(link, rg_start, sizeof rg_start, session, 0, 0);
        line("asked-for-route", 0);
    }
    return r;
}

static int hook_stop(void) {
    if (wifi_link) {
        line("iphone-gone, route messages:", routes);
        if (lost) line("not taken by the helper:", lost);
        forget_route();
    }
    wifi_link = 0;
    return orig_stop();
}

/* Copies the function's first four instructions (they only need t9 = its address) and jumps past them. */
static void *hook(u32 addr, void *to, u32 *tramp) {
    u32 *fn = (u32 *)addr, i;
    tramp[0] = 0x3c190000 | addr >> 16;      /* lui  t9 */
    tramp[1] = 0x37390000 | (addr & 0xffff); /* ori  t9 */
    for (i = 0; i < 4; i++) tramp[2 + i] = fn[i];
    tramp[6] = 0x3c010000 | addr >> 16;             /* lui  at */
    tramp[7] = 0x34210000 | ((addr + 16) & 0xffff); /* ori  at */
    tramp[8] = 0x00200008;                          /* jr   at */
    tramp[9] = 0;
    fn[0] = 0x3c190000 | (u32)to >> 16;
    fn[1] = 0x37390000 | ((u32)to & 0xffff);
    fn[2] = 0x03200008; /* jr t9 */
    fn[3] = 0;
    cacheflush(fn, 16, 3);
    return tramp;
}

static int expected(void) {
    static const u32 r[4] = {0x3c1c0013, 0x279c89f8, 0x0399e021, 0x8f998af8};
    static const u32 s[4] = {0x3c1c0011, 0x279c6404, 0x0399e021, 0x27bdff90};
    static const u32 e[4] = {0x3c1c0012, 0x279c7e34, 0x0399e021, 0x27bdffd8};
    const u32 *a = (const u32 *)WIFI_RECV, *b = (const u32 *)LINK_SEND, *c = (const u32 *)WIFI_STOP;
    int i;
    for (i = 0; i < 4; i++)
        if (a[i] != r[i] || b[i] != s[i] || c[i] != e[i]) return 0;
    return 1;
}

__attribute__((constructor)) static void init(void) {
    char exe[128];
    u32 *t;
    int n = readlink("/proc/self/exe", exe, sizeof exe - 1);
    unsetenv("LD_PRELOAD"); /* programs started by sdDongle must not get this */
    if (n < 9) return;
    exe[n] = 0;
    if (strcmp(exe + n - 9, "/sdDongle")) return;

    log_fd = open(LOG, 0x109, 0644); /* MIPS: write, append, create */
    if (log_fd >= 0) log_size = lseek(log_fd, 0, 2);
    if (log_size > LOG_MAX / 2) { /* keep one old file, so a new drive has room */
        close(log_fd);
        rename(LOG, LOG ".old");
        log_fd = open(LOG, 0x109, 0644);
        log_size = 0;
    }
    if (!expected()) {
        line("other-firmware-doing-nothing", 0);
        return;
    }
    t = mmap(0, 4096, 7, 0x802, -1, 0); /* private, anonymous */
    if (t == (void *)-1 || mprotect((void *)(WIFI_RECV & ~0xfff), 0x2000, 7) || /* and WIFI_STOP */
        mprotect((void *)(LINK_SEND & ~0xfff), 0x1000, 7)) {
        line("no-memory-doing-nothing", 0);
        return;
    }
    orig_recv = (recv_fn)(t);
    orig_send = (send_fn)(t + 16);
    orig_stop = (stop_fn)(t + 32);
    hook(WIFI_RECV, hook_recv, t);
    hook(LINK_SEND, hook_send, t + 16);
    hook(WIFI_STOP, hook_stop, t + 32);
    cacheflush(t, 4096, 3);
    mkfifo(PIPE, 0600);
    pipe_fd = open(PIPE, 0x80082, 0); /* MIPS: read and write, never wait, not for child programs */
    line("start", pipe_fd >= 0);
}
