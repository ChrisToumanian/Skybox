"""Bake the supplied unrigged Realistic Rabbit FBX, including its embedded coat.

blender -b --factory-startup --disable-autoexec -P tools/rabbit.py -- "Realistic+Rabbit_FBX.zip"

Use the original archive locally. Neither it nor a Blender install is needed at
runtime. The four OWM weights are paw, foreleg, head and tail as in wildlife.py.
"""
from pathlib import Path
from tempfile import TemporaryDirectory
from zipfile import ZipFile
import heapq
import struct
import sys

import bmesh
import bpy


def smooth(a, b, x):
    t = min(1, max(0, (x-a)/(b-a)))
    return t*t*(3-2*t)


def along_leg(mesh):
    # Adjacent paws, elbows and belly nearly touch in the FBX. Measure
    # distance along the welded skin, so the joints don't pull the belly.
    edges = [[] for v in mesh.vertices]
    for edge in mesh.edges:
        i, j = edge.vertices
        length = (mesh.vertices[i].co-mesh.vertices[j].co).length
        edges[i].append((j, length))
        edges[j].append((i, length))
    queue = []
    distances = [(1., False) for v in mesh.vertices]
    for v in mesh.vertices:
        x, back, y = v.co
        if y < .016:
            distances[v.index] = (0., back < 0.)
            heapq.heappush(queue, (0., v.index))
    while queue:
        d, i = heapq.heappop(queue)
        best, fore = distances[i]
        if best < d or d > .2:
            continue
        for j, length in edges[i]:
            if distances[j][0] > d+length:
                distances[j] = (d+length, fore)
                heapq.heappush(queue, (d+length, j))
    return distances


def save(path, mesh):
    mesh.calc_loop_triangles()
    legs = along_leg(mesh)
    vertices = {}
    indices = []
    for face in mesh.loop_triangles:
        for corner in face.loops:
            vert = mesh.vertices[mesh.loops[corner].vertex_index]
            u, v = mesh.uv_layers.active.data[corner].uv
            x, back, y = vert.co
            nx, nb, ny = vert.normal
            z = -back
            distance, fore = legs[vert.index]
            paw = max(0., 1.-distance/.2)
            head = smooth(.061, .14, z)*smooth(.024, .062, y+.06*smooth(.11, .155, z))
            if fore:
                head *= smooth(.11, .18, distance)
            else:
                y -= .01*smooth(.111, .038, distance)
            tail = smooth(-.173, -.21, z)*smooth(.025, .068, y)
            weights = [round(255*t) for t in (paw, fore, head, tail)]
            key = struct.pack('<8f4B', x, y, z, nx, ny, -nb, u, 1-v, *weights)
            indices.append(vertices.setdefault(key, len(vertices)))
    assert 0 < len(vertices) <= 32768 and 0 < len(indices) <= 65535
    with path.open('wb') as out:
        out.write(struct.pack('<4sII', b'OWM1', len(vertices), len(indices)))
        out.writelines(vertices)
        out.write(struct.pack('<%dH' % len(indices), *indices))
    print(path.name, len(vertices), 'vertices', len(indices)//3, 'triangles')


out = Path(__file__).resolve().parents[1]/'server/assets/rabbits'
bpy.ops.wm.read_factory_settings(use_empty=True)
with ZipFile(sys.argv[sys.argv.index('--')+1]) as archive, TemporaryDirectory() as tmp:
    source = Path(tmp)/'Realistic Rabbit.fbx'
    source.write_bytes(archive.read(source.name))
    bpy.ops.import_scene.fbx(filepath=str(source))
    coat, = [image for image in bpy.data.images if image.packed_file]
    data = coat.packed_file.data
    assert data.startswith(b'\x89PNG')
    (out/'coat.png').write_bytes(data)

obj = bpy.data.objects['Realistic Rabbit Mesh']
mesh = obj.data
mesh.uv_layers.active_index = 0
bm = bmesh.new()
bm.from_mesh(mesh)
bmesh.ops.remove_doubles(bm, verts=list(bm.verts), dist=1e-7)
# One adult is 25 cm to the ear tips in its relaxed bind pose.
scale = .25/max(v.co.z for v in bm.verts)
for v in bm.verts:
    v.co *= scale
bm.to_mesh(mesh)
bm.free()
mesh.update()
mesh.calc_loop_triangles()
assert len(mesh.loop_triangles) == 9232
save(out/'body.owm', mesh)
reduce = obj.modifiers.new('Silhouette', 'DECIMATE')
reduce.use_collapse_triangulate = True
for name, budget in [('middle', 2360), ('far', 760)]:
    reduce.ratio = budget/len(mesh.loop_triangles)
    proxy = obj.evaluated_get(bpy.context.evaluated_depsgraph_get())
    save(out/(name+'.owm'), proxy.to_mesh())
    proxy.to_mesh_clear()
