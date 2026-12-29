"""Swim out from the sample landing, dive, surface, and jump back onto it."""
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


def run(stage, path):
    shutil.copytree(stage, path, ignore=shutil.ignore_patterns("worlds", "*.log"))
    sample = Path("worlds/Venice/data")
    shutil.copytree(Path(__file__).resolve().parents[1]/"examples/venice/data", path / sample)
    with socket.socket() as sock:
        sock.bind(("127.0.0.1", 0))
        port = sock.getsockname()[1]
    # Both clients spawn on the same narrow deck. A flying observer can
    # see the swim state without blocking the swimmer on the return trip.
    (path / "world.yaml").write_text(
        f"world_name: Venice\nseed: 3081991\nradius_m: 45000\nport: {port}\n"
        "bind: 127.0.0.1\nmax_players: 4\nwalk_mps: 4.4\nsprint_mps: 6.4\n"
        "ocean: true\navatars: true\nallow_flight: true\n")

    with host(path, port, "Watcher") as (player, watcher):
        radius = float(player.welcome[3])
        start = player.foot
        height = math.hypot(*start) - radius
        watcher.send("FLASH 0\nFLY")
        # The platform can settle while the nearby buildings stream in.
        while (row := watcher.read())[0] != "FLIGHT":
            assert row[:2] == ["POSE", "0"], row
        assert row[2] == "1"
        watcher.read("POSE")
        watcher.send("MOVE 1 0 0 0 0 0 0 0")
        watcher.read("POSE")

        def expect_stroke(active):
            # Drain queued snapshots, then check the next fresh one.
            watcher.send("PING")
            watcher.read("PONG")
            snapshot = watcher.read("VISITOR")
            assert snapshot[9] == "Scout" and snapshot[12:] == ["0", str(int(active))], snapshot

        def step(forward=0, yaw=0, space=False, dive=False, press=False):
            nonlocal height
            time.sleep(.017)
            player.seq += 1
            # The client sends held Space only in water. Once airborne,
            # vertical is reserved for fresh jump presses on land.
            vertical = (int(space) - int(dive)) if height < -1.12 else 0
            player.send(f"MOVE {player.seq} {yaw} {forward} 0 0 {vertical} 0 {int(press)}")
            pose = player.read("POSE")
            while int(pose[1]) < player.seq:  # idle gravity on join
                pose = player.read("POSE")
            assert int(pose[1]) == player.seq, pose
            player.foot = tuple(map(float, pose[2:5]))
            height = math.hypot(*player.foot) - radius
            return height

        for _ in range(6):
            deck = step()
        assert .70 < deck < .85, deck
        for _ in range(72):
            step(forward=1)
        assert -1.35 < height < -1.12 and math.dist(start, player.foot) > 4, height

        # A press at depth is an ascent, even if Space stays held at the surface.
        for _ in range(36):
            step(dive=True)
        assert height < -2, height
        expect_stroke(True)
        for flight in (True, False):
            player.send("FLY")
            assert player.read("FLIGHT")[2] == str(int(flight))
            player.read("POSE")
            expect_stroke(not flight)
        ascent = [step(space=True, press=i == 0) for i in range(84)]
        assert max(ascent) < -1.12 and ascent[-1] > -1.35, ascent

        # A fresh press at the surface launches once, even when held through
        # splashdown. The second half of the hold must stay in the water.
        step()
        arc = [step(space=True, press=i == 0) for i in range(124)]
        assert max(arc) > deck and max(arc[68:]) < -1.12, arc

        for _ in range(110):
            step(forward=1, yaw=math.pi)
        assert -1.35 < height < -1.12 and math.dist(start, player.foot) < 2.5, height
        for i in range(36):
            step(forward=1, yaw=math.pi, space=True, press=i == 0)
        landed = [step() for _ in range(36)]
        # Wait past the apex before checking for stable support.
        landed = landed[14:]
        assert all(abs(h - deck) < .01 for h in landed), landed
        assert math.dist(start, player.foot) < 1.2, player.foot
        expect_stroke(False)
    print("PASS: observer sees swimming, submerged flight without strokes and return to land")
    print(f"PASS: dive, held ascent, single open-water jump, landing on {deck:.2f} m pier")


if __name__ == "__main__":
    source = Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory(dir=source.parent) as temp:
        run(source, Path(temp) / "water test")
