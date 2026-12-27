"""Fit a turned hardwood cap and brass reveal to the exported diffuser."""
from math import copysign, cos, sin, hypot, tau
from pathlib import Path
import struct


def cap(path):
    data = path.read_bytes()
    magic, count, size = struct.unpack_from("<4sII", data)
    assert magic == b"OWM1"
    model = list(struct.iter_unpack("<8fI", data[12:12+36*count]))
    if any(v[-1] != 4 for v in model):
        return  # Already fitted
    faces = list(struct.unpack_from("<%dH" % size, data, 12+36*count))
    vertices = []
    for x, y, z, a, b, c, u, v, part in model:
        # Retain contact and original collision volume. Seat the neck
        # inside the slab, with the inset keeping the underside closed.
        a, b, c = a/.94, b/.895, c/.94
        d = (a*a+b*b+c*c)**.5
        vertices.append((x*.94, (y+.4162)*.895-.4162, z*.94, a/d, b/d, c/d, u, v, part))
    steps = 64
    def ring(radius, y, tilt, part):
        for i in range(steps):
            t = i*tau/steps
            x, z = [copysign(abs(f)**.5, f) for f in (cos(t), sin(t))]
            a, c = x**3/.4301, z**3/.3977
            scale = cos(tilt)/hypot(a, c)
            vertices.append((x*.4301*radius, y, z*.3977*radius,
                             a*scale, sin(tilt), c*scale, 0, 0, part))

    def turn(profile, part):
        base = len(vertices)
        for r, y, angle in profile:
            ring(r, y, angle*tau/360, part)
        for j in range(len(profile)-1):
            for k in range(steps):
                a = base+j*steps+k
                b = base+j*steps+(k+1)%steps
                faces.extend((a, a+steps, b, b, a+steps, b+steps))
        for end in (0, 1):
            a = base+steps*(len(profile)-1)*end
            for j in range(1, steps-1):
                faces.extend((a, a+j+end, a+j+1-end))

    turn([(.936,.313,-90),(.961,.316,-51),(.987,.328,-28),
          (.992,.339,-3),(.992,.362,0),(.988,.367,42),(.988,.377,-39),
          (.999,.385,-22),(1,.398,5),(.997,.407,36),(.988,.413,63),
          (.968,.4162,90)], 3)
    turn([(.985,.363,-75),(.995,.365,-21),(.996,.374,11),(.991,.377,62)], 2)
    with path.open("wb") as out:
        out.write(struct.pack("<4sII", magic, len(vertices), len(faces)))
        for v in vertices:
            out.write(struct.pack("<8fI", *v))
        out.write(struct.pack("<%dH" % len(faces), *faces))


if __name__ == "__main__":
    cap(Path(__file__).resolve().parents[1]/"server/assets/lit-table/table.owm")
