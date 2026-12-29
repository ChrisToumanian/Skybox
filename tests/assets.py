"""Exercise live add, replacement, removal, archive safety and stable world IDs."""
import hashlib
import json
import math
from collections import Counter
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

sample = Path(__file__).resolve().parents[1] / "examples" / "Celadon-Vase.skypack"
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
    if int(row[2]) == 18:
        assert data[:4] == b"OWF1" and len(data) <= 40
        return data[4:].decode("ascii")
    mesh, texture, gif = struct.unpack_from("<III", data)
    assert len(data) == 12 + mesh + texture + gif and data[12:16] == b"OWM1"
    assert b"def interact" not in data
    if gif:
        assert data[-gif:][:4] == b"GIF8"
    return data


def check_catalogue(a, b, packs):
    # The installed filename need not follow the display name (Aframe.skypack).
    # Check each pack against its ID in this fresh world's actual slot registry.
    registry = json.loads((packs.parent / "worlds/AssetTest/data/asset-ids.json").read_text())
    assert a.assets == b.assets and a.icons == b.icons
    assert set(a.assets) == {r[0] for r in registry.values()}
    assert set(a.assets) <= set(range(6, 256))
    assert set(a.icons) == set(range(6)) | set(a.assets)
    assert len(set(a.icons.values())) == len(a.assets) + 6
    kinds = {"tv": 1, "table": 2, "bench": 13, "deck": 14, "rail": 15, "post": 16,
             "lumber": 17, "foliage": 18, "architecture": 19, "canoe": 20, "decor": 21,
             "planter": 22, "parasol": 23, "car": 24, "door": 25}
    roles = "spot beam strobe laser uplight floor neon mirror fog panel screen sign pad bear console camera".split()
    installed = set()
    received = {}
    seeds = set()
    critters = 0
    for asset in packs.glob("*.skypack"):
        if asset.name.startswith("bad-"):
            continue
        with zipfile.ZipFile(asset) as z:
            manifest = json.loads(z.read("asset.json"))
            key, kind = manifest["id"], manifest["kind"]
            assert key not in installed, key
            installed.add(key)
            if kind == "critter":
                # Server-side wildlife and the six built-in tools take no ASSET slots.
                assert key not in registry and z.read(manifest.get("config", "critter.json")), key
                critters += 1
                continue
            if kind == "blocks":
                assert key == "skybox.blocks" and key not in registry
                for slot, tool in enumerate(("concrete", "travertine", "wood", "lamp", "pot", "tile")):
                    assert a.icons[slot] == z.read(manifest["icons"][tool]), tool
                continue
            slot, saved_kind, bounds = registry[key]
            row = a.assets[slot]
            if kind == "show":
                expected = 26 + roles.index(manifest["role"])
            elif kind == "building":
                expected = 3 + materials.index(manifest["name"])
            else:
                expected = kinds[kind]
            assert saved_kind == int(row[2]) == expected, (key, row)
            assert math.dist(bounds, list(map(float, row[3:6]))) < 1e-5, key
            assert " ".join(row[9:]) == manifest["name"], (key, row)
            assert a.icons[slot] == z.read(manifest["icon"]), key
            assert int(row[7]) > 0, key
            received[key] = expected
            if kind == "foliage":
                species = fetch(a, row)
                assert species == manifest["species"] and species not in seeds, key
                seeds.add(species)
            if "model" in manifest:
                # The server advertises the portable mesh even on clients
                # built with private cabin artwork. Cars have a 3 MiB budget.
                mesh = z.read(manifest["model"])
                assert 0 < len(mesh) <= (3 if kind == "car" else 1) * 1024**2, key
                texture = z.read(manifest["texture"]) if kind == "tv" else b""
                screen = z.read(manifest["screen"]) if kind == "tv" else b""
                payload = struct.pack("<III", len(mesh), len(texture), len(screen)) + mesh + texture + screen
                assert len(payload) == int(row[7]) and hashlib.sha256(payload).hexdigest() == row[8], key
    assert critters == 33 and "skybox.blocks" in installed
    assert received.keys() == registry.keys() and len(received) == len(a.assets)
    assert received["skybox.aframe"] == 25
    groups = {"skybox": 75, "venice": 32, "city": 26, "cabin": 15, "villa": 16,
              "desert": 14, "entrances": 4, "brutalist": 14, "show": 25}
    if any(key.startswith("salvage.") for key in received):
        groups["salvage"] = 27
        assert received["salvage.door"] == 25
    assert Counter(key.partition(".")[0] for key in received) == groups
    counts = Counter(received.values())
    assert counts[20] == 1 and counts[24] == 4 and counts[25] == 9 + int("salvage" in groups)
    # Leave room for both live installs, including the vase's slot while removed.
    assert len(a.icons) + 2 <= 256
    # Match the IDs used by the example worlds, independent of their local slots.
    for world, prefix, count in (("venice", "venice.", 32), ("manhattan", "city.", 26)):
        example = json.loads((sample.parent / world / "data" / "asset-ids.json").read_text())
        kit = {key: value[1] for key, value in example.items() if key.startswith(prefix)}
        assert len(kit) == count, (world, kit)
        if world == "venice":
            kit["venice.portal"] = 25
        assert {k: v for k, v in received.items() if k.startswith(prefix)} == kit
    print(f"PASS: {len(installed)} packs, {len(a.assets)} inventory entries and {len(a.icons)} icons")
    assert len(seeds) == 54
    print("PASS: 54 unique, downloadable foliage recipes")


