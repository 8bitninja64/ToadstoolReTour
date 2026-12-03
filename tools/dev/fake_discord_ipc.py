"""Fake Discord IPC server for testing the game's Rich Presence client (src/app/discord_presence.cpp)
without a real Discord. Standard library only; run with `python -I`.

  python -I tools/dev/fake_discord_ipc.py --name mgtt-test-ipc --log out.jsonl [--seconds 60]
         [--reject] [--drop-after N] [--ping-every S]

Windows: a byte-mode named pipe \\\\.\\pipe\\<name> (like Discord's). Elsewhere: an AF_UNIX socket at
$TMPDIR/<name>. Start the game with MGTT_DISCORD_IPC set to that path. Every event is one JSON line in
the log: connect, handshake (the client's JSON), activity (each SET_ACTIVITY), pong (ok: payload
matched the ping), disconnect. --reject answers the handshake with CLOSE 4000; --drop-after N closes
the connection after N received frames (the server then waits for a reconnect).
"""
import argparse, json, os, struct, sys, threading, time

OP_HANDSHAKE, OP_FRAME, OP_CLOSE, OP_PING, OP_PONG = 0, 1, 2, 3, 4
t0 = time.time()
log_lock = threading.Lock()


def log(f, ev, **kw):
    rec = {"t": round(time.time() - t0, 3), "ev": ev, **kw}
    with log_lock:
        f.write(json.dumps(rec) + "\n")
        f.flush()
    print(json.dumps(rec), flush=True)


if sys.platform == "win32":
    import ctypes
    from ctypes import wintypes
    k32 = ctypes.WinDLL("kernel32", use_last_error=True)
    k32.CreateNamedPipeW.restype = wintypes.HANDLE
    k32.CreateNamedPipeW.argtypes = [wintypes.LPCWSTR, wintypes.DWORD, wintypes.DWORD, wintypes.DWORD,
                                     wintypes.DWORD, wintypes.DWORD, wintypes.DWORD, wintypes.LPVOID]
    k32.ConnectNamedPipe.argtypes = [wintypes.HANDLE, wintypes.LPVOID]
    k32.PeekNamedPipe.argtypes = [wintypes.HANDLE, wintypes.LPVOID, wintypes.DWORD, wintypes.LPVOID,
                                  ctypes.POINTER(wintypes.DWORD), wintypes.LPVOID]
    k32.ReadFile.argtypes = [wintypes.HANDLE, wintypes.LPVOID, wintypes.DWORD, ctypes.POINTER(wintypes.DWORD), wintypes.LPVOID]
    k32.WriteFile.argtypes = [wintypes.HANDLE, wintypes.LPCVOID, wintypes.DWORD, ctypes.POINTER(wintypes.DWORD), wintypes.LPVOID]
    k32.DisconnectNamedPipe.argtypes = [wintypes.HANDLE]
    k32.CloseHandle.argtypes = [wintypes.HANDLE]
    INVALID = wintypes.HANDLE(-1).value

    class Conn:
        def __init__(self, h):
            self.h = h

        def avail(self):
            n = wintypes.DWORD(0)
            if not k32.PeekNamedPipe(self.h, None, 0, None, ctypes.byref(n), None):
                return -1
            return n.value

        def read(self, n):
            buf = ctypes.create_string_buffer(n)
            got = 0
            while got < n:
                r = wintypes.DWORD(0)
                if not k32.ReadFile(self.h, ctypes.byref(buf, got), n - got, ctypes.byref(r), None) or r.value == 0:
                    return None
                got += r.value
            return buf.raw

        def write(self, data):
            w = wintypes.DWORD(0)
            return bool(k32.WriteFile(self.h, data, len(data), ctypes.byref(w), None)) and w.value == len(data)

        def close(self):
            k32.DisconnectNamedPipe(self.h)
            k32.CloseHandle(self.h)

    def endpoint(name):
        return "\\\\.\\pipe\\" + name

    def accept(path):
        h = k32.CreateNamedPipeW(path, 3, 0, 1, 65536, 65536, 0, None)  # duplex, byte mode, blocking
        if h == INVALID or h is None:
            raise OSError("CreateNamedPipeW failed: %d" % ctypes.get_last_error())
        if not k32.ConnectNamedPipe(h, None) and ctypes.get_last_error() != 535:  # 535: already connected
            k32.CloseHandle(h)
            return None
        return Conn(h)
