"""Run in Blender 3.1 background mode on each of the two original .blend files.
Only export the prop in local coordinates. No scene transforms or source writes.
"""
import bpy
import math
import struct
from pathlib import Path

table = "Seat" in bpy.context.scene.objects
out = Path(__file__).resolve().parents[1] / "server" / "assets" / ("lit-table" if table else "tv")
out.mkdir(exist_ok=True)
vertices, indices = {}, []
for obj in bpy.context.scene.objects:
    if obj.type != "MESH" or obj.name == "Plane":
        continue
    if table and obj.name != "Seat":
        continue
    mesh = obj.data
    # Keep the curved CRT intact. Simplify the many coplanar triangles on
    # the case and the turned knobs, preserving material boundaries.
    if table:
        # Subdivide the whole closed shell, including the inside of each
        # arch. Fit it back to the authoritative game collision bounds.
        smooth = obj.modifiers.new("Rounded molded shell", "SUBSURF")
        smooth.levels = 2
        polish = obj.modifiers.new("Even out small ripples", "SMOOTH")
        polish.factor = .68
        polish.iterations = 8
        reduce = obj.modifiers.new("Simplify rounded surface", "DECIMATE")
        reduce.ratio = .36
        mesh = obj.evaluated_get(bpy.context.evaluated_depsgraph_get()).data
        lo = [min(v.co[i] for v in mesh.vertices) for i in range(3)]
        hi = [max(v.co[i] for v in mesh.vertices) for i in range(3)]
        def fit(x, axis):
            return (x-lo[axis]) / (hi[axis]-lo[axis]) - .5
    elif obj.name != "Screen":
        reduce = obj.modifiers.new("Simplify", "DECIMATE")
        reduce.ratio = .38 if "Cylinder" in obj.name else .72
        mesh = obj.evaluated_get(bpy.context.evaluated_depsgraph_get()).data
    for poly in mesh.polygons:
        poly.use_smooth = True
    mesh.use_auto_smooth = not table
    mesh.auto_smooth_angle = math.radians(46)
    mesh.calc_normals_split()
    mesh.calc_loop_triangles()
    tex = mesh.uv_layers.active.data
    for tri in mesh.loop_triangles:
        for i in tri.loops:
            loop = mesh.loops[i]
            x, y, z = mesh.vertices[loop.vertex_index].co
            nx, ny, nz = loop.normal
            u, v = tex[i].uv
            if table:
                pos = fit(x, 0)*.8602, fit(z, 2)*.8324, -fit(y, 1)*.7954
                u, v = 0, 1
                norm = nx, nz, -ny
                part = 4
            else:
                pos = x*.43, y*.43, z*.43
                norm = nx, ny, nz
                part = 0
                if obj.name == "Screen" and tri.material_index == 1:
                    part = 1
                    u, v = (x+.8345)/1.2865, (y+.3814)/.976
                elif "Cylinder" in obj.name or "pPlane1" in obj.name:
                    part = 2
                elif "pCube1" in obj.name:
                    part = 3
            record = struct.pack("<8fI", *pos, *norm, u, 1-v, part)
            indices.append(vertices.setdefault(record, len(vertices)))
path = out / ("table.owm" if table else "tv.owm")
with path.open("wb") as stream:
    stream.write(struct.pack("<4sII", b"OWM1", len(vertices), len(indices)))
    stream.writelines(vertices)
    stream.write(struct.pack("<%dH" % len(indices), *indices))
print(path.name, len(vertices), "vertices", len(indices)//3, "triangles")
if table:
    import runpy
    runpy.run_path(str(Path(__file__).with_name("tabletop.py")))["cap"](path)
