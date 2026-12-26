"""Build individual .skypacks, three starter bundles and native gallery fixtures.

Run with a path to a Skybox installation. --packs-only just builds assets.
The default renders the furnished locations. Add --catalog for store stills.
Use --tour with a fully packaged stage to add the three locations to a copy
of examples/manhattan/data. All tour outputs go to build/tour.
"""
from pathlib import Path
import argparse
import json
import os
import shutil
import subprocess
import sys
import zipfile

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
import pack
import objects
import starter_cabin
import starter_villa
import starter_desert
import entrances

groups = {
    "cabin": ("cabin-starter-pack", starter_cabin),
    "villa": ("seaside-villa-starter-pack", starter_villa),
    "desert": ("desert-lookout-starter-pack", starter_desert),
}


def make_packs(out, stage, reuse):
    if not reuse:
        entrances.build(out,stage)
    entries = {}
    seen = set()
    for theme, (slug, module) in groups.items():
        with zipfile.ZipFile(out/(slug+".zip"), "w") as bundle:
            for key, name, kind, mesh in module.pieces():
                asset_id = theme+"."+key
                stem = name.replace(" ", "-")
                if stem.lower() in seen or asset_id in entries:
                    raise ValueError(f"Duplicate starter piece {asset_id}")
                seen.add(stem.lower())
                file = out/"assets"/(stem+".skypack")
                if not reuse and kind != "door":
                    source = out/"source"/asset_id
                    source.mkdir(exist_ok=True, parents=True)
                    (source/"model.owm").write_bytes(mesh.bake(weld=True))
                    (source/"icon.png").write_bytes(pack.preview(asset_id, mesh))
                    manifest = dict(format=1, id=asset_id, name=name, kind=kind,
                                    model="model.owm", color="C8B09A", icon="icon.png")
                    (source/"asset.json").write_text(json.dumps(manifest, indent=2))
                    pack.pack(source, file)
                obj = objects.read(file)
                if obj.key != asset_id or not obj.icon or obj.name != name:
                    raise ValueError(f"Bad starter package {file}")
                entries[asset_id] = (24+len(entries), obj)
                if kind != "door":
                    if stage:
                        shutil.copy2(file, stage/"assets"/file.name)
                    bundle.writestr(zipfile.ZipInfo(file.name), file.read_bytes())
            if len(bundle.namelist()) < 12:
                raise ValueError(f"Incomplete pack {theme}")
            print(f"{slug}: {len(bundle.namelist())} items", flush=True)
    return entries


def scenes(out, stage, entries, catalog, tour=False):
    # A private offline slot table, independent of server or save IDs.
    base = {}
    for file in (stage/"assets").glob("*.skypack"):
        if file.stem == "Blocks":
            continue
        obj = objects.read(file)
        # Gallery slot 17 is a framed, see-through pane. A Shoji screen
        # in the same slot would block daylight and views through the house.
        if obj.key == "venice.pane":
            base[17] = obj
        elif (1 <= obj.kind <= 16 and obj.kind != 12) or (obj.kind == 17 and obj.name == "4x8 Beam"):
            base[obj.kind+5] = obj
        elif file.stem == "Spruce":
            base[23] = obj
    if set(base) != set(range(6,24)):
        raise ValueError("Missing gallery dependencies")
    products = [*sorted(base.items()), *entries.values()]
    if catalog:
        for key,(name,_,_) in entrances.models.items():
            if key not in entries:
                file = out/"assets"/(name.replace(" ","-")+".skypack")
                products.append((6+len(products),objects.read(file)))
    lines = [f"{len(products)} {2 if tour else int(catalog)}"]
    for slot, obj in products:
        (out/f"{slot}.visual").write_bytes(obj.data)
        lines.append(" ".join(map(str, [slot, obj.kind, *obj.bounds, obj.color,
                                       obj.key if slot >= 24 else "base"])))
    placed = set()
    for theme, (_, module) in groups.items():
        def put(key, x, y, z, yaw=0, scale=1):
            asset_id = theme+"."+key
            slot, item = entries[asset_id]
            placed.add(asset_id)
            lines.append(" ".join(map(str, [theme, slot, x, y+scale*item.bounds[1], z, yaw, scale])))
        module.layout(put)
    if missing := entries.keys() - placed:
        raise ValueError(f"Unused models {missing}")
    (out/"starters.plan").write_text("\n".join(lines)+"\n")
    if tour:
        # A failed render must never pass an old authoring file to the merger.
        (out/"tour.parts").write_text("")
    env = dict(os.environ, SKYBOX_WIDE_GALLERY="1")
    subprocess.run([stage/"Skybox.exe", "--gallery", out], env=env, check=True, timeout=360)
    return {slot: obj.key for slot, obj in [*base.items(), *entries.values()]}


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("stage", type=Path)
    parser.add_argument("--packs-only", action="store_true")
    parser.add_argument("--reuse", action="store_true")
    parser.add_argument("--catalog", action="store_true")
    parser.add_argument("--tour", action="store_true", help="Author a combined world in build/tour")
    parser.add_argument("--out", type=Path, help="Independent output directory for comparison renders")
    args = parser.parse_args()
    stage = args.stage.resolve()
    root = Path(__file__).resolve().parents[1]
    out = args.out.resolve() if args.out else root/"build"/("tour" if args.tour else "starters")
    out.mkdir(exist_ok=True, parents=True)
    if args.tour:
        if args.reuse or args.packs_only or args.catalog:
            parser.error("--tour uses the installed models directly and cannot be combined with pack options")
        import author_tour
        author_tour.generate(root, out, stage, groups, scenes)
    else:
        entries = make_packs(out, stage if args.packs_only else None, args.reuse)
        if not args.packs_only:
            scenes(out, stage, entries, args.catalog)
