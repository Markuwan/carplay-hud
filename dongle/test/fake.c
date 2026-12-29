/* Fake iPhone inside the original program: takes the place of main(), opens the program's own
 * Wi-Fi iAP2 link and talks to it, so the add-on's hooks run in the real code. */
typedef unsigned char u8;
typedef unsigned int u32;
#include "build/msgs.h"
int printf(const char *, ...); int snprintf(char *, u32, const char *, ...); int fflush(void *); void _exit(int); int pipe(int *); int usleep(u32);
int read(int, void *, u32); int write(int, const void *, u32); void *memcpy(void *, const void *, u32);
int memcmp(const void *, const void *, u32); char *getenv(const char *); int strcmp(const char *, const char *);
struct pfd { int fd; short ev, rev; }; int poll(struct pfd *, u32, int); int system(const char *); int open(const char *, int, ...);

#include "unaligned.h"

/* functions of the original program */
#define iap2_wifi_init ((int (*)(void *))0x444de8)
#define iap2_wifi_start ((int (*)(void))0x444fa4)
#define iap2_wifi_stop ((int (*)(void))0x44512c)
#define wifi_receive ((void (*)(const u8 *, u32))0x4451fc)
#define wifi_callback ((void (*)(void *, void *))0x44532c)
#define parse_by_handle ((int (*)(void *, const u8 *, u32))0x44607c)
#define dup_msg ((void *(*)(int))0x4462a0)
#define car_send ((void *)0x44f5a8)

/* settings and the MFi chip, which don't exist here */
static int bridge;
int ark_get_info_int(const char *k, int d) { return !strcmp(k, "BRIDGE") ? bridge : d; }
int iap2_get_config_int(const char *k, int d) { return !strcmp(k, "LINK_TYPE") ? 7 : d; }
char *iap2_get_config_string(const char *k, char *d) { return !strcmp(k, "REVERSE_DEVICE_NAME") ? "VehiConn_TEST" : d; }
int mfi_get_serial_num(void *b, int n) { (void)b; (void)n; return -1; }
int prop_get_int(const char *k, int d) { (void)k; return d; }

static int out[2], seq = 100, ack, control, to_car, last_car_id;
static int from_link(void *ctx, const u8 *b, u32 n) { /* the link sends bytes to the iPhone */
    u8 h[2] = {n >> 8, n};
    (void)ctx;
    write(out[1], h, 2);
    write(out[1], b, n);
    return n;
}
static int count_car(const u8 *d, int n, int s) { (void)n; (void)s; to_car++; last_car_id = d[4] << 8 | d[5]; return 0; }

static u8 sum(const u8 *p, u32 n) { u8 s = 0; while (n--) s += *p++; return -s; }
static void packet(int ctrl, int sess, const u8 *data, u32 n) {
    u8 b[3000]; u32 len = 9 + (n ? n + 1 : 0);
    b[0] = 0xff; b[1] = 0x5a; b[2] = len >> 8; b[3] = len; b[4] = ctrl; b[5] = seq; b[6] = ack; b[7] = sess;
    b[8] = sum(b, 8);
    if (n) { memcpy(b + 9, data, n); b[9 + n] = sum(data, n); }
    wifi_receive(b, len);
}
static void msg(const u8 *m, u32 n) { seq = (seq + 1) & 255; packet(0x40, control, m, n); }
static void small(int id) { u8 m[6] = {0x40, 0x40, 0, 6, id >> 8, id}; msg(m, 6); }

static u8 got[8192]; static u32 got_len;
/* waits for one iAP2 message with this id; answers the link's handshake on the way */
static int wait_id(int id, int ms) {
    static u8 b[8192];
    for (;;) {
        struct pfd p = {out[0], 1, 0}; u32 n, k = 0; u8 h[2];
        if (poll(&p, 1, ms) <= 0) return 0;
        read(out[0], h, 2); n = h[0] << 8 | h[1];
        while (k < n) k += read(out[0], b + k, n - k);
        if (n >= 6 && b[0] == 0xff && b[1] == 0x55) { wifi_receive(b, n); continue; }
        if (n < 9 || b[0] != 0xff || b[1] != 0x5a) { printf("? %u bytes\n", n); continue; }
        if (b[4] & 0x80) { ack = b[5]; control = b[19]; /* id of the first session */ packet(0xc0, 0, b + 9, n - 10); if (id == 0) return 1; continue; }
        if (n > 9) {
            ack = b[5];
            packet(0x40, 0, 0, 0);
            memcpy(got, b + 9, n - 10); got_len = n - 10;
            if (got[0] == 0x40 && (got[4] << 8 | got[5]) == id) return 1;
            printf("   also got %02x%02x\n", got[4], got[5]);
        }
    }
}
static int has(const u8 *m, u32 n) { u32 i; for (i = 0; i + n <= got_len; i++) if (!memcmp(got + i, m, n)) return 1; return 0; }
static int bad;
#define CHECK(c) do { int ok = !!(c); printf("%s  %s\n", ok ? "ok  " : "FAIL", #c); bad += !ok; } while (0)

