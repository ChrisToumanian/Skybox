"""Make a reproducible Skybox asset from a single object directory."""
from pathlib import Path
import os
import sys
import zipfile

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "server" / "runtime"))
import objects


def pack(folder, output):
    if output.suffix != ".skyasset":
        raise ValueError("Choose a .skyasset filename")
    output.parent.mkdir(parents=True, exist_ok=True)
    temporary = output.with_suffix(".skyasset.tmp")
    try:
        with zipfile.ZipFile(temporary, "w") as archive:
            for item in sorted(folder.iterdir()):
                if item.is_file() and not item.name.startswith(".") and item.suffix != ".skyasset":
                    archive.writestr(zipfile.ZipInfo(item.name), item.read_bytes(),
                                     compress_type=zipfile.ZIP_DEFLATED)
        obj = objects.read(temporary)
        os.replace(temporary, output)
        print(f"{obj.key} -> {output}")
    finally:
        temporary.unlink(missing_ok=True)


if __name__ == "__main__":
    if len(sys.argv) != 3:
        raise SystemExit("Usage: pack.py object-folder output.skyasset")
    pack(Path(sys.argv[1]), Path(sys.argv[2]))
