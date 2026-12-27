"""Hard-surface helpers. Game axes: +X driver's left, +Y up, +Z nose. Metres."""
import bpy, bmesh, math
from math import sin, cos, pi, tau
from mathutils import Vector, Matrix, Quaternion

def G(p): return Vector((p[0], -p[2], p[1]))

class Kit:
    def __init__(self): self.mats={}; self.parent=None; self.objs=[]
    def finish(self, me, name, mat, bevel=0, seg=2, angle=32, sub=0):
        o=bpy.data.objects.new(name,me); bpy.context.scene.collection.objects.link(o)
        if mat: me.materials.append(self.mats[mat])
        for p in me.polygons: p.use_smooth=True
        if bevel:
            m=o.modifiers.new('b','BEVEL'); m.width=bevel; m.segments=seg
            m.limit_method='ANGLE'; m.angle_limit=math.radians(angle); m.harden_normals=False
            w=o.modifiers.new('w','WEIGHTED_NORMAL'); w.keep_sharp=True; w.weight=60
        else:
            me.set_sharp_from_angle(angle=math.radians(40))
        o.parent=self.parent
        self.objs.append(o)
        return o
    def mesh(self,name,verts,faces,mat,bevel=0,seg=2,recalc=True,angle=32,raw=False):
        me=bpy.data.meshes.new(name)
        me.from_pydata([v if raw else G(v) for v in verts],[],faces)
        bm=bmesh.new(); bm.from_mesh(me)
        bmesh.ops.remove_doubles(bm,verts=bm.verts,dist=1e-6)
        if recalc: bmesh.ops.recalc_face_normals(bm,faces=bm.faces)
        bm.to_mesh(me); bm.free()
        return self.finish(me,name,mat,bevel,seg,angle)
    def box(self,c,s,mat,bevel=.012,rot=None,seg=1,name='box',taper=None):
        h=[v/2 for v in s]; vs=[]
        for x in (-1,1):
            for y in (-1,1):
                for z in (-1,1):
                    k=taper if (taper and y>0) else (1,1)
                    p=Vector((x*h[0]*k[0],y*h[1],z*h[2]*k[1]))
                    if rot: p=Quaternion(Vector(rot[0]),rot[1])@p
                    vs.append(p+Vector(c))
        f=[(0,1,3,2),(4,6,7,5),(0,4,5,1),(2,3,7,6),(0,2,6,4),(1,5,7,3)]
        return self.mesh(name,vs,f,mat,min(bevel,.45*min(s)) if bevel>=.0045 and sorted(s)[1]>.03 else 0,seg)
    def prism(self,pts,axis,lo,hi,mat,bevel=.012,seg=1,name='prism',place=None):
        """Extrude a 2D outline. axis x: pts are (z,y). z: (x,y). y: (x,z)."""
        def P(a,b,t):
            if place: return place(a,b,t)
            return {'x':(t,b,a),'z':(a,b,t),'y':(a,t,b)}[axis]
        n=len(pts)
        vs=[P(a,b,lo) for a,b in pts]+[P(a,b,hi) for a,b in pts]
        f=[tuple(range(n)),tuple(range(2*n-1,n-1,-1))]+[(i,(i+1)%n,n+(i+1)%n,n+i) for i in range(n)]
        return self.mesh(name,vs,f,mat,bevel,seg)
    def ring(self,outer,inner,place,lo,hi,mat,bevel=.01,seg=2,name='ring'):
        n=len(outer); vs=[place(a,b,t) for loop in (outer,inner) for t in (lo,hi) for a,b in loop]
        f=[]
        for i in range(n):
            j=(i+1)%n; o0,o1,i0,i1=0,n,2*n,3*n
            f+=[(o0+i,o0+j,o1+j,o1+i),(i0+i,i1+i,i1+j,i0+j),(o1+i,o1+j,i1+j,i1+i),(o0+i,i0+i,i0+j,o0+j)]
        return self.mesh(name,vs,f,mat,bevel,seg)
    def loft(self,rings,mat,bevel=0,seg=2,name='loft',cap=True,closed=True):
        n=len(rings[0]); vs=[p for r in rings for p in r]; f=[]
        for k in range(len(rings)-1):
            for i in range(n if closed else n-1):
                j=(i+1)%n; f.append((k*n+i,k*n+j,(k+1)*n+j,(k+1)*n+i))
        if cap: f+=[tuple(range(n)),tuple(range(len(vs)-1,len(vs)-n-1,-1))]
        return self.mesh(name,vs,f,mat,bevel,seg)
    def lathe(self,prof,c,axis,mat,n=24,name='lathe',cap=True,bevel=0):
        """prof: (radius, distance along axis)."""
        rm=max(r for r,_ in prof); n=min(n,6 if rm<.013 else 10 if rm<.03 else 12 if rm<.039 else 18 if rm<.052 else 16 if rm<.09 else 99)
        a=Vector(axis).normalized(); u=a.orthogonal().normalized(); v=a.cross(u)
        return self.loft([[Vector(c)+a*d+(u*cos(tau*i/n)+v*sin(tau*i/n))*max(r,1e-4) for i in range(n)]
                          for r,d in prof],mat,bevel,name=name,cap=cap)
    def tube(self,pts,r,mat,n=10,name='tube',fillet=0,steps=4,cap=True,closed=False):
        n=min(n,4 if r<.005 else 6 if r<.018 else 8 if r<.04 and not closed else 99); steps=3 if r<.028 else steps
        P=[Vector(p) for p in pts]
        if fillet and len(P)>2:
            Q=[P[0]]
            for i in range(1,len(P)-1):
                a,b=(P[i-1]-P[i]),(P[i+1]-P[i]); d=min(fillet,a.length*.48,b.length*.48)
                s,e=P[i]+a.normalized()*d,P[i]+b.normalized()*d
                for k in range(steps+1):
                    t=k/steps; Q.append(s*(1-t)**2+P[i]*2*t*(1-t)+e*t*t)
            P=Q+[P[-1]]
        rings=[]; u=None
        for i,p in enumerate(P):
            t=((P[(i+1)%len(P)] if closed or i<len(P)-1 else p)-(P[i-1] if closed or i else p)).normalized()
            u=(t.orthogonal() if u is None else u-t*u.dot(t)).normalized(); v=t.cross(u)
            rings.append([p+(u*cos(tau*k/n)+v*sin(tau*k/n))*r for k in range(n)])
        if closed: rings.append(rings[0])
        o=self.loft(rings,mat,name=name,cap=cap and not closed); o.data.set_sharp_from_angle(angle=tau/n+.06 if n>4 else .7); return o
    def ribbon(self,path,th,axis_lo,axis_hi,mat,bevel=.01,name='ribbon'):
        """Sheet of thickness th following a (z,y) path, extruded over x."""
        P=[Vector((a,b)) for a,b in path]; off=[]
        for i,p in enumerate(P):
            t=(P[min(i+1,len(P)-1)]-P[max(i-1,0)]).normalized(); off.append(p+Vector((-t.y,t.x))*th)
        return self.prism([tuple(p) for p in P]+[tuple(p) for p in reversed(off)],'x',axis_lo,axis_hi,mat,bevel,name=name)

