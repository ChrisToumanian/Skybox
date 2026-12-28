"""Bake the authored 4x4 into the game's vehicle mesh.

Every vertex carries its finish, a baked colour (ambient occlusion and road
dust included) and, on moving parts, the same transform tags as the other cars.
Usage: export.py model.owm"""
import sys,struct,collections; sys.path.insert(0,__file__.rsplit('/',1)[0])
from build import *
from mathutils.bvhtree import BVHTree
import numpy as np
HALF=(1.1,.93,2.16)
# material: finish, sRGB colour, dust response. Finishes 72.. pick a sheen.
MATTE,SOFT,LEATHER,SATIN,METAL,GLOSS,FLUTE=72,73,74,75,76,77,78
P=dict(paint=(70,None,.8),dark=(SATIN,'2a2c2f',.7),trim=(SOFT,'303236',.7),rubber=(MATTE,'2c2b2a',0),steel=(METAL,'9a9b9a',.4),
  alloy=(METAL,'8a8c8f',.35),iron=(SATIN,'4a4642',.7),hide=(LEATHER,'9c5a33',0),hide2=(LEATHER,'6e4229',0),insertZ=(FLUTE,'925330',0),insertY=(FLUTE,'925330',0),
  radiator=(SOFT,'1b1c1e',0),stitch=(MATTE,'c9b083',0),belt=(MATTE,'242426',0),canvas=(MATTE,'7d7350',.3),olive=(SATIN,'545f47',.4),pad=(MATTE,'29292b',.3),
  dash=(SOFT,'34363a',0),soft=(SOFT,'ab9a7c',0),fascia=(SOFT,'3b3d41',0),carpet=(MATTE,'33302d',0),amber=(GLOSS,'d9791c',.2),clear=(GLOSS,'d5d8d5',.2),
  white=(GLOSS,'dedbd0',0),panel=(MATTE,'121315',0),screen=(GLOSS,'0d181d',0),dialA=(MATTE,'151618',0),dialB=(MATTE,'151618',0),shackle=(SATIN,'8a2f22',.4),
  chrome=(62,None,0),mirror=(66,None,0),reflector=(None,None,0),lens=(58,None,0),red=(59,None,0),glass=(0,None,0))
DUST=np.array([.55,.47,.37])
def rgb(h): return np.array([int(h[i:i+2],16)/255 for i in (0,2,4)])
def inv(v): return (v[0],v[2],-v[1])
def snap(p):
    # The saved footprint is exact, so parked cars in existing worlds still fit.
    x,y,z=p; x=math.copysign(1.1,x) if abs(x)>1.0995 else x
    return x,0. if y<.0004 else y,max(-2.16,min(2.16,z))
