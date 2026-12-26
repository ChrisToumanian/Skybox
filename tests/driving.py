"""Drive a packaged car on a private raised test track with two TCP clients."""
import json
import math
from pathlib import Path
import shutil
import socket
import sys
import tempfile
import time
import zipfile

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
from integration import host


def sync(client):
    client.send("PING")
    rows = []
    while (row := client.read())[0] != "PONG":
        rows.append(row)
    return rows


def position(row):
    return tuple(map(float, row[2:5]))


def run(source, path, index):
    # No saved player positions, catalog, server settings or live worlds are copied.
    path.mkdir()
    shutil.copy2(source / "SkyboxServer.exe", path)
    shutil.copytree(source / "engine", path / "engine")
    packs = path / "assets"
    packs.mkdir()
    for archive in (source / "assets").glob("*.skypack"):
        with zipfile.ZipFile(archive) as pack:
            kind = json.loads(pack.read("asset.json"))["kind"]
        if kind in ("blocks", "car"):
            shutil.copy2(archive, packs)
    with socket.socket() as sock:
        sock.bind(("127.0.0.1", 0))
        port = sock.getsockname()[1]
    (path / "world.yaml").write_text(
        f"world_name: Driving\nseed: 3081991\nradius_m: 45000\nport: {port}\n"
        "bind: 127.0.0.1\nmax_players: 4\nwalk_mps: 4.4\nsprint_mps: 6.4\nocean: true\n")
    (path / "admins.yaml").write_text("admins: [Scout]\n")
    # Use a broad concrete platform clear of the procedural terrain. The
    # watcher can reach the driver's door without standing in the car's path.
    data = path / "worlds" / "Driving" / "data"
    data.mkdir(parents=True)
    save = data / "3081991-45000-continents.owb"
    save.write_text("OWB1 1 2\n1 0 45399.5 0 1 0 0 0 1 0 1 0\nSTRETCH 120 1 120\n")
    save.with_suffix(".places").write_text(
        "P Scout 0 45400 0 1 0 0\nP Watcher 2.35 45400 -3.95 1 0 0\n")

    with host(path, port, "Watcher") as (a, b):
        vehicles = [slot for slot, row in a.assets.items() if row[2] == "24" and int(row[7])]
        assert vehicles, "No drivable car in this stage"
        assert len(vehicles)==4, vehicles
        slot = sorted(vehicles)[index]
        name = " ".join(a.assets[slot][9:])
        assert len(a.blocks) == 1 and a.foot == (0, 45400, 0), a.foot
        a.send(f"ACT 0 0 {-math.atan2(1.68, 3.95)} {slot}")
        car, = [r for r in sync(a) if r[0] == "BLOCK"]
        assert car in sync(b) and int(car[12]) == 2*slot
        time.sleep(.1)
        a.send(f"BOARD {car[1]} 3.1 0")
        assert not any(r[0] == "POSE" and len(r) > 13 for r in sync(a))
        time.sleep(.1)
        a.send(f"BOARD {car[1]} {a.aim_at(car)}")
        start = a.read("POSE")
        assert start[13] == car[1]
        look = b.aim_at(car)
        b.send(f"BOARD {car[1]} {look}")
        assert not any(r[0] == "POSE" and len(r) > 13 for r in sync(b)), "duplicate driver"
        time.sleep(.1)
        b.send(f"ACT 1 {look} {slot}")
        assert not any(r[0] == "DELETE" for r in sync(b)), "removed occupied vehicle"
        time.sleep(.1)
        b.send(f"EDIT {car[1]} {' '.join(car[2:11])} 0 0 0 .1 0 {look} 0")
        b.read("NOTE")
        time.sleep(.2)
        b.send("ACT 1 0 -1.57 0")
        assert not any(r[0] == "DELETE" for r in sync(b)), "removed road under driver"

        def drive(ticks, forward=0, steering=0, brake=0):
            for _ in range(ticks):
                a.seq += 1
                a.send(f"MOVE {a.seq} 0 {forward} {steering} {brake} 0 0")
                row = a.read("POSE")
                assert int(row[1]) == a.seq and row[13] == car[1], row
                time.sleep(.015)
            return row

        cruise = drive(60, forward=1)
        assert position(cruise)[2] > position(start)[2] + 1.
        turn = drive(25, forward=1, steering=1)
        assert math.dist(tuple(map(float, start[5:8])), tuple(map(float, turn[5:8]))) > .025
        coast = drive(12)
        assert math.dist(position(turn), position(coast)) > .3
        stop = drive(55, brake=1)
        assert math.hypot(*map(float, stop[8:11])) < .001
        a.send("ASHORE")
        parked = a.read("BLOCK")
        assert math.dist(position(parked), position(stop)) < .001
        exit_pose = a.read("POSE")
        assert len(exit_pose) == 13 and math.dist(position(exit_pose), position(parked)) > .8
        updates = [r for r in sync(b) if r[0] == "BLOCK"]
        assert 2 <= len(updates) < a.seq and updates[-1] == parked

        # Reclaim the same seat, reverse and switch to flight without ASHORE.
        a.foot, a.east = position(exit_pose), tuple(map(float, exit_pose[5:8]))
        a.send(f"BOARD {car[1]} {a.aim_at(parked)}")
        assert a.read("POSE")[13] == car[1]
        back = drive(24, forward=-1)
        assert math.dist(position(stop), position(back)) > .25
        a.send("FLY")
        assert math.dist(position(a.read("BLOCK")), position(back)) < .001
        assert a.read("FLIGHT")[2] == "1"
        assert len(a.read("POSE")) == 13
        sync(b)
        time.sleep(2.5)
        track = [r for r in sync(b) if r[:2] == ["BLOCK", car[1]]]
        assert len(track) > 6, track
        parked = track[-1]
        # Continue reversing for another ~1.8 m after the pilot leaves.
        assert 1.3 < math.dist(position(parked), position(back)) < 2.2, parked
        assert math.dist(position(parked), position(stop)) > 1.6, parked
        assert [r for r in sync(a) if r[0] == "BLOCK"][-1] == parked
        # Give the coalesced checkpoint time to land before terminating the process.
        time.sleep(3.2)
        assert not any(r[0] == "BLOCK" for r in sync(b)), "car never stopped"
    with host(path, port, "Watcher") as (a, b):
        for client in (a, b):
            assert parked in client.blocks
    print(f"PASS: {name} placement, exclusive driving, edit lock, steering, coasting, braking, "
          "reverse, dismount, flight, observer updates and server restart")


if __name__ == "__main__":
    stage = Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory(dir=stage.parent) as tmp:
        for index in range(4):
            run(stage, Path(tmp) / f"driving test {index}", index)
