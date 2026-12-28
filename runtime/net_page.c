/* Sockets for the browser build. The game runs in a worker; net_page.js keeps the WebSocket on the page's thread and notes here what came in. */
#include <emscripten/threading.h>
#include <stddef.h>
#include <string.h>
#include "net_page.h"
#undef socket
#undef close

/* A message starts with this, both ways; what an operation does is told in scripts/serve.py. */
enum { OPEN, BIND, LISTEN, CONNECT, SEND, SENDTO, CLOSE, LOOKUP, NAME, OPTION };
typedef struct { uint8_t op, slot; uint16_t port; uint32_t id, address, value; } Head;
/* Written by the page's thread, in the order net_page.js knows: messages waiting, 1 connected or -1 failed, over, error. */
typedef struct { _Atomic int32_t waiting, connected, over, error; } News;
typedef struct { _Atomic int32_t done, error; _Atomic uint32_t address, port; } Reply;
enum { SOCKETS = 256, OURS = 128, SLOTS = 9, WOULD_BLOCK = 10035, NOT_CONNECTED = 10057, NO_BUFFERS = 10055, LOST = 10050 };

static News g_news[SOCKETS];
static Reply g_reply[SLOTS];
static _Atomic int32_t g_state;              /* 0 not tried, 1 opening, 2 open, 3 none */
static struct { uint32_t id; int used, datagram, connecting; struct sockaddr_in peer; } g_page[SOCKETS];
static uint32_t g_error, g_age;

extern void page_net_open(void *state, void *news, void *reply);
extern int page_net_send(const void *head, int head_size, const void *data, int size);
extern int page_net_take(uint32_t id, void *to, int size, int peek, void *from);

int page_net_ready(void)
{
    if (!g_state) g_state = 1, page_net_open(&g_state, g_news, g_reply);
    while (g_state == 1) emscripten_futex_wait(&g_state, 1, 1000);
    return g_state == 2;
}
uint32_t page_error(void) { return g_error; }
static int fail(uint32_t error) { g_error = error; return -1; }

static int tell(Head h, const void *data, size_t size) { return page_net_send(&h, sizeof h, data, (int)size) ? 0 : fail(LOST); }
/* Sends it and waits for the answer: a millisecond or so. */
static int ask(Head h, const void *data, size_t size)
{
    Reply *r = &g_reply[h.slot];
    r->done = 0;
    if (tell(h, data, size)) return -1;
    while (!r->done && g_state == 2) emscripten_futex_wait(&r->done, 0, 1000);
    if (!r->done) return fail(LOST);
    return r->error ? fail((uint32_t)r->error) : 0;
}
static Head about(int op, int s, const struct sockaddr *a)
{
    const struct sockaddr_in *in = (const struct sockaddr_in *)a;
    return (Head){ .op = (uint8_t)op, .id = g_page[s].id, .port = in ? ntohs(in->sin_port) : 0, .address = in ? in->sin_addr.s_addr : 0 };
}
static void address(struct sockaddr *a, socklen_t *length, uint32_t ip, uint32_t port)
{
    const struct sockaddr_in in = { .sin_family = AF_INET, .sin_port = htons((uint16_t)port), .sin_addr.s_addr = ip };
    if (a) memcpy(a, &in, sizeof in);
    if (length) *length = sizeof in;
}