def main(path):
    reset(); r=build(); pose(r); k=r.k
    bpy.context.view_layer.update(); dg=bpy.context.evaluated_depsgraph_get()
    tag={}
    def mark(e,f):
        for c in e.children: tag[c]=f; mark(c,f)
    for i,e in enumerate(r.doors): mark(e,lambda p,i=i:(20.+6*i+.876,.63))
    mark(r.steer,lambda p:(45.,0.))
    for a,z in enumerate((AXR,AXF)):
        mark(r.axles[a],lambda p,z=z:(60.,z))
        for s in (0,1):
            c=2*a+s; mark(r.spin[c],lambda p,z=z:(-20.-WR,z))
            for e in (r.springs[c],r.shocks[c]): mark(e,lambda p,z=z:(60.+min(.99,max(0.,(p[1]-WR-.05)/.685)),z))
    parts=[];V=[];F=[];wheelV=[];wheelF=[]
    for o in k.objs:
        me=bpy.data.meshes.new_from_object(o.evaluated_get(dg)); M=o.matrix_world.copy(); w=[M@v.co for v in me.vertices]
        names=[m.name.split('.')[0] if m else 'dark' for m in me.materials]; (print('no material',o.name) if None in list(me.materials) else 0); parts.append((o,me,M,w,names))
        if 'glass' in names or 'lens' in names: continue
        rolling=tag.get(o) and tag[o]((0,0,0))[0]<-20
        if rolling:
            if not wheelV: wheelV=w; wheelF=[tuple(p.vertices) for p in me.polygons]; WM=M.inverted()
        elif not (tag.get(o) and tag[o]((0,0,0))[0]<44): b=len(V); V+=w; F+=[tuple(b+i for i in p.vertices) for p in me.polygons]
    tree=BVHTree.FromPolygons(V,F); wtree=BVHTree.FromPolygons([WM@v for v in wheelV],wheelF)
    N=40; g=(1+5**.5)/2; D=[]
    for i in range(N):
        z=(1-(i+.5)/N)**.5; a=2*pi*i/g; q=(1-z*z)**.5; D.append(Vector((q*cos(a),q*sin(a),z)))
    wheelAO={}
    def ao(p,n,t,reach):
        T=Vector((0,0,1)).rotation_difference(n); o=p+n*.004; s=0.
        for d in D:
            h=t.ray_cast(o,T@d,reach); s+=1. if h[0] is None else (h[3]/reach)**.7
        return s/N
    seen={}; vb=bytearray(); idx=[]; dropped=0; count=collections.Counter(); steer=[]
    for o,me,M,w,names in parts:
        R=M.to_3x3().inverted().transposed(); f=tag.get(o); lo=f((0,0,0))[0] if f else 0.; rolling=lo<-20; me.calc_loop_triangles(); cn=me.corner_normals
        MI=M.inverted() if rolling else None
        for t in me.loop_triangles:
            name=names[t.material_index] if names else 'dark'; fin,hx,dusty=P[name]
            if fin is None: continue
            c=[w[i] for i in t.vertices]; fn=(c[1]-c[0]).cross(c[2]-c[0])
            if fn.length<2e-8: continue
            fn.normalize(); face=(R@me.polygons[t.polygon_index].normal).normalized()
            if name=='glass' and inv(face)[2]<.5: continue
            if name=='lens' and inv(face)[2]<-.2: continue
            row=[]; ns=[(R@cn[l].vector).normalized() for l in t.loops]
            occ=[]
            for q,(p,n) in enumerate(zip(c,ns)):
                if n.dot(face)<.2: n=ns[q]=face
                key=(round(p.x,4),round(p.y,4),round(p.z,4),round(n.x,1),round(n.y,1),round(n.z,1)) if not rolling else tuple(round(v,3) for v in (*(MI@p),*(M.to_3x3().inverted()@n)))
                s=wheelAO.get(key)
                if s is None:
                    if rolling: s=ao(MI@p,(M.to_3x3().inverted()@n).normalized(),wtree,.10)
                    else: s=ao(p,n,tree,.30)
                    wheelAO[key]=s
                occ.append(s)
            # Faces hidden inside the bodywork are never drawn.
            if name not in('glass','lens') and not rolling and max(occ)<.10 and lo!=45.:
                mid=(c[0]+c[1]+c[2])/3
                if ao(mid,face,tree,.30)<.10: dropped+=1; continue
            ids=[]
            for p,n,s in zip(c,ns,occ):
                P3=snap(inv(p)); N3=inv(n); u=f(P3) if f else (0.,0.); shade=.34+.66*min(1.,s*1.18)
                y=P3[1]; low=max(0.,min(1.,(.78-y)/.62)); low=low*low*(3-2*low)*.62; up=.16*max(0.,N3[1])**3
                dust=dusty*max(low,up)
                if name=='rubber':
                    rr=((p-M.translation)).length if False else math.hypot(*(MI@p)[1:]) if rolling else None
                    q=MI@p if rolling else None
                    if rolling: a=math.hypot(q.y,q.z); dust=.75*max(0.,min(1.,(.402-a)/.02))*(.35+.65*max(0.,min(1.,(a-.26)/.10)))
                    else: dust=.25
                if fin==70: col=(shade,dust,0.); col=[max(1/255,v) for v in col]
                elif hx is None: col=(0,0,0)
                else: col=np.maximum((rgb(hx)*(1-dust)+DUST*dust)*shade,1/255)
                word=fin|sum(int(round(min(1.,v)*255))<<(8+8*i) for i,v in enumerate(reversed(col)))
                pk=struct.pack('<8fI',P3[0],P3[1]-HALF[1],P3[2],*N3,*u,word)
                kk=struct.pack('<8iI',*(int(round(v*2e4)) for v in (P3[0],P3[1],P3[2])),*(int(round(v*60)) for v in N3),*(int(round(v*1000)) for v in u),word&255)
                i=seen.get(kk)
                if i is None: i=seen[kk]=len(vb)//36; vb+=pk
                ids.append(i)
            if len(set(ids))<3: continue
            (steer if lo==45. else idx).extend(ids); count[name]+=1
    idx+=steer; nv=len(vb)//36; arr=np.frombuffer(bytes(vb),dtype=np.dtype([('p','<f4',3),('r','<f4',5),('w','<u4')]))
    print('bounds',np.abs(arr['p']).max(0),arr['p'].min(0),arr['p'].max(0)); print('verts',nv,'tris',len(idx)//3,'steering',len(steer)//3,'hidden',dropped,count.most_common(8))
    assert nv<=65535 and len(idx)<=196605
    open(path,'wb').write(struct.pack('<4sII',b'OWM1',nv,len(idx))+vb+struct.pack('<%dH'%len(idx),*idx))
if __name__=='__main__': main(sys.argv[1])
