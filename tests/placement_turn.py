"""Exercise stepped placement rotation on a private flat deck with real clients."""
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
from integration import Client, edit_pack, host
from seats import setup


def check_distance_and_grid(builder, observer):
    assert builder.snap_capable and observer.snap_capable
    assert builder.camera_capable and observer.camera_capable

    def action(command):
        time.sleep(.18)
        builder.send(command)
        rows = [r for r in sync(builder) if r[0] in ("BLOCK", "DELETE")]
        assert rows == [r for r in sync(observer) if r[0] in ("BLOCK", "DELETE")]
        return rows

    def place(x, distance, options):
        yaw = math.atan2(x, distance)
        pitch = -math.atan2(1.68, math.hypot(x, distance))
        return action(f"ACT 0 {yaw} {pitch} {options}")

    # Reject a ray beyond 500 ft and an in-range ray which would snap beyond it.
    assert not place(.23, 152.41, "0")
    assert not place(.23, 152.21, "0 SNAP")
    for options, distance, x, z, paint in (
        ("0", 152.35, .23, -152.35, 0),
        ("0 SNAP", 151.25, .5, -151.5, 0),
        ("2 5 TURN 3 SNAP", 46.7, .5, -46.5, 13),
        ("3 PAINT 4 TURN -2 SNAP", 23.9, .5, -23.5, 4),
    ):
        block, = place(.23, distance, options)
        assert math.dist(position(block), (x, 45400.5, z)) < .0001, block
        assert block[13:] == ([str(paint)] if paint else []), block
        ray = builder.aim_at(block)
        assert not action(f"ACT 2 {ray} 0")  # Ordinary interactions remain local.
        assert action(f"ACT 1 {ray} 0 TARGET {block[1]}") == [["DELETE", block[1]]]
    print("PASS: 500 ft placement, contact snapping, paint, wood, turns and local interaction range")

    # Camera above and behind the player, aimed off axis. The third
    # cube's contact is above eye level, invisible from the avatar.
    def ray(x, y, z):
        return f"{math.atan2(x, 3-z)} {math.atan2(y-4, math.hypot(x, 3-z))}"

    camera = "CAMERA 0 2.32 3"
    stack = []
    for level in range(3):
        block, = action(f"ACT 0 {ray(.32, level, -2.28)} 0 SNAP {camera}")
        assert math.dist(position(block), (.5, 45400.5+level, -2.5)) < .0001, block
        stack.append(block)
    # Both bad offsets would otherwise place a legitimate distant block.
    assert not action("ACT 0 0 -.4 0 CAMERA .5 0 -5")  # inside the stack's shadow
    assert not action("ACT 0 0 -.4 0 CAMERA 0 26 0")   # outside follow-camera range
    top = stack[-1]
    edited, = action(f"EDIT {top[1]} {' '.join(top[2:11])} 0 0 0 0 0 "
                     f"{ray(.5, 3, -2.5)} 4 -1 1 1 1 1 1 1 {camera}")
    assert edited[1] == top[1] and edited[13:] == ["4"], edited
    for level in (2, 1, 0):
        target = stack[level][1]
        assert action(f"ACT 1 {ray(.5, level+1, -2.5)} 0 TARGET {target} {camera}") == [["DELETE", target]]

    # A 155 m ray from the camera can still be within 500 ft of the
    # player. Moving the camera cannot extend the player's actual reach.
    assert not action(f"ACT 0 {ray(.23, 0, -152.41)} 0 {camera}")
    block, = action(f"ACT 0 {ray(.23, 0, -151.25)} 0 SNAP {camera}")
    assert math.dist(position(block), (.5, 45400.5, -151.5)) < .0001, block
    assert action(f"ACT 1 {ray(.5, 1, -151.5)} 0 TARGET {block[1]} {camera}") == [["DELETE", block[1]]]
    print("PASS: off-axis camera stack, paint, delete, obstructed camera and player-relative reach")