def _text(self,txt,size,place,mat,depth=.003,name='text',spacing=1.):
    c=bpy.data.curves.new(name,'FONT'); c.body=txt; c.size=size; c.align_x='CENTER'; c.align_y='CENTER'; c.space_character=spacing
    c.extrude=depth; c.offset=size*.012; c.resolution_u=4
    o=bpy.data.objects.new(name,c); bpy.context.scene.collection.objects.link(o); bpy.context.view_layer.update()
    me=bpy.data.meshes.new_from_object(o); bpy.data.objects.remove(o)
    for v in me.vertices: v.co=G(place(*v.co))
    me.materials.clear(); me.update(); bm=bmesh.new(); bm.from_mesh(me); bmesh.ops.recalc_face_normals(bm,faces=bm.faces); bm.to_mesh(me); bm.free()
    return self.finish(me,name,mat)
Kit.text=_text

def rounded(pts,r,steps=4,closed=True):
    P=[Vector(p[:2]) for p in pts]; R=[p[2] if len(p)>2 else r for p in pts]; out=[]
    for i,p in enumerate(P):
        if not closed and i in (0,len(P)-1): out.append(tuple(p)); continue
        a,b=P[i-1]-p,P[(i+1)%len(P)]-p; d=min(R[i],a.length*.48,b.length*.48)
        if d<1e-5: out.append(tuple(p)); continue
        s,e=p+a.normalized()*d,p+b.normalized()*d
        for k in range(steps+1):
            t=k/steps; out.append(tuple(s*(1-t)**2+p*2*t*(1-t)+e*t*t))
    return out
def rrect(w,h,r,cx=0,cy=0,steps=4):
    return rounded([(cx-w/2,cy-h/2),(cx+w/2,cy-h/2),(cx+w/2,cy+h/2),(cx-w/2,cy+h/2)],r,steps)