else:
    import socket, select

    class Conn:
        def __init__(self, s):
            self.s = s

        def avail(self):
            r, _, _ = select.select([self.s], [], [], 0)
            if not r:
                return 0
            try:
                d = self.s.recv(65536, socket.MSG_PEEK)
            except OSError:
                return -1
            return len(d) if d else -1

        def read(self, n):
            out = b""
            while len(out) < n:
                d = self.s.recv(n - len(out))
                if not d:
                    return None
                out += d
            return out

        def write(self, data):
            try:
                self.s.sendall(data)
                return True
            except OSError:
                return False

        def close(self):
            self.s.close()

    _srv = None

    def endpoint(name):
        return os.path.join(os.environ.get("TMPDIR", "/tmp"), name)

    def accept(path):
        global _srv
        if _srv is None:
            if os.path.exists(path):
                os.unlink(path)
            _srv = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
            _srv.bind(path)
            _srv.listen(1)
        c, _ = _srv.accept()
        return Conn(c)


def send(c, op, obj):
    data = json.dumps(obj).encode()
    return c.write(struct.pack("<II", op, len(data)) + data)


def recv(c, timeout=0.05):
    """One frame or None (no data yet); raises EOFError when the peer is gone."""
    a = c.avail()
    if a < 0:
        raise EOFError
    if a < 8:
        time.sleep(timeout)
        return None
    hdr = c.read(8)
    if hdr is None:
        raise EOFError
    op, n = struct.unpack("<II", hdr)
    if n > 65536:
        raise EOFError
    body = c.read(n) if n else b""
    if body is None:
        raise EOFError
    return op, body


def serve(args, f):
    path = endpoint(args.name)
    log(f, "listen", path=path)
    while True:
        c = accept(path)
        if c is None:
            continue
        log(f, "connect")
        frames = 0
        ping_n = 0
        last_ping = time.time()
        try:
            while True:
                fr = recv(c)
                if args.ping_every and time.time() - last_ping >= args.ping_every:
                    ping_n += 1
                    last_ping = time.time()
                    send(c, OP_PING, {"n": ping_n})
                if fr is None:
                    continue
                op, body = fr
                frames += 1
                try:
                    j = json.loads(body.decode("utf-8"))
                except ValueError:
                    log(f, "bad_json", op=op, raw=body[:200].decode("latin-1"))
                    j = None
                if op == OP_HANDSHAKE:
                    log(f, "handshake", data=j)
                    if args.reject:
                        send(c, OP_CLOSE, {"code": 4000, "message": "Invalid Client ID"})
                        time.sleep(0.2)
                        break
                    send(c, OP_FRAME, {"cmd": "DISPATCH", "evt": "READY", "data": {"v": 1, "user": {"id": "0", "username": "fake"}}})
                elif op == OP_FRAME:
                    cmd = j.get("cmd") if isinstance(j, dict) else None
                    if cmd == "SET_ACTIVITY":
                        log(f, "activity", activity=j.get("args", {}).get("activity"), pid=j.get("args", {}).get("pid"), nonce=j.get("nonce"))
                        send(c, OP_FRAME, {"cmd": "SET_ACTIVITY", "nonce": j.get("nonce"), "evt": None, "data": {}})
                    else:
                        log(f, "frame", data=j)
                elif op == OP_PONG:
                    log(f, "pong", ok=(j == {"n": ping_n}), data=j)
                elif op == OP_CLOSE:
                    log(f, "client_close", data=j)
                    break
                else:
                    log(f, "unknown_op", op=op)
                if args.drop_after and frames >= args.drop_after:
                    log(f, "drop", frames=frames)
                    args.drop_after = 0  # only once
                    break
        except EOFError:
            pass
        c.close()
        log(f, "disconnect", frames=frames)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--name", default="mgtt-test-ipc")
    ap.add_argument("--log", required=True)
    ap.add_argument("--seconds", type=float, default=60)
    ap.add_argument("--reject", action="store_true")
    ap.add_argument("--drop-after", type=int, default=0)
    ap.add_argument("--ping-every", type=float, default=5)
    args = ap.parse_args()
    with open(args.log, "w") as f:
        threading.Thread(target=serve, args=(args, f), daemon=True).start()
        time.sleep(args.seconds)
        log(f, "end")


if __name__ == "__main__":
    main()
