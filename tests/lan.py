"""Exercise real TCP and a disk-backed restart against a disposable world."""
import sqlite3
import os, select, pathlib, socket, subprocess, sys, tempfile, time

class PipePeer:
    def __init__(self):
        self.server_read, self.write = os.pipe()
        self.read, self.server_write = os.pipe()
        for fd in (self.server_read, self.server_write):
            os.set_blocking(fd, False)
    def sendall(self, data):
        assert os.write(self.write, data) == len(data)
    def recv(self, size):
        assert select.select([self.read], [], [], 3)[0]
        return os.read(self.read, size)
    def __enter__(self):
        return self
    def __exit__(self, *args):
        os.close(self.read)
        os.close(self.write)

def connect(name):
    sock = clients.pop(0) if pairs else socket.create_connection(("127.0.0.1", port), timeout=3)
    if not pairs: sock.settimeout(3)
    sock.sendall((name+"\n").encode())
    return sock

def until(sock, token):
    data = b""
    end = time.monotonic()+4
    while token not in data:
        part = sock.recv(32768)
        assert part and time.monotonic()<end, data[-300:]
        data += part
    return data

with tempfile.TemporaryDirectory() as root:
    pairs = "--pairs" in sys.argv
    port = 4177
    if not pairs:
        try:
            probe = socket.socket()
        except PermissionError:
            sys.exit(77)
        with probe:
            probe.bind(("127.0.0.1", 0))
            port = probe.getsockname()[1]
    # A classic (version 4) world: its two airships exist from the start.
    with sqlite3.connect(str(pathlib.Path(root)/"test.db")) as db:
        db.execute("CREATE TABLE terrain_version(v INTEGER)")
        db.execute("INSERT INTO terrain_version VALUES(4)")
    for phase in range(2):
        args = [sys.argv[1], str(pathlib.Path(root)/"test.db"), str(port), "73"]
        if phase==1:
            # Install a stocked crate in the disposable world for the join snapshot.
            with sqlite3.connect(args[1]) as db:
                db.execute("INSERT INTO edits VALUES(0,19,-2,21)")
                db.execute("INSERT INTO machines VALUES(0,19,-2,'0 19 -2 21 0 0 23 4 0 0')")
        kwargs = {}
        if pairs:
            clients = [PipePeer(), PipePeer()]
            kwargs["pass_fds"] = [fd for c in clients for fd in (c.server_read, c.server_write)]
            args.extend(map(str, kwargs["pass_fds"]))
        proc = subprocess.Popen(args, stdout=subprocess.PIPE, **kwargs)
        if pairs:
            for fd in kwargs["pass_fds"]:
                os.close(fd)
        try:
            assert proc.stdout.readline()
            with connect("Ada") as a, connect("Bo") as b:
                if phase == 0:
                    until(a,b"P Bo ")
                    a.sendall(b"0 0.588 -0.29 5 1\n")
                    b.sendall(b"0 0.588 -0.29 5 1\n")
                    until(a,b"E 2 19 -3 10\n")
                    time.sleep(.25)
                    a.sendall(b"0 0 -1.55 1 1\n")
                    until(b,b"E 0 18 0 0\n")
                    until(a,b"P Ada 0.5 18 0.5 ")
                else:
                    snapshot=until(a,b"\n.\n")
                    assert b"E 0 18 0 0\n" in snapshot
                    assert b"E 2 19 -3 10\n" in snapshot
                    assert b"M 0 19 -2 21 0 0 23 4 0 0" in snapshot
                    other=next(row for row in snapshot.splitlines() if row.startswith(b"P Bo "))
                    player=next(row for row in snapshot.splitlines() if row.startswith(b"P Ada "))
                    assert player.split()[8]==b"1",player
                    assert sorted([int(player.split()[22]),int(other.split()[22])])==[1,4]
                    until(b,b"M 0 19 -2 21 0 0 23 4 0 0")
                    a.sendall(b"0 0 0 10 1\n")
                    until(b,b"M 0 19 -2 21 0 0 0 0 0 0")
                    b.sendall(b"24 0 0 0 1\n")
                    time.sleep(.4)
                    a.sendall(b"16 0 -1.55 2 1\n")
                    time.sleep(.2)
                    a.sendall(b"0 0 -1.55 2 1\n")
                    until(b,b"E 0 18 0 1\n")
                    a.sendall(b"0 0 0 26 1\n")
                    until(b,b"D1 0 B2 0 T1 0 A1 0 F1 -1 ")  # aboard ship 0, on the deck
                    a.sendall(b"1 0 0 0 1\n")  # walk forward to the helm
                    time.sleep(1.6)
                    a.sendall(b"0 0 0 5 1\n")  # E: take it
                    until(b,b"F1 0 ")
                    a.sendall(b"1 0 0 0 1\n")  # and fly ahead
                    for sock in (a,b):
                        until(sock,b"D 1.")
                    a.sendall(b"0 0 0 26 1\n")
                    until(b,b"D1 -1\nP Bo ")
        finally:
            proc.terminate()
            proc.wait(timeout=5)
print("Two peers, restart, inventory and rebuilding passed")
