"""Exercise shared terrain in a disposable headless server with real TCP peers."""
from contextlib import closing
import math
from pathlib import Path
import shutil
import socket
import stat
import sys
import tempfile
import time

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
from integration import Client, edit_pack, host


def receive(peer, kind):
    while True:
        row = peer.read()
        if row[0] == kind:
            return row
        assert row[0] == "POSE", row  # Falling when terrain changes underfoot.


def snapshot(peer, *, legacy=False):
    assert peer.terrain_capable and peer.clear_capable
    peer.send("WATCHTERRAIN" if legacy else "WATCHTERRAIN CLEAR")
    result = []
    while (row := peer.read())[0] != "TERRAIN_READY":
        if row[0] != "POSE":
            assert row[0] == "TERRAIN", row
            result.append(row)
    return result


def brush(tool, point, radius=8, stroke=1):
    return f"SCULPT {tool} {' '.join(map(str, point))} {radius} {stroke}"


def paint(a, b, edits, command):
    time.sleep(.13)
    a.send(command)
    edit = receive(a, "TERRAIN")
    assert edit == receive(b, "TERRAIN")
    edits.append(edit)
    return edit


def switch(a, b, old, new):
    a.send(f"REGENERATE {old} {new}")
    for peer in (a, b):
        msg = receive(peer, "PLANET")
        assert int(msg[2]) == new
        while (row := peer.read())[0] != "READY":
            assert row[0] in ("MARK", "BLOCK"), row
        peer.send(f"SYNC {msg[1]}")


def objects(folder, port, log, ground, east, assets):
    def vec(v):
        return " ".join(map(str, v))

    up = [v / math.hypot(*ground) for v in ground]
    south = [east[i-2]*up[i-1] - east[i-1]*up[i-2] for i in range(3)]

    def point(x, y, z=0):
        return [g + i*x + j*y + k*z for g, i, j, k in zip(ground, east, up, south)]

    def asset(kind):
        slot, = [slot for slot, row in assets.items() if row[2] == str(kind) and int(row[7])]
        return 2*slot, float(assets[slot][4])

    tree, th = asset(18)
    car, ch = asset(24)
    boat, bh = asset(20)
    # Start each footing on the same plane, independent of the earlier
    # off-centre drag strokes at the east and west edges of the meadow.
    with log.open("ab") as file:
        file.write(f"TERRAIN 2 {vec(ground)} 5 {math.hypot(*ground)-45000}\n".encode())
    rows = [
        (point(1.05, .46), 1, 0),     # foundation
        (point(1.38, 1.46), 1, 0),    # offset second storey
        (point(1.73, 2.46, .34), 1, 6),  # lamp on top
        (point(2.05, .46), 1, 0),     # adjacent slab just outside the brush
        (point(.9, 7.), 1, 0),        # floating
        (point(0, .45, -1.1), 1, 8),  # freestanding pot
        (point(0, th-.012, 1.05), 1, tree),
        (point(-1.1, ch*.4), .4, car),
        (point(-1.7, bh*.25, .8), .25, boat)
    ]
    save = log.with_suffix(".owb")
    save.write_text(f"OWB1 {len(rows)} {len(rows)+1}\n" + "".join(
        f"{i} {vec(p)} {vec(east)} {vec(up)} {size} {finish}\n"
        for i, (p, size, finish) in enumerate(rows, 1)))
    observer = point(1.38, 1.96, -.30)
    log.with_suffix(".places").write_text(
        f"P Scout {vec(ground)} {vec(east)}\nP Observer {vec(observer)} {vec(east)}\n"
        f"P Late {vec(point(0, 3))} {vec(east)}\nP Driver {vec(point(-2.5, .1))} {vec(east)}\n")

    def positions(blocks):
        return {int(row[1]): tuple(map(float, row[2:5])) for row in blocks}

    moving = {1, 2, 3, 6, 7, 8}
    with host(folder, port, "Observer") as (a, b):
        assert snapshot(a) == snapshot(b)
        original = positions(a.blocks)
        assert original == positions(b.blocks) and len(original) == len(rows)
        # Clear bypasses the terrain support solver, including for the
        # deliberately placed spruce and vehicles inside its footprint.
        a.send(brush(3, ground, 3))
        clear = a.read("TERRAIN")
        assert clear == b.read("TERRAIN") and clear[1] == "3"
        assert "MOVE" not in log.read_text().splitlines()[-1]
        with closing(Client(port, "Late")) as late:
            assert positions(late.blocks) == original
        time.sleep(.13)
        a.send(brush(0, ground, 2))
        assert a.read("TERRAIN") == b.read("TERRAIN")
        lifted = positions([a.read("BLOCK") for _ in moving])
        assert lifted.keys() == moving and lifted == positions([b.read("BLOCK") for _ in moving])
        shifts = {k: [x-y for x, y in zip(v, original[k])] for k, v in lifted.items()}
        assert all(.05 < math.hypot(*v) < .35 for v in shifts.values())
        assert all(math.dist(shifts[i], shifts[1]) < 1e-7 for i in (2, 3))
        pose = b.read("POSE")
        assert math.dist([x-y for x, y in zip(map(float, pose[2:5]), observer)], shifts[1]) < .001
        with closing(Client(port, "Late")) as late:
            assert positions(late.blocks) == original | lifted
        assert b" MOVE " in log.read_bytes()

    # The test host terminates the process abruptly. First restore from
    # the terrain record, then exercise the periodic object checkpoint.
    with host(folder, port) as (a, _):
        assert positions(a.blocks) == original | lifted
        snapshot(a)
        for _ in range(50):
            if "TERRAIN " in save.read_text():
                break
            time.sleep(.1)
        assert "TERRAIN " in save.read_text()
        a.send(brush(1, ground, 2))
        receive(a, "TERRAIN")
        restored = positions([a.read("BLOCK") for _ in moving])
        assert all(math.dist(restored[i], original[i]) < 1e-6 for i in moving)
    with host(folder, port, "Driver") as (a, driver):
        latest = positions(a.blocks)
        assert all(math.dist(latest[i], original[i]) < 1e-6 for i in original)
        assert snapshot(a) == snapshot(driver)
        driver.send("BOARD 8 " + driver.aim_at(driver.blocks[7]))
        assert receive(driver, "POSE")[13] == "8"
        for tool in (0, 2):
            time.sleep(.13)
            a.send(brush(tool, ground, 2))
            assert receive(a, "TERRAIN") == receive(driver, "TERRAIN")
            moved = positions([a.read("BLOCK") for _ in moving])
            assert moved == positions([driver.read("BLOCK") for _ in moving])
            pose = driver.read("POSE")
            assert pose[13] == "8" and math.dist(moved[8], tuple(map(float, pose[2:5]))) < .001
        # Flatten levels all of these independently grounded objects to the
        # new central height, including one directly under a driver.
        for i in moving:
            assert abs(math.dist(original[i], moved[i])-.35) < .001, (i, math.dist(original[i], moved[i]))
    print("PASS  Stacked floor, occupant, lamp, pot, foliage and car move together and recover without drift")