int page_socket(int family, int type, int protocol)
{
    (void)family, (void)protocol;
    for (int s = 0; s < OURS; s++) {
        if (g_page[s].used) continue;
        g_page[s].used = 1, g_page[s].datagram = type == SOCK_DGRAM, g_page[s].connecting = 0;
        g_page[s].id = (uint32_t)s | ++g_age << 8;
        memset(&g_news[s], 0, sizeof g_news[s]);
        Head h = about(OPEN, s, NULL);
        h.value = type == SOCK_DGRAM;
        if (!ask(h, NULL, 0)) return s;
        g_page[s].used = 0;
        return -1;
    }
    return fail(NO_BUFFERS);
}
int page_close(int s) { g_page[s].used = 0; return tell(about(CLOSE, s, NULL), NULL, 0); }
int page_bind(int s, const struct sockaddr *a, socklen_t length) { (void)length; return ask(about(BIND, s, a), NULL, 0); }
int page_listen(int s, int most) { Head h = about(LISTEN, s, NULL); h.value = (uint32_t)most; return ask(h, NULL, 0); }
int page_connect(int s, const struct sockaddr *a, socklen_t length)
{
    (void)length;
    memcpy(&g_page[s].peer, a, sizeof g_page[s].peer);
    if (tell(about(CONNECT, s, a), NULL, 0)) return -1;
    g_page[s].connecting = 1;
    return fail(WOULD_BLOCK);
}
int page_accept(int s, struct sockaddr *a, socklen_t *length)
{
    uint32_t id, from[2];
    if (page_net_take(g_page[s].id, &id, sizeof id, 0, from) != sizeof id) return fail(WOULD_BLOCK);
    const int n = (int)(id & (SOCKETS - 1));
    g_page[n].used = 1, g_page[n].datagram = 0, g_page[n].connecting = 0, g_page[n].id = id;
    address((struct sockaddr *)&g_page[n].peer, NULL, from[0], from[1]);
    address(a, length, from[0], from[1]);
    return n;
}
ssize_t page_recvfrom(int s, void *to, size_t size, int flags, struct sockaddr *a, socklen_t *length)
{
    uint32_t from[2] = { 0 };
    const News *news = &g_news[s];
    if (news->waiting) {
        const int n = page_net_take(g_page[s].id, to, (int)size, flags & MSG_PEEK, from);
        if (n >= 0) { address(a, length, from[0], from[1]); return n; }
    }
    if (news->over) return news->error ? fail((uint32_t)news->error) : 0;
    return fail(WOULD_BLOCK);
}
ssize_t page_sendto(int s, const void *from, size_t size, int flags, const struct sockaddr *a, socklen_t length)
{
    (void)flags, (void)length;
    if (g_news[s].over && !g_page[s].datagram) return fail(g_news[s].error ? (uint32_t)g_news[s].error : 10054);
    if (!a && g_news[s].connected != 1) return fail(g_page[s].connecting ? WOULD_BLOCK : NOT_CONNECTED);
    return tell(about(a ? SENDTO : SEND, s, a), from, size) ? -1 : (ssize_t)size;
}
int page_setsockopt(int s, int level, int option, const void *value, socklen_t length)
{
    static const struct { int host; uint32_t winsock; } options[] = { { SO_REUSEADDR, 4 }, { SO_KEEPALIVE, 8 }, { SO_BROADCAST, 0x20 }, { SO_SNDBUF, 0x1001 }, { SO_RCVBUF, 0x1002 } };
    (void)level;
    Head h = about(OPTION, s, NULL);
    for (size_t i = 0; i < sizeof options / sizeof *options; i++) if (options[i].host == option) h.value = options[i].winsock;
    return ask(h, value, length);
}
/* Only SO_ERROR is asked for: how connecting went. */
int page_getsockopt(int s, int level, int option, void *value, socklen_t *length)
{
    (void)level, (void)option, (void)length;
    const int error = g_news[s].error;
    memcpy(value, &error, sizeof error);
    return 0;
}
int page_getsockname(int s, struct sockaddr *a, socklen_t *length)
{
    if (ask(about(NAME, s, NULL), NULL, 0)) return -1;
    address(a, length, g_reply[0].address, g_reply[0].port);
    return 0;
}
int page_getpeername(int s, struct sockaddr *a, socklen_t *length)
{
    if (g_page[s].datagram || g_news[s].connected != 1) return fail(NOT_CONNECTED);
    address(a, length, g_page[s].peer.sin_addr.s_addr, ntohs(g_page[s].peer.sin_port));
    return 0;
}
int page_poll(struct pollfd *p, nfds_t count, int wait)
{
    (void)count, (void)wait;
    const News *news = &g_news[p->fd];
    p->revents = 0;
    if (news->waiting || news->over) p->revents |= POLLIN;
    if (g_page[p->fd].datagram || news->connected) p->revents |= POLLOUT;
    if (news->connected < 0) p->revents |= POLLERR;
    p->revents &= p->events | POLLERR;
    return p->revents != 0;
}
uint32_t page_lookup(int slot, const char *name)
{
    if (g_state != 2 || ask((Head){ .op = LOOKUP, .slot = (uint8_t)slot }, name, strlen(name))) return 0;
    return g_reply[slot].address;
}
