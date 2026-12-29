"""Open the packaged Venice world and paddle away from its starting pier."""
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
from integration import host


def position(row):
    return tuple(map(float, row[2:5]))


def run(stage, sample, path):
    shutil.copytree(stage, path, ignore=shutil.ignore_patterns("worlds", "*.log"))
    data = path / "worlds" / "Venice" / "data"
    shutil.copytree(sample, data)
    with socket.socket() as sock:
        sock.bind(("127.0.0.1", 0))
        port = sock.getsockname()[1]
    # Keep the shipped seed, terrain generation and radius. A mismatch would
    # silently create another world instead of opening the example.
    config = path / "world.yaml"
    settings = {"world_name": "Venice", "bind": "127.0.0.1", "port": port}
    lines = config.read_text().splitlines()
    for i, line in enumerate(lines):
        key = line.partition(":")[0]
        if key in settings:
            lines[i] = f"{key}: {settings[key]}"
    config.write_text("\n".join(lines) + "\n")

    save = data / "3081991-45000-continents.owb"
    rows = save.read_text().splitlines()
    count = int(rows[0].split()[1])
    assert count >= 3000
    expected = {(row[0], row[11]) for row in map(str.split, rows[1:count+1])}
    slots = {v[0]: 25 if k=="venice.portal" else v[1] for k, v in json.loads((data / "asset-ids.json").read_text()).items()
             if k.startswith("venice.")}
    assert len(slots) == 32
    spawn = position(save.with_suffix(".places").read_text().split())
    with host(path, port, "Visitor") as (rider, visitor):
        for client in (rider, visitor):
            assert len(client.blocks) == count
            assert {(b[1], b[12]) for b in client.blocks} == expected
            for slot, kind in slots.items():
                row = client.assets[slot]
                assert int(row[2]) == kind and int(row[7]) > 0, row
        assert math.dist(rider.foot, spawn) < .05
        canoes = [b for b in rider.blocks if slots.get(int(b[12]) // 2) == 20]
        boat = min(canoes, key=lambda b: math.dist(position(b), rider.foot))
        start = position(boat)
        radius = float(rider.welcome[3])
        # Let the server settle the player on the pier before clicking.
        time.sleep(.18)
        rider.send("PING")
        while (line := rider.read())[0] != "PONG":
            assert line[0] == "POSE", line
            rider.foot, rider.east = position(line), tuple(map(float, line[5:8]))
        assert .7 < math.hypot(*rider.foot) - radius < .85
        # A rejected BOARD command is silent. The first movement tick
        # always sends a pose so the seat check also catches blocked hulls.
        rider.send(f"BOARD {boat[1]} {rider.aim_at(boat)}\nMOVE 1 0 1 0 0 0 0")
        for seq in range(1, 51):
            if seq > 1:
                time.sleep(.017)
                rider.send(f"MOVE {seq} 0 1 0 0 0 0")
            pose = rider.read("POSE")
            assert len(pose) == 14 and pose[13] == boat[1], pose
            assert abs(math.hypot(*position(pose)) - radius - .12) < .001
        end = position(pose)
        distance = math.dist(start, end)
        assert distance > 3, f"Blocked after {distance:.2f} m leaving the pier"
        rider.send("ASHORE")
        parked = rider.read("BLOCK")
        assert parked[1] == boat[1] and math.dist(position(parked), end) < .001
        ashore = rider.read("POSE")
        assert len(ashore) == 13 and .8 < math.dist(position(ashore), end) < 1.2
    print(f"PASS: Venice, {count} pieces, {len(slots)} assets, pier spawn, "
          f"boarding, {distance:.2f} m of open water and dismount")


if __name__ == "__main__":
    source = Path(sys.argv[1]).resolve()
    sample = Path(sys.argv[2]) if len(sys.argv) > 2 else Path(__file__).resolve().parents[1] / "examples" / "venice" / "data"
    with tempfile.TemporaryDirectory(dir=source.parent) as temp:
        run(source, sample, Path(temp) / "venice test")
