#!/usr/bin/env python3
"""Serve build/wasm/ to this machine only, with the headers WebAssembly threads need, and the network for its game. Usage: serve.py [port]

A page cannot open sockets, so this program opens them for it: one WebSocket at /network, for the page served here and no other.
Each message starts with 16 bytes: operation, slot, port, socket, address, value; an answer has the slot of its question.
"""
import base64
import errno
import functools
import hashlib
import http.server
import os
import select
import socket
import struct
import sys
import threading

FOLDER = os.environ.get('BUILD_DIR') or os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'build', 'wasm')
SERVED = ('index.html', 'edition.js', 'page.js', 'jazz.js', 'jazz.wasm')

HEAD = struct.Struct('<BBHI4si')
OPEN, BIND, LISTEN, CONNECT, SEND, SENDTO, CLOSE, LOOKUP, NAME, OPTION = range(10)      # from the page
REPLY, CONNECTION, ACCEPTED, DATA, FROM, ENDED = range(6)                               # to the page
OPTIONS = {4: socket.SO_REUSEADDR, 8: socket.SO_KEEPALIVE, 0x20: socket.SO_BROADCAST, 0x1001: socket.SO_SNDBUF, 0x1002: socket.SO_RCVBUF}
WINSOCK = {errno.EACCES: 10013, errno.EINVAL: 10022, errno.EMSGSIZE: 10040, errno.EADDRINUSE: 10048, errno.EADDRNOTAVAIL: 10049, errno.ENETDOWN: 10050,
           errno.ENETUNREACH: 10051, errno.ECONNABORTED: 10053, errno.ECONNRESET: 10054, errno.EPIPE: 10054, errno.ENOTCONN: 10057, errno.ETIMEDOUT: 10060,
           errno.ECONNREFUSED: 10061, errno.EHOSTUNREACH: 10065}
BUSY = (errno.EINPROGRESS, errno.EWOULDBLOCK, errno.EAGAIN, getattr(errno, 'WSAEWOULDBLOCK', errno.EAGAIN))
FIRST_ACCEPTED, SOCKETS, MOST_UNSENT = 128, 256, 1 << 22


def number(error):
    """An error as Winsock counts it; on Windows it already is one."""
    return error if error >= 10000 else WINSOCK.get(error, 10050)


class Endpoint:
    def __init__(self, sock, datagram=False, state='new'):
        sock.setblocking(False)
        self.sock, self.datagram, self.state, self.unsent = sock, datagram, state, bytearray()


class Relay:
    """One page's sockets. The page's messages arrive on one thread, the network's news on another."""

    def __init__(self, tell):
        self.tell, self.ends, self.lock, self.age, self.open = tell, {}, threading.RLock(), 0, True
        self.wake, self.woken = socket.socketpair()
        self.wake.setblocking(False)
        threading.Thread(target=self.watch, daemon=True).start()

    def news(self, kind, id_, slot=0, address=('0.0.0.0', 0), value=0, data=b''):
        self.tell(HEAD.pack(kind, slot, address[1], id_, socket.inet_aton(address[0]), value) + data)

    def changed(self):
        try:
            self.wake.send(b'.')
        except OSError:                                 # it is awake enough
            pass

    def close(self):
        with self.lock:
            self.open = False
            for end in self.ends.values():
                end.sock.close()
            self.ends.clear()
        self.changed()

    def take(self, message):
        op, slot, port, id_, address, value = HEAD.unpack_from(message)
        if op > OPTION:
            raise struct.error('unknown operation')      # which closes the connection
        data, to = message[HEAD.size:], (socket.inet_ntoa(address), port)
        if op == LOOKUP:                                # may take seconds, so not on this thread
            threading.Thread(target=self.look_up, args=(slot, data.decode('latin-1')), daemon=True).start()
            return
        with self.lock:
            try:
                found = self.work(op, id_, to, value, data)
                error = 0
            except KeyError:
                found, error = None, 10038              # no such socket
            except OSError as e:
                found, error = None, number(e.errno or 0)
        if op in (OPEN, BIND, LISTEN, NAME, OPTION):
            self.news(REPLY, id_, slot, found or ('0.0.0.0', 0), error)
        self.changed()

    def work(self, op, id_, to, value, data):
        if op == OPEN:
            self.ends[id_] = Endpoint(socket.socket(socket.AF_INET, socket.SOCK_DGRAM if value else socket.SOCK_STREAM), bool(value))
            return None
        end = self.ends[id_]
        if op == BIND:
            end.sock.bind(to)
            end.state = 'open' if end.datagram else end.state
        elif op == LISTEN:
            end.sock.listen(max(1, min(value, 128)))
            end.state = 'listening'
        elif op == CONNECT:
            error = end.sock.connect_ex(to)
            if error and error not in BUSY:
                self.news(CONNECTION, id_, value=number(error))
            else:
                end.state = 'connecting'
        elif op == SEND:
            end.unsent += data
            if len(end.unsent) > MOST_UNSENT:
                self.end(id_, end, 10054)
            else:
                self.flush(id_, end)
        elif op == SENDTO:
            end.state = 'open'
            try:
                end.sock.sendto(data, to)
            except OSError:                             # a datagram may get lost
                pass
        elif op == CLOSE:
            self.ends.pop(id_).sock.close()
        elif op == NAME:
            return end.sock.getsockname()
        elif op == OPTION:
            end.sock.setsockopt(socket.SOL_SOCKET, OPTIONS[value], struct.unpack_from('<i', data)[0])
        return None

    def look_up(self, slot, name):
        try:
            self.news(REPLY, 0, slot, (socket.gethostbyname(name), 0))
        except (OSError, UnicodeError):
            self.news(REPLY, 0, slot, value=11001)

    def end(self, id_, end, error=0):
        end.state = 'over'
        self.news(ENDED, id_, value=error)

    def flush(self, id_, end):
        try:
            while end.unsent:
                del end.unsent[:end.sock.send(end.unsent)]
        except OSError as e:
            if e.errno not in BUSY:
                self.end(id_, end, number(e.errno or 0))

    def watch(self):
        while True:
            with self.lock:
                if not self.open:
                    break
                ends = {e.sock: (i, e) for i, e in self.ends.items() if e.state in ('open', 'listening', 'connecting')}
                read = [s for s, (_, e) in ends.items() if e.state != 'connecting']
                write = [s for s, (_, e) in ends.items() if e.state == 'connecting' or e.unsent]
            try:
                ready = select.select([self.woken, *read], write, write)
            except (OSError, ValueError):               # one was closed meanwhile
                continue
            if self.woken in ready[0]:
                self.woken.recv(4096)
            with self.lock:
                for s in {*ready[0], *ready[1], *ready[2]} - {self.woken}:
                    id_, end = ends[s]
                    if self.ends.get(id_) is end:
                        self.serve(id_, end, s in ready[0])
        self.wake.close()
        self.woken.close()

    def serve(self, id_, end, readable):
        try:
            if end.state == 'connecting':
                error = end.sock.getsockopt(socket.SOL_SOCKET, socket.SO_ERROR)
                end.state = 'over' if error else 'open'
                self.news(CONNECTION, id_, value=number(error) if error else 0)
            elif end.state == 'listening':
                sock, address = end.sock.accept()
                taken = {i % SOCKETS for i in self.ends}
                place = next((n for n in range(FIRST_ACCEPTED, SOCKETS) if n not in taken), None)
                if place is None:
                    sock.close()
                    return
                self.age = self.age % 0x7FFFF + 1
                new = place | self.age << 8
                self.ends[new] = Endpoint(sock, state='open')
                self.news(ACCEPTED, id_, address=address, value=new)
            elif end.datagram and readable:
                data, address = end.sock.recvfrom(65536)
                self.news(FROM, id_, address=address, data=data)
            else:
                self.flush(id_, end)
                if readable and end.state == 'open':
                    data = end.sock.recv(65536)
                    if data:
                        self.news(DATA, id_, data=data)
                    else:
                        self.end(id_, end)
        except OSError as e:
            if e.errno not in BUSY and not end.datagram:        # a datagram nobody took says so on some systems
                self.end(id_, end, number(e.errno or 0))


