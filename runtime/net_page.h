/* The host's sockets for a page, which has none: scripts/serve.py opens them, and one WebSocket carries what goes in and out. */
#pragma once
#include <netdb.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdint.h>
#include <sys/socket.h>

int page_net_ready(void);                    /* whether the server that brought the page passes the network on */
uint32_t page_error(void);                   /* the last one, as Winsock numbers it */
uint32_t page_lookup(int slot, const char *name);      /* waits for the answer; 0: no such name */

int page_socket(int family, int type, int protocol);
int page_close(int s);
int page_bind(int s, const struct sockaddr *a, socklen_t length);
int page_connect(int s, const struct sockaddr *a, socklen_t length);
int page_listen(int s, int most);
int page_accept(int s, struct sockaddr *a, socklen_t *length);
ssize_t page_recvfrom(int s, void *to, size_t size, int flags, struct sockaddr *a, socklen_t *length);
ssize_t page_sendto(int s, const void *from, size_t size, int flags, const struct sockaddr *a, socklen_t length);
int page_setsockopt(int s, int level, int option, const void *value, socklen_t length);
int page_getsockopt(int s, int level, int option, void *value, socklen_t *length);
int page_getsockname(int s, struct sockaddr *a, socklen_t *length);
int page_getpeername(int s, struct sockaddr *a, socklen_t *length);
int page_poll(struct pollfd *p, nfds_t count, int wait);

#define socket page_socket
#define close page_close
#define bind page_bind
#define connect page_connect
#define listen page_listen
#define accept page_accept
#define recv(s, to, size, flags) page_recvfrom(s, to, size, flags, NULL, NULL)
#define recvfrom page_recvfrom
#define send(s, from, size, flags) page_sendto(s, from, size, flags, NULL, 0)
#define sendto page_sendto
#define setsockopt page_setsockopt
#define getsockopt page_getsockopt
#define getsockname page_getsockname
#define getpeername page_getpeername
#define poll page_poll
