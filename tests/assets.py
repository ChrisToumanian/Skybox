"""Exercise live add, replacement, removal, archive safety and stable world IDs."""
import hashlib
import json
from pathlib import Path
import shutil
import socket
import struct
import sys
import tempfile
import time
import zipfile

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
from integration import host, edit_pack

sample = Path(__file__).resolve().parents[1] / "examples" / "Jade-Cluster.skypack"
materials = ("Fired Brick", "Fieldstone", "Sandstone", "White Marble", "Slate Tile",
             "Parquet Oak", "Hammered Copper", "Weathered Bronze", "Terrazzo", "Shoji Panel")


def variant(archive, out, key, name, rule=None, unsafe=False):
    temp = out.with_suffix(".tmp")
    with zipfile.ZipFile(archive) as src, zipfile.ZipFile(temp, "w") as dst:
        settings = json.loads(src.read("asset.json"))
        settings.update(id=key, name=name)
        dst.writestr("asset.json", json.dumps(settings))
        for item in src.namelist():
            if item != "asset.json":
                dst.writestr(item, rule if rule and item == "script.py" else src.read(item))
        if unsafe:
            dst.writestr("../escape.txt", b"outside")
    temp.replace(out)


def fetch(client, row):
    client.send(f"FETCH {row[1]} {row[8]}")
    data = bytearray()
    while len(data) < int(row[7]):
        _, slot, offset, size = client.read("CHUNK")
        assert slot == row[1] and int(offset) == len(data)
        assert 0 < int(size) <= 32768
        data.extend(client.stream.read(int(size)))
    assert hashlib.sha256(data).hexdigest() == row[8]
    mesh, texture, gif = struct.unpack_from("<III", data)
    assert len(data) == 12 + mesh + texture + gif and data[12:16] == b"OWM1"
    assert b"def interact" not in data
    if gif:
        assert data[-gif:][:4] == b"GIF8"
    return data


def check_materials(a, b, packs):
    rows = {int(row[2]): row for row in a.assets.values() if 3 <= int(row[2]) <= 12}
    assert a.assets == b.assets and len(a.assets) == len(materials) + 10
    structural = [r for r in a.assets.values() if int(r[2])>=14]
    assert sorted(int(r[2]) for r in structural)==[14,15,16,17,17,17,17]
    for r in structural:
        assert int(r[1]) in a.icons
        fetch(a,r)
    seat=next(row for row in a.assets.values() if row[2]=="13")
    assert seat[9:]==["Rustic","Bench"]
    fetch(a,seat)
    with zipfile.ZipFile(packs/"Rustic-Bench.skypack") as z:
        assert a.icons[int(seat[1])]==z.read("icon.png")
    assert set(a.icons) == set(range(6)) | set(a.assets) and a.icons == b.icons
    assert len(set(a.icons.values())) == len(materials) + 16
    pose = None
    for kind, name in enumerate(materials, start=3):
        row = rows[kind]
        slot = int(row[1])
        assert " ".join(row[9:]) == name and list(map(float, row[3:6])) == [.5]*3
        with zipfile.ZipFile(packs / (name.replace(" ", "-") + ".skypack")) as z:
            assert a.icons[slot] == z.read("icon.png")
            assert json.loads(z.read("asset.json"))["kind"] == "building"
        fetch(a, row)
        # Reuse one clear site. Every material must snap to the same grid pose.
        for yaw in (0, 1, -1, 2, -2, 3):
            time.sleep(.08)
            a.send(f"ACT 0 {yaw} -0.69 {slot}\nPING")
            placed = a.read()
            if placed[0] == "BLOCK":
                a.read("PONG")
                break
        assert placed[0] == "BLOCK" and int(placed[12]) == 2 * slot and b.read("BLOCK") == placed
        assert pose is None or pose == placed[2:12]
        pose = placed[2:12]
        look = a.aim_at(placed)
        time.sleep(.08)
        a.send(f"ACT 2 {look} {slot}")
        alternate = a.read("BLOCK")
        assert int(alternate[12]) == 2 * slot + 1 and b.read("BLOCK") == alternate
        time.sleep(.08)
        a.send(f"ACT 1 {look} {slot}")
        assert a.read("DELETE") == b.read("DELETE") == ["DELETE", placed[1]]
    print("PASS: ten building packs with icons, matching grid, alternate finishes and replication")
    return rows


