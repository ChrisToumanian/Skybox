"""Create offline OpenGL screenshots using server pack visuals as test fixtures."""
from pathlib import Path
import subprocess
import sys
import tempfile

sys.dont_write_bytecode = True
root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root / "server" / "runtime"))
import objects

stage = Path(sys.argv[1]).resolve()
dest = root / "build" / "gallery"
dest.mkdir(parents=True, exist_ok=True)
with tempfile.TemporaryDirectory(dir=dest) as tmp:
    folder = Path(tmp)
    for slot, name in ((6, "CRT-TV"), (7, "Lit-Table")):
        item = objects.read(stage / "assets" / (name + ".skypack"))
        (folder / f"{slot}.visual").write_bytes(item.data)
    for pack in (stage/"assets").glob("*.skypack"):
        if pack.stem in ("Blocks","CRT-TV","Lit-Table"): continue
        item=objects.read(pack)
        if 3<=getattr(item,"kind",0)<=17 and (item.kind!=17 or item.name=="4x8 Beam"):
            (folder / f"{item.kind+5}.visual").write_bytes(item.data)
    subprocess.run([stage / "Skybox.exe", "--gallery", folder], check=True, timeout=120)
    assert (folder / "screen-warm.png").read_bytes() != (folder / "screen-blue.png").read_bytes()
    assert (folder / "studio-blue.png").read_bytes() != (folder / "studio-off.png").read_bytes()
    for view in ("joshua", "spires", "mesas", "explorer", "icefields", "moraine", "inlet",
                 "divide", "arete", "cirque", "head", "hair", "trail", "base-layers",
                 "drawing", "lantern", "torch", "torch-first", "pack", "no-pack", "portrait",
                 "sit","sleep","kneel","sit-rise","sleep-rise","kneel-rise","stormheads","snow","surfaces",
                 "bench", "bench-sit", "bridge", "bridge-walk", "bridge-dusk",
                 "terrace", "chalet", "villa", "harbour", "quayside"):
        assert (folder / f"{view}.png").stat().st_size > 50000, f"Missing or blank view: {view}"
    for a, b in (("head", "hair"), ("run-front", "base-layers"), ("pack","no-pack"),("snow","snow-later"),
                 ("profile","drawing"), ("drawing","lantern"), ("torch-first","torch-off")):
        assert (folder / f"{a}.png").read_bytes() != (folder / f"{b}.png").read_bytes()
    print((folder / "landscapes.txt").read_text())
    city = (folder / "harbour.txt").read_text()
    print(city)
    assert "PASS: city streaming and edits" in city
    (folder / "harbour.txt").replace(dest / "harbour.txt")
    for screenshot in folder.glob("*.png"):
        screenshot.replace(dest / screenshot.name)
print(f"PASS: gallery, GIF animation and lighting in {dest}")
