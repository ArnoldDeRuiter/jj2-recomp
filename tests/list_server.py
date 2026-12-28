#!/usr/bin/env python3
"""A list server for Jazz Jackrabbit 2 (1.24), as the games of 1998 expect it: games register over TCP, and players ask which are open.

Usage: list_server.py [ADDRESS]   ports 10053 (ask) and 10054 (register), on 127.0.0.1 unless told otherwise; see decisions, section 4
"""
import socket
import struct
import sys
import threading

ASK, REGISTER = 10053, 10054
REGISTRATION = struct.Struct('<H33sBBB4s')              # the game's port, its name, players, most players, kind, version
games, lock = {}, threading.Lock()


def exactly(link, n):
    data = b''
    while len(data) < n:
        got = link.recv(n - len(data))
        if not got:
            return None
        data += got
    return data


def entry(address, port, name):
    """Length, address and port with their low bytes first, name."""
    name = name[:39]
    return bytes([7 + len(name)]) + socket.inet_aton(address)[::-1] + struct.pack('<H', port) + name


def register(link, address):
    """A game: one registration, then two bytes whenever its players change. It is listed as long as it stays connected."""
    data = exactly(link, REGISTRATION.size)
    if data is None:
        return
    port, name, players, most, kind, version = REGISTRATION.unpack(data)
    name = name.split(b'\0')[0]
    key = (address, port)
    with lock:
        games[key] = (name, link)
    print(f'listed: {address}:{port} "{name.decode("latin-1")}" {players}/{most} kind {kind} version {version.decode("latin-1")}', flush=True)
    try:
        while (change := exactly(link, 2)) is not None:
            print(f'{address}:{port} now has {change[1]} players', flush=True)
    finally:
        with lock:
            if games.get(key, (None, None))[1] is link:
                del games[key]
        print(f'gone: {address}:{port}', flush=True)


def ask(link, address):
    with lock:
        found = [(a, p, name) for (a, p), (name, _) in games.items()]
    link.sendall(b'\x07LIST\x01\x01' + b''.join(entry(*g) for g in found))
    print(f'told {address} of {len(found)} games', flush=True)


def one(serve, link, address):
    try:
        with link:
            serve(link, address)
    except OSError as e:
        print(f'{address}: {e}', flush=True)


def listen(host, port, serve):
    with socket.create_server((host, port)) as server:
        print(f'port {port} is open', flush=True)
        while True:
            link, (address, _) = server.accept()
            threading.Thread(target=one, args=(serve, link, address), daemon=True).start()


if __name__ == '__main__':
    where = sys.argv[1] if len(sys.argv) > 1 else '127.0.0.1'
    threading.Thread(target=listen, args=(where, ASK, ask), daemon=True).start()
    listen(where, REGISTER, register)
