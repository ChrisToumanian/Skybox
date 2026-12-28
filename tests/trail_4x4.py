"""Check the baked Trail rig. Optionally check an installed Skybox folder too."""
import math
from pathlib import Path
import struct
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.dont_write_bytecode = True
sys.path.insert(0, str(ROOT / "server" / "runtime"))
import objects


def check(stage=None):
    mesh = (ROOT / "tools" / "trail_4x4" / "model.owm").read_bytes()
    bounds = objects.extents(mesh, 24)
    assert math.dist(bounds, (1.1, .93, 2.16)) < 1e-6, "save collision extents changed"
    if stage:
        pack = objects.read(stage / "assets" / "Trail-4x4.skypack")
        assert pack.name == "Trail 4x4" and pack.kind == 24 and pack.color == 0x79AA74
        assert pack.data[12:] == mesh, "repackage the fitted Trail mesh"
        assert pack.icon == (ROOT / "server" / "previews" / f"{pack.key}.png").read_bytes()

    nv, ni = struct.unpack_from("<II", mesh, 4)
    rows = list(struct.iter_unpack("<8fI", mesh[12:12+36*nv]))
    indices = struct.unpack_from(f"<{ni}H", mesh, 12+36*nv)
    assert any(row[6] == 45 for row in rows), "cockpit replacement requires tagged steering"
    assert any((row[8] & 255) == 70 for row in rows), "the enamel must be repaintable"
    assert not any(abs(x) < .52 and y > .70 and -.39 < z < .26 for x,y,z,*_ in rows), "roof obstructs cabin"
    for side in (-1, 1):
        for axle in (-1.244, 1.339):
            wheel = [r for r in rows if r[6] < -20 and side*r[0] > 0 and abs(r[7]-axle) < .001]
            assert wheel and all(abs(r[6]+20.407) < 1e-4 for r in wheel)
            assert abs(min(r[1] for r in wheel) + .93) < .001
            assert max(math.hypot(r[1]+.93-.407, r[2]-axle) for r in wheel) < .408
            assert any(60.1 < r[6] < 61 and side*r[0] > 0 and abs(r[7]-axle) < .001 for r in rows)
        door = [r for r in rows if 20 < r[6] < 44 and side*r[0] > 0]
        hinge = .876 + (20 if side > 0 else 26)
        assert door and all(abs(r[6]-hinge) < .001 and abs(r[7]-.63) < .001 for r in door)
        assert max(.876 + (side*r[0]-.876)*math.cos(1.04) - (r[2]-.63)*math.sin(1.04)
                   for r in door) > 1.75, "door does not clear the seat"
        # Require actual emitting triangles close to each projector.
        for finish, target in [(58,(side*.596, .846-.93, 2.01)), (59,(side*.713, .846-.93, -2.02))]:
            assert any((rows[i][8] & 255) == finish and math.dist(rows[i][:3],target) < .11
                       for i in indices), (finish, target)
    print(f"PASS Trail 4x4, {nv} vertices and {ni//3} triangles. "
          "Bounds, open cabin, paint, four wheels, springs, doors, steering and lamps verified.")


if __name__ == "__main__":
    check(Path(sys.argv[1]) if len(sys.argv)>1 else None)
