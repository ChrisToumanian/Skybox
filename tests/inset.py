"""Ctrl-place packaged doors and windows into real walls with two loopback clients."""
import math
from pathlib import Path
import shutil
import socket
import sys
import tempfile
import time

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
from driving import position, sync
from integration import host


def setup(stage, folder, port):
    folder.mkdir()
    shutil.copy2(stage/"SkyboxServer.exe", folder)
    shutil.copytree(stage/"engine", folder/"engine", ignore=shutil.ignore_patterns("*.log", "profile*"))
    assets = folder/"assets"
    assets.mkdir()
    for name in ("Blocks", "Chalet-Double-Door", "Arched-Window", "Clear-Glass-Pane"):
        shutil.copy2(stage/"assets"/(name+".skypack"), assets)
    (folder/"world.yaml").write_text(
        f"world_name: Inset\nport: {port}\nbind: 127.0.0.1\nseed: 3081991\nradius_m: 45000\n"
        "max_players: 4\nwalk_mps: 4.4\nsprint_mps: 6.4\nocean: true\n")
    (folder/"admins.yaml").write_text("admins: []\n")
    data = folder/"worlds"/"Inset"/"data"
    data.mkdir(parents=True)
    save = data/"3081991-45000-continents.owb"
    # Deck, door wall ahead, window wall at right, low wall at left, pane-sized wall behind.
    save.write_text(
        "OWB1 5 6\n"
        "1 0 45399.5 0 1 0 0 0 1 0 1 0\n"
        "2 0 45402 -3 1 0 0 0 1 0 1 0\n"
        "3 3 45402 0 1 0 0 0 1 0 1 0\n"
        "4 -3 45401 0 1 0 0 0 1 0 1 0\n"
        "5 0 45401 3 1 0 0 0 1 0 1 0\n"
        "COLORS 0 3 4 5 1\n"
        "STRETCH 120 1 120  5 4 .4  .4 4 5  .4 2 5  1 2 .4\n")
    save.with_suffix(".places").write_text(
        "P Scout 0 45400 0 1 0 0\nP Watcher 8 45400 0 1 0 0\n")
    return save


def changes(client):
    return [row for row in sync(client) if row[0] in ("BLOCK", "DELETE", "ERROR", "NOTE")]


def check(builder, watcher, save):
    slots = {" ".join(row[9:]): i for i, row in builder.assets.items()}
    door = slots["Chalet Double Door"]
    arch = slots["Arched Window"]
    glass = slots["Clear Glass Pane"]
    state = {row[1]: row for row in builder.blocks}
    assert len(state) == 5

    def act(command):
        time.sleep(.22)  # Respect the Blocks cooldown and door interaction debounce.
        builder.send(command)
        rows = changes(builder)
        assert changes(watcher) == rows, rows
        for row in rows:
            if row[0] == "DELETE":
                del state[row[1]]
            else:
                assert row[0] == "BLOCK", row
                state[row[1]] = row
        return rows

    # A failed fit must not leave a cut or allocate any new IDs.
    before = save.read_bytes()
    assert not act(f"ACT 0 {-math.pi/2} 0 {door} JOIN")
    assert save.read_bytes() == before

    # The door sill follows the base, even though the ray is at eye height.
    left, right, lintel, frame = act(f"ACT 0 0 0 {door} JOIN PAINT 2")
    assert left[1] == "2" and len(state) == 8
    assert frame[12:] == [str(door*2), "2"], frame
    assert math.dist(position(frame), (0, 45401.24, -2.96)) < .001
    for piece, center, size in (
            (left, (-1.7, 45402, -3), (1.6, 4, .4)),
            (right, (1.7, 45402, -3), (1.6, 4, .4)),
            (lintel, (0, 45403.24, -3), (1.8, 1.52, .4))):
        assert piece[12:14] == ["0", "3"] and math.dist(position(piece), center) < .001, piece
        assert math.dist(tuple(map(float, piece[14:])), size) < .001, piece
    print("PASS: invalid cut rejected, painted door fitted flush, original wall split around the frame")

    # The adjacent wall is thin on X, so +Z of the installed arch points toward -X.
    *surround, window = act(f"ACT 0 {math.pi/2} 0 {arch} JOIN")
    assert len(surround) == 4 and surround[0][1] == "3" and len(state) == 12
    assert int(window[12]) == arch*2 and math.dist(position(window), (3, 45401.68, 0)) < .001
    assert math.dist(tuple(map(float, window[5:8])), (0, 0, 1)) < .001
    hw, hh = map(float, builder.assets[arch][3:5])
    area = 0
    for piece in surround:
        x, y, z = position(piece)
        sx, sy, sz = map(float, piece[14:])
        assert piece[12:14] == ["0", "4"] and abs(sx-.4) < .001 and abs(x-3) < .001
        assert abs(z) >= hw+sz/2-.001 or abs(y-45401.68) >= hh+sy/2-.001, piece
        area += sy*sz
    assert abs(area + 4*hw*hh - 20) < .001

    # A perfect fit removes the whole wall. Neither client should retain a hidden collider.
    removed, pane = act(f"ACT 0 {math.pi} 0 {glass} JOIN")
    assert removed == ["DELETE", "5"] and int(pane[12]) == glass*2 and len(state) == 12
    assert math.dist(position(pane), (0, 45401, 3)) < .001
    print("PASS: side-wall arch retained all four painted surrounds, exact-fit glass replaced wall")

    # Without Ctrl a window mounts on its wall and can be removed without cutting it.
    wall = state["4"]
    hung, = act(f"ACT 0 {-math.pi/2} 0 {glass}")
    assert position(hung)[0] > -2.8 and int(hung[12]) == glass*2, hung
    assert act(f"ACT 1 {-math.pi/2} 0 {glass}") == [["DELETE", hung[1]]]
    assert len(state) == 12 and state["4"] == wall

    # Exercise the new panel and actually cross the opening on the server.
    opened, = act(f"DOOR {frame[1]} 0 0 1")
    assert opened[1] == frame[1] and int(opened[12]) == door*2+1
    for _ in range(60):
        builder.walk(False)
        time.sleep(.017)
    assert builder.foot[2] < -3.8, builder.foot
    return state


def run(stage):
    with tempfile.TemporaryDirectory(dir=stage.parent) as tmp:
        with socket.socket() as sock:
            sock.bind(("127.0.0.1", 0))
            port = sock.getsockname()[1]
        folder = Path(tmp)/"wall openings"
        save = setup(stage, folder, port)
        with host(folder, port, "Watcher") as peers:
            expected = check(*peers, save)
        with host(folder, port, "Watcher") as peers:
            for client in peers:
                assert {row[1]: row for row in client.blocks} == expected, client.blocks
    print("PASS: door opened, player crossed the sill and both clients saw every edit after restart")


if __name__ == "__main__":
    run(Path(sys.argv[1]).resolve())
