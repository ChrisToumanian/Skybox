"""Check the source cutouts, archive validation and numeric foliage records offline."""
from pathlib import Path
import json
import sys
import tempfile
import zipfile

sys.dont_write_bytecode = True
root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root / "server/runtime"))
sys.path.insert(0, str(root / "tools"))
import foliage_masks
import objects


def run(folder):
    target = folder / "Tree.skypack"
    seen = set()
    for name, mask in foliage_masks.generate():
        source = root / "server/assets" / name
        with zipfile.ZipFile(target, "w") as pack:
            for file in source.iterdir():
                if file.is_file() and not file.name.startswith("."):
                    pack.write(file, file.name)
        tree = objects.read(target)
        species, biomes, rate, scale, color, card, bits = tree.spawn.split()
        assert tree.data == b"OWF1" + name.encode("ascii")
        assert objects.foliage[int(species)] == name
        assert len(bits) == 256 and bits == "".join(mask.text().splitlines()), name
        assert bits not in seen and 0 < int(bits, 16).bit_count() < 1024
        seen.add(bits)
    assert len(seen) == 24

    source = root / "server/assets/oak"
    valid = ["80000000", *(["0a1b2c3d"] * 30), "00000001"]

    def variant(filename, data):
        manifest = json.loads((source / "asset.json").read_bytes())
        manifest["spawn"].pop("silhouette")
        if filename is not None:
            manifest["spawn"]["silhouette"] = filename
        with zipfile.ZipFile(target, "w") as pack:
            pack.writestr("asset.json", json.dumps(manifest))
            pack.write(source / "icon.png", "icon.png")
            if data is not None:
                pack.writestr("custom.mask", data)
        return objects.read(target).spawn.split()[-1]

    assert variant(None, None) == variant("", None) == "-"
    for ending in ("\n", "\r\n"):
        for tail in ("", ending):
            assert variant("custom.mask", ending.join(valid) + tail) == "".join(valid).upper()
    for bad in (None, b"", b"x"*321, "\n".join(valid[:-1]), "\n".join(valid + ["FFFFFFFF"]),
                "\n".join(valid).replace("80000000", "8000000"), "\n".join(valid).replace("a", "G"),
                "\n".join(valid).replace("a", " "), "\n".join(valid).replace("a", "é")):
        try:
            variant("custom.mask", bad)
        except ValueError:
            continue
        raise AssertionError(f"Accepted malformed silhouette {bad!r}")
    print("PASS: 24 distinct cutouts, bit order, native fallback, line endings and invalid archives")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as temporary:
        run(Path(temporary))
