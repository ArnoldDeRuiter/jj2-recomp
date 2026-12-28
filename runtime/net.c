/* Winsock 1.1 on the host's own sockets. pcrecomp's lacks accepting a call and the messages about it, and has no network on Windows. */
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#elif defined(__EMSCRIPTEN__)
#include <arpa/inet.h>
#include <unistd.h>
#include "net_page.h"
#else
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#endif
#ifdef __SWITCH__
#include <switch.h>
#endif
#include <SDL.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "machine.h"

/* A socket is a small number to the game: its place in the table, from 0x1000 as pcrecomp counts too. */
enum { FIRST = 0x1000, SOCKETS = 256, NONE = -1, EV_READ = 1, EV_WRITE = 2, EV_ACCEPT = 8, EV_CONNECT = 16, EV_CLOSE = 32 };
enum { WOULD_BLOCK = 10035, NOT_SOCKET = 10038, NO_FAMILY = 10047, NO_BUFFERS = 10055, NOT_READY = 10091, NO_HOST = 11001 };
typedef struct { int used, connecting, connected; intptr_t host; uint32_t window, message, wants, told, read_told; } Socket;
static Socket g_socket[SOCKETS];
static uint32_t g_error;

#ifdef _WIN32
static uint32_t last_error(void) { return (uint32_t)WSAGetLastError(); }
static void unblock(intptr_t s) { u_long on = 1; ioctlsocket((SOCKET)s, (long)FIONBIO, &on); }
#define close closesocket
#define poll WSAPoll
#define QUIET 0
#elif defined(__EMSCRIPTEN__)
static uint32_t last_error(void) { return page_error(); }
static void unblock(intptr_t s) { (void)s; }
#define QUIET 0
#else
static uint32_t last_error(void)
{
    static const struct { int host; uint32_t winsock; } errors[] = { { EINPROGRESS, WOULD_BLOCK }, { EWOULDBLOCK, WOULD_BLOCK }, { EACCES, 10013 }, { EINVAL, 10022 }, { EMSGSIZE, 10040 },
        { EADDRINUSE, 10048 }, { EADDRNOTAVAIL, 10049 }, { ENETDOWN, 10050 }, { ENETUNREACH, 10051 }, { ECONNABORTED, 10053 }, { ECONNRESET, 10054 }, { EPIPE, 10054 },
        { EISCONN, 10056 }, { ENOTCONN, 10057 }, { ETIMEDOUT, 10060 }, { ECONNREFUSED, 10061 }, { EHOSTUNREACH, 10065 } };
    for (size_t i = 0; i < sizeof errors / sizeof *errors; i++) if (errors[i].host == errno) return errors[i].winsock;
    return 10050;
}
static void unblock(intptr_t s) { fcntl((int)s, F_SETFL, fcntl((int)s, F_GETFL) | O_NONBLOCK); }
#ifdef MSG_NOSIGNAL
#define QUIET MSG_NOSIGNAL
#else
#define QUIET 0
#endif
#endif

static Socket *socket_at(uint32_t id)
{
    if (id >= FIRST && id < FIRST + SOCKETS && g_socket[id - FIRST].used) return &g_socket[id - FIRST];
    g_error = NOT_SOCKET;
    return NULL;
}
static uint32_t keep(intptr_t host)
{
    for (uint32_t i = 0; i < SOCKETS; i++) {
        if (g_socket[i].used) continue;
        g_socket[i] = (Socket){ .used = 1, .host = host };
        unblock(host);                       /* the games wait for messages, never in a call */
#ifdef SO_NOSIGPIPE
        setsockopt((int)host, SOL_SOCKET, SO_NOSIGPIPE, &(int){ 1 }, sizeof(int));
#endif
        return FIRST + i;
    }
    close((int)host);
    g_error = NO_BUFFERS;
    return ~0u;
}

static struct sockaddr_in to_host(uint32_t at)
{
    struct sockaddr_in a = { .sin_family = AF_INET };
    memcpy(&a.sin_port, hle_ptr(at + 2), 2), memcpy(&a.sin_addr, hle_ptr(at + 4), 4);
    return a;
}
static void to_game(const struct sockaddr_in *a, uint32_t at, uint32_t length_at)
{
    if (!at) return;
    memset(hle_ptr(at), 0, 16);
    MEM16(at) = 2;
    memcpy(hle_ptr(at + 2), &a->sin_port, 2), memcpy(hle_ptr(at + 4), &a->sin_addr, 4);
    if (length_at) MEM32(length_at) = 16;
}

/* What the host answered, as Winsock says it: -1 and an error. */
static uint32_t answer(Socket *s, intptr_t result)
{
    if (result >= 0) return (uint32_t)result;
    g_error = s ? last_error() : NOT_SOCKET;
    return ~0u;
}

