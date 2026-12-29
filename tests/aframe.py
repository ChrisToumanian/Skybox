"""Place a cabin, use its entrance, and verify it with another player and a restart."""
import math
from pathlib import Path
import shutil
import socket
import sys
import tempfile
import time

sys.dont_write_bytecode = True
from inset import changes, setup
from integration import host


def run(stage):
    with tempfile.TemporaryDirectory(dir=stage.parent) as tmp:
        with socket.socket() as sock:
            sock.bind(("127.0.0.1", 0))
            port = sock.getsockname()[1]
        path = Path(tmp) / "cabin"
        save = setup(stage, path, port)
        shutil.copy2(stage / "assets" / "Aframe.skypack", path / "assets")
        # Keep just the raised level pad and the two starting positions.
        save.write_text("OWB1 1 2\n1 0 45399.5 0 1 0 0 0 1 0 1 0\nSTRETCH 120 1 120\n")
        with host(path, port, "Watcher") as (a, b):
            slot, = [i for i, row in a.assets.items() if " ".join(row[9:]) == "A-Frame Cabin"]

            def act(command):
                time.sleep(.23)
                a.send(command)
                rows = changes(a)
                assert rows == changes(b), rows
                assert len(rows) == 1 and rows[0][0] == "BLOCK", rows
                return rows[0]

            def walk(ticks, forward=1, side=0):
                for _ in range(ticks):
                    a.seq += 1
                    a.send(f"MOVE {a.seq} 0 {forward} {side} 0 0 0")
                    pose = a.read("POSE")
                    assert int(pose[1]) == a.seq
                    a.foot = tuple(map(float, pose[2:5]))
                    a.east = tuple(map(float, pose[5:8]))
                    time.sleep(.017)

            placed = act(f"ACT 0 0 {-math.atan(1.68 / 8)} {slot}")
            assert int(placed[12]) == 2 * slot and abs(float(placed[4]) + 8) < .05, placed
            walk(53)
            assert -4.15 < a.foot[2] < -3.3 and a.foot[1] > 45400.5, a.foot
            opened = act(f"DOOR {placed[1]} 0 0 1")
            assert int(opened[12]) == 2 * slot + 1, opened
            walk(42)
            assert a.foot[2] < -6 and a.foot[1] > 45400.5, a.foot
            # Aim at a swung leaf from the inside, not the now empty portal.
            leaf = [None, None, .9, 45401.72, float(placed[4]) + 3.39]
            shut = act(f"DOOR {placed[1]} {a.aim_at(leaf)} 0")
            assert int(shut[12]) == 2 * slot, shut
            leaf[2] = 0
            opened = act(f"DOOR {placed[1]} {a.aim_at(leaf)} 1")
            assert int(opened[12]) == 2 * slot + 1, opened
            print("PASS: climbed porch, opened paired doors, walked inside, closed and reopened them")
            # Climb the whole staircase, turn around on the landing and
            # operate the balcony without changing the downstairs entrance.
            walk(9, 0, -1)
            walk(81)
            assert a.foot[1] > 45403.6 and a.foot[2] < -12.5, a.foot
            walk(17, 0, 1)
            walk(68, -1)
            balcony = [None, None, 0, 45405., float(placed[4]) + 1.90]
            opened = act(f"DOOR {placed[1]} {a.aim_at(balcony)} 1")
            assert int(opened[12]) == 2 * slot + 1 and opened[-1] == "LOFT", opened
            balcony[2] = .90
            balcony[4] += .42
            closed = act(f"DOOR {placed[1]} {a.aim_at(balcony)} 0")
            assert int(closed[12]) == 2 * slot + 1 and "LOFT" not in closed, closed
            balcony[2] = 0
            assert act(f"DOOR {placed[1]} {a.aim_at(balcony)} 1") == opened
            walk(42, -1)
            assert a.foot[1] > 45403.6 and -5.55 < a.foot[2] < -5., a.foot
            print("PASS: climbed loft stairs, independently operated upper pair and reached balcony")
        with host(path, port, "Watcher") as clients:
            for client in clients:
                assert opened in client.blocks, client.blocks
        print("PASS: both players received the same open cabin after restart")


if __name__ == "__main__":
    run(Path(sys.argv[1]).resolve())
