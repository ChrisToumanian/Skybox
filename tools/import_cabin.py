"""Adapt Ali-Nasiri's woodenhouse.glb (CGTrader 3406095) to Skybox.

Optional private import. Requires NumPy and a separately supplied GLB.
The output is excluded from public model packs and does not replace the
procedural model or the public icon.
The shell, roof window, trusses, railings, glass and deck derive from the
artist's mesh. Refit the stairs, entrance and landing for a walking avatar.
All dimensions below are metres, measured from grade with +Z toward the deck.
"""
from collections import defaultdict
import json
from math import copysign, hypot
from pathlib import Path
import struct
import sys

import numpy as np

sys.dont_write_bytecode = True
from aframe import (ASSET, Mesh, SIDES, GLASS, MAHOGANY, IPE, CEDAR, CHESTNUT,
                    FLOOR, PINE, entrance, stairs, bake)


def load(path):
    """Read the named Blender export's packed positions and triangle indices."""
    src = path.read_bytes()
    magic, version, size, length, tag = struct.unpack_from("<4sIII4s", src)
    if (magic, version, size, tag) != (b"glTF", 2, len(src), b"JSON"):
        raise ValueError("Expected woodenhouse.glb")
    gltf = json.loads(src[20:20+length])
    data = memoryview(src)[28+length:]

    def read(index):
        a = gltf["accessors"][index]
        view = gltf["bufferViews"][a["bufferView"]]
        width = {"SCALAR": 1, "VEC3": 3}[a["type"]]
        dtype = {5123: "<u2", 5125: "<u4", 5126: "<f4"}[a["componentType"]]
        offset = view.get("byteOffset", 0) + a.get("byteOffset", 0)
        return np.frombuffer(data, dtype, a["count"]*width, offset).reshape(-1, 3)

    def visit(i, parent):
        node = gltf["nodes"][i]
        x, y, z, w = node.get("rotation", (0, 0, 0, 1))
        rotation = np.array([[1-2*y*y-2*z*z, 2*x*y-2*z*w, 2*x*z+2*y*w],
                             [2*x*y+2*z*w, 1-2*x*x-2*z*z, 2*y*z-2*x*w],
                             [2*x*z-2*y*w, 2*y*z+2*x*w, 1-2*x*x-2*y*y]])
        trans = np.eye(4)
        trans[:3, :3] = rotation * node.get("scale", (1, 1, 1))
        trans[:3, 3] = node.get("translation", (0, 0, 0))
        trans = parent @ trans
        if "mesh" in node:
            for prim in gltf["meshes"][node["mesh"]]["primitives"]:
                material = gltf["materials"][prim["material"]]["name"]
                points = read(prim["attributes"]["POSITION"]) @ trans[:3, :3].T + trans[:3, 3]
                yield material, points[read(prim["indices"])]
        for child in node.get("children", ()):
            yield from visit(child, trans)

    for i in gltf["scenes"][gltf["scene"]]["nodes"]:
        yield from visit(i, np.eye(4))


def parts(triangles):
    """Find separate pieces across normal and UV seams, preserving face order."""
    neighbors = defaultdict(list)
    rounded = triangles.round(5)
    for i, tri in enumerate(rounded):
        for p in tri:
            neighbors[tuple(p)].append(i)
    unseen = set(range(len(triangles)))
    while unseen:
        pending = [min(unseen)]
        group = []
        while pending:
            i = pending.pop()
            if i not in unseen:
                continue
            unseen.remove(i)
            group.append(i)
            for p in rounded[i]:
                pending.extend(neighbors.pop(tuple(p), ()))
        yield triangles[sorted(group)]


def shell(x, y, z):
    # Preserve the original roof rake, including the cut for the left sash.
    return x*4/4.125, .6+(y-.8)*7.8/7.84079952, -6+(z+12)*.92


def deck(x, y, z):
    return x*4/4.125, y*.75, 5+z*11/12


def railing(x, y, z):
    u = np.interp(abs(x), (1.03125, 1.125, 4.09375), (1.06, 1.14, 3.99))
    v = np.interp(y, (-.048, .8, 1.74), (0., .6, 1.52))
    w = np.interp(z, (-2.025, -.045, .995), (3., 4.94, 6.))
    return copysign(u, x), v, w


def balcony(x, y, z):
    return (x+.096)*.9, 3.68+(y-4.16811)*.92/.94, z+5.225


def emit(m, faces, material, transform):
    pts = np.array([transform(*p) for p in faces.reshape(-1, 3)]).reshape(-1, 3, 3)
    for tri in pts:
        a, b, c = tri
        normal = np.abs(np.cross(b-a, c-a))
        # A few collinear cap triangles on the GLB's sliding sash collapse
        # when quantized to float positions in the game.
        if normal.max() < 1e-8:
            continue
        if material == IPE:
            uv = [(z, hypot(4-abs(x), y-.6)) for x, y, z in tri]
        elif material == FLOOR:
            uv = [(z, x) for x, y, z in tri]
        elif material == CEDAR and np.min(tri[:, 2]) > 3.1:
            # Run the grain up each inclined fascia instead of through it.
            uv = [((y-.6)*.89-abs(x)*.456, (8.4-y)*.456-abs(x)*.89)
                  for x, y, z in tri]
        else:
            u, v = ((2, 1), (2, 0), (0, 1))[np.argmax(normal)]
            if material == MAHOGANY and np.ptp(tri[:, v]) > np.ptp(tri[:, u]):
                u, v = v, u
            uv = [(p[u], p[v]) for p in tri]
        m.tri(*map(tuple, tri), material, uv)


