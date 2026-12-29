"""Make a reproducible Skybox asset from a single object directory."""
import json
import os
from pathlib import Path
import sys
import zipfile

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "server" / "runtime"))
import objects


def preview(key, mesh):
    # Studio renders are shipped as source art. A newly authored model
    # still gets a generated thumbnail before its first gallery session.
    image = Path(__file__).resolve().parents[1]/"server"/"previews"/(key+".png")
    return image.read_bytes() if image.is_file() else mesh.icon()


def pack(folder, output):
    if output.suffix != ".skypack":
        raise ValueError("Choose a .skypack filename")
    output.parent.mkdir(parents=True, exist_ok=True)
    key = json.loads((folder / "asset.json").read_bytes())["id"]
    temporary = output.with_suffix(".skypack.tmp")
    try:
        with zipfile.ZipFile(temporary, "w") as archive:
            for item in sorted(folder.iterdir()):
                # The client owns native rabbit art. Editable servers need
                # only its behavior settings and the species manifest.
                if key == "skybox.rabbits" and item.name not in {"asset.json", "critter.json"}:
                    continue
                if key == "skybox.aframe" and item.name == "licensed.owm":
                    continue
                if item.is_file() and not item.name.startswith(".") and item.suffix != ".skypack":
                    archive.writestr(zipfile.ZipInfo(item.name), item.read_bytes(),
                                     compress_type=zipfile.ZIP_DEFLATED)
        obj = objects.read(temporary)
        os.replace(temporary, output)
        print(f"{obj.key} -> {output}")
    finally:
        temporary.unlink(missing_ok=True)


if __name__ == "__main__":
    if len(sys.argv) != 3:
        raise SystemExit("Usage: pack.py object-folder output.skypack")
    pack(Path(sys.argv[1]), Path(sys.argv[2]))
