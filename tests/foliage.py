"""Two peers, one seeded meadow, one portable host, no live saves."""
import shutil
import socket
import subprocess
import sys
import tempfile
import time
from pathlib import Path

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
from integration import host, edit_pack


def run(stage, path):
    shutil.copytree(stage, path, ignore=shutil.ignore_patterns("data", "cache", "*.log"))
    with socket.socket() as sock:
        sock.bind(("127.0.0.1", 0))
        port = sock.getsockname()[1]
    (path / "world.yaml").write_text(f"seed: 3081991\nradius_m: 45000\nport: {port}\n"
                                     "bind: 127.0.0.1\nmax_players: 4\nwalk_mps: 4.4\nsprint_mps: 6.4\nocean: true\n"
                                     "allow_teleport: true\n")
    exe = Path(__file__).resolve().parents[1] / "build/Release/PlantTests.exe"
    lines = subprocess.check_output([exe, "--clearing"], text=True).splitlines()
    hits = [line for line in lines if line.startswith("UPROOT ")]
    wanted = {line.split()[1] for line in hits[:-1]}
    assert len(wanted) >= 2
    with host(path, port, "Watcher") as (a, b):
        # A real key from the meadow cannot clear a plant from across the planet.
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
        for line in hits[:-1]:
            time.sleep(.08)
            a.send(line + "\nPING")
            assert a.read("UPROOT") == b.read("UPROOT")
            a.read("PONG")
        time.sleep(.08)
        a.send(hits[0] + "\nPING")
        a.read("PONG")
        b.send("PING")
        b.read("PONG")
        # A placed tree still gets an ordinary editable object and a save ID.
        spruce = next(r[1] for r in a.assets.values() if r[9:] == ["Spruce"])
        a.send(f"ACT 0 0 -.82 {spruce}")
        tree = a.read("BLOCK")
        assert int(tree[12]) == int(spruce)*2 and b.read("BLOCK") == tree
    with host(path, port, "Watcher") as (a, b):
        assert a.cleared == b.cleared == wanted
        assert a.blocks == b.blocks and a.blocks[:-1] == initial and a.blocks[-1][1:5] == tree[1:5]
    # Exercise both limits in one dense region using the meadow tree, so
    # both saved players must receive every object across multiple batches.
    save, = (path / "worlds").rglob("*.owb")
    original = save.read_bytes()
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
    print("PASS: two clients streamed a dense 16,384-object region with 65,536 clearings")
    pack = path / "assets" / "Blocks.skypack"
    edit_pack(pack, {"blocks.yaml": lambda text: text.replace("allow_remove: true", "allow_remove: false")})
    with host(path, port) as (a, b):
        a.send("GO Meadow")
        a.read("ARRIVE")
        a.send(hits[-1] + "\nPING")
        a.read("PONG")
    (path / "world.yaml").write_text((path / "world.yaml").read_text().replace("3081991", "3081992"))
    with host(path, port) as (a, b):
        assert not a.cleared and not b.cleared
    print("PASS: remote and duplicate clicks ignored, clearing replicated, persisted and scoped to the seed")


if __name__ == "__main__":
    stage = Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory(dir=stage.parent) as tmp:
        run(stage, Path(tmp)/"plant world")
