"""Join a staged Manhattan world twice and inspect the lookout, city, models and Garage."""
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
from assets import fetch
from integration import host


def check_objects(save, client):
    rows = save.read_text().splitlines()
    header, count, _ = rows[0].split()
    count = int(count)
    assert header == "OWB1" and count >= 1000
    # The avenue extends past the range for street props. While flying,
    # visit its far end and compare the union of the two streamed views
    # with every saved object, including the otherwise invisible cars.
    blocks = list(client.blocks)
    seen = {row[1] for row in blocks}
    assert len(blocks) == len(seen) < count
    distant = [row for row in map(str.split, rows[1:count+1]) if row[0] not in seen]
    for row in distant:
        assert math.dist(client.foot, tuple(map(float, row[1:4]))) > 805, row
    x, y, z = map(float, distant[0][1:4])
    lon = .5 + math.atan2(z, x) / math.tau
    lat = math.acos(y / math.hypot(x, y, z)) / math.pi
    client.send(f"TELEPORT {lon} {lat}")
    client.read("ARRIVE")
    blocks.extend(row for row in client.blocks if row[1] not in seen)
    assert len(blocks) == count, (len(blocks), count)
    # Colours and stretch factors follow the list in the save, but on the wire
    # they are individual optional fields after each object's transform.
    trailers = {r[0]: r[1:] for r in map(str.split, rows[count+1:])}
    colors = trailers.get("COLORS", ["0"]*count)
    scales = trailers.get("STRETCH", ["1"]*(3*count))
    assert len(colors) == count and len(scales) == 3*count
    received = {row[1]: row for row in blocks}
    assert len(received) == count
    for i, row in enumerate(map(str.split, rows[1:count+1])):
        block = received[row[0]]
        assert block[12] == row[11] and math.dist(tuple(map(float, block[2:12])),
                                                   tuple(map(float, row[1:11]))) < 1e-6, block
        assert int(block[13] if len(block) > 13 else 0) == int(colors[i]), block
        assert math.dist(tuple(map(float, block[14:] or [1, 1, 1])),
                         tuple(map(float, scales[3*i:3*i+3]))) < 1e-6, block
        slot = int(block[12]) // 2
        assert slot < 6 or int(client.assets[slot][7]) > 0, block
    return count


def check_models(packs, slots, client):
    checked = set()
    for archive in packs.glob("*.skypack"):
        with zipfile.ZipFile(archive) as pack:
            manifest = json.loads(pack.read("asset.json"))
            key = manifest["id"]
            if not key.startswith("city."):
                continue
            slot, kind, half = slots[key]
            row = client.assets[slot]
            assert slot not in checked and int(row[2]) == kind, (key, row)
            assert math.dist(tuple(map(float, row[3:6])), half) < 1e-5, (key, row)
            assert " ".join(row[9:]) == manifest["name"], row
            assert client.icons[slot] == pack.read(manifest["icon"]), key
            assert fetch(client, row)[12:] == pack.read(manifest["model"]), key
            checked.add(slot)
    assert len(checked) == len(slots) == 26, (checked, slots.keys())


