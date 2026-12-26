"""Verify independent seats and driver controls using the real server and three TCP clients."""
from contextlib import closing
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
from driving import position, sync
from integration import Client, host


def setup(stage, folder, port):
    folder.mkdir()
    shutil.copy2(stage/"SkyboxServer.exe", folder)
    shutil.copytree(stage/"engine", folder/"engine", ignore=shutil.ignore_patterns("*.log", "profile*"))
    packs = folder/"assets"
    packs.mkdir()
    for file in (stage/"assets").glob("*.skypack"):
        with zipfile.ZipFile(file) as archive:
            if json.loads(archive.read("asset.json"))["kind"] in ("car", "blocks"):
                shutil.copy2(file, packs)
    (folder/"world.yaml").write_text(
        f"world_name: Seats\nport: {port}\nbind: 127.0.0.1\nseed: 3081991\nradius_m: 45000\n"
        "max_players: 4\nwalk_mps: 4.4\nsprint_mps: 6.4\nocean: true\n")
    (folder/"admins.yaml").write_text("admins: []\n")
    data = folder/"worlds"/"Seats"/"data"
    data.mkdir(parents=True)
    path = data/"3081991-45000-continents.owb"
    # Level road clear of terrain. Keep both bystanders to the sides of the car.
    path.write_text("OWB1 1 2\n1 0 45399.5 0 1 0 0 0 1 0 1 0\nSTRETCH 120 1 120\n")
    path.with_suffix(".places").write_text(
        "P Scout 0 45400 0 1 0 0\nP Passenger -2.5 45400 -3.95 1 0 0\n"
        "P Other 2.5 45400 -3.95 1 0 0\n")


def pose(peer, seat, car, *, paddling=False):
    for _ in range(100):
        row = peer.read()
        if row[0] == "POSE" and int(row[1]) == peer.seq:
            if seat is None:
                assert len(row) == 13, row
            elif paddling:
                assert row[13:] == ([car[1], str(seat)] if seat else [car[1]]), row
            else:
                assert row[13:15] == [car[1], str(seat)] and len(row) == 19, row
                assert row[15:17] == ["0", "0"], row  # flat deck
            peer.foot, peer.east = position(row), tuple(map(float, row[5:8]))
            return row
    raise AssertionError(("no current pose", peer.seq))


def board(peer, seat, car):
    # Dismount leaves 1.5 cm of clearance above the deck. The server may
    # send gravity corrections under the previous sequence number, while
    # BOARD itself has no sequence. Settle with neutral input before aiming.
    for _ in range(8):
        feet = move(peer, None, car)
        if math.hypot(*map(float, feet[8:11])) < .001:
            break
    else:
        raise AssertionError(("could not settle beside car", feet))
    peer.send(f"BOARD {car[1]} {peer.aim_at(car)} {seat}")
    return pose(peer, seat, car)


def move(peer, seat, car, forward=0, turn=0, *, paddling=False, brake=0):
    peer.seq += 1
    peer.send(f"MOVE {peer.seq} 0 {forward} {turn} {brake} 0 0")
    return pose(peer, seat, car, paddling=paddling)