def run(stage, folder):
    (folder / "assets").mkdir(parents=True)
    shutil.copy2(stage / "SkyboxServer.exe", folder)
    shutil.copytree(stage / "engine/runtime", folder / "engine/runtime")
    pack = folder / "assets/Blocks.skypack"
    shutil.copy2(stage / "assets/Blocks.skypack", pack)
    for name in ("Spruce", "Midnight-Sedan", "Lagoon-Canoe"):
        shutil.copy2(stage / f"assets/{name}.skypack", folder / "assets")
    with socket.socket() as sock:
        sock.bind(("127.0.0.1", 0))
        port = sock.getsockname()[1]
    (folder / "world.yaml").write_text(
        f"world_name: Sculpt\nseed: 3081991\nradius_m: 45000\nport: {port}\n"
        "bind: 127.0.0.1\nmax_players: 5\nwalk_mps: 4.4\nsprint_mps: 6.4\n"
        "ocean: true\nallow_teleport: true\n")
    (folder / "admins.yaml").write_text("admins: [Scout]\n")
    log = folder / "worlds/Sculpt/data/3081991-45000-continents.terrain"
    with host(folder, port, "Observer") as (a, b), closing(Client(port, "Older")) as older:
        assert snapshot(a) == snapshot(b) == []
        a.send("GO Meadow")
        a.read("ARRIVE")
        ground = a.foot
        axis = a.east
        radius = math.hypot(*ground)
        # Unsupported tool, out-of-range radius, malformed, far or invented contact.
        for command in (brush(4, ground), brush(0, ground, 1), brush(0, ground, 25),
                        brush(3, ground, 2.99), brush(3, ground, 25), brush(3, ground, stroke=-1),
                        brush(3, ground) + " extra", brush(3, [-v for v in ground]),
                        brush(3, [v * (radius + 25) / radius for v in ground]),
                        brush(2, [v * (radius + 25) / radius for v in ground]),
                        brush(0, ground) + " CAMERA 0 30 0",
                        brush(3, ground) + " CAMERA 0 -4 0"):
            time.sleep(.1)
            a.send(command + "\nPING")
            receive(a, "PONG")
        assert not log.exists()

        edits = []
        # A burst only applies once. The server pushes the standing player up.
        raise_ground = brush(0, ground)
        first = paint(a, b, edits, raise_ground + "\n" + raise_ground)
        assert first[1] == "0" and first[5:] == ["8", "0"]
        raised = receive(a, "POSE")
        assert abs(math.hypot(*map(float, raised[2:5])) - radius - .35) < .001
        camera = " CAMERA 0 2.32 3"
        down = paint(a, b, edits, brush(1, ground) + camera)
        assert abs(math.hypot(*map(float, down[2:5])) - radius - .35) < .001

        flat = paint(a, b, edits, brush(2, ground, 2, 2) + camera)
        assert abs(float(flat[6]) - (radius-45000)) < .001
        east = [x + 2.5 * dx for x, dx in zip(ground, a.east)]
        drag = paint(a, b, edits, brush(2, east, 2, 2))
        assert drag[6] == flat[6]
        assert abs(math.hypot(*map(float, drag[2:5])) - radius) > .001
        west = [x - 2.5 * dx for x, dx in zip(ground, a.east)]
        assert paint(a, b, edits, brush(2, west, 2, 3))[6] != flat[6]
        older.send("PING")
        older.read("PONG")  # Subscribers alone receive terrain messages.
        assert snapshot(older, legacy=True) == edits
        older.send(brush(3, older.foot) + "\nPING")
        receive(older, "PONG")  # A legacy subscription cannot publish Clear.
        clear = paint(a, b, edits, brush(3, ground, 8, 4) + camera)
        assert clear[1] == "3" and clear[5:] == ["8", "0"]
        assert abs(math.hypot(*map(float, clear[2:5])) - radius) < .001
        assert "Update Skybox" in " ".join(receive(older, "NOTE"))
        with closing(Client(port, "Legacy")) as legacy:
            legacy.send("WATCHTERRAIN")
            assert "Update Skybox" in " ".join(receive(legacy, "NOTE"))
        a.send("ENV 540 0 -1")
        assert receive(a, "ENV") == receive(b, "ENV")
        receive(a, "WORLD_OK")
        with closing(Client(port, "Late")) as late:
            assert snapshot(late) == edits
        print("PASS  Replication, contact checks, rate limit, flatten drag and Clear negotiation")
        # Both clients denied by the Clear brush receive a three-second
        # grace period to display the upgrade notice. They cannot send SYNC.
        # Wait for the actual disconnect before starting the two-client test.
        while older.stream.readline():
            pass
        switch(a, b, 3081991, 3081992)
        assert snapshot(a) == snapshot(b) == []
        time.sleep(2.1)
        switch(a, b, 3081992, 3081991)
        assert snapshot(a) == snapshot(b) == edits

    # A partial append never applies. Resume at the last complete, durable row.
    original = log.read_bytes()
    with log.open("ab") as file:
        file.write(b"TERRAIN 3 123")
    with host(folder, port) as (a, b):
        assert snapshot(a) == snapshot(b) == edits
        a.send("GO Meadow")
        a.read("ARRIVE")
        assert math.dist(a.foot, ground) < .001
        # A failed disk write must leave both physics and subscribers alone.
        log.chmod(stat.S_IREAD)
        try:
            a.send(brush(3, ground))
            assert "save" in " ".join(receive(a, "NOTE"))
        finally:
            log.chmod(stat.S_IWRITE | stat.S_IREAD)
        accepted = paint(a, b, edits, brush(0, a.foot, 24))
        assert abs(math.hypot(*map(float, accepted[2:5])) - radius) < .001
        assert log.read_bytes().startswith(original) and b"TERRAIN 3 123" not in log.read_bytes()
    # Exercise the bounded replay queue with a large history. Append a live
    # edit while the other client is still receiving its initial snapshot.
    repeated = b"TERRAIN 0 0 45000 0 8 0\n"
    count = 65535 - len(edits)
    with log.open("ab") as file:
        file.write(repeated * count)
    with host(folder, port) as (a, b):
        assert len(snapshot(a)) == 65535
        a.send("GO Meadow")
        a.read("ARRIVE")
        assert abs(math.hypot(*a.foot) - radius - .35) < .001
        b.send("WATCHTERRAIN CLEAR")
        assert b.read("TERRAIN") == edits[0]
        a.send(brush(3, a.foot))
        last = receive(a, "TERRAIN")
        for edit in edits[1:]:
            assert b.read("TERRAIN") == edit
        expected = repeated.decode().split()
        for _ in range(count):
            assert b.read("TERRAIN") == expected
        assert b.read("TERRAIN") == last
        b.read("TERRAIN_READY")
        time.sleep(.1)
        a.send(brush(3, a.foot))
        assert "limit" in " ".join(receive(a, "NOTE"))
    print("PASS  Ordered replay and concurrent live edit across 65,536 brush records")
    log.write_bytes(original)
    edit_pack(pack, {"blocks.yaml": lambda text: text.replace("allow_remove: true", "allow_remove: false")})
    with host(folder, port) as (a, b):
        assert snapshot(a) == snapshot(b) == edits[:-1]
        a.send(brush(3, a.foot))
        assert "disabled" in " ".join(receive(a, "NOTE"))
        b.send("PING")
        receive(b, "PONG")
    print("PASS  Seed isolation, durable restart, partial record recovery and read-only worlds")
    edit_pack(pack, {"blocks.yaml": lambda text: text.replace("allow_remove: false", "allow_remove: true")})
    objects(folder, port, log, ground, axis, a.assets)


if __name__ == "__main__":
    stage = Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory(dir=stage.parent) as tmp:
        run(stage, Path(tmp))
