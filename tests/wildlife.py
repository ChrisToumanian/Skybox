"""Exercise the shipped wildlife densities and flight paths on a private server."""
from collections import Counter
from pathlib import Path
import math
import shutil
import socket
import sys
import tempfile
import time

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
from driving import sync
from integration import Client, host


class Observer:
    def __init__(self, peer, biomes=False):
        assert peer.wild_capable
        self.peer = peer
        self.models = {}
        self.live = {}
        self.flights = set()
        self.round_trips = set()
        peer.send("WATCHWILD FISH BIOMES" if biomes else "WATCHWILD")

    def poll(self):
        for row in sync(self.peer):
            if row[0] == "WILD_RESET":
                self.models.clear()
                self.live.clear()
                self.flights.clear()
                self.round_trips.clear()
            elif row[0] == "WILD_TYPE":
                assert int(row[1]) == len(self.models) and len(row) == 6, row
                self.models[row[1]] = int(row[-1])
            elif row[0] == "WILD_DROP":
                self.live.pop(row[1], None)
            elif row[0] == "WILD":
                kind = self.models[row[2]]
                bird = 9 <= kind < 13
                assert len(row) == (15 if bird else 17 if 13 <= kind < 23 else 14), row
                assert 0 <= int(row[3]) <= 0xffffff and all(map(math.isfinite, map(float, row[4:]))), row
                previous = self.live.get(row[1])
                if previous:
                    assert previous[2:4] == row[2:4], (previous, row)
                if bird:
                    duration, lift = float(row[11]), float(row[14])
                    if duration and not lift:
                        start = tuple(map(float, row[4:7]))
                        end = tuple(map(float, row[7:10]))
                        assert 0 < math.dist(start, end) < 3.2 and .53 <= duration <= 1.25, row
                        if previous:
                            assert previous[7:10] == row[4:7]
                    elif duration:
                        start = tuple(map(float, row[4:7]))
                        end = tuple(map(float, row[7:10]))
                        assert 5 - .01 <= math.dist(start, end) <= 50 + .01, row
                        assert 2.59 <= duration <= 11 and 2.2 <= lift <= 22, row
                        self.flights.add(tuple(row))
                        if previous:
                            # A second flight must start at the first landing
                            # after enough server time for its full arc.
                            assert previous[7:10] == row[4:7], (previous, row)
                            if float(previous[11]):
                                landed = float(previous[10]) + float(previous[11])
                                assert float(row[10]) > landed, (previous, row)
                                self.round_trips.add((tuple(previous), tuple(row)))
                    else:
                        assert lift == 0 and row[4:7] == row[7:10], row
                self.live[row[1]] = row
            elif row[0] == "ERROR":
                raise AssertionError(row)


def check(a, b):
    for peer in a, b:
        peer.send("GO Meadow")
        peer.read("ARRIVE")
    first, second = Observer(a, True), Observer(b, True)

    def wait_for(predicate, label, timeout=5.):
        until = time.monotonic() + timeout
        while time.monotonic() < until:
            first.poll()
            second.poll()
            if predicate():
                return
            time.sleep(.08)
        raise AssertionError((label, [(s.models, len(s.live), len(s.flights), len(s.round_trips))
                                      for s in (first, second)]))

    def same_animals():
        return first.live and first.live == second.live

    wait_for(same_animals, "common meadow population")
    assert first.models == second.models and sorted(first.models.values()) == list(range(33))
    counts = Counter(first.models[row[2]] for row in first.live.values())
    rabbits = counts[0]
    birds = sum(n for kind, n in counts.items() if 9 <= kind < 13)
    # Seeded meadow. Compare an ordinary population against the former
    # stress density (~130 rabbits in the 36 m ground spawn radius).
    assert rabbits <= 10 and 0 < birds <= 20 and len(first.live) <= 32, counts
    print(f"PASS: 33 species, both players saw {len(first.live)} animals including "
          f"{rabbits} rabbits and {birds} birds at packaged densities")
    wait_for(lambda: first.flights & second.flights, "shared takeoff", 14.)
    wait_for(lambda: first.round_trips & second.round_trips, "shared landing and departure", 32.)
    print("PASS: identical flights including endpoints, lift, clock, landing and next takeoff")

    meadow = set(first.live)
    a.send("GO Dunes")
    wait_for(lambda: first.live and not meadow.intersection(first.live) and meadow.intersection(second.live),
             "independent wildlife after teleport")
    b.send("GO Dunes")
    wait_for(same_animals, "shared wildlife after reunion")
    assert len(first.live) <= 32
    print(f"PASS: players left the meadow and reunited among {len(first.live)} animals in the dunes")


def run(stage):
    with tempfile.TemporaryDirectory(dir=stage.parent) as tmp:
        path = Path(tmp)
        shutil.copy2(stage/"SkyboxServer.exe", path)
        shutil.copytree(stage/"engine", path/"engine", ignore=shutil.ignore_patterns("*.log", "profile*"))
        shutil.copytree(stage/"assets", path/"assets")
        with socket.socket() as sock:
            sock.bind(("127.0.0.1", 0))
            port = sock.getsockname()[1]
        (path/"world.yaml").write_text(
            f"world_name: Wildlife\nseed: 3081991\nradius_m: 45000\nport: {port}\n"
            "bind: 127.0.0.1\nmax_players: 4\nwalk_mps: 4.4\nsprint_mps: 6.4\n"
            "ocean: true\nallow_teleport: true\n")
        (path/"admins.yaml").write_text("admins: []\n")
        with host(path, port, "Watcher") as peers:
            check(*peers)
            legacy = Client(port, "Legacy")
            try:
                observer = Observer(legacy)
                until = time.monotonic() + 5.
                while len(observer.models) < 13 and time.monotonic() < until:
                    observer.poll()
                    time.sleep(.08)
                assert sorted(observer.models.values()) == list(range(13))
                print("PASS: original WATCHWILD still announces 13 compatible models")
            finally:
                legacy.close()


if __name__ == "__main__":
    run(Path(sys.argv[1]).resolve())
