"""Release a moving vehicle on a private, level track with three TCP clients."""
from contextlib import closing
import math
from pathlib import Path
import socket
import sys
import tempfile
import time

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
from driving import position, sync
from integration import Client, host
from seats import board, move, pose, setup


def speed(row):
    return math.hypot(*map(float, row[8:11]))


def updates(peer, car):
    return [row for row in sync(peer) if row[:2] == ["BLOCK", car[1]]]


def check(driver, passenger, observer):
    slot, = [i for i, asset in driver.assets.items() if " ".join(asset[9:]) == "Trail 4x4"]
    driver.send(f"ACT 0 0 {-math.atan2(1.68, 3.95)} {slot}")
    car, = [row for row in sync(driver) if row[0] == "BLOCK"]
    assert car in sync(passenger) and car in sync(observer)
    time.sleep(.12)
    board(driver, 0, car)
    board(passenger, 1, car)
    # Leave enough room to walk back to the driver's door after coasting.
    for _ in range(22):
        cruise = move(driver, 0, car, 1)
        time.sleep(.016)
    initial = speed(cruise)
    assert 2.4 < initial < 3.0 and float(cruise[10]) > 2.4, cruise
    driver.send("ASHORE")
    released = driver.read("BLOCK")
    assert math.dist(position(released), position(cruise)) < .001
    exit_pose = pose(driver, None, car)
    x, y, z = position(exit_pose)
    assert speed(exit_pose) < .001 and abs(x) > 1. and abs(y-45400.) < .03, exit_pose
    assert abs(z-position(released)[2]) < 1., exit_pose
    sync(observer)
    # An empty driver's seat does not allow taking over a moving car.
    observer.send(f"BOARD {car[1]} {observer.aim_at(released)} 0")

    # The passenger follows along but cannot brake or turn the rolling car.
    for _ in range(15):
        rider = move(passenger, 1, car, -1, 1, brake=1)
        time.sleep(.017)
    assert .5*initial < speed(rider) < initial, rider
    assert position(rider)[2] > position(released)[2]+.25 and abs(position(rider)[0]) < .01, rider
    seen = sync(observer)
    assert not any(r[0] == "POSE" and len(r) > 13 for r in seen), seen
    passenger.send("ASHORE")
    # Use a new input sequence so a queued passenger correction can't be
    # mistaken for the response to the exit.
    left = move(passenger, None, car)
    assert position(left)[0]*x < 0 and abs(position(left)[1]-45400.) < .03, left
    print("PASS: stationary driver on the deck, independent passenger coast and exit")

    # Neither player sends input during the rest of the coast. Check both
    # the observer's stream and the driver's view after prediction stops.
    time.sleep(3.2)
    track = [r for r in seen if r[:2] == ["BLOCK", car[1]]] + updates(observer, car)
    assert len(track) >= 10, track[-2:]
    distances = [position(row)[2]-position(released)[2] for row in track]
    assert all(a <= b+.001 for a, b in zip(distances, distances[1:])), distances
    assert distances[-1] > distances[len(track)//2] > .6*distances[-1], distances
    assert 2.5 < distances[-1] < 5.0 and position(track[-1])[2] > position(left)[2]+1.5, distances
    parked = track[-1]
    assert updates(driver, car)[-1] == parked and updates(passenger, car)[-1] == parked
    time.sleep(.4)
    assert not updates(observer, car), "car still moving after rolling to rest"
    feet = move(driver, None, car)
    assert math.dist(position(feet), position(exit_pose)) < .03 and speed(feet) < .001, feet
    boarded = board(driver, 0, parked)
    assert math.dist(position(boarded), position(parked)) < .001 and speed(boarded) < .001, boarded
    print(f"PASS: empty car coasted {distances[-1]:.2f} m, slowed to rest and could be driven again")

    # Motion belongs to the car, even when the driver socket disappears.
    for _ in range(12):
        rolling = move(driver, 0, parked, 1)
        time.sleep(.016)
    assert speed(rolling) > 1.
    driver.close()
    time.sleep(2.)
    final = updates(observer, car)[-1]
    assert position(final)[2] > position(rolling)[2]+.5, final
    assert updates(passenger, car)[-1] == final
    time.sleep(3.2)
    assert not updates(observer, car)
    return final


def run(stage):
    with tempfile.TemporaryDirectory(dir=stage.parent) as tmp:
        with socket.socket() as sock:
            sock.bind(("127.0.0.1", 0))
            port = sock.getsockname()[1]
        folder = Path(tmp)/"coasting test"
        setup(stage, folder, port)
        with host(folder, port, "Passenger") as (driver, passenger):
            with closing(Client(port, "Other")) as observer:
                final = check(driver, passenger, observer)
        with host(folder, port, "Passenger") as peers:
            for peer in peers:
                assert final in peer.blocks
        print("PASS: continued past disconnect, stopped and restored at the observed final pose")


if __name__ == "__main__":
    run(Path(sys.argv[1]).resolve())
