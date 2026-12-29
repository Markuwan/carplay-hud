/* Passes the iPhone's route messages on to the head-up display box over Wi-Fi.
 *   hudlinkd <named pipe> <port> <status file>
 * The add-on in sdDongle writes each iAP2 message into the pipe, with a u16 little-endian length in
 * front. Clients get the same bytes. Length 0 is a sign of life, sent every 5 s. A new client first
 * gets the current route, starting with 0x1D00 ("forget everything"). */
#define _GNU_SOURCE
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define ALIVE_MS 5000
#define CLIENTS 2
#define KEEP 32       /* turns and lane sets kept for a new client; Google Maps is about 4 ahead */
#define KEEP_LEN 400  /* the longest one in two recorded drives had 165 bytes */
#define STATUS_LINES 300
#define MAX_LEN 2048   /* same limit in hudlog.c: one write into the pipe stays in one piece */

typedef unsigned char u8;
struct msg { int len; u8 b[KEEP_LEN]; };

static const u8 forget[6] = {0x40, 0x40, 0, 6, 0x1d, 0x00};
/* shortcut: only the last 0x5201 is kept, because Google Maps and ABRP send every known value each
 * time; merge the values here if an app turns up that sends only changes */
static struct msg update, turns[KEEP], lanes[KEEP];
static int turn_at, lane_at;
static int client[CLIENTS] = {-1, -1};
static int status;

static long long now_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1000LL + t.tv_nsec / 1000000;
}

static char *put_number(char *p, unsigned n) {
    if (n > 9) p = put_number(p, n / 10);
    *p = '0' + n % 10;
    return p + 1;
}

/* One status line: seconds since the start, text, number. Without printf, which would not fit into the
 * last free flash block. */
static void say(const char *text, int n) {
    static int lines;
    char b[80], *p = put_number(b, now_ms() / 1000);
    if (++lines > STATUS_LINES) return;
    *p++ = ' ';
    while (*text && p < b + 60) *p++ = *text++;
    *p++ = ' ';
    p = put_number(p, n);
    *p++ = '\n';
    if (write(status, b, p - b) < 0) return;
}

static void drop(int i, const char *why) {
    if (client[i] < 0) return;
    close(client[i]);
    client[i] = -1;
    say(why, i);
}

/* Never waits: a client that can't keep up is dropped, connects again and gets the current route. */
static void send_to(int i, const u8 *b, int len) {
    u8 out[2 + MAX_LEN];
    if (client[i] < 0) return;
    out[0] = len;
    out[1] = len >> 8;
    if (len) memcpy(out + 2, b, len);
    if (send(client[i], out, len + 2, MSG_DONTWAIT | MSG_NOSIGNAL) != len + 2) drop(i, "send failed, client");
}

/* Value of an iAP2 parameter in a message, or -1 (first 2 bytes, or 1 if it has only one). */
static int value(const u8 *b, int len, int id) {
    int p = 6, n;
    for (; p + 4 <= len; p += n) {
        n = b[p] << 8 | b[p + 1];
        if (n < 4 || n > len - p) return -1;
        if ((b[p + 2] << 8 | b[p + 3]) == id) return n == 5 ? b[p + 4] : n >= 6 ? b[p + 4] << 8 | b[p + 5] : -1;
    }
    return -1;
}

static void clear_route(void) {
    update.len = 0;
    memset(turns, 0, sizeof turns);
    memset(lanes, 0, sizeof lanes);
}

/* Same number again replaces the old one, else the oldest goes. */
static void keep(struct msg *list, int *at, const u8 *b, int len) {
    int i, no = value(b, len, 1);
    for (i = 0; i < KEEP; i++)
        if (list[i].len && value(list[i].b, list[i].len, 1) == no) break;
    if (i == KEEP) {
        i = *at;
        *at = (i + 1) % KEEP;
    }
    memcpy(list[i].b, b, len);
    list[i].len = len;
}