def check(builder, observer, port):
    assert builder.turn_capable and observer.turn_capable
    assert builder.undo_capable and observer.undo_capable
    check_distance_and_grid(builder, observer)
    # An explicit bearing locks even player-facing props to the compass.
    # Keep aim points distinct so each ray hits the deck.
    distance = 3.2
    pitch = -math.atan2(1.68, distance)
    placed = []
    for yaw, material, options, steps, paint in (
        (0., 0, "", None, 0),  # Legacy client
        (.9, 0, "", 1, 0),
        (1.8, 2, " 5", -3, 13),
        (2.7, 3, " PAINT 4", 2, 4),
        (3.6, 0, " PAINT 8", -12, 8),
        (4.5, 2, " 0", 12, 0),
        (5.4, 3, "", 0, 0),
        (.24, 0, " PAINT 3", -1, 3),  # Ray clears the first cube, the turned corner overlaps it
    ):
        time.sleep(.18)  # Blocks pack cooldown
        turn = "" if steps is None else f" TURN {steps}"
        builder.send(f"ACT 0 {yaw} {pitch} {material}{options}{turn}")
        block, = [row for row in sync(builder) if row[0] == "BLOCK"]
        assert block in sync(observer), block
        placed.append(block)

        # The turn changes only the basis. A vertical ray offset or rotated
        # placement position would break correspondence with the preview.
        center = (distance * math.sin(yaw), 45400.5, -distance * math.cos(yaw))
        angle = math.radians(15 * (steps or 0))
        assert math.dist(position(block), center) < .0001, block
        assert math.dist(tuple(map(float, block[5:8])), (math.cos(angle), 0., math.sin(angle))) < .0002, block
        assert math.dist(tuple(map(float, block[8:11])), (0., 1., 0.)) < .0002, block
        assert float(block[11]) == 1. and int(block[12]) == 2 * material, block
        assert block[13:] == ([str(paint)] if paint else []), block

    def change(command):
        def updates(peer):
            return [r for r in sync(peer) if r[0] in ("DELETE", "BLOCK", "ERROR", "NOTE")]

        time.sleep(.18)
        builder.send(command)
        rows = updates(builder)
        seen = updates(observer)
        assert rows == seen, (command, rows, seen)
        result, = rows
        return result

    # The first cube already occupied part of this space before deletion.
    # Undo must reproduce the exact ID, transform and paint for both players.
    last = placed[-1]
    assert math.dist(position(placed[0]), position(last)) < 1.
    assert change(f"ACT 1 {builder.aim_at(last)} 0 TARGET {last[1]}") == ["DELETE", last[1]]
    assert change("UNDO_DELETE") == last

    # Move the second cube along its rotated X axis into the restored one.
    second = placed[1]
    assert math.dist(position(second), position(last)) > 1.5
    moved = change(f"EDIT {second[1]} {' '.join(second[2:11])} -1.4 0 0 0 0 {builder.aim_at(second)} 0")
    expected = tuple(x - 1.4 * float(axis) for x, axis in zip(position(second), second[5:8]))
    assert moved[:2] == second[:2] and moved[5:] == second[5:], moved
    assert math.dist(position(moved), expected) < .0001 and math.dist(position(moved), position(last)) < 1., moved
    assert change("UNDO_DELETE") == second
    moved = change(f"EDIT {second[1]} {' '.join(second[2:11])} -.2 0 0 .21 .1 {builder.aim_at(second)} 0 -1 1 1 1 .75 1 1")
    assert moved[:2] == second[:2] and moved[5:11] != second[5:11]
    assert change("UNDO_DELETE") == second
    print("PASS: server undoes committed move, rotation and stretch on both peers")
    print("PASS: undo restored overlapping block, pose and paint. Both players saw the next overlap edit.")

    with closing(Client(port, "Other")) as newcomer:
        assert newcomer.blocks[1:] == placed, newcomer.blocks
        # Malformed ACT packets close the sender's connection. PING distinguishes
        # rejection from a parsed but ignored action (e.g. on cooldown).
        for peer, bad in ((newcomer, "13"), (observer, "-13"), (builder, "1.5")):
            peer.send(f"ACT 0 0 {pitch} 0 TURN {bad}\nPING")
            try:
                for line in peer.stream:
                    assert not line.startswith((b"BLOCK ", b"PONG")), (bad, line)
            except (ConnectionResetError, ConnectionAbortedError):
                pass
    print("PASS: block and prop placement turns, overlap, paint, replication and invalid step rejection")


def run(stage):
    with tempfile.TemporaryDirectory(dir=stage.parent) as tmp:
        with socket.socket() as sock:
            sock.bind(("127.0.0.1", 0))
            port = sock.getsockname()[1]
        folder = Path(tmp) / "placement test"
        setup(stage, folder, port)
        # Extend the deck past the far limit. Fill the opposite hemisphere
        # with blocks counted by the server but outside the streamed region.
        deck, = folder.glob("worlds/*/data/*.owb")

        def populate(count):
            with deck.open("w") as file:
                file.write(f"OWB1 {count} {count+1}\n1 0 45399.5 -64 1 0 0 0 1 0 1 0\n")
                for i in range(2, count+1):
                    file.write(f"{i} {i%128} -45400 {i//128} 1 0 0 0 -1 0 1 0\n")
                file.write("STRETCH 256 1 256" + " 1 1 1"*(count-1) + "\n")

        populate(5328)  # The old default pack refused new blocks above 4096.
        with host(folder, port, "Passenger") as (builder, observer):
            check(builder, observer, port)

        def check_limit(count, message):
            populate(count)
            with host(folder, port, "Passenger") as (builder, observer):
                builder.send("ACT 0 0 -.32 0 SNAP")
                assert message in " ".join(builder.read("NOTE"))
                assert not any(row[0] in ("BLOCK", "NOTE") for row in sync(observer))

        check_limit(16384, "world limit of 16384 objects")
        edit_pack(folder/"assets"/"Blocks.skypack", {
            "blocks.yaml": lambda text: text.replace("max_blocks: 16384", "max_blocks: 4096")})
        check_limit(5328, "block limit of 4096")
        print("PASS: large build enabled, world and custom block limits reported only to the builder")


if __name__ == "__main__":
    run(Path(sys.argv[1]).resolve())
