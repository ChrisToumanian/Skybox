"""Exercise a real skypack, three riders, one observer and a server restart."""
from contextlib import closing
from pathlib import Path
import math
import shutil
import socket
import sys
import tempfile
import time

sys.dont_write_bytecode = True
sys.path.insert(0,str(Path(__file__).resolve().parent))
from integration import Client, host
import seats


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

    with (host(path, port, "Watcher") as (a, b),
          closing(Client(port, "Bow")) as bow,
          closing(Client(port, "Stern")) as stern):
        riders = [(bow, 1), (stern, 2)]
        players = (a, b, bow, stern)
        slot = next(n for n, row in a.assets.items() if row[2] == "20")
        # Test a placement ray from the water surface after the swimmers settle.
        for i in range(15):
            x = (.5+i*.73/(2*math.pi)) % 1
            for client in players:
                client.send(f"TELEPORT {x} .5")
            time.sleep(.65)
            for client in players:
                sync(client)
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
        for client in (b, bow, stern):
            assert boat in sync(client)
        assert abs(math.hypot(*map(float,boat[2:5]))-45000.12) < .001
        time.sleep(.1)
        # A correct ID alone cannot authorize a through-wall or off-axis click.
        a.send(f"BOARD {boat[1]} 3.1 0")
        assert not sync(a)
        time.sleep(.08)
        a.send(f"BOARD {boat[1]} {a.aim_at(boat)}")
        pose = a.read("POSE")
        assert pose[13] == boat[1], pose
        for peer, seat in riders:
            peer.send(f"BOARD {boat[1]} {peer.aim_at(boat)} {seat}")
            first = seats.pose(peer, seat, boat, paddling=True)
            # Passengers cannot turn the hull or start paddling.
            attempted = seats.move(peer, seat, boat, 1, -1, paddling=True)
            assert attempted[2:11] == first[2:11], attempted
        for seat in (0, 1, 2, 3):
            b.send(f"BOARD {boat[1]} {b.aim_at(boat)} {seat}")
            time.sleep(.08)
            assert not sync(b), ("occupied or invalid seat accepted", seat)
        for i in range(1, 87):
            pose = seats.move(a, 0, boat, int(i<65), int(i>=65), paddling=True)
            if i == 64:
                release = tuple(map(float, pose[2:5]))
            time.sleep(.016)
        end = tuple(map(float, pose[2:5]))
        assert math.dist(end, release)>1.5 and abs(math.hypot(*end)-45000.12) < .001
        for peer, seat in riders:
            updates = [r for r in sync(peer) if r[0] == "POSE"]
            assert updates and all(r[13:] == [boat[1], str(seat)] for r in updates)
            assert updates[-1][2:11] == pose[2:11], (updates[-1], pose)
        a.send("ASHORE")
        final = a.read("BLOCK")
        assert math.dist(tuple(map(float, final[2:5])), end)<.001
        landing = seats.pose(a, None, boat)
        updates = [r for r in sync(b) if r[0]=="BLOCK"]
        assert 1 < len(updates)<46 and math.dist(tuple(map(float,updates[-1][2:5])),end) < .001
        # A departing paddler does not give either passenger control. Each
        # rider steps off alongside their own bench, even after the turn.
        exits = [tuple(map(float, landing[2:5]))]
        for peer, seat in riders:
            stopped = seats.move(peer, seat, boat, 1, 1, paddling=True)
            assert stopped[2:8] == pose[2:8] and math.hypot(*map(float, stopped[8:11])) < .001
            peer.send("ASHORE")
            seats.pose(peer, None, boat)
            assert all(math.dist(peer.foot, other) > .7 for other in exits)
            exits.append(peer.foot)
        print("PASS: both passenger benches, paddle ownership, turning together and separate exits")
        # Movement saves are coalesced into the existing checkpoint timer.
        time.sleep(3.2)
    # Restore the same two saved swimmers near the canoe.
    with host(path, port, "Watcher") as (a,b):
        for client in (a,b):
            restored = next(r for r in client.blocks if r[1] == boat[1])
            assert math.dist(tuple(map(float,restored[2:5])), end)<.001
    print("PASS: water placement, boarding, exclusive seat, steering, coast, dismount, replication and persistence")


if __name__ == "__main__":
    source = Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory(dir=source.parent) as tmp:
        run(source,Path(tmp)/"canoe test")
