"""Verify fish skinning, LOD budgets and installed source packs without a GPU."""
from pathlib import Path
import json
import math
import struct
import sys
import tempfile
import zipfile
import zlib

sys.dont_write_bytecode = True
root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root / "tools"))
import fish
from pack import objects, pack


def check_mesh(raw, species, lod):
    magic, vertices, count = struct.unpack_from("<4sII", raw)
    assert magic == b"OWM1" and 0 < vertices <= 32768
    assert count % 3 == 0 and len(raw) == 12 + 36*vertices + 2*count
    points = list(struct.iter_unpack("<8f4B", raw[12:12 + 36*vertices]))
    indices = struct.unpack_from(f"<{count}H", raw, 12 + 36*vertices)
    assert max(indices) < vertices
    for v in points:
        assert all(math.isfinite(x) for x in v)
        assert abs(math.hypot(*v[3:6]) - 1) < .0001
        assert 0 < v[6] < 1 and 0 < v[7] < 1
    assert all(max(v[i] for v in points) > 192 for i in range(8,12))
    z = [v[2] for v in points]
    assert .95 < (max(z)-min(z))/species.length < 1.04
    for i in range(0,count,3):
        a,b,c = (points[j] for j in indices[i:i+3])
        # A UV span across the atlas would paint scales on the eyes or fins.
        assert min(a[7],b[7],c[7]) > .697 or max(a[7],b[7],c[7]) < .697
        area = math.hypot(*fish.cross(fish.sub(b,a),fish.sub(c,a)))
        assert area > 1.e-12, (species.model,lod,i)
    limits = (2000,700,200) if species.model=="ray" else (1300,450,140)
    assert count//3 <= limits[lod]
    return count//3


def check(folder):
    assert tuple(s.model for s in fish.species) == tuple(objects.fish_models)
    assert len(fish.species)==10
    textures = set()
    for number,s in enumerate(fish.species):
        source = root/"server/assets"/s.model
        bundle = folder/(s.name.replace(" ","-")+".skypack")
        pack(source,bundle)
        parsed = objects.read(bundle)
        assert parsed.key == "skybox."+s.model and parsed.kind==-1
        with zipfile.ZipFile(bundle) as contents:
            config = json.loads(contents.read("critter.json"))
            assert config["schoolSize"] == list(s.group)
            assert config["depth"] == list(s.depth)
            assert set(config["biomes"]) == set(s.waters.split())
            assert 0 < config["spawnrate"] <= (.25 if number<6 else .06)
            assert (s.group[0] >= 3 if number<6 else s.group == (1,1))
            assert config["temperament"] == "shy" and config["fleeDistance"] > 0
            coat = contents.read("coat.png")
            assert coat[:8]==b"\x89PNG\r\n\x1a\n"
            assert struct.unpack_from(">2I",coat,16)==(512,512)
            textures.add(zlib.crc32(coat))
            counts = []
            for lod,name in enumerate(("body.owm","middle.owm","far.owm")):
                raw = contents.read(name)
                counts.append(check_mesh(raw,s,lod))
                fish.Fish(s,lod).save(folder/name)
                # Trigonometric functions can differ by a few ULPs between
                # platforms. Verify topology and weight bytes exactly.
                expected = (folder/name).read_bytes()
                end = 12+36*struct.unpack_from("<I", raw, 4)[0]
                assert raw[:12] == expected[:12] and raw[end:] == expected[end:]
                for start in range(12,end,36):
                    a = struct.unpack_from("<8f4B",raw,start)
                    b = struct.unpack_from("<8f4B",expected,start)
                    assert all(abs(x-y)<1.e-6 for x,y in zip(a,b)), "Regenerate with tools/fish.py"
            assert counts[0]>counts[1]>counts[2]
    assert len(textures)==10
    print("PASS: ten independent fish packs, six schools, four solitary species and 30 weighted meshes")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as tmp:
        check(Path(tmp))