def check_garage(driver, watcher, city, garage, seq):
    assert "Garage" in driver.places and "Garage" in watcher.places
    driver.send("GO Garage")
    arrival = driver.read("ARRIVE")
    assert arrival[-1] == "Garage" and math.dist(tuple(map(float, arrival[1:4])), garage) < .001
    driver.send("FLY")
    assert driver.read("FLIGHT")[1:3] == ["1", "0"]
    # Let the on-foot pose settle onto the asphalt before aiming.
    time.sleep(.25)
    driver.send("PING")
    while (row := driver.read())[0] != "PONG":
        assert row[0] == "POSE" and int(row[1]) == seq, row
        driver.foot = tuple(map(float, row[2:5]))
        driver.east = tuple(map(float, row[5:8]))
    assert math.dist(driver.foot, garage) < .25, driver.foot

    slot, kind, _ = city["city.jeep"]
    assert kind == 24 and " ".join(driver.assets[slot][9:]) == "Trail 4x4"
    def position(row):
        return tuple(map(float, row[2:5]))
    jeep = min((b for b in driver.blocks if int(b[12]) // 2 == slot),
               key=lambda b: math.dist(driver.foot, position(b)))
    assert math.dist(driver.foot, position(jeep)) < 4.1, jeep
    driver.send(f"BOARD {jeep[1]} {driver.aim_at(jeep)}")
    seated = driver.read("POSE")
    assert seated[13] == jeep[1] and math.dist(position(seated), position(jeep)) < .01
    for _ in range(180):
        seq += 1
        driver.send(f"MOVE {seq} 0 1 0 0 0 0 0")
        pose = driver.read("POSE")
        assert int(pose[1]) == seq and pose[13] == jeep[1], pose
        time.sleep(.015)
    distance = math.dist(position(seated), position(pose))
    assert distance > 14., f"Garage lane blocked after {distance:.2f} m"
    driver.send("ASHORE")
    parked = driver.read("BLOCK")
    assert parked[1] == jeep[1] and math.dist(position(parked), position(pose)) < .001
    standing = driver.read("POSE")
    assert len(standing) == 13 and math.dist(position(standing), position(parked)) > .8
    watcher.send("PING")
    updates = []
    while (row := watcher.read())[0] != "PONG":
        if row[0] == "BLOCK" and row[1] == jeep[1]:
            updates.append(row)
    assert len(updates) > 1 and updates[-1] == parked
    return distance


def run(stage, sample, path):
    shutil.copytree(stage, path, ignore=shutil.ignore_patterns("worlds", "*.log", "__pycache__"))
    data = path / "worlds" / "Manhattan" / "data"
    shutil.copytree(sample, data)
    save = data / "3081991-45000-continents.owb"
    places = save.with_suffix(".places").read_text().splitlines()
    spawn, = [tuple(map(float, p[2:5])) for p in map(str.split, places) if p[0] == "S"]
    garage, = [tuple(map(float, p[2:5])) for p in map(str.split, places) if p[:2] == ["L", "Garage"]]
    height = math.hypot(*spawn) - 45000
    assert 55 < height < 90, height
    registry = json.loads((data / "asset-ids.json").read_text())
    city = {key: row for key, row in registry.items() if key.startswith("city.")}

    with socket.socket() as sock:
        sock.bind(("127.0.0.1", 0))
        port = sock.getsockname()[1]
    # Retain the shipped seed and terrain settings. Grant flight only to
    # the observer in this temporary copy, leaving the second player on foot.
    config = path / "world.yaml"
    settings = {"world_name": "Manhattan", "bind": "127.0.0.1", "port": port}
    keep = [line for line in config.read_text().splitlines() if line.partition(":")[0] not in settings]
    config.write_text("\n".join(keep + [f"{k}: {v}" for k, v in settings.items()]) + "\n")
    (path / "admins.yaml").write_text("admins: [Scout]\n")

    with host(path, port, "Visitor") as (observer, walker):
        assert observer.blocks == walker.blocks
        assert observer.assets == walker.assets and observer.icons == walker.icons
        for client in (observer, walker):
            assert client.welcome[2:4] == ["3081991", "45000"] and '"Manhattan"' in client.world
            assert math.dist(client.foot, spawn) < .05, client.foot
            client.send("WATCHSPAWN")
        # Drain any initial gravity corrections before requesting binary chunks.
        time.sleep(.24)
        for client in (observer, walker):
            client.send("PING")
            marker = None
            while (row := client.read())[0] != "PONG":
                if row[0] == "SPAWN":
                    marker = tuple(map(float, row[1:4]))
                else:
                    assert row[0] == "POSE", row
                    client.foot = tuple(map(float, row[2:5]))
            assert marker and math.dist(marker, spawn) < .001, marker
            assert math.dist(client.foot, spawn) < .35, client.foot

        observer.send("FLY")
        assert observer.read("FLIGHT")[1:3] == ["1", "1"]
        observer.read("POSE")
        for seq in range(1, 10):
            observer.send(f"MOVE {seq} 0 0 0 0 1 0 0")
            pose = observer.read("POSE")
            assert int(pose[1]) == seq
        assert math.hypot(*map(float, pose[2:5])) > math.hypot(*observer.foot) + 1., pose
        check_models(path / "assets", city, observer)

        start = walker.foot
        for _ in range(8):
            walker.walk(False)
        assert math.dist(start, walker.foot) > .3, walker.foot
        assert abs(math.hypot(*walker.foot) - math.hypot(*start)) < .1, walker.foot
        observer.send("PING")
        observer.read("PONG")
        remote = observer.read("VISITOR")
        assert remote[9] == "Visitor" and math.dist(tuple(map(float, remote[2:5])), walker.foot) < .01, remote
        count = check_objects(save, observer)
        time.sleep(.55)  # Shared cooldown for coordinate and named travel.
        distance = check_garage(observer, walker, city, garage, seq)
    print(f"PASS: Manhattan, {count} objects across two views, {len(city)} streamed city models, "
          f"{height:.2f} m lookout, flight, walking, GO Garage, {distance:.2f} m drive and replicated dismount")


if __name__ == "__main__":
    source = Path(sys.argv[1]).resolve()
    sample = Path(sys.argv[2]) if len(sys.argv) > 2 else Path(__file__).resolve().parents[1] / "examples" / "manhattan" / "data"
    with tempfile.TemporaryDirectory(dir=source.parent) as temp:
        run(source, sample, Path(temp) / "manhattan test")