def imported(m, path):
    # The GLB is a static architectural model. Identify the subassemblies
    # by their spatial bounds, so the original ladder and sealed rooms can
    # be replaced without modifying any of the artist's exterior woodwork.
    for name, triangles in load(path):
        if name == "woodroof":
            emit(m, triangles, IPE, shell)
        elif name == "base":
            emit(m, triangles, CHESTNUT, deck)
        elif name == "ground":
            # The exported floor stops at the footprints of its original
            # room dividers. Retain the apron and span the entire platform
            # with a continuous surface under the new open-plan interior.
            emit(m, triangles[triangles[:, :, 1].min(axis=1) < .75], FLOOR, deck)
            slab = [(-4,.6,-6), (-4,.6,5), (4,.6,5), (4,.6,-6)]
            m.quad(*slab, FLOOR, uv=[(z,x) for x,y,z in slab])
        elif name == "woodenroof1":
            for group in parts(triangles):
                low, high = group.min(axis=(0, 1)), group.max(axis=(0, 1))
                # End boards, ridge trusses, purlins and skylight reveals.
                if low[1] > 5 or (low[1] < 1 and (high[2] < -11 or low[2] > -2.1)):
                    emit(m, group, CEDAR, shell)
        elif name == "stair":
            for group in parts(triangles):
                low, high = group.min(axis=(0, 1)), group.max(axis=(0, 1))
                if low[1] < 0:
                    emit(m, group, MAHOGANY, railing)
                elif high[1] > 7:
                    emit(m, group, MAHOGANY, shell)
                elif low[1] > 4 and high[2] > -2.4:
                    emit(m, group, MAHOGANY, balcony)
        elif name == "Glass_material":
            # The mirrored sash in this GLB reverses winding. Both sides
            # need the same exterior reflection on the left roof slope.
            a, b, c = triangles[0]
            if np.cross(b-a, c-a)[1] < 0:
                triangles = triangles[:, ::-1]
            emit(m, triangles, GLASS, shell)
        elif name in ("Window_material", "Sill_material"):
            emit(m, triangles, CEDAR, shell)
        elif name == "glass":
            # Keep a single two-sided skin, not both surfaces of the IGU.
            for group in parts(triangles):
                z = group[:, :, 2]
                upper = z.max() < -4.
                front = group[np.abs(z-z.max()).max(axis=1) < .001]
                if upper:
                    def loft(x, y, z):
                        w = np.interp(abs(x), (0, .51, 1.009, 1.514, 2.018),
                                      (0, .915, 1.035, 1.562, 2.145))
                        h = np.interp(y, (4.168, 5.127, 6.086, 6.186, 8.003),
                                      (3.68, 4.80, 5.86, 5.95, 7.83))
                        return copysign(w, x), h, 1.9
                    emit(m, front, GLASS, loft)
                else:
                    def living(x, y, z):
                        w = np.interp(abs(x), (1.029, 1.499, 2.227, 2.736, 3.806),
                                      (.94, 1.6, 2.255, 2.56, 3.72))
                        h = np.interp(y, (.805, 2.808, 2.908, 3.761), (.60, 2.85, 2.94, 3.5))
                        return copysign(w, x), h, 2.94
                    emit(m, front, GLASS, living)


def lining(m):
    # The original inner roof is broken by room dividers. Run the boards
    # straight through to the gable ends, leaving the skylight well open.
    for side in SIDES:
        def surface(y, z):
            return side*3.72*(7.83-y)/7.23, y, z
        def panel(y0, y1, z0, z1):
            p = [surface(y0,z0), surface(y0,z1), surface(y1,z1), surface(y1,z0)]
            if side < 0:
                p.reverse()
            m.quad(*p, PINE, uv=[(z, y*1.125) for x, y, z in p])
        if side < 0:
            z0, z1 = shell(0, 0, -7)[2], shell(0, 0, -5.5)[2]
            panel(.6, 7.83, -5.82, z0)
            panel(.6, 7.83, z1, 3.14)
            panel(.6, 5.04, z0, z1)
            panel(6.20, 7.83, z0, z1)
        else:
            panel(.6, 7.83, -5.82, 3.14)
        m.beam(surface(.6,3.13),surface(7.83,3.13),.106,.17, CEDAR)
    rear = [(-3.72,.6,-5.68), (3.72,.6,-5.68), (0,7.83,-5.68)]
    m.tri(*rear, PINE, uv=[(x,y) for x,y,z in rear])


def build(path):
    m = Mesh()
    imported(m, path)
    lining(m)
    entrance(m)
    stairs(m)
    (ASSET / "licensed.owm").write_bytes(bake(m))


if __name__ == "__main__":
    if len(sys.argv) != 2:
        raise SystemExit("Usage: import_cabin.py path/to/woodenhouse.glb")
    build(Path(sys.argv[1]))