def run(stage, target):
    shutil.copytree(stage, target, ignore=shutil.ignore_patterns("data", "cache", "*.log"))
    packs = target / "assets"
    tv = packs / "CRT-TV.skypack"
    new = packs / "Jade.skypack"
    with socket.socket() as sock:
        sock.bind(("127.0.0.1", 0))
        port = sock.getsockname()[1]
    (target/"world.yaml").write_text(f"seed: 4567\nradius_m: 16000\nport: {port}\nbind: 127.0.0.1\n"
                                     "max_players: 4\nwalk_mps: 4\nsprint_mps: 8\nocean: true\n")
    edit_pack(packs / "Blocks.skypack", {"blocks.yaml": lambda t: t.replace("starter_pier: true", "starter_pier: false")
                                                         .replace("cooldown_ms: 160", "cooldown_ms: 0")})
    variant(sample, packs/"bad-path.skypack", "unsafe.path", "Unsafe", unsafe=True)
    variant(sample, packs/"bad-code.skypack", "unsafe.code", "Unsafe",
            'import os\nopen("bad.txt", "w")\n')
    (packs/"bad-zip.skypack").write_bytes(b"not a ZIP")
    with host(target, port) as (a, b):
        architecture = check_materials(a, b, packs)
        assert not (target/"engine"/"bad.txt").exists() and not (target/"escape.txt").exists()
        with zipfile.ZipFile(tv) as z:
            assert a.icons[6] == z.read("icon.png")
        original = fetch(a, a.assets[6])
        with zipfile.ZipFile(tv) as z:
            assert original.endswith(z.read("screen.gif"))
        with zipfile.ZipFile(packs/"Lit-Table.skypack") as z:
            updated_icon = z.read("icon.png")
        edit_pack(tv, {"icon.png": lambda _: updated_icon})
        for peer in (a, b):
            assert peer.read("ICON")[1] == "6" and peer.icons[6] == updated_icon
        print("PASS: streamed icons, icon-only hot reload, unsafe archives ignored")
        variant(sample, new, "example.jade", "Locked Jade", 'def interact(event):\n    return "deny"\n')
        row = a.read("ASSET")
        assert row == b.read("ASSET") and row[1:3] == ["8", "0"]
        fetch(b, row)
        a.send("ACT 0 0 -0.75 8\nPING")
        a.read("PONG")
        shutil.copyfile(sample, new)
        row = a.read("ASSET")
        assert row == b.read("ASSET") and row[9:] == ["Jade", "Cluster"]
        for yaw in (0, 1, -1, 2, -2, 3):
            time.sleep(.18)
            a.send(f"ACT 0 {yaw} -0.75 8\nPING")
            block = a.read()
            if block[0] == "BLOCK":
                a.read("PONG")
                break
        assert block[0] == "BLOCK" and block[12] == "16" and b.read("BLOCK") == block
        print("PASS: live pack replacement, interaction rules, custom OBJ placement and replication")
        new.unlink()
        assert a.read("ASSET")[7] == b.read("ASSET")[7] == "0"
        a.send("ACT 0 1 -0.75 8\nPING")
        a.read("PONG")
        variant(tv, packs/"Another-TV.skypack", "example.crt", "Cabin TV")
        another = a.read("ASSET")
        assert another == b.read("ASSET") and another[1:3] == ["9", "1"]
        assert fetch(b, another) == original
    shutil.copyfile(sample, packs/"Renamed.skypack")
    with host(target, port) as (a, b):
        assert a.assets[8] == row and a.assets[9] == another
        assert all(a.assets[int(old[1])] == old for old in architecture.values())
        assert a.blocks == b.blocks == [block]
        print("PASS: second TV, pack removal, renamed pack and restored world after restart")


if __name__ == "__main__":
    stage = Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory(dir=stage.parent) as tmp:
        run(stage, Path(tmp)/"pack server")