def check_materials(a, b):
    rows = {int(row[2]): row for row in a.assets.values() if 3 <= int(row[2]) <= 12}
    structural = [r for r in a.assets.values() if 14 <= int(r[2]) <= 17]
    assert sorted(int(r[2]) for r in structural)==[14,15,16,17,17,17,17]
    for r in structural:
        assert int(r[1]) in a.icons
        fetch(a,r)
    seat=next(row for row in a.assets.values() if row[2]=="13")
    assert seat[9:]==["Rustic","Bench"]
    fetch(a,seat)
    pose = None
    for kind, name in enumerate(materials, start=3):
        row = rows[kind]
        slot = int(row[1])
        assert " ".join(row[9:]) == name and list(map(float, row[3:6])) == [.5]*3
        fetch(a, row)
        # Reuse the same ray. Every material must follow its exact impact.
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
    print("PASS: ten building packs with icons, matching free placement, alternate finishes and replication")


def check_free_build(a, b):
    deck, rail = (next(row for row in a.assets.values() if int(row[2]) == k) for k in (14, 15))

    def action(command, result="BLOCK"):
        time.sleep(.08)
        a.send(command)
        message = a.read(result)
        if result != "NOTE":
            assert message == b.read(result)
        return message

    base = action(f"ACT 0 0 -.58 {deck[1]}")
    center, east, up = (list(map(float, base[i:i+3])) for i in (2, 5, 8))
    point = base.copy()
    point[2:5] = [c + x*.287 + y*float(deck[4]) for c, x, y in zip(center, east, up)]
    edge = float(deck[3]) - float(rail[3])
    # The initial BLOCK must carry the chosen finish to both clients,
    # without a follow-up EDIT or any change to the placement rules.
    for option, offset, paint in [("", .287, 0), (" JOIN", edge, 0),
                                  (" PAINT 3", .287, 3), (" JOIN PAINT 8", edge, 8)]:
        side = action(f"ACT 0 {a.aim_at(point)} {rail[1]}{option}")
        assert int(side[13] if len(side) > 13 else 0) == paint, side
        expected = [c + x*offset + y*(float(deck[4])+float(rail[4])) for c, x, y in zip(center, east, up)]
        assert math.dist(expected, list(map(float, side[2:5]))) < .00001
        look = a.aim_at(side)
        if not option:
            # The anchor stays within reach when the center moves over 60 m.
            lift = float(rail[4]) * 123.5
            tall = action(f"EDIT {side[1]} {' '.join(side[2:11])} 0 {lift} 0 0 0 {look} 0 -1 1 1 1 1 124.5 1")
            assert list(map(float, tall[14:])) == [1.,124.5,1.]
            # The long rail must still respect the 500 ft (152.4 m) edit radius.
            action(f"EDIT {tall[1]} {' '.join(tall[2:11])} 165 0 0 0 0 {look} 0 -1 1 124.5 1 1 124.5 1", "NOTE")
        assert action(f"ACT 1 {look} {rail[1]}", "DELETE")[1] == side[1]
    assert action(f"ACT 1 {a.aim_at(base)} {deck[1]}", "DELETE")[1] == base[1]
    print("PASS: free and joined rails, paint presets, long anchored edits, reach and replication")

    # Both seats are in reach. The observer must see the requested ID, even
    # when another seat is closer. Deleting it should make the player stand.
    b.send("FLASH 0")
    slot = next(row[1] for row in a.assets.values() if row[2] == "13")
    seats = [action(f"ACT 0 {angle} -1.17 {slot}") for angle in (0, 3.14159)]

    def expect_pose(*pose):
        for _ in range(8):
            line = b.read("VISITOR")
            if line[9] == "Scout" and line[12:] == list(pose):
                return
        raise AssertionError((line, pose))

    for seat in seats:
        a.send(f"REST 1 {seat[1]}")
        expect_pose("1", seat[1])
    for seat in reversed(seats):
        assert action(f"ACT 1 {a.aim_at(seat)} {slot}", "DELETE")[1] == seat[1]
        expect_pose("0")
        a.send(f"REST 1 {seat[1]}")
        expect_pose("0")
    print("PASS: two reachable benches, selected seat replication, deletion and stale clicks")


