"""Exercise per-player object streaming against a private copy of the Windows server."""
from contextlib import contextmanager
from pathlib import Path
import shutil
import socket
import subprocess
import sys
import tempfile
import time


# Keep the full example city, including stretched surfaces and painted pieces.
# Add a workshop high above the north pole and 10,000 props at the south pole.
# The workshop floor is deliberately much larger than the placement ray.
CITY = 1992
FLOOR, BEAM, BEHIND, AHEAD, SOUTH = range(CITY + 1, CITY + 6)
COUNT = SOUTH + 10_000
WORKSHOP = {FLOOR, BEAM, BEHIND}


def fixture(stage, folder, port):
    shutil.copytree(stage, folder, ignore=shutil.ignore_patterns("worlds", "cache", "*.log", "profile*"))
    (folder / "world.yaml").write_text(
        f'world_name: "Regions"\nseed: 3081991\nradius_m: 45000\nport: {port}\nbind: 127.0.0.1\n'
        'max_players: 5\nwalk_mps: 4\nsprint_mps: 20\nocean: true\nallow_teleport: false\n')
    (folder / "admins.yaml").write_text("admins: [Builder]\n")
    data = folder / "worlds" / "Regions" / "data"
    shutil.copytree(Path(__file__).resolve().parents[1] / "examples/manhattan/data", data)
    save = data / "3081991-45000-continents.owb"
    lines = save.read_text().splitlines()
    assert lines[0] == f"OWB1 {CITY} {CITY+1}"
    extra = [
        f"{FLOOR} 0 45399.5 0 1 0 0 0 1 0 1 0",
        # Within range only when the server accounts for the beam's near end.
        f"{BEAM} 770 45399 0 1 0 0 0 1 0 4 0",
        f"{BEHIND} 0 45400 221 1 0 0 0 1 0 1 6",
        f"{AHEAD} 0 45400 -242 1 0 0 0 1 0 1 6",
        f"{SOUTH} 0 -45399.5 0 1 0 0 0 -1 0 1 0",
    ]
    for i in range(10_000):
        extra.append(f"{SOUTH+1+i} {i%100-50} -45400.5 {i//100+10} 1 0 0 0 -1 0 1 14")
    colors, stretch = lines[CITY+1:]
    assert colors.startswith("COLORS ") and stretch.startswith("STRETCH ")
    save.write_text("\n".join([f"OWB1 {COUNT} {COUNT+1}", *lines[1:CITY+1], *extra,
                             colors + " 0"*len(extra),
                             stretch + " 28 1 28 100 1 1" + " 1 1 1"*(len(extra)-2)]) + "\n")
    with save.with_suffix(".places").open("a") as places:
        places.write('P Builder 0 45400 0 1 0 0\nP Neighbor 5 45400 0 1 0 0\n'
                     'T "Workshop" -5 45400 0 1 0 0\nT "South" 0 -45400 0 1 0 0\n')


class Peer:
    """Track exactly what this socket received, including silent loads and evictions."""
    def __init__(self, connection, name):
        self.sock = connection
        self.file = connection.makefile("rb")
        self.objects = {}
        self.rows = self.bytes = self.total = 0
        self.travel_at = 0
        self.send("HELLO 13 " + name)
        assert self.until("WELCOME")[1] == "13"
        self.finish("READY", name + " join")

    def send(self, text):
        self.sock.sendall((text + "\n").encode())

    def until(self, expected):
        deadline = time.monotonic() + 20
        while time.monotonic() < deadline:
            raw = self.file.readline()
            self.total += len(raw)
            row = raw.decode().split()
            assert row, ("connection closed waiting for", expected)
            kind = row[0]
            if kind == "ICON":
                size = int(row[2])
                assert len(self.file.read(size)) == size
                self.total += size
            elif kind == "REGION":
                self.objects.clear()
                self.rows = self.bytes = 0
            elif kind in ("BLOCK", "LOAD"):
                key = int(row[1])
                assert kind != "LOAD" or key not in self.objects, ("duplicate load", key)
                self.objects[key] = row[2:]
                self.rows += 1
                self.bytes += len(raw)
            elif kind in ("DROP", "DELETE"):
                key = int(row[1])
                assert key in self.objects, ("unknown removal", row)
                del self.objects[key]
                self.rows += 1
                self.bytes += len(raw)
            elif kind in ("NOTE", "ERROR", "SHUTDOWN", "BUSY"):
                raise AssertionError(row)
            if kind == expected:
                return row
        raise AssertionError(("timed out waiting for", expected))

    def finish(self, ready, label):
        row = self.until(ready)
        if ready == "ARRIVE":
            assert " ".join(row[7:]) == label, row
        urgent = len(self.objects)
        assert 0 < urgent <= 128, (label, urgent)
        self.until("STREAMED")
        assert self.rows == len(self.objects), ("repeated snapshot rows", label, self.rows)
        print(f"{label}: {urgent} urgent / {self.rows} total objects, "
              f"{self.bytes:,} object bytes, {self.total:,} bytes including other messages")

    def travel(self, label):
        time.sleep(max(0., self.travel_at + .55 - time.monotonic()))
        self.travel_at = time.monotonic()
        self.total = 0
        self.send("TP " + label)
        self.until("REGION")
        self.finish("ARRIVE", label)

    def sync(self):
        self.send("PING")
        self.until("PONG")


