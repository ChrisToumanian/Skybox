"""Check wildlife replication and pack reloads on two live loopback connections."""
import json
import math
from pathlib import Path
import shutil
import socket
import sys
import tempfile
import time

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
from driving import sync
from integration import edit_pack, host


class Wildlife:
    def __init__(self, client):
        self.client = client
        self.generation = 0
        self.types = {}
        self.live = {}
        self.hops = set()
        client.send("WATCHWILD")

    def poll(self):
        for row in sync(self.client):
            if row[0] == "WILD_RESET":
                self.generation += 1
                self.types.clear()
                self.live.clear()
                self.hops.clear()
            elif row[0] == "WILD_TYPE":
                assert self.generation and len(row) > 2 and row[1] == "0", row
                self.types[row[1]] = row[2:]
            elif row[0] == "WILD_DROP":
                self.live.pop(row[1], None)
            elif row[0] == "WILD":
                assert len(row) == 14 and row[2] in self.types, row
                assert int(row[1]) > 0 and 0 <= int(row[3]) <= 0xffffff, row
                values = list(map(float, row[4:]))
                assert all(map(math.isfinite, values)), row
                start, end = values[:3], values[3:6]
                duration, size = values[7:9]
                assert size > 0 and duration >= 0, row
                previous = self.live.get(row[1])
                if previous:
                    assert previous[2:4] == row[2:4], (previous, row)
                    if previous[7:10] != row[7:10] and math.dist(start, end) > .01:
                        # Both observers are stationary. A rabbit must finish
                        # its last landing and turn before the next bound.
                        assert previous[7:10] == row[4:7], (previous, row)
                        assert values[6] >= float(previous[10]) + float(previous[11]) + .1, row
                        assert duration >= .16 and math.dist(start, end) < 1.45, row
                        self.hops.add(tuple(row))
                self.live[row[1]] = row
            elif row[0] == "ERROR":
                raise AssertionError(row)


def check(a, b, pack):
    for client in (a, b):
        client.send("GO Meadow")
        client.read("ARRIVE")
    assert a.foot == b.foot
    first, second = Wildlife(a), Wildlife(b)

    def wait_for(predicate, description, timeout=5.):
        until = time.monotonic() + timeout
        while time.monotonic() < until:
            first.poll()
            second.poll()
            if predicate():
                return
            time.sleep(.08)
        status = [(w.generation, w.types, len(w.live), len(w.hops)) for w in (first, second)]
        raise AssertionError((description, status))

    def shared():
        return first.types == second.types and first.live.keys() & second.live.keys()

    def cleared():
        return not first.live and not second.live

    def reload(change, ready, description):
        before = first.generation, second.generation
        change()
        wait_for(lambda: first.generation > before[0] and second.generation > before[1] and ready(),
                 description)

    wait_for(shared, "shared nearby rabbits")
    # Compare complete messages, including the server clock and both endpoints.
    # A repeated initial snapshot must not pass as an actual hop.
    def grazing():
        for row in first.hops & second.hops:
            start, end = tuple(map(float, row[4:7])), tuple(map(float, row[7:10]))
            if math.dist(a.foot, start) > 6:
                length = math.dist(start, end)
                assert length < .85 and length / float(row[11]) < 2.2, row
                return True
        return False

    wait_for(grazing, "synchronized short grazing hop", timeout=12.)
    print("PASS: both players saw the same rabbits taking short grazing hops")

    def disable(text):
        config = json.loads(text)
        assert config["spawnrate"] > 0
        config["spawnrate"] = 0
        return json.dumps(config)

    original = pack.read_bytes()

    # Force a generous detection radius in this temporary world. At the
    # normal five metres only a handful of spawns begin within reach.
    def shy(text):
        config = json.loads(text)
        config.update(fleeDistance=22, runChance=0, temperament="shy")
        return json.dumps(config)

    reload(lambda: edit_pack(pack, {"critter.json": shy}), shared, "shy species")

    def fleeing():
        fast = set()
        for row in first.hops & second.hops:
            start, end = tuple(map(float, row[4:7])), tuple(map(float, row[7:10]))
            initial = math.dist(a.foot, start)
            assert math.dist(end, a.foot) >= min(22., initial)-.001, row
            if initial < 20 and math.dist(end, a.foot) > initial + .9 and math.dist(start, end) > 5 * float(row[11]):
                fast.add(row[1])
        return len(fast) >= 3

    wait_for(fleeing, "players causing synchronized flight")
    print("PASS: multiple shy rabbits fled from the players at running speed")
    reload(lambda: edit_pack(pack, {"critter.json": disable}), cleared, "zero spawn rate")
    # Allow the next simulation ticks to run, guarding against a reset that
    # temporarily emptied the scene but left the old spawning rules active.
    time.sleep(.55)
    first.poll()
    second.poll()
    assert cleared(), "rabbits respawned with spawnrate set to zero"
    pack_tmp = pack.with_suffix(".tmp")
    pack_tmp.write_bytes(original)
    reload(lambda: pack_tmp.replace(pack), shared, "rabbits after re-enabling")
    print("PASS: zero spawn rate cleared wildlife and restoring the pack respawned it")

    removed = pack.parent.parent/pack.name
    reload(lambda: pack.rename(removed),
           lambda: cleared() and not first.types and not second.types, "removed pack")
    reload(lambda: removed.rename(pack), shared, "reinstalled pack")
    print("PASS: uninstalling and reinstalling the pack updated both players without reconnecting")


def run(stage):
    with tempfile.TemporaryDirectory(dir=stage.parent) as tmp:
        path = Path(tmp)
        shutil.copy2(stage/"SkyboxServer.exe", path)
        shutil.copytree(stage/"engine", path/"engine", ignore=shutil.ignore_patterns("*.log", "profile*"))
        (path/"assets").mkdir()
        pack = path/"assets"/"Rabbits.skypack"
        shutil.copy2(stage/"assets"/pack.name, pack)
        # Keep the stress population isolated to this private world. Several
        # concurrent escape paths would be unlikely at the play density.
        def stress(text):
            config = json.loads(text)
            assert config["spawnrate"] == .5
            config["spawnrate"] = 32
            return json.dumps(config)

        edit_pack(pack, {"critter.json": stress})
        with socket.socket() as sock:
            sock.bind(("127.0.0.1", 0))
            port = sock.getsockname()[1]
        (path/"world.yaml").write_text(
            f"world_name: Wildlife\nseed: 3081991\nradius_m: 45000\nport: {port}\n"
            "bind: 127.0.0.1\nmax_players: 4\nwalk_mps: 4.4\nsprint_mps: 6.4\n"
            "ocean: true\nallow_teleport: true\n")
        (path/"admins.yaml").write_text("admins: []\n")
        with host(path, port, "Watcher") as peers:
            check(*peers, pack)


if __name__ == "__main__":
    run(Path(sys.argv[1]).resolve())
