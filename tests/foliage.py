"""Two peers, one seeded meadow, one portable host, no live saves."""
import shutil
import socket
import subprocess
import sys
import tempfile
import time
from contextlib import closing
from pathlib import Path

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
from driving import sync
from integration import Client, host, edit_pack
from terrain import brush, snapshot


def run(stage, path):
    shutil.copytree(stage, path, ignore=shutil.ignore_patterns("data", "cache", "*.log"))
    with socket.socket() as sock:
        sock.bind(("127.0.0.1", 0))
        port = sock.getsockname()[1]
    (path / "world.yaml").write_text(f"seed: 3081991\nradius_m: 45000\nport: {port}\n"
                                     "bind: 127.0.0.1\nmax_players: 4\nwalk_mps: 4.4\nsprint_mps: 6.4\nocean: true\n"
                                     "allow_teleport: true\n")
    exe = stage.parent / "native/Release/PlantTests.exe"
    if not exe.exists():
        exe = Path(__file__).resolve().parents[1] / "build/Release/PlantTests.exe"
    with host(path, port, "Watcher") as (a, b):
        assert snapshot(a) == snapshot(b) == []
        # Construct well-formed legacy clicks against this host's actual packs.
        with closing(Client(port, "Botanist")) as probe:
            probe.send("WATCHWILD")
            growth = [r for r in sync(probe) if r[0].startswith("GROWTH")]
        assert growth[0] == ["GROWTH_RESET"] and growth[-1] == ["GROWTH_END"]
        masks = [bytes.fromhex(r[7]) for r in growth[1:-1]]
        assert len(masks) == len(set(masks)) == 24 and all(len(m) == 128 for m in masks)
        rules = "\n".join(" ".join(r[1:]) for r in growth[1:-1])
        lines = subprocess.check_output([exe, "--growth"], input=rules, text=True).splitlines()
        hits = [line for line in lines if line.startswith("UPROOT ")]
        assert len({line.split()[1] for line in hits}) >= 2
        a.send("GO Cove")
        a.read("ARRIVE")
        a.send(hits[0] + "\nPING")
        a.read("PONG")
        time.sleep(.55)
        for client in (a, b):
            client.send("GO Meadow")
            client.read("ARRIVE")
        initial = list(a.blocks)
        assert initial == b.blocks
        # Even a real local plant key can no longer create a tombstone.
        a.send("WATCHPLANTS\n" + "\n".join(hits) + "\nPING")
        a.read("PONG")
        b.send("PING")
        b.read("PONG")
        a.send(brush(3, a.foot, 3))
        clear = a.read("TERRAIN")
        assert clear == b.read("TERRAIN") and clear[1] == "3" and clear[5:] == ["3", "0"]
        time.sleep(.2)
        # A placed tree still gets an ordinary editable object and a save ID.
        spruce = next(r[1] for r in a.assets.values() if r[9:] == ["Spruce"])
        a.send(f"ACT 0 0 -.82 {spruce}")
        tree = a.read("BLOCK")
        assert int(tree[12]) == int(spruce)*2 and b.read("BLOCK") == tree
    with host(path, port, "Watcher") as (a, b):
        assert snapshot(a) == snapshot(b) == [clear]
        assert not a.cleared and not b.cleared
        assert a.blocks == b.blocks and a.blocks[:-1] == initial and a.blocks[-1][1:5] == tree[1:5]
    # Exercise both limits in one dense region using the meadow tree, so
    # both saved players must receive every object across multiple batches.
    save, = (path / "worlds").rglob("*.owb")
    original = save.read_bytes()
    assert b"CLEARED" not in original
    record = next(row.split(maxsplit=1)[1] for row in original.decode().splitlines()
                  if row.startswith(tree[1] + " "))
    with save.open("w") as file:
        file.write("OWB1 16384 16385\n")
        for i in range(1, 16385):
            file.write(f"{i} {record}\n")
        file.write("CLEARED 65536\n")
        for i in range(65536):
            file.write(f"{(1 << 64) - 1 - i}\n")
    with host(path, port, "Watcher") as (a, b):
        assert len(a.blocks) == len(b.blocks) == 16384
        assert [int(row[1]) for row in a.blocks] == list(range(1, 16385))
        assert a.blocks == b.blocks
        assert len(a.cleared) == 65536 and a.cleared == b.cleared
        assert str((1 << 64) - 1) in a.cleared
    save.write_bytes(original)
    print("PASS  Two clients streamed 16,384 objects with 65,536 legacy plant IDs")
    pack = path / "assets" / "Blocks.skypack"
    edit_pack(pack, {"blocks.yaml": lambda text: text.replace("allow_remove: true", "allow_remove: false")})
    with host(path, port) as (a, b):
        assert snapshot(a) == snapshot(b) == [clear]
        a.send("GO Meadow")
        a.read("ARRIVE")
        a.send(hits[-1] + "\nPING")
        a.read("PONG")
        a.send(brush(3, a.foot))
        assert "disabled" in " ".join(a.read("NOTE"))
    (path / "world.yaml").write_text((path / "world.yaml").read_text().replace("3081991", "3081992"))
    with host(path, port) as (a, b):
        assert snapshot(a) == snapshot(b) == []
        assert not a.cleared and not b.cleared
    print("PASS  Single-plant clicks ignored, brush persisted per seed, placed spruce retained")


if __name__ == "__main__":
    stage = Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory(dir=stage.parent) as tmp:
        run(stage, Path(tmp)/"plant world")