static void n_WSAStartup(void)               /* (version, &WSADATA) */
{
    const uint32_t data = A32(1);
#if defined(__EMSCRIPTEN__)
    if (!page_net_ready()) RET(NOT_READY, 2);          /* a page cannot open sockets: scripts/serve.py does; elsewhere the game goes on without */
#elif defined(_WIN32)
    WSADATA own;
    if (WSAStartup(0x202, &own)) RET(NOT_READY, 2);
#elif defined(__SWITCH__)
    if (socketInitializeDefault()) RET(NOT_READY, 2);
#endif
    memset(hle_ptr(data), 0, 400);
    MEM16(data) = 0x101, MEM16(data + 2) = 0x202, MEM16(data + 390) = SOCKETS, MEM16(data + 392) = 65467;      /* versions, most sockets, longest datagram */
    strcpy(hle_ptr(data + 4), "SDL host"), strcpy(hle_ptr(data + 261), "Running");
    RET(0, 2);
}
static void n_WSACleanup(void)
{
    for (int i = 0; i < SOCKETS; i++) if (g_socket[i].used) close((int)g_socket[i].host), g_socket[i].used = 0;
    RET(0, 0);
}
static void n_WSAGetLastError(void) { RET(g_error, 0); }
static void n_WSASetLastError(void) { g_error = A32(0); RETV(1); }

static void n_socket(void)                   /* (family, type, protocol) */
{
    if (A32(0) != 2) { g_error = NO_FAMILY; RET(~0u, 3); }                /* IPX, as on any Windows since Vista */
    const intptr_t host = (intptr_t)socket(AF_INET, A32(1) == 2 ? SOCK_DGRAM : SOCK_STREAM, 0);
    const uint32_t id = host < 0 ? answer(&g_socket[0], NONE) : keep(host);
    RET(id, 3);
}
static void n_closesocket(void)
{
    Socket *s = socket_at(A32(0));
    if (!s) RET(~0u, 1);
    close((int)s->host);
    s->used = 0;
    RET(0, 1);
}
static void n_bind(void)                     /* (socket, address, length) */
{
    Socket *s = socket_at(A32(0));
    const struct sockaddr_in a = to_host(A32(1));
    const uint32_t r = answer(s, s ? bind((int)s->host, (const struct sockaddr *)&a, sizeof a) : NONE);
    RET(r, 3);
}
static void n_connect(void)                  /* (socket, address, length) */
{
    Socket *s = socket_at(A32(0));
    const struct sockaddr_in a = to_host(A32(1));
    const uint32_t r = answer(s, s ? connect((int)s->host, (const struct sockaddr *)&a, sizeof a) : NONE);
    if (s && (!r || g_error == WOULD_BLOCK)) s->connecting = 1;
    RET(r, 3);
}
static void n_listen(void)
{
    Socket *s = socket_at(A32(0));
    const uint32_t r = answer(s, s ? listen((int)s->host, (int)A32(1)) : NONE);
    RET(r, 2);
}
static void n_accept(void)                   /* (socket, &address, &length) */
{
    Socket *s = socket_at(A32(0));
    struct sockaddr_in a = { 0 };
    socklen_t length = sizeof a;
    if (!s) RET(~0u, 3);
    s->told &= ~(uint32_t)EV_ACCEPT;
    const intptr_t host = (intptr_t)accept((int)s->host, (struct sockaddr *)&a, &length);
    const uint32_t id = host < 0 ? answer(s, NONE) : keep(host);
    if (id != ~0u) g_socket[id - FIRST].connected = 1, to_game(&a, A32(1), A32(2));
    RET(id, 3);
}

/* Told once that there is something to read; told again after it read. */
static void n_recv(void)                     /* (socket, buffer, length, flags) */
{
    Socket *s = socket_at(A32(0));
    if (s) s->told &= ~(uint32_t)EV_READ;
    const uint32_t r = answer(s, s ? recv((int)s->host, hle_ptr(A32(1)), A32(2), (int)A32(3)) : NONE);
    RET(r, 4);
}
static void n_recvfrom(void)                 /* (socket, buffer, length, flags, &address, &length) */
{
    Socket *s = socket_at(A32(0));
    struct sockaddr_in a = { 0 };
    socklen_t length = sizeof a;
    if (s) s->told &= ~(uint32_t)EV_READ;
    const uint32_t r = answer(s, s ? recvfrom((int)s->host, hle_ptr(A32(1)), A32(2), (int)A32(3), (struct sockaddr *)&a, &length) : NONE);
    if (r != ~0u) to_game(&a, A32(4), A32(5));
    RET(r, 6);
}
static uint32_t sent(Socket *s, intptr_t result)
{
    const uint32_t r = answer(s, result);
    if (s && r == ~0u && g_error == WOULD_BLOCK) s->told &= ~(uint32_t)EV_WRITE;
    return r;
}
static void n_send(void)                     /* (socket, buffer, length, flags) */
{
    Socket *s = socket_at(A32(0));
    const uint32_t r = sent(s, s ? send((int)s->host, hle_ptr(A32(1)), A32(2), QUIET) : NONE);
    RET(r, 4);
}
static void n_sendto(void)                   /* (socket, buffer, length, flags, address, length) */
{
    Socket *s = socket_at(A32(0));
    const struct sockaddr_in a = to_host(A32(4));
    const uint32_t r = sent(s, s ? sendto((int)s->host, hle_ptr(A32(1)), A32(2), QUIET, (const struct sockaddr *)&a, sizeof a) : NONE);
    RET(r, 6);
}

