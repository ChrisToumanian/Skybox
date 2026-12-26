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
from integration import Client, host
from seats import setup


def check(builder, observer, port):
    assert builder.turn_capable and observer.turn_capable
    assert builder.undo_capable and observer.undo_capable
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
        with host(folder, port, "Passenger") as (builder, observer):
            check(builder, observer, port)


if __name__ == "__main__":
    run(Path(sys.argv[1]).resolve())
