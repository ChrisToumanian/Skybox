"""Check the aquatic capability, shared motion and pack reload over loopback."""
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
from driving import sync
from integration import host, edit_pack


def check(stage):
    with tempfile.TemporaryDirectory(dir=stage.parent) as tmp:
        path = Path(tmp)
        shutil.copy2(stage / "SkyboxServer.exe", path)
        shutil.copytree(stage / "engine/runtime", path / "engine/runtime")
        shutil.copytree(stage / "assets", path / "assets")
        # Use a private high-density variant at one shallow beach. Production
        # rates intentionally leave some inlets empty.
        def school(text):
            rules = json.loads(text)
            rules.update(biomes=["coast", "alpine", "island", "jungle"], spawnrate=18,
                         depth=[.55, 1.45], schoolSize=[3, 5])
            return json.dumps(rules)

        def sardine(file):
            with zipfile.ZipFile(file) as bundle:
                return json.loads(bundle.read("asset.json"))["id"] == "skybox.sardine"

        pack, = (file for file in (path / "assets").glob("*.skypack") if sardine(file))
        edit_pack(pack, {"critter.json": school})
        with socket.socket() as sock:
            sock.bind(("127.0.0.1", 0))
            port = sock.getsockname()[1]
        (path / "world.yaml").write_text(
            f"world_name: Reef\nseed: 3081991\nradius_m: 45000\nport: {port}\n"
            "bind: 127.0.0.1\nmax_players: 4\nwalk_mps: 4.4\nsprint_mps: 6.4\n"
            "ocean: true\nallow_teleport: true\n")
        (path / "admins.yaml").write_text("admins: []\n")
        with host(path, port, "Diver") as peers:
            for peer in peers:
                peer.send("GO Cove")
                peer.read("ARRIVE")
                peer.send("WATCHWILD FISH")
            kinds = [{}, {}]
            paths = [set(), set()]

            def poll():
                for i, peer in enumerate(peers):
                    for row in sync(peer):
                        if row[0] == "WILD_RESET":
                            kinds[i].clear()
                            paths[i].clear()
                        elif row[0] == "WILD_TYPE":
                            assert len(row) == 6 and int(row[1]) == len(kinds[i]), row
                            kinds[i][row[1]] = int(row[5])
                        elif row[0] == "WILD" and kinds[i][row[2]] >= 13:
                            assert len(row) == 17 and all(map(math.isfinite, map(float, row[4:]))), row
                            if kinds[i][row[2]] != 13:
                                continue
                            start = tuple(map(float, row[4:7]))
                            end = tuple(map(float, row[7:10]))
                            bend = tuple(map(float, row[14:17]))
                            assert math.dist(start, end) < 3. and math.hypot(*bend) <= 1., row
                            middle = [(p + q + v) * .5 for p, q, v in zip(start, end, bend)]
                            assert all(.549 <= 45000 - math.hypot(*p) <= 1.451 for p in (start, middle, end)), row
                            if float(row[11]) > 0.:
                                paths[i].add(tuple(row))

            until = time.monotonic() + 4.
            while time.monotonic() < until:
                poll()
                if len(paths[0] & paths[1]) >= 2:
                    break
                time.sleep(.1)
            assert kinds[0] == kinds[1] and sorted(kinds[0].values()) == list(range(23)), kinds
            assert len(paths[0] & paths[1]) >= 2, paths
            print("PASS: both clients received 23 types and identical underwater patrol curves")
            pack.rename(path / pack.name)
            until = time.monotonic() + 5.
            while time.monotonic() < until:
                poll()
                if all(len(types) == 22 for types in kinds):
                    break
                time.sleep(.1)
            assert all(len(types) == 22 and 13 not in types.values() for types in kinds), kinds
            print("PASS: removing one fish pack cleared its schools for both clients")


if __name__ == "__main__":
    check(Path(sys.argv[1]).resolve())