/* next message the add-on put into the pipe for the helper: is it this one? */
static int hud = -1;
static int in_pipe(const u8 *m, u32 n) {
    u8 h[2], b[2048];
    if (read(hud, h, 2) != 2 || (h[0] | h[1] << 8) != (int)n) return 0;
    return read(hud, b, n) == (int)n && !memcmp(b, m, n);
}
static const u8 forget[] = {0x40, 0x40, 0, 6, 0x1d, 0x00};

static void run(const char *mode) {
    static u32 ctx[32]; int i, *car = (int *)car_send;
    static const u8 rg[] = {0, 42, 0, 30, 0, 6, 0, 0, 0x13, 0x89};
    int refuse = !strcmp(mode, "refuse"), own = !strcmp(mode, "own"), off = !strcmp(mode, "off");
    pipe(out);
    hud = open("/tmp/hudlink", 0x82, 0); /* MIPS: read and write, never wait */
    CHECK((hud >= 0) == !off);
    { extern int mprotect(void *, u32, int); extern int cacheflush(void *, int, int); u32 h = (u32)count_car;
      mprotect((void *)0x44f000, 0x1000, 7);
      car[0] = 0x3c190000 | h >> 16; car[1] = 0x37390000 | (h & 0xffff); car[2] = 0x03200008; car[3] = 0; cacheflush(car, 16, 3); }
    *(void **)0x567d60 = dup_msg(0x1d01); /* msg1d01, as when the car identifies itself */
    parse_by_handle(*(void **)0x567d60, own ? own_ident : car_ident, own ? sizeof own_ident : sizeof car_ident);
    bridge = 1;
    wifi_callback(from_link, 0);
    CHECK(iap2_wifi_init(ctx) == 0);
    CHECK(iap2_wifi_start() == 0);
    CHECK(wait_id(0, 5000));
    usleep(300000);
    small(0x1d00);
    CHECK(wait_id(0x1d01, 5000));
    CHECK(has((const u8 *)"VehiConn_TEST", 13) && has((const u8 *)"Test 46", 8));
    if (off) CHECK(!has(rg, 10));
    else if (own) { CHECK(!has(rg, 10)); CHECK(has((const u8 *)"Cluster", 8)); }
    else CHECK(has(rg, 10));
    if (refuse) {
        small(0x1d03);
        CHECK(wait_id(0x1d01, 5000));
        CHECK(!has(rg, 10) && has((const u8 *)"Test 46", 8));
    }
    small(0x1d02);
    small(0xaa05);
    i = wait_id(0x5200, 1500);
    if (off || own || refuse) CHECK(!i); else CHECK(i && got_len == 20);
    to_car = 0;
    for (i = 0; i < ROUTES; i++) { msg(routes[i], route_len[i]); usleep(20000); }
    usleep(300000);
    if (!off) {
        int same = in_pipe(forget, 6);
        for (i = 0; i < ROUTES; i++) same += in_pipe(routes[i], route_len[i]);
        CHECK(same == 1 + ROUTES);
    }
    if (off || own) CHECK(to_car == ROUTES); else if (!refuse) CHECK(to_car == 0);
    to_car = 0;
    small(0x5001); usleep(200000);
    CHECK(to_car == 1 && last_car_id == 0x5001);
    if (!off) { /* no helper and a full pipe: CarPlay must go on */
        static u8 junk[4096];
        while (write(hud, junk, sizeof junk) > 0) {}
        while (write(hud, junk, 1) > 0) {}
        msg(routes[0], route_len[0]);
        small(0x5001); usleep(200000);
        CHECK(last_car_id == 0x5001 && to_car == (own || refuse ? 3 : 2));
        while (read(hud, junk, sizeof junk) > 0) {}
        iap2_wifi_stop(); /* the iPhone leaves */
        CHECK(in_pipe(forget, 6));
        CHECK(system("grep -q 'iphone-gone, route messages: 9$' /usr/data/log/hud.log") == 0);
    }
    CHECK(system("test -z \"$LD_PRELOAD\" || test \"$HUDTEST\" = off") == 0);
}

int __libc_start_main(void *m, int argc, char **argv, void (*in)(int, char **, char **), void *a, void *b, void *c) {
    char *mode = getenv("HUDTEST");
    (void)m; (void)a; (void)b; (void)c;
    in(argc, argv, argv + argc + 1);
    allow_unaligned();
    run(mode);
    printf("%d uneven accesses handled\n", fixed_up);
    printf(bad ? "%s: %d FAILED\n" : "%s: passed\n", mode, bad);
    fflush(0);
    _exit(bad != 0);
    return 0;
}