class Handler(http.server.SimpleHTTPRequestHandler):
    def end_headers(self):
        self.send_header('Cross-Origin-Opener-Policy', 'same-origin')
        self.send_header('Cross-Origin-Embedder-Policy', 'require-corp')
        self.send_header('Cache-Control', 'no-cache')
        super().end_headers()

    def do_GET(self):
        if self.path == '/network':
            self.network()
        else:
            super().do_GET()

    def network(self):
        host, key = self.headers.get('Host', ''), self.headers.get('Sec-WebSocket-Key')
        mine = [f'{name}:{self.server.server_port}' for name in ('127.0.0.1', 'localhost')]
        if host not in mine or self.headers.get('Origin') != 'http://' + host or not key:
            self.send_error(403)
            return
        self.close_connection = True
        accept = base64.b64encode(hashlib.sha1((key + '258EAFA5-E914-47DA-95CA-C5AB0DC85B11').encode()).digest()).decode()
        self.wfile.write(f'HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: {accept}\r\n\r\n'.encode())
        self.connection.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
        self.sending = threading.Lock()
        relay = Relay(self.frame)
        try:
            for message in self.messages():
                relay.take(message)
        except (OSError, struct.error):
            pass
        finally:
            relay.close()

    def frame(self, data):
        size = len(data)
        head = bytes([0x82, size]) if size < 126 else bytes([0x82, 126]) + size.to_bytes(2, 'big') if size < 1 << 16 else bytes([0x82, 127]) + size.to_bytes(8, 'big')
        try:
            with self.sending:
                self.connection.sendall(head + data)
        except OSError:                                 # the page has gone, which messages() finds too
            pass

    def messages(self):
        whole = b''
        while len(head := self.rfile.read(2)) == 2:
            size, kind = head[1] & 127, head[0] & 15
            if size > 125:
                size = int.from_bytes(self.rfile.read(2 if size == 126 else 8), 'big')
            if not head[1] & 128 or size + len(whole) > 1 << 20 or kind == 8:
                return
            mask, data = self.rfile.read(4), self.rfile.read(size)
            if len(data) < size:
                return
            if kind > 2:                                # a ping or its answer
                continue
            whole += (int.from_bytes(data, 'big') ^ int.from_bytes((mask * (size // 4 + 1))[:size], 'big')).to_bytes(size, 'big')
            if head[0] & 128:
                yield whole
                whole = b''

    def send_head(self):
        name = self.path.split('?')[0].lstrip('/') or 'index.html'
        if name not in SERVED:
            self.send_error(404)
            return None
        return super().send_head()

    def log_message(self, *args):
        pass


def server(port, folder=FOLDER):
    http.server.ThreadingHTTPServer.daemon_threads = True
    return http.server.ThreadingHTTPServer(('127.0.0.1', port), functools.partial(Handler, directory=folder))


if __name__ == '__main__':
    with server(int(sys.argv[1]) if len(sys.argv) > 1 else 8000) as s:
        print(f'http://127.0.0.1:{s.server_port}/')
        try:
            s.serve_forever()
        except KeyboardInterrupt:
            pass