def run(stage, target):
    shutil.copytree(stage, target, ignore=shutil.ignore_patterns("data", "cache", "*.log"))
    packs = target / "assets"
    tv = packs / "CRT-TV.skypack"
    new = packs / sample.name
    with socket.socket() as sock:
        sock.bind(("127.0.0.1", 0))
        port = sock.getsockname()[1]
    (target/"world.yaml").write_text(f"world_name: AssetTest\nseed: 4567\nradius_m: 16000\nport: {port}\nbind: 127.0.0.1\n"
                                     "max_players: 4\nwalk_mps: 4\nsprint_mps: 8\nocean: true\nallow_teleport: true\n")
    edit_pack(packs / "Blocks.skypack", {"blocks.yaml": lambda t: t.replace("cooldown_ms: 160", "cooldown_ms: 0")})
    variant(sample, packs/"bad-path.skypack", "unsafe.path", "Unsafe", unsafe=True)
    variant(sample, packs/"bad-code.skypack", "unsafe.code", "Unsafe",
            'import os\nopen("bad.txt", "w")\n')
    (packs/"bad-zip.skypack").write_bytes(b"not a ZIP")
    with host(target, port, "Builder") as (a, b):
        # Keep replication checks local and restore both clients at the
        # same build site when the server reopens the save.
        for client in (a, b):
            client.send("GO Meadow")
            client.read("ARRIVE")
        assert a.foot == b.foot
        check_catalogue(a, b, packs)
        check_materials(a, b)
        stock = a.assets.copy()
        check_free_build(a, b)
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
        variant(sample, new, "example.vase", "Locked Vase", 'def interact(event):\n    return "deny"\n')
        row = a.read("ASSET")
        vase_slot = int(row[1])
        assert row == b.read("ASSET") and row[2] == "0" and vase_slot not in stock
        fetch(b, row)
        a.send(f"ACT 0 0 -0.75 {vase_slot}\nPING")
        a.read("PONG")
        shutil.copyfile(sample, new)
        row = a.read("ASSET")
        assert row == b.read("ASSET") and row[9:] == ["Celadon", "Vase"] and int(row[1]) == vase_slot
        for yaw in (0, 1, -1, 2, -2, 3):
            time.sleep(.18)
            a.send(f"ACT 0 {yaw} -0.75 {vase_slot}\nPING")
            block = a.read()
            if block[0] == "BLOCK":
                a.read("PONG")
                break
        assert block[0] == "BLOCK" and int(block[12]) == 2 * vase_slot and b.read("BLOCK") == block
        print("PASS: live pack replacement, interaction rules, custom OBJ placement and replication")
        new.unlink()
        removed = a.read("ASSET")
        assert removed == b.read("ASSET") and int(removed[1]) == vase_slot and removed[7] == "0"
        a.send(f"ACT 0 1 -0.75 {vase_slot}\nPING")
        a.read("PONG")
        variant(tv, packs/"Another-TV.skypack", "example.crt", "Cabin TV")
        another = a.read("ASSET")
        tv_slot = int(another[1])
        assert another == b.read("ASSET") and another[2] == "1"
        assert tv_slot not in stock and tv_slot != vase_slot
        assert fetch(b, another) == original
    shutil.copyfile(sample, packs/"Renamed.skypack")
    # With Cinderfall installed, both new IDs fill the remaining slots.
    # One more valid pack must leave every previously assigned ID intact.
    if len(stock) + 2 == 250:
        assert set(stock) | {vase_slot, tv_slot} == set(range(6, 256))
        variant(sample, packs/"Overflow.skypack", "example.overflow", "Overflow Vase")
    with host(target, port, "Builder") as (a, b):
        assert a.assets == b.assets == {**stock, vase_slot: row, tv_slot: another}
        assert a.blocks == b.blocks == [block]
        print("PASS: second TV, pack removal, renamed pack and restored world after restart")


if __name__ == "__main__":
    stage = Path(sys.argv[1]).resolve()
    with tempfile.TemporaryDirectory(dir=stage.parent) as tmp:
        run(stage, Path(tmp)/"pack server")
