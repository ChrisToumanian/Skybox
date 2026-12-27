"""Assemble the Trail 4x4 and pose its moving parts. Run export.py to update model.owm."""
from jeep import *; import mats
class Rig: pass
def build(**kw):
    k=Kit(); k.mats=mats.library(**kw); r=Rig(); r.k=k
    r.car=empty('car'); r.body=empty('body',parent=r.car); k.parent=r.body
    def make_wheel(parent,mirror=False):
        par=k.parent; k.parent=parent
        if not hasattr(r,'wm'):
            objs=wheel(k,'w'); bpy.context.view_layer.update(); dg=bpy.context.evaluated_depsgraph_get()
            bm=bmesh.new(); ms=[]
            for o in objs:
                me=bpy.data.meshes.new_from_object(o.evaluated_get(dg)); mt=me.materials[0]
                if mt not in ms: ms.append(mt)
                b0=len(bm.faces); bm.from_mesh(me); bm.faces.ensure_lookup_table()
                for f in bm.faces[b0:]: f.material_index=ms.index(mt)
            for o in objs: k.objs.remove(o); bpy.data.objects.remove(o)
            me=bpy.data.meshes.new('wheel'); bm.to_mesh(me); [me.materials.append(m) for m in ms]
            me.set_sharp_from_angle(angle=.6); r.wm=me
        o=bpy.data.objects.new('wheel',r.wm); bpy.context.scene.collection.objects.link(o); o.parent=parent; k.objs.append(o)
        k.parent=par; return [o]
    tub(k); decals(k); hood(k); nose(k); tail(k,make_wheel); screen(k); cage(k); seats(k); r.steer=dash(k); cargo(k); chassis(k)
    r.doors=[door(k,1),door(k,-1)]
    r.axles=[]; r.spin=[]; r.lock=[]; r.springs=[]; r.shocks=[]
    for z,front in ((AXR,0),(AXF,1)):
        e=empty('axle',(0,WR,z),r.car); r.axles.append(e); axle(k,e,front)
        for s in (-1,1):
            l=empty('lock',(s*1.021,0,0),e); q=empty('spin',(0,0,0),l); r.lock.append(l); r.spin.append(q)
            inner=empty('flip',(0,0,0),q); inner.rotation_euler=(0,0,0 if s>0 else pi); make_wheel(inner)
            sp=empty('spring',(s*.52,WR,z),r.car); spring(k,sp); r.springs.append(sp)
            sh=empty('shock',(s*.52,WR,z),r.car); par=k.parent; k.parent=sh
            k.lathe([(.030,0),(.030,.55)],(0,0,0),(0,1,0),'dark',10); k.lathe([(.016,.5),(.016,1.)],(0,0,0),(0,1,0),'chrome',8); k.parent=par; r.shocks.append(sh)
    # Driveshafts belong to the body frame visually
    k.tube([(0,.47,-.30),(0,.42,AXR+.10)],.028,'steel',10); k.tube([(.12,.46,.45),(.17,.42,AXF-.12)],.024,'steel',10)
    return r
def pose(r,travel=(0,0,0,0),lift=0,pitch=0,roll=0,spin=0,lock=0,doors=(0,0)):
    """travel per corner in metres (rear -X, +X, front -X, +X), body lift/pitch/roll."""
    r.body.location=G((0,lift,0)); 
    R=Matrix.Rotation(roll,4,Vector((0,-1,0)))@Matrix.Rotation(pitch,4,Vector((1,0,0)))
    piv=G((0,.7,0)); M=Matrix.Translation(G((0,lift,0))+piv)@R@Matrix.Translation(-piv); r.body.matrix_local=M
    for a in (0,1):
        lo,hi=travel[2*a],travel[2*a+1]; z=(AXR,AXF)[a]; t=(hi-lo)/(2*.89); e=r.axles[a]
        e.location=G((0,WR+(lo+hi)/2,z)); e.rotation_euler=(0,-math.atan(t),0)
        A=Matrix.Translation(e.location)@e.rotation_euler.to_matrix().to_4x4()
        for i,s in enumerate((-1,1)):
            c=2*a+i; r.spin[c].rotation_euler=(-spin,0,0) if False else (spin,0,0)
            r.lock[c].rotation_euler=(0,0,lock if a else 0)
            p=A@G((s*.52,.05,0)); q=M@G((s*.52,.735,z)); d=q-p
            for o,w in ((r.springs[c],1),(r.shocks[c],1)):
                o.matrix_local=Matrix.Translation(p)@Vector((0,0,1)).rotation_difference(d).to_matrix().to_4x4()@Matrix.Diagonal((1,1,d.length,1))
    for d,a in zip(r.doors,doors): d.rotation_euler=(0,0,a)
def tris(r):
    bpy.context.view_layer.update(); dg=bpy.context.evaluated_depsgraph_get(); n=0
    for o in r.k.objs:
        me=o.evaluated_get(dg).to_mesh(); n+=sum(len(p.vertices)-2 for p in me.polygons)
    return n
