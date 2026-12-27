"""Decode installed packs and photograph each placeable item in isolation."""
from pathlib import Path
import argparse
import sys
import subprocess

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "server/runtime"))
import objects


def prepare(stage, output, resolution):
    output.mkdir(parents=True, exist_ok=True)
    rows = []
    for source in sorted((stage / "assets").glob("*.skypack")):
        obj = objects.read(source)
        if hasattr(obj, "model") and isinstance(obj.model, str) and obj.model:
            (output/"pot.visual").write_text(obj.model)
        if getattr(obj, "kind", -1) < 1:
            continue
        (output / (obj.key + ".visual")).write_bytes(obj.data)
        rows.append((obj.kind, obj.key, obj.bounds, obj.color, obj.name))
    with (output / "collection.plan").open("w", encoding="utf-8") as f:
        print(len(rows), resolution, file=f)
        for kind, key, bounds, color, name in sorted(rows):
            print(key, kind, *bounds, color, name, file=f)
    return len(rows)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("stage", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--size", type=int, default=480, choices=range(128,865), metavar="128..864")
    parser.add_argument("--prepare", action="store_true")
    args = parser.parse_args()
    n = prepare(args.stage, args.output, args.size)
    if not args.prepare:
        subprocess.run([args.stage.resolve()/"Skybox.exe", "--gallery", args.output.resolve()], check=True)
    print(f"{n} models in {args.output}")