@contextmanager
def connected(server, port, name):
    for _ in range(160):
        assert server.poll() is None, "test server failed to start"
        try:
            sock = socket.create_connection(("127.0.0.1", port), timeout=10)
            break
        except ConnectionRefusedError:
            time.sleep(.05)
    else:
        raise AssertionError("test server did not listen")
    with sock:
        peer = Peer(sock, name)
        try:
            yield peer
        finally:
            peer.file.close()


def flight(builder):
    # Cross both sides of the prop subscription boundary without teleporting.
    builder.send("FLY")
    assert builder.until("FLIGHT")[2] == "1"
    builder.until("POSE")
    # Gain clearance first: constant-altitude flight follows a curved surface
    # whereas the workshop deck is flat.
    seq = 10
    builder.send("\n".join(f"MOVE {i} 0 0 0 0 1 0" for i in range(1, seq+1)))
    while int((pose := builder.until("POSE"))[1]) < seq:
        pass
    assert float(pose[3]) > 45400.5, pose
    for direction, loaded, evicted in [(1, AHEAD, BEHIND), (-1, BEHIND, AHEAD)]:
        for _ in range(90):
            time.sleep(.17)
            builder.send("\n".join(f"MOVE {seq+i} 0 {direction} 0 1 0 0" for i in range(1, 11)))
            seq += 10
            while int((pose := builder.until("POSE"))[1]) < seq:
                pass
            builder.sync()
            if loaded in builder.objects and evicted not in builder.objects:
                break
        else:
            raise AssertionError(("flight did not refresh region", direction, pose, builder.objects.keys()))
    print("PASS: continuous movement loads approaching props and evicts departing ones in both directions")


def check(server, port):
    with (connected(server, port, "Builder") as builder,
          connected(server, port, "Neighbor") as neighbor,
          connected(server, port, "Visitor") as visitor):
        assert set(builder.objects) == set(neighbor.objects) == WORKSHOP
        assert builder.objects[BEAM][-3:] == ["100", "1", "1"]
        city = visitor.objects.copy()
        # Building 202 is a city slab 1.8 km away. Small street props stop sooner.
        assert 202 in city and 300 < len(city) <= CITY and max(city) <= CITY
        print(f"PASS: distinct joins in a {COUNT:,}-object world with far skyline retained")

        before = visitor.rows
        builder.send("ACT 0 0 -.72 0 PAINT 3")
        created = builder.until("BLOCK")
        assert neighbor.until("BLOCK") == created and int(created[1]) == COUNT+1
        visitor.sync()
        assert visitor.rows == before and visitor.objects == city
        visitor.travel("Workshop")
        assert visitor.objects == builder.objects == neighbor.objects
        visitor.travel("Spawn")
        assert visitor.objects == city
        before = visitor.rows
        time.sleep(.2)
        builder.send("ACT 1 0 -.72 0")
        deleted = builder.until("DELETE")
        assert deleted == neighbor.until("DELETE") == ["DELETE", created[1]]
        visitor.sync()
        assert visitor.rows == before and visitor.objects == city
        visitor.travel("Workshop")
        assert set(visitor.objects) == WORKSHOP and visitor.objects == neighbor.objects
        print("PASS: placements and removals reach neighbors only, revisits see current state")

        visitor.travel("South")
        assert set(visitor.objects) == set(range(SOUTH, COUNT+1))
        visitor.travel("Spawn")
        visitor.sync()
        assert visitor.objects == city
        print("PASS: dense destination fully streamed and then purged on return")
        flight(builder)


def run(stage):
    with tempfile.TemporaryDirectory(dir=stage.parent) as tmp:
        folder = Path(tmp)/"region test"
        with socket.socket() as sock:
            sock.bind(("127.0.0.1", 0))
            port = sock.getsockname()[1]
        fixture(stage, folder, port)
        server = subprocess.Popen([folder/"SkyboxServer.exe", "--headless"], cwd=folder,
                                  creationflags=subprocess.CREATE_NO_WINDOW)
        try:
            check(server, port)
        finally:
            server.terminate()
            server.wait(timeout=5)


if __name__ == "__main__":
    run(Path(sys.argv[1]).resolve())
