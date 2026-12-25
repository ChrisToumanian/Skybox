"""Generate the twelve core pack photos from an installed copy of Skybox."""
from pathlib import Path
import os
import sys
import subprocess
sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
from canal import objects

# Stable order for the studio compositions in catalog.inl only.
parts = """crt-tv lit-table fired-brick fieldstone sandstone white-marble slate-tile
parquet-oak hammered-copper weathered-bronze terrazzo shoji-panel rustic-bench
bridge-planks bridge-rail bridge-post 2x4-board 4x4-timber 4x8-beam 6x6-timber""".split()
plants = """aspen coastal-tree oak joshua-tree coconut-palm spruce mesquite umbrella-thorn
pandanus fan-palm weeping-cedar scots-pine larch birch cottonwood red-maple barrel-cactus
ocotillo gentian paintbrush lupine black-eyed-susan lily-of-the-valley red-trillium
heliconia spider-lily fir-sapling prickly-pear yucca agave wood-fern leafy-shrub sagebrush
flowering-brush desert-grass meadow-grass sedge wild-oats buttercups white-daisies
poppies violet-meadow kelp seagrass""".split()


def catalog(stage, out):
    out.mkdir(exist_ok=True, parents=True)
    files = {p.stem.lower(): p for p in (stage / "assets").glob("*.skypack")}
    rows = []
    for start, names in [(6, parts), (27, plants)]:
        for slot, name in enumerate(names, start):
            obj = objects.read(files[name])
            (out / f"{slot}.visual").write_bytes(obj.data)
            rows.append(" ".join(map(str, (obj.kind, *obj.bounds, obj.color))))
    rows.append(objects.read(files["blocks"]).model)
    (out / "catalog.plan").write_text("\n".join(rows) + "\n")
    subprocess.run([stage / "Skybox.exe", "--gallery", out], check=True, timeout=240,
                   env=dict(os.environ, SKYBOX_WIDE_GALLERY="1"))


if __name__ == "__main__":
    catalog(Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve())