static void message(const u8 *b, int len) {
    int i, id;
    if (len < 6 || len > MAX_LEN) return;
    id = b[4] << 8 | b[5];
    if (id == 0x1d00) clear_route();
    if (id == 0x5201 && value(b, len, 1) == 0) clear_route(); /* no route: turn numbers start again */
    if (len <= KEEP_LEN) {
        if (id == 0x5201) {
            memcpy(update.b, b, len);
            update.len = len;
        } else if (id == 0x5202) keep(turns, &turn_at, b, len);
        else if (id == 0x5204) keep(lanes, &lane_at, b, len);
    }
    for (i = 0; i < CLIENTS; i++) send_to(i, b, len);
}

static void new_client(int fd) {
    static int next;
    int i, one = 1;
    for (i = 0; i < CLIENTS && client[i] >= 0; i++) {}
    if (i == CLIENTS) { /* probably left over from a box that lost its power */
        i = next;
        next = (next + 1) % CLIENTS;
        drop(i, "replaced client");
    }
    setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
    client[i] = fd;
    send_to(i, forget, sizeof forget);
    for (int k = 0; k < KEEP; k++) if (turns[k].len) send_to(i, turns[k].b, turns[k].len);
    for (int k = 0; k < KEEP; k++) if (lanes[k].len) send_to(i, lanes[k].b, lanes[k].len);
    if (update.len) send_to(i, update.b, update.len);
}

int main(int argc, char **argv) {
    struct sockaddr_in at = {.sin_family = AF_INET};
    static u8 in[2 * MAX_LEN + 4];
    int in_len = 0, pipe_fd, port, one = 1, i;
    long long alive;
    if (argc != 4) return 2;
    status = open(argv[3], O_WRONLY | O_APPEND | O_CREAT | O_CLOEXEC, 0644);

    at.sin_port = htons(atoi(argv[2]));
    port = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
    setsockopt(port, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    if (bind(port, (void *)&at, sizeof at) || listen(port, 2)) { /* e.g. a second copy of this program */
        say("port is taken", 1);
        return 1;
    }
    mkfifo(argv[1], 0600); /* whoever is first makes it, the add-on or this program */
    pipe_fd = open(argv[1], O_RDWR | O_NONBLOCK | O_CLOEXEC); /* read and write: never reports "closed" */
    if (pipe_fd < 0) {
        say("no pipe", 1);
        return 1;
    }
    say("ready", 1);

    alive = now_ms() + ALIVE_MS;
    for (;;) {
        struct pollfd p[2 + CLIENTS] = {{pipe_fd, POLLIN, 0}, {port, POLLIN, 0}};
        long long wait = alive - now_ms();
        for (i = 0; i < CLIENTS; i++) p[2 + i] = (struct pollfd){client[i], POLLIN, 0};
        poll(p, 2 + CLIENTS, wait < 0 ? 0 : (int)wait);
        for (i = 0; i < CLIENTS; i++)
            if (p[2 + i].revents) {
                u8 b[64]; /* clients have nothing to say */
                if (recv(client[i], b, sizeof b, MSG_DONTWAIT) <= 0) drop(i, "closed by client");
            }
        if (p[0].revents) {
            int n = read(pipe_fd, in + in_len, sizeof in - in_len), len, used = 0;
            if (n > 0) in_len += n;
            while (in_len - used >= 2 && in_len - used >= 2 + (len = in[used] | in[used + 1] << 8)) {
                message(in + used + 2, len);
                used += 2 + len;
            }
            if (in_len - used >= 2 && (in[used] | in[used + 1] << 8) > MAX_LEN) used = in_len; /* not ours */
            memmove(in, in + used, in_len -= used);
        }
        if (p[1].revents) {
            struct sockaddr_in who;
            socklen_t l = sizeof who;
            int fd = accept4(port, (void *)&who, &l, SOCK_CLOEXEC);
            if (fd >= 0) {
                say("connected: last number of the address", ntohl(who.sin_addr.s_addr) & 255);
                new_client(fd);
            }
        }
        if (now_ms() >= alive) {
            alive = now_ms() + ALIVE_MS;
            for (i = 0; i < CLIENTS; i++) send_to(i, 0, 0);
        }
    }
}