static void n_setsockopt(void)               /* (socket, level, option, &value, length) */
{
    static const struct { uint32_t winsock; int host; } options[] = { { 4, SO_REUSEADDR }, { 8, SO_KEEPALIVE }, { 0x20, SO_BROADCAST }, { 0x1001, SO_SNDBUF }, { 0x1002, SO_RCVBUF } };
    Socket *s = socket_at(A32(0));
    const int value = (int)MEM32(A32(3));
    if (!s) RET(~0u, 5);
    for (size_t i = 0; A32(1) == 0xFFFF && i < sizeof options / sizeof *options; i++) {
        if (options[i].winsock != A32(2)) continue;
        const uint32_t r = answer(s, setsockopt((int)s->host, SOL_SOCKET, options[i].host, (const void *)&value, sizeof value));
        RET(r, 5);
    }
    hle_fatal("setsockopt: option %X of level %X is not known", A32(2), A32(1));
}

static void name_of(int peer)                /* (socket, &address, &length) */
{
    Socket *s = socket_at(A32(0));
    struct sockaddr_in a = { 0 };
    socklen_t length = sizeof a;
    const uint32_t r = answer(s, s ? (peer ? getpeername : getsockname)((int)s->host, (struct sockaddr *)&a, &length) : NONE);
    if (!r) to_game(&a, A32(1), A32(2));
    RET(r, 3);
}
static void n_getsockname(void) { name_of(0); }
static void n_getpeername(void) { name_of(1); }

static void n_gethostname(void)
{
    const uint32_t r = answer(&g_socket[0], gethostname(hle_ptr(A32(0)), A32(1)));
    RET(r, 2);
}
static void n_inet_addr(void) { const uint32_t r = inet_addr(ASTR(0)); RET(r, 1); }
static void n_ntohl(void) { RET(ntohl(A32(0)), 1); }
static void n_ntohs(void) { RET(ntohs((uint16_t)A32(0)), 1); }

/* ---- what the games wait for: a message to a window ---- */

static void n_WSAAsyncSelect(void)           /* (socket, window, message, events) */
{
    Socket *s = socket_at(A32(0));
    if (!s) RET(~0u, 4);
    s->window = A32(1), s->message = A32(2), s->wants = A32(3), s->told = 0;
    RET(0, 4);
}

static void notify(Socket *s, uint32_t event, uint32_t error)
{
    if (!(s->wants & event) || s->told & event) return;
    s->told |= event;
    if (event == EV_READ) s->read_told = SDL_GetTicks();
    hle_post_message(s->window, s->message, FIRST + (uint32_t)(s - g_socket), event | error << 16);
}

/* A name is looked up on a thread of its own; its answer waits here. */
enum { FREE, LOOKING, FOUND };
typedef struct { int state; uint32_t id, window, message, buffer, size, address; char name[256]; } Lookup;
static Lookup g_lookup[8];
static uint32_t g_last_lookup;
static pthread_mutex_t g_lookup_lock = PTHREAD_MUTEX_INITIALIZER;

static void *look_up(void *at)
{
    Lookup *l = at;
#ifdef __EMSCRIPTEN__
    const uint32_t address = page_lookup((int)(l - g_lookup) + 1, l->name);
#else
    struct addrinfo want = { .ai_family = AF_INET }, *found = NULL;
    uint32_t address = 0;
    if (!getaddrinfo(l->name, NULL, &want, &found) && found) memcpy(&address, &((struct sockaddr_in *)found->ai_addr)->sin_addr, 4);
    if (found) freeaddrinfo(found);
#endif
    pthread_mutex_lock(&g_lookup_lock);
    l->address = address, l->state = FOUND;
    pthread_mutex_unlock(&g_lookup_lock);
    return NULL;
}