def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)
def studio(res=(1600,900),samples=48,floor=True,elev=.62,rot=2.5,**_):
    """Late-morning sky, sun, a gravel yard and a distant tree line for reflections."""
    sc=bpy.context.scene; sc.render.engine='CYCLES'; sc.cycles.samples=samples; sc.cycles.use_denoising=True
    sc.cycles.use_adaptive_sampling=True; sc.cycles.adaptive_threshold=.04; sc.cycles.max_bounces=5; sc.cycles.transparent_max_bounces=6; sc.cycles.sample_clamp_indirect=6
    sc.render.resolution_x,sc.render.resolution_y=res; sc.view_settings.view_transform='AgX'
    try: sc.view_settings.look='AgX - Medium High Contrast'
    except Exception as e: print(e)
    w=bpy.data.worlds.new('w'); sc.world=w; w.use_nodes=True; nt=w.node_tree; bg=next(n for n in nt.nodes if n.type=='BACKGROUND')
    sky=nt.nodes.new('ShaderNodeTexSky'); sky.sky_type='MULTIPLE_SCATTERING'; sky.sun_disc=False; sky.sun_elevation=elev; sky.sun_rotation=rot
    nt.links.new(sky.outputs[0],bg.inputs[0]); bg.inputs[1].default_value=SKY
    l=bpy.data.lights.new('sun','SUN'); l.energy=SUN; l.angle=.012; l.color=(1,.94,.85); o=bpy.data.objects.new('sun',l); o.rotation_euler=(.80,.10,.62); sc.collection.objects.link(o)
    if floor:
        n=1; me=bpy.data.meshes.new('g'); me.from_pydata([(-90,-90,0),(90,-90,0),(90,90,0),(-90,90,0)],[],[(0,1,2,3)]); me.materials.append(mats.surf('ground','8b7f6d',.95,spec=.2,tone=.22,bump=('noise',38.,.8,.03),grime=.0)); sc.collection.objects.link(bpy.data.objects.new('g',me))
    import random; rnd=random.Random(2); vs=[];fs=[]; N=240
    for i in range(N):
        a=tau*i/N; h=5+3.5*rnd.random()+2.5*math.sin(a*5); vs+=[(70*cos(a),70*sin(a),-.1),(70*cos(a),70*sin(a),h)]; j=(i+1)%N; fs.append((2*i,2*j,2*j+1,2*i+1))
    me=bpy.data.meshes.new('trees'); me.from_pydata(vs,[],fs); me.materials.append(mats.simple('trees','4a5540',1.)); sc.collection.objects.link(bpy.data.objects.new('trees',me))
    c=bpy.data.cameras.new('c'); co=bpy.data.objects.new('c',c); sc.collection.objects.link(co); sc.camera=co; return co
SKY,SUN=.11,3.6
def softbox(res=(1600,1000),samples=48,tone='77797b'):
    """Photographer's sweep with three large softboxes, so the finishes show honestly."""
    global SKY,SUN
    cam=studio(res=res,samples=samples,floor=False); sc=bpy.context.scene
    for n in ('trees','sun'): bpy.data.objects.remove(bpy.data.objects[n])
    nt=sc.world.node_tree; bg=next(n for n in nt.nodes if n.type=='BACKGROUND'); [nt.links.remove(l) for l in list(bg.inputs[0].links)]; bg.inputs[0].default_value=(.55,.60,.66,1); bg.inputs[1].default_value=.42
    vs=[];N=48; prof=[(0,0),(9,0)]+[(9+5*sin(a),5-5*cos(a)) for a in [i*pi/2/10 for i in range(1,11)]]+[(14,16)]
    for r,h in prof: vs+=[(r*cos(i*tau/N),r*sin(i*tau/N),h) for i in range(N)]
    me=bpy.data.meshes.new('sweep'); me.from_pydata(vs,[],[(q*N+i,q*N+(i+1)%N,(q+1)*N+(i+1)%N,(q+1)*N+i) for q in range(len(prof)-1) for i in range(N)])
    for p in me.polygons: p.use_smooth=True
    me.materials.append(mats.surf('sweep',tone,.55,spec=.4,tone=.03,grime=0)); sc.collection.objects.link(bpy.data.objects.new('sweep',me))
    for at,size,w,col in (((-.5,6.4,-1.2),(8,3.2),430,(1,.97,.92)),((7.5,3.2,5.),(5.5,1.6),620,(1,.95,.88)),((-7,3.6,-3.5),(6,1.0),560,(.80,.90,1)),((3.5,2.6,-8),(4.5,1.6),300,(.86,.93,1))):
        l=bpy.data.lights.new('soft','AREA'); l.shape='RECTANGLE'; l.size,l.size_y=size; l.energy=w; l.color=col
        o=bpy.data.objects.new('soft',l); sc.collection.objects.link(o); o.location=G(at); o.rotation_euler=(G((0,.7,0))-o.location).to_track_quat('-Z','Y').to_euler()
    return cam
def aim(cam,eye,target,lens=60):
    e,t=G(eye),G(target); cam.location=e; cam.rotation_euler=(t-e).to_track_quat('-Z','Y').to_euler(); cam.data.lens=lens
def shoot(path): bpy.context.scene.render.filepath=path; bpy.ops.render.render(write_still=True)
