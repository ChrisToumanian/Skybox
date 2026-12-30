"""Exercise shared-system travel against a temporary loopback-only server."""
import contextlib
import math
from pathlib import Path
import shutil
import socket
import sys
import tempfile
import time

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
from integration import Client, host


# For seed 4567, slot 1 is airless, slot 4 is the gas giant.
class Traveler(Client):
    def __init__(self, port, name):
        super().__init__(port, name + " SYSTEM")

    def system(self, index, all_biomes=True):
        assert super().read("SYSTEM")[1:] == ["4567", "16000", str(index), str(int(all_biomes)), "1"]

    def read(self, kind=None):
        if kind == "WELCOME":
            self.system(0)
        return super().read(kind)

    def travel(self, command, index, *, gas=False):
        self.send(f"ORBIT 4567 {command}\nSETTP Stale")  # Input in flight before SYNC.
        return self.transition(index, gas=gas)

    def transition(self, index, *, gas=False, all_biomes=True):
        self.system(index, all_biomes)
        planet = self.read()
        assert planet[0].startswith("PLANET") and int(planet[1]), planet
        self.foot = tuple(map(float, planet[3:6]))
        self.environment = self.read("ENV")
        self.blocks = []
        while True:
            row = self.read()
            if row[0] == "READY":
                break
            assert row[0] in ("BLOCK", "MARK", "CLEARED"), row
            if row[0] == "BLOCK":
                self.blocks.append(row)
        if gas:
            assert "Respawned" in self.read("NOTE")
        self.send(f"SYNC {planet[1]}\nPING")
        self.read("PONG")
        return planet


def check(stage, folder):
    shutil.copytree(stage, folder, ignore=shutil.ignore_patterns("worlds", "data", "cache", "profile*", "*.log"))
    with socket.socket() as sock:
        sock.bind(("127.0.0.1", 0))
        port = sock.getsockname()[1]
    (folder / "world.yaml").write_text(
        f"seed: 4567\nradius_m: 16000\nport: {port}\nbind: 127.0.0.1\n"
        "max_players: 6\nwalk_mps: 4\nsprint_mps: 8\nocean: true\nday_minutes: 23\n"
        "allow_flight: false\nallow_teleport: false\n")
    (folder / "admins.yaml").write_text("admins: [Scout, Pilot]\n")
    with host(folder, port) as (scout, _), contextlib.closing(Traveler(port, "Pilot")) as p:
        with contextlib.closing(Traveler(port, "-")) as guest:
            guest.send("ORBIT 4567 1")
            assert "Permission" in guest.read("WORLD_ERROR")
        for invalid in ("777 1", "4567 0", "4567 9", "4567 1 .5", "4567 1 2 0", "4567 4 .5 .5"):
            p.send("ORBIT " + invalid)
            assert "Invalid" in p.read("WORLD_ERROR")
        home = p.foot
        planet = p.travel("1 .25 .5", 1)
        assert math.hypot(*p.foot[:2]) < .001 and p.foot[2] < -500
        assert p.environment[3:] == ["1", "0"]
        with socket.create_connection(("127.0.0.1", port), timeout=4) as duplicate:
            duplicate.sendall(b"HELLO 14 pILoT SYSTEM\n")
            with duplicate.makefile("rb") as incoming:
                assert incoming.readline().strip() == b"BUSY"
        scout.send("REGENERATE 4567 99")
        assert "home" in scout.read("WORLD_ERROR")
        p.send("REGENERATE " + planet[2] + " 99")
        assert "home" in p.read("WORLD_ERROR")
        p.send("WATCHWILD FISH BIOMES\nPING")
        p.read("WILD_RESET")
        p.read("GROWTH_RESET")
        p.read("GROWTH_END")
        p.read("PONG")
        for yaw in (0, 1, -1, 2, -2, 3):
            time.sleep(.08)
            p.send(f"ACT 0 {yaw} -0.69 0\nPING")
            block = p.read()
            if block[0] == "BLOCK":
                p.read("PONG")
                break
        assert block[0] == "BLOCK"
        time.sleep(.30)
        p.send("WATCHTP\nSETTP Crater")
        pin = p.read("TPPIN")
        assert pin[-1] == "Crater"
        p.read("NOTE")
        scout.send("WATCHTP\nENV 390 0 2")
        env = scout.read("ENV")
        scout.read("WORLD_OK")
        moon = p.read("ENV")
        assert moon[1:3] == env[1:3] and moon[3:] == ["1", "0"]
        time.sleep(.25)
        p.travel("0", 0)
        assert math.dist(home, p.foot) < .01
        assert not p.blocks
        p.send("WATCHTP\nPING")
        p.read("PONG")
    with host(folder, port) as (scout, guest), contextlib.closing(Traveler(port, "Pilot")) as p:
        p.travel("1", 1)
        assert p.blocks == [block]
        p.send("WATCHTP")
        assert p.read("TPPIN") == pin
        assert math.dist(tuple(map(float, pin[1:4])), p.foot) < .01
        time.sleep(.55)
        p.travel("4", 0, gas=True)
        assert abs(math.hypot(*p.foot) - 16000) < 500
        change = 'REGENERATE 4567 4567 "Skybox" 16000 '
        p.send(change + '16000 1 0')
        assert "newer" in p.read("WORLD_ERROR")  # Legacy clients cannot predict restricted terrain.
        scout.close()
        guest.close()
        time.sleep(.30)
        p.send(change + '637814 1 1')
        assert "size." in p.read("WORLD_ERROR")
        time.sleep(.30)
        p.send("SETTP Base")
        assert "Saved" in p.read("NOTE")
        time.sleep(.30)
        p.send(change + '16000 1 0')
        assert p.transition(0, all_biomes=False)[0] == "PLANET_RELIEF3"
        assert "all_biomes: false" in (folder/"world.yaml").read_text()
        p.send("WATCHTP\nPING")
        p.read("PONG")
        time.sleep(2.10)
        p.send(change + '16000 0 1')
        assert p.transition(0)[0] == "PLANET"
        assert "all_biomes: true" in (folder/"world.yaml").read_text()
        p.send("WATCHTP")
        assert p.read("TPPIN")[-1] == "Base"
    print("PASS  Orbital travel, identity, landings, clock, saves, respawn and biome profile changes")


if __name__ == "__main__":
    stage = Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory(dir=stage.parent) as tmp:
        check(stage, Path(tmp)/"orbit test")
