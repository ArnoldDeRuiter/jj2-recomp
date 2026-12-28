// The page's end of runtime/net_page.c: one WebSocket to scripts/serve.py. These run on the page's thread; the game's worker waits for them.
addToLibrary({
  $PAGE_NET: { socket: null, state: 0, news: 0, reply: 0, queues: {} },

  page_net_open__proxy: 'sync',
  page_net_open__deps: ['$PAGE_NET'],
  page_net_open: (state, news, reply) => {
    const WAITING = 0, CONNECTED = 1, OVER = 2, ERROR = 3;                 // the fields of News
    const REPLY = 0, CONNECTION = 1, ACCEPTED = 2, DATA = 3, FROM = 4, ENDED = 5;
    Object.assign(PAGE_NET, { state, news, reply });
    const say = value => { Atomics.store(HEAP32, state >> 2, value); Atomics.notify(HEAP32, state >> 2); };
    if (location.protocol !== 'http:') return say(3);                      // not scripts/serve.py, and a safe page may not ask
    const socket = PAGE_NET.socket = new WebSocket(`ws://${location.host}/network`);
    socket.binaryType = 'arraybuffer';
    socket.onopen = () => say(2);
    socket.onclose = () => {
      say(3);
      for (let s = 0; s < 256; s++) Atomics.store(HEAP32, (news >> 2) + s * 4 + ERROR, 10050), Atomics.store(HEAP32, (news >> 2) + s * 4 + OVER, 1);
    };
    socket.onmessage = e => {
      const v = new DataView(e.data), kind = v.getUint8(0), slot = v.getUint8(1), port = v.getUint16(2, true), id = v.getUint32(4, true);
      const address = v.getUint32(8, true), value = v.getInt32(12, true);
      if (kind === REPLY) {
        const r = (reply >> 2) + slot * 4;
        Atomics.store(HEAP32, r + 1, value), Atomics.store(HEAP32, r + 2, address | 0), Atomics.store(HEAP32, r + 3, port);
        Atomics.store(HEAP32, r, 1), Atomics.notify(HEAP32, r);
        return;
      }
      const at = id => (news >> 2) + (id & 255) * 4;
      if (kind === ACCEPTED) {                                             // value: the new socket, whose place is the server's to give
        PAGE_NET.queues[value & 255] = { id: value >>> 0, got: [] };
        for (let i = 0; i < 4; i++) Atomics.store(HEAP32, at(value) + i, i === CONNECTED ? 1 : 0);
      }
      const q = PAGE_NET.queues[id & 255];
      if (!q || q.id !== id) return;                                       // for a socket that is closed
      if (kind === CONNECTION) Atomics.store(HEAP32, at(id) + ERROR, value), Atomics.store(HEAP32, at(id) + CONNECTED, value ? -1 : 1);
      else if (kind === ENDED) Atomics.store(HEAP32, at(id) + ERROR, value), Atomics.store(HEAP32, at(id) + OVER, 1);
      else {
        q.got.push({ bytes: new Uint8Array(e.data, kind === ACCEPTED ? 12 : 16), address, port, whole: kind === FROM });
        Atomics.store(HEAP32, at(id) + WAITING, q.got.length);
      }
    };
  },

  page_net_send__proxy: 'sync',
  page_net_send__deps: ['$PAGE_NET'],
  page_net_send: (head, headSize, data, size) => {
    if (PAGE_NET.socket.readyState !== 1) return 0;
    const id = HEAPU32[(head >> 2) + 1], op = HEAPU8[head];
    if (op === 0) PAGE_NET.queues[id & 255] = { id, got: [] };             // OPEN
    if (op === 6) delete PAGE_NET.queues[id & 255];                        // CLOSE
    const message = new Uint8Array(headSize + size);
    message.set(HEAPU8.subarray(head, head + headSize));
    message.set(HEAPU8.subarray(data, data + size), headSize);
    PAGE_NET.socket.send(message);
    return 1;
  },

  // Bytes of a connection, or one whole message; -1: nothing there.
  page_net_take__proxy: 'sync',
  page_net_take__deps: ['$PAGE_NET'],
  page_net_take: (id, to, size, peek, from) => {
    const q = PAGE_NET.queues[id & 255];
    if (!q || q.id !== id >>> 0 || !q.got.length) return -1;
    let n = 0;
    HEAPU32[from >> 2] = q.got[0].address, HEAPU32[(from >> 2) + 1] = q.got[0].port;
    do {
      const m = q.got[0], part = Math.min(size - n, m.bytes.length);
      HEAPU8.set(m.bytes.subarray(0, part), to + n);
      n += part;
      if (peek) break;
      if (m.whole || part === m.bytes.length) q.got.shift(); else m.bytes = m.bytes.subarray(part);
      if (m.whole) break;
    } while (n < size && q.got.length);
    Atomics.store(HEAP32, (PAGE_NET.news >> 2) + (id & 255) * 4, q.got.length);
    return n;
  },
});