static void n_WSAAsyncGetHostByName(void)    /* (window, message, name, &hostent, size) */
{
    for (int i = 0; i < 8; i++) {
        Lookup *l = &g_lookup[i];
        pthread_t thread;
        pthread_mutex_lock(&g_lookup_lock);
        const int is_free = l->state == FREE;
        if (is_free) *l = (Lookup){ .state = LOOKING, .id = ++g_last_lookup, .window = A32(0), .message = A32(1), .buffer = A32(3), .size = A32(4) };
        pthread_mutex_unlock(&g_lookup_lock);
        if (!is_free) continue;
        snprintf(l->name, sizeof l->name, "%s", ASTR(2));
        const uint32_t id = l->id;
        if (pthread_create(&thread, NULL, look_up, l)) { l->state = FREE; break; }
        pthread_detach(thread);
        RET(id, 5);
    }
    g_error = NO_BUFFERS;
    RET(0, 5);
}
static void n_WSACancelAsyncRequest(void)
{
    for (int i = 0; i < 8; i++) if (g_lookup[i].state != FREE && g_lookup[i].id == A32(0)) g_lookup[i].message = 0;
    RET(0, 1);
}

static void lookups(void)
{
    for (int i = 0; i < 8; i++) {
        Lookup *l = &g_lookup[i];
        pthread_mutex_lock(&g_lookup_lock);
        const int found = l->state == FOUND;
        pthread_mutex_unlock(&g_lookup_lock);
        if (!found) continue;
        const uint32_t b = l->buffer, name = (uint32_t)strlen(l->name) + 1, need = 32 + name;
        const uint32_t error = !l->address ? NO_HOST : l->size < need ? NO_BUFFERS : 0;
        if (l->message && !error) {                          /* HOSTENT: name, no aliases, family and length, one address */
            MEM32(b) = b + 32, MEM32(b + 4) = b + 20, MEM16(b + 8) = 2, MEM16(b + 10) = 4, MEM32(b + 12) = b + 16;
            MEM32(b + 16) = b + 24, MEM32(b + 20) = 0, MEM32(b + 24) = l->address;
            memcpy(hle_ptr(b + 32), l->name, name);
        }
        if (l->message) hle_post_message(l->window, l->message, l->id, need | error << 16);
        l->state = FREE;
    }
}

/* With every round of the window's messages, on whichever of the game's threads asks for them. */
void net_poll(void)
{
    lookups();
    for (int i = 0; i < SOCKETS; i++) {
        Socket *s = &g_socket[i];
        if (!s->used || !s->wants) continue;
        /* The game's network thread passes over news of a connection its main thread has not listed yet: say it again. */
        if (s->told & EV_READ && SDL_GetTicks() - s->read_told > 100) s->told &= ~(uint32_t)EV_READ;
        const uint32_t open = s->wants & ~s->told;
        struct pollfd p = { .fd = s->host, .events = POLLIN };
        if (s->connecting || open & EV_WRITE) p.events |= POLLOUT;
        if (poll(&p, 1, 0) != 1) continue;
        if (s->connecting) {
            int error = 0;
            socklen_t length = sizeof error;
            if (!(p.revents & (POLLOUT | POLLERR | POLLHUP))) continue;
            getsockopt((int)s->host, SOL_SOCKET, SO_ERROR, (void *)&error, &length);
            s->connecting = 0, s->connected = !error;
#if !defined(_WIN32) && !defined(__EMSCRIPTEN__)
            if (error) errno = error, error = (int)last_error();
#endif
            notify(s, EV_CONNECT, (uint32_t)error);
            if (error) continue;
        }
        if (p.revents & POLLOUT) notify(s, EV_WRITE, 0);
        if (p.revents & (POLLIN | POLLHUP | POLLERR)) {
            char first;
            notify(s, EV_ACCEPT, 0);
            if (!s->connected) { if (p.revents & POLLIN) notify(s, EV_READ, 0); continue; }
            const intptr_t n = recv((int)s->host, &first, 1, MSG_PEEK);
            if (n > 0) notify(s, EV_READ, 0);
            else if (!n) notify(s, EV_CLOSE, 0);
            else if (last_error() != WOULD_BLOCK) notify(s, EV_CLOSE, last_error());
        }
    }
}

#define SHIM(number, name) { "wsock32.dll#" #number, n_##name }, { #name, n_##name }
const win32hle_shim net_shims[] = { SHIM(1, accept), SHIM(2, bind), SHIM(3, closesocket), SHIM(4, connect), SHIM(5, getpeername), SHIM(6, getsockname),
        SHIM(10, inet_addr), SHIM(13, listen), SHIM(14, ntohl), SHIM(15, ntohs), SHIM(16, recv), SHIM(17, recvfrom), SHIM(19, send), SHIM(20, sendto),
        SHIM(21, setsockopt), SHIM(23, socket), SHIM(57, gethostname), SHIM(101, WSAAsyncSelect), SHIM(103, WSAAsyncGetHostByName),
        SHIM(108, WSACancelAsyncRequest), SHIM(111, WSAGetLastError), SHIM(112, WSASetLastError), SHIM(115, WSAStartup), SHIM(116, WSACleanup), { 0, 0 } };