def check(driver, passenger, other):
    slot, = [i for i, asset in driver.assets.items() if " ".join(asset[9:]) == "Trail 4x4"]
    driver.send(f"ACT 0 0 {-math.atan2(1.68, 3.95)} {slot}")
    car, = [row for row in sync(driver) if row[0] == "BLOCK"]
    assert int(car[12]) == slot*2 and car in sync(passenger) and car in sync(other)
    time.sleep(.12)
    start = board(driver, 0, car)
    first = board(passenger, 1, car)
    for seat in (0, 1, 2):  # Both seats are occupied. A third does not exist.
        other.send(f"BOARD {car[1]} {other.aim_at(car)} {seat}")
        time.sleep(.12)
        assert not any(row[0] == "POSE" and len(row) > 13 for row in sync(other)), seat
    # Opt the observer into seat snapshots, just as the desktop client does.
    # POSE alone does not tell observers where to draw the other two players.
    other.send("FLASH 0")
    seen = {}
    until = time.monotonic() + 2
    while len(seen) < 2 and time.monotonic() < until:
        visitor = other.packet("VISITOR")
        if visitor[0] == "VISITOR" and len(visitor) >= 14:
            seen[visitor[9]] = visitor[12:]
    assert seen == {"Scout": ["1", car[1]], "Passenger": ["1", car[1], "1"]}, seen
    print("PASS: Trail 4x4 placed, independent passenger and driver, duplicate seat requests denied")

    # A passenger may look around but cannot control propulsion, lights or horn.
    passenger.send("LIGHTS 1\nHORN")
    for _ in range(18):
        attempted = move(passenger, 1, car, 1, 1)
        time.sleep(.017)
    assert math.dist(position(attempted), position(first)) < .001
    assert math.dist(position(move(driver, 0, car)), position(start)) < .001
    assert not any(row[0] in ("BLOCK", "HORN", "LIGHTS") for row in sync(other))
    driver.send("LIGHTS 1\nHORN")
    time.sleep(.25)
    for peer in (driver, passenger, other):
        received = sync(peer)
        assert ["LIGHTS", car[1], "1"] in received, received
        horn, = [row for row in received if row[0] == "HORN"]
        assert math.dist(tuple(map(float, horn[1:])), position(car)) < .001
    print("PASS: driver-only movement, replicated headlights and spatial horn")

    for i in range(68):
        cruise = move(driver, 0, car, .62 if i < 15 else 1, .65 if i > 48 else 0)
        time.sleep(.017)
    distance = math.dist(position(cruise), position(start))
    assert distance > 2., cruise
    # No passenger input was sent during the entire drive.
    updates = [row for row in sync(passenger) if row[0] == "POSE"]
    assert updates and all(row[13:15] == [car[1], "1"] for row in updates), updates[-2:]
    assert math.dist(position(updates[-1]), position(cruise)) < .001
    assert updates[-1][5:11] == cruise[5:11] and updates[-1][15:] == cruise[15:], (updates[-1], cruise)
    assert math.dist(position(updates[-1]), position(first)) > 2.
    print(f"PASS: idle passenger followed over {distance:.1f} m under driver control")

    # The host continues an idle driver's momentum. Stop before
    # testing re-entry into the same parked car.
    for _ in range(48):
        stopped = move(driver, 0, car, brake=1)
        time.sleep(.017)
    assert math.hypot(*map(float, stopped[8:11])) < .001
    sync(passenger)
    # The passenger can leave and board while the driver retains control.
    passenger.send("ASHORE")
    exited = pose(passenger, None, car)
    assert math.dist(position(exited), position(cruise)) > .8
    parked = next(row for row in reversed(sync(other)) if row[:2] == ["BLOCK", car[1]])
    time.sleep(.12)
    board(passenger, 1, parked)
    driver.send("ASHORE")
    driver_exit = pose(driver, None, parked)
    # An in-flight controller message after unseating should not walk or disconnect.
    late = move(driver, None, parked, .35, -.22)
    assert math.dist(position(driver_exit), position(late)) < .02
    time.sleep(.25)
    assert ["LIGHTS", car[1], "-1"] in sync(other)
    still_seated = move(passenger, 1, parked, 1)
    assert math.dist(position(still_seated), position(stopped)) < .001
    assert math.hypot(*map(float, still_seated[8:11])) < .001
    passenger.send("ASHORE")
    final_exit = pose(passenger, None, parked)
    assert math.dist(position(driver_exit), position(final_exit)) > .7
    time.sleep(.12)
    board(driver, 0, parked)
    board(passenger, 1, parked)
    print("PASS: separate exits, driver cleanup, occupied passenger seat preserved, both seats reusable")


def run(stage):
    with tempfile.TemporaryDirectory(dir=stage.parent) as tmp:
        with socket.socket() as sock:
            sock.bind(("127.0.0.1", 0))
            port = sock.getsockname()[1]
        folder = Path(tmp)/"seat test"
        setup(stage, folder, port)
        with host(folder, port, "Passenger") as (driver, passenger):
            with closing(Client(port, "Other")) as other:
                check(driver, passenger, other)


if __name__ == "__main__":
    run(Path(sys.argv[1]).resolve())
