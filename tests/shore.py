"""Test water entry, abandoned vehicle saves and recovery after a rollover."""
import math
from pathlib import Path
import socket
import sys
import tempfile
import time

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
from driving import position, sync
from integration import host
from seats import setup, board, pose


def move(driver, car):
    time.sleep(.016)
    driver.seq += 1
    driver.send(f"MOVE {driver.seq} 0 1 0 0 0 0")
    for _ in range(100):
        row = driver.read()
        if row[0] == "POSE" and int(row[1]) == driver.seq:
            assert row[13:15] == [car[1], "0"], row
            return row
    raise AssertionError(("no vehicle pose", driver.seq))


def height(row):
    return math.hypot(*position(row)) - 45000.


def check_water(folder, port, save):
    # The ocean is 26 m deep here. Leave a straight approach on a low
    # pier and plenty of room for the observer beside the driver.
    save.write_text("OWB1 1 2\n1 0 44999.5 0 1 0 0 0 1 0 1 0\nSTRETCH 12 1 16\n")
    save.with_suffix(".places").write_text(
        "P Scout 0 45000 0 1 0 0\nP Passenger -2.5 45000 -3.95 1 0 0\n")
    with host(folder, port, "Passenger") as (driver, observer):
        slot, = [i for i, asset in driver.assets.items() if " ".join(asset[9:]) == "Midnight SUV"]
        driver.send(f"ACT 0 0 {-math.atan2(1.68, 3.95)} {slot}")
        car, = [row for row in sync(driver) if row[0] == "BLOCK"]
        assert car in sync(observer)
        time.sleep(.12)
        board(driver, 0, car)
        for _ in range(280):
            row = move(driver, car)
            if height(row) < -1.:
                break
        assert position(row)[2] > 10. and -1.25 < height(row) < -1. and int(row[15]) > 0, row
        driver.send("ASHORE")
        swimmer = pose(driver, None, car)
        assert -2.2 < height(swimmer) < -1.2 and math.dist(position(row), position(swimmer)) > 1.4, swimmer
        sync(observer)
        time.sleep(1.2)
        seen = [r for r in sync(observer) if r[:2] == ["BLOCK", car[1]]]
        assert len(seen) >= 3 and .6 < height(row) - height(seen[-1]) < 1.8, seen[-2:]
        print("PASS: drove off a pier, swam out and observed the empty car sink")
        # The checkpoint must use a settled copy even while the live
        # car is still sinking. Wait for the normal coalesced save.
        time.sleep(3.3)
        latest = [r for r in sync(observer) if r[:2] == ["BLOCK", car[1]]][-1]
        assert -8. < height(latest) < -3., latest
    with host(folder, port, "Passenger") as (driver, observer):
        for peer in (driver, observer):
            parked, = [r for r in peer.blocks if r[1] == car[1]]
            assert -30. < height(parked) < -20., parked
            assert math.dist(position(parked)[::2], position(latest)[::2]) < .3, parked
        print(f"PASS: restart recovered the SUV on the seabed at {-height(parked):.2f} m")
    return slot


def check_roll(folder, port, save, slot):
    # Start partway up a long ramp. The landing deck is banked across
    # the direction of travel, enough for a one-sided impact to tip it.
    slope, bank = .23, .46
    c, s = math.cos(slope), math.sin(slope)
    u, v = math.cos(bank), math.sin(bank)
    save.write_text(
        "OWB1 3 4\n"
        f"1 0 45393.5 60 {u} {v} 0 {-v} {u} 0 1 0\n"
        f"2 0 45400 0 1 0 0 0 {c} {-s} 1 0\n"
        f"3 0 {45400+1.4245*c} {-1.4245*s} 1 0 0 0 {c} {-s} 1 {2*slot}\n"
        "STRETCH 12 1 100 18 1 60 1 1 1\n")
    feet = 45400+.5*c+.22*math.tan(slope)+.008
    save.with_suffix(".places").write_text(
        f"P Scout 2.5 {feet} {-.5*s} 1 0 0\n"
        f"P Passenger -2.5 {feet} {-.5*s} 1 0 0\n")
    with host(folder, port, "Passenger") as (driver, observer):
        assert len(driver.blocks) == 3, (driver.foot, driver.blocks, save.read_text())
        car, = [r for r in driver.blocks if r[1] == "3"]
        board(driver, 0, car)
        checked_air = False
        for _ in range(365):
            row = move(driver, car)
            if not checked_air and int(row[15]) >= 30:
                driver.send("RIGHT_CAR")
                assert int(move(driver, car)[15]) > int(row[15]), row
                checked_air = True
            if abs(int(row[16])) >= 30:
                break
        assert checked_air and 30 <= abs(int(row[16])) < 45 and abs(float(row[18])) > 1.25, row
        observer.send("RIGHT_CAR")
        sync(observer)
        tipped = move(driver, car)
        assert 30 <= abs(int(tipped[16])) < 50, tipped
        driver.send("RIGHT_CAR")
        # A second tap during recovery must not restart the kick. The
        # driver's view and the bystander's snapshots should show the hop.
        recovery = []
        for i in range(36):
            if i == 10:
                driver.send("RIGHT_CAR")
            righted = move(driver, car)
            if not int(righted[16]):
                break
            recovery.append(righted)
        assert 24 <= len(recovery) <= 32, len(recovery)
        ticks = [abs(int(r[16])) for r in recovery]
        assert ticks[0] >= 89 and all(b > a for a, b in zip(ticks, ticks[1:])), ticks
        assert max(map(height, recovery)) > height(tipped)+.2, recovery[12]
        assert any(.6 < abs(float(r[18])) < 1.2 for r in recovery)
        assert righted[15:17] == ["0", "0"] and abs(float(righted[18])) < .55, righted
        # Subtract the support of the *rotated* chassis along the bank
        # normal. Simply rolling across a corner raises the centre too.
        hx, hy, hz = map(float, driver.assets[slot][3:6])

        def clearance(snapshot):
            x, y, _ = position(snapshot)
            nx = u*float(snapshot[6])-v*float(snapshot[5])
            ny = u*float(snapshot[9])-v*float(snapshot[8])
            nz = math.sqrt(max(0., 1.-nx*nx-ny*ny))
            return u*(y-45393.5)-v*x-.5 - (hx*abs(nx)+hy*abs(ny)+hz*nz)

        seen = [r for r in sync(observer) if r[:2] == ["BLOCK", car[1]]]
        assert seen and .13 < max(map(clearance, seen)) < .4, list(map(clearance, seen))
        print("PASS: driver-only righting popped and twisted the car upright after a banked landing")


def run(stage):
    with tempfile.TemporaryDirectory(dir=stage.parent) as tmp:
        with socket.socket() as sock:
            sock.bind(("127.0.0.1", 0))
            port = sock.getsockname()[1]
        folder = Path(tmp) / "shore test"
        setup(stage, folder, port)
        save = folder / "worlds/Seats/data/3081991-45000-continents.owb"
        slot = check_water(folder, port, save)
        check_roll(folder, port, save, slot)


if __name__ == "__main__":
    run(Path(sys.argv[1]).resolve())
