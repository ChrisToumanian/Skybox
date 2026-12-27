"""Offline wildlife art import. Blender 3.1+ with --background --factory-startup
--disable-autoexec --python tools/wildlife.py -- <directory of CC0 GLBs>.
Static art from https://mint.gg/free-3d-models/<slug>. Animation is in Skybox.
"""
import bpy
import bmesh
import sys
import json
import struct
from pathlib import Path

# Pack, source slug, adult height to crown (metres), fore/hind split, shoulder,
# throat, base of tail. Joint envelopes are specified in normalized bind space.
rigs = [
    ('bears','grizzly-bear',1.36,.38,.560,.690,.0),
    ('wolves','gray-wolf',1.01,.552,.51,.676,.275),
    ('mountain-lions','mountain-lion',.908,.553,.56,.732,.25),
    ('foxes','red-fox',.522,.555,.514,.712,.31),
    ('squirrels','red-squirrel',.295,.595,.386,.641,.395),
    ('deer','deer',1.48,.383,.53,.692,.095),
]

def smooth(a,b,x):
    t=min(1,max(0,(x-a)/(b-a)))
    return t*t*(3-2*t)

def save(path, mesh, bounds, rig,weights=None):
    _,_,height,split,shoulder,neck,tail=rig
    miny,maxy,minz,maxz=bounds
    scale=height/(maxy-miny)
    few=rig[0]=='squirrels'
    mesh.calc_loop_triangles()
    vertices={}
    indices=[]
    for face in mesh.loop_triangles:
        for k in face.loops:
            vertex=mesh.vertices[mesh.loops[k].vertex_index]
            a,b=mesh.uv_layers.active.data[k].uv
            x,back,y=vertex.co
            nx,nb,ny=vertex.normal
            z=-back
            h=(y-miny)/(maxy-miny)
            p=(z-minz)/(maxz-minz)
            # The hind chain is plantigrade on bears, digitigrade in cats
            # and canids. Keep the groin blended into the pelvis.
            tailWeight=smooth(tail+.04,tail-.055,p) if tail else 0.
            if few:
                tailWeight=smooth(.58,.32,p)*smooth(.06,.45,h)
            head=smooth(neck-.095,neck+.104,p)*smooth(.34,.64,h)
            if weights is not None:
                head,tailWeight=weights(rig[0],x/(maxy-miny),h,p,head,tailWeight)
            leg=smooth(shoulder+.059,shoulder-.252,h)*(1-tailWeight)
            leg*=smooth(.01,.13,abs(x)/(maxy-miny)+.11*smooth(.36,.19,h))
            fore=smooth(split-.075,split+.075,p)
            bone=struct.pack('<4B',*(round(a*255) for a in (leg,fore,head,tailWeight)))
            key=struct.pack('<8f4s',x*scale,(y-miny)*scale,(z-(minz+maxz)*.5)*scale,
                            nx,ny,-nb,a,1-b,bone)
            indices.append(vertices.setdefault(key,len(vertices)))
    assert len(vertices)<65536
    with path.open('wb') as out:
        out.write(struct.pack('<4sII',b'OWM1',len(vertices),len(indices)))
        out.writelines(vertices)
        out.write(struct.pack('<%dH'%len(indices),*indices))

def shape(mesh,rig,bounds):
    # Broad changes to planes only. Keep a stable sole and eye line across
    # all three levels and generate the final vertex normals from the sculpt.
    name,_,height,split,shoulder,neck,tail=rig
    lo,hi,back,nose=bounds
    size=hi-lo
    ear,cheek,ruff,paw={
        'bears':(.026,.052,.076,.075),
        'wolves':(.058,.074,.085,.065),
        'mountain-lions':(.028,.066,.05,.092),
        'foxes':(.089,.124,.092,.074),
        'deer':(.044,.042,.034,.018),
        'squirrels':(.067,.102,.038,.081),
    }[name]
    for point in mesh.vertices:
        x,y,z=point.co
        h=(z-lo)/size
        p=(-y-back)/(nose-back)
        head=smooth(neck-.02,neck+.13,p)
        crown=smooth(.826,.995,h)*head
        jaw=head*smooth(.985,.856,p)*smooth(.055,.195,abs(x)/size)
        mane=smooth(neck-.245,neck-.025,p)*smooth(neck+.123,neck,p)*smooth(.39,.7,h)
        sole=smooth(.148,.039,h)*smooth(.02,.082,abs(x)/size)
        point.co.x=x*(1.+jaw*cheek+sole*paw*.53+ruff*mane+crown*ear)
        point.co.z=z+size*(ear*.41*crown+.011*mane)
        if name in ('foxes','squirrels'):
            point.co.x+=x*.125*smooth(.36,.13,p)
    mesh.update()


def convert(root,rig,sculpt=None,weights=None):
    folder,slug,*_=rig
    out=Path(__file__).resolve().parents[1]/'server'/'assets'/folder
    src=root/(slug+'.glb')
    data=src.read_bytes()
    offset=int.from_bytes(data[12:16],'little')+28
    info=json.loads(data[20:offset-8])
    mat=info['materials'][0]
    for layer,slot in [('coat',mat['pbrMetallicRoughness']['baseColorTexture']),('normal',mat['normalTexture'])]:
        image=info['images'][info['textures'][slot['index']]['source']]
        assert image['mimeType']=='image/jpeg'
        view=info['bufferViews'][image['bufferView']]
        start=offset+view.get('byteOffset',0)
        (out/(layer+'.jpg')).write_bytes(data[start:start+view['byteLength']])
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=str(src))
    obj=next(o for o in bpy.context.scene.objects if o.type=='MESH')
    mesh=obj.data
    bm=bmesh.new()
    bm.from_mesh(mesh)
    bmesh.ops.remove_doubles(bm, verts=list(bm.verts),dist=.00001)
    bm.to_mesh(mesh)
    bm.free()
    mesh.update()
    ys=[v.co.z for v in mesh.vertices]
    zs=[-v.co.y for v in mesh.vertices]
    bounds=min(ys),max(ys),min(zs),max(zs)
    if sculpt is None:
        shape(mesh,rig,bounds)
    else:
        sculpt(mesh,rig,bounds)
        ys=[v.co.z for v in mesh.vertices]
        zs=[-v.co.y for v in mesh.vertices]
        bounds=min(ys),max(ys),min(zs),max(zs)
    mod=obj.modifiers.new('Silhouette','DECIMATE')
    mod.use_collapse_triangulate=True
    for name,count in [('body',10900),('middle',2480),('far',584)]:
        mod.ratio=min(1.,count/len(mesh.polygons))
        graph=bpy.context.evaluated_depsgraph_get()
        proxy=obj.evaluated_get(graph)
        lod=proxy.to_mesh()
        print(slug,name,len(lod.polygons))
        save(out/(name+'.owm'),lod,bounds,rig,weights)
        proxy.to_mesh_clear()

if __name__=='__main__':
    root=Path(sys.argv[sys.argv.index('--')+1])
    for rig in rigs:
        convert(root,rig)
