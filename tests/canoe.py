"""Exercise a real skypack, two clients, open water and a server restart."""
from pathlib import Path
import math
import shutil
import socket
import sys
import tempfile
import time

sys.dont_write_bytecode = True
sys.path.insert(0,str(Path(__file__).resolve().parent))
from integration import host


def run(stage, path):
    shutil.copytree(stage, path, ignore=shutil.ignore_patterns("worlds", "*.log"))
    with socket.socket() as sock:
        sock.bind(("127.0.0.1", 0))
        port = sock.getsockname()[1]
    (path/"world.yaml").write_text(
        f"world_name: Canal\nseed: 3081991\nradius_m: 45000\nport: {port}\n"
        "bind: 127.0.0.1\nmax_players: 4\nwalk_mps: 4.4\nsprint_mps: 6.4\n"
        "ocean: true\nallow_teleport: true\n")

    def sync(client):
        client.send("PING")
        payload = []
        while True:
            line = client.read()
            if line[0] == "PONG":
                return payload
            if line[0] in ("POSE", "ARRIVE"):
                i = 2 if line[0] == "POSE" else 1
                client.foot = tuple(map(float, line[i:i+3]))
                client.east = tuple(map(float, line[i+3:i+6]))
            payload.append(line)

    with host(path, port, "Watcher") as (a, b):
        slot = next(n for n, row in a.assets.items() if row[2] == "20")
        # Test a placement ray from the water surface after both swimmers settle.
        for i in range(15):
            x = (.5+i*.73/(2*math.pi)) % 1
            for client in (a, b):
                client.send(f"TELEPORT {x} .5")
            time.sleep(.65)
            sync(a)
            sync(b)
            height = math.hypot(*a.foot)-45000
            if height > -1.2:
                continue
            pitch = -math.atan2(height+1.68, 3.8)
            a.send(f"ACT 0 0 {pitch} {slot}")
            result = [r for r in sync(a) if r[0]=="BLOCK"]
            if result:
                break
        else:
            raise AssertionError("No open water for canoe")
        boat, = result
        assert boat in sync(b)
        assert abs(math.hypot(*map(float,boat[2:5]))-45000.12) < .001
        time.sleep(.1)
        # A correct ID alone cannot authorize a through-wall or off-axis click.
        a.send(f"BOARD {boat[1]} 3.1 0")
        assert not sync(a)
        time.sleep(.08)
        a.send(f"BOARD {boat[1]} {a.aim_at(boat)}")
        pose = a.read("POSE")
        assert pose[13] == boat[1], pose
        b.send(f"BOARD {boat[1]} {b.aim_at(boat)}")
        assert not sync(b), "seat claimed twice"
        for i in range(1, 87):
            a.send(f"MOVE {i} 0 {int(i<65)} {int(i>=65)} 0 0 0")
            pose = a.read("POSE")
            assert pose[13] == boat[1]
            if i == 64:
                release = tuple(map(float, pose[2:5]))
            time.sleep(.016)
        end = tuple(map(float, pose[2:5]))
        assert math.dist(end, release)>1.5 and abs(math.hypot(*end)-45000.12) < .001
        a.send("ASHORE")
        final = a.read("BLOCK")
        assert math.dist(tuple(map(float, final[2:5])), end)<.001
        assert len(a.read("POSE")) == 13
        updates = [r for r in sync(b) if r[0]=="BLOCK"]
        assert 1 < len(updates)<46 and math.dist(tuple(map(float,updates[-1][2:5])),end) < .001
        # Movement saves are coalesced into the existing checkpoint timer.
        time.sleep(3.2)
    with host(path, port) as (a,b):
        for client in (a,b):
            restored = next(r for r in client.blocks if r[1] == boat[1])
            assert math.dist(tuple(map(float,restored[2:5])), end)<.001
    print("PASS: water placement, boarding, exclusive seat, steering, coast, dismount, replication and persistence")


if __name__ == "__main__":
    source = Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory(dir=source.parent) as tmp:
        run(source,Path(tmp)/"canoe test")
