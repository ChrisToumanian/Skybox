"""Offline contracts for native wildlife, density and editable pack models."""
import contextlib
import json
import math
from pathlib import Path
import struct
import sys
import tempfile
import zipfile

sys.dont_write_bytecode = True
root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root / "tools"))
from pack import objects, pack


def check_mammal(bundle, rabbit=False):
    # Rabbit artwork is optional and compiled locally into the client.
    # A public checkout exercises the procedural fallback with no files.
    with contextlib.ExitStack() as stack:
        if rabbit:
            def read(name):
                return (bundle / name).read_bytes()
            assert read("coat.png").startswith(b"\x89PNG\r\n\x1a\n")
        else:
            read = stack.enter_context(zipfile.ZipFile(bundle)).read
            for layer in ("coat.jpg", "normal.jpg"):
                assert read(layer).startswith(b"\xff\xd8\xff")
        full_height = None
        for name, limit in (("body", 10900), ("middle", 2480), ("far", 800 if rabbit else 584)):
            raw = read(name + ".owm")
            tag, n, count = struct.unpack_from("<4sII", raw)
            assert tag == b"OWM1" and 0 < n <= 32768 and count % 3 == 0
            end = 12 + 36 * n
            assert len(raw) == end + count * 2 and 0 < count <= 3 * limit
            assert max(struct.unpack_from(f"<{count}H", raw, end)) < n
            points = list(struct.iter_unpack("<8f4B", raw[12:end]))
            assert all(math.isfinite(f) for point in points for f in point[:8])
            assert all(max(p[channel] for p in points) > 200 for channel in (8, 9, 10))
            height = max(p[1] for p in points)
            if rabbit:
                assert .24 < height < .26 and max(p[11] for p in points) > 200
                assert all(0 <= channel <= 1 for p in points for channel in p[6:8])
                # The folded forepaws must stay planted while the head turns.
                for front in (False, True):
                    toes = [p for p in points if p[1] < .008 and (p[2] > .02) == front]
                    assert toes and all(p[8] > 200 and p[9] == 255*front and p[10] == 0 for p in toes)
            if full_height is None:
                full_height = height
            assert .94 < height / full_height < 1.06
            assert abs(min(p[1] for p in points)) < .04 * full_height


def check(folder):
    # This ordering is shared with the client mesh dispatch. Species IDs in
    # an individual world can change when packs are installed or removed.
    models = "rabbit bear wolf cougar fox squirrel deer snake lizard songbird raptor gull parrot".split()
    fish = "sardine anchovy mackerel snapper butterflyfish tang grouper barracuda mahi ray".split()
    mammals = ("arctic-fox moose bactrian-camel saiga-antelope wild-boar zebra "
               "jaguar fishing-cat red-panda polar-bear").split()
    models += fish + mammals
    assert tuple(models) == tuple(objects.critter_models)
    assert len(objects.biomes) == 19
    birds = set()
    seen = {}
    checked_lods = 0
    density = dict.fromkeys(objects.biomes, 0.)
    objects.base = folder
    for source in sorted((root / "server/assets").glob("*/critter.json")):
        manifest = json.loads((source.parent / "asset.json").read_bytes())
        config = json.loads(source.read_bytes())
        output = folder / "assets" / (manifest["name"].replace(" ", "-") + ".skypack")
        pack(source.parent, output)
        animal = objects.read(output)
        header, _, swimming = animal.spec.partition("|")
        fields = header.split()
        model = config["model"]
        if model in fish:
            assert list(map(float, swimming.split())) == config["schoolSize"] + config["depth"]
            assert config["schoolSize"][1] <= 8
        else:
            assert not swimming
        if model in mammals:
            assert config["biomes"] == [objects.biomes[9 + mammals.index(model)]]
            check_mammal(output)
            checked_lods += 3
        if model == "rabbit":
            with zipfile.ZipFile(output) as archive:
                assert set(archive.namelist()) == {"asset.json", "critter.json"}
                assert "pixelcgstudio2025" in json.loads(archive.read("asset.json"))["credit"]
            if all((source.parent / f).is_file() for f in ("body.owm", "middle.owm", "far.owm", "coat.png")):
                check_mammal(source.parent, rabbit=True)
                checked_lods += 3
        assert len(fields) == 13 + len(objects.biomes) and fields[-2:] == ["0", str(models.index(model))]
        assert int(fields[0]) == objects.biome_mask(config["biomes"])
        assert set(config["coats"]) == set(config["biomes"])
        assert model not in seen and animal.kind == -1
        seen[model] = float(fields[1])
        assert 0 < seen[model] <= .60
        for biome, tint in config["coats"].items():
            assert int(fields[9 + objects.biomes.index(biome)]) == int(tint, 16)
            if model not in fish:
                density[biome] += seen[model]
        if model in ("songbird", "gull", "parrot"):
            birds.update(config["biomes"])
    assert set(seen) == set(models) and birds == set(objects.biomes)
    assert seen["rabbit"] == .5 and max(density.values()) < 2
    assert all(seen[m] < .02 for m in ("wolf", "bear", "cougar"))
    with contextlib.chdir(folder):
        assert objects.scan() == "UPDATE"
        assert not objects.slots and not objects.active
        assert len(objects.critters.splitlines()) == len(models)
    print(f"PASS: {len(models)} distinct wildlife packs, {checked_lods} checked mammal LODs, every biome has birds, no inventory slots used")

    part = dict(center=[0, .1, 0], halfSize=[.15, .13, .25], color="ABCDEF", bone="hind")
    custom = dict(biomes=["forest"], model="custom", parts=[part])
    fields = objects.critter_spec(custom).split()
    assert fields[11 + len(objects.biomes)] == "1" and fields[-3:] == [str(0xABCDEF), "3", "0"]
    assert objects.critter_spec({"biomes": ["meadow"]}).split()[-2:] == ["0", "0"]
    for bad in ({"model": "unknown"}, {"model": "bear"}, {"parts": []},
                {"spawnrate": -1}, {"biomes": ["river"]}, {"parts": [part] * 17}):
        try:
            objects.critter_spec({**custom, **bad})
        except ValueError:
            continue
        raise AssertionError(f"Accepted invalid critter settings {bad}")
    print("PASS: legacy default, native/custom separation and invalid model checks")
    swimmer = {"biomes": ["coast"], "model": "sardine"}
    for bad in ({"schoolSize": [0, 3]}, {"schoolSize": [5, 4]}, {"schoolSize": [2, 9]},
                {"schoolSize": [True, 2]}, {"depth": [.1, 5]}, {"depth": [4, 2]},
                {"depth": [1, 65]}, {"biomes": ["forest"]}, {"model": "fox", "depth": [1, 5]}):
        try:
            objects.critter_spec({**swimmer, **bad})
        except ValueError:
            continue
        raise AssertionError(f"Accepted invalid fish settings {bad}")
    print("PASS: water habitats, school-size bounds and depth intervals")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as tmp:
        check(Path(tmp))
