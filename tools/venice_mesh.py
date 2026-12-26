"""Mesh and icon authoring helpers for the Venetian collection. Units are metres."""
import math
from math import *
import struct
import zlib

palette = "8baaaa f4e2cb e5caa8 958878 b0553d 53776e 735135 28262a 2b4b40 593324 966345 c38b37 d03428 466436 b75230 302327 f4dfc8 d58b48 b95839 d5927b 337475 802a27 eeb038 d89a62 fff3d4 a67760 85c6c6 4b2926 d74029 fbb53b 83a452 285744 bd5931 815343 373455 ffe59a 43afac e38726 be4620 ffc74e f9dbb2 d2b89c e58b28 ba3520 ffbf3d 999794".split()

# City facade finishes, park foliage, vehicles, pavement and paths (46–70).
palette += ("d2bca6 386079 c7956e 844832 b9957a 76604c b8b2aa "
            "275344 536135 3b6157 967030 64402c ffe3a1 f82a14 295069 "
            "364457 929ca0 ffb026 f1eae1 203249 b3aea2 454f2d d2c3a8 171d25 749a75").split()

def sub(a,b): return tuple(i-j for i,j in zip(a,b))
def dot(a,b): return sum(i*j for i,j in zip(a,b))
def cross(a,b):
    x,y,z=a
    i,j,k=b
    return (y*k-z*j,z*i-x*k,x*j-y*i)
def unit(a):
    n=hypot(*a) or 1
    return tuple(i/n for i in a)

class Mesh:
    def __init__(self):
        self.faces=[]
        self.cap=0.
        self.hinges={}
        self.uvs={}
        self.normals={}

    def tri(self,a,b,c,part,uv=None):
        face=(a,b,c)
        self.faces.append((face,part))
        if uv: self.uvs[face]=uv
    def quad(self,a,b,c,d,part,uv=None):
        face=(a,b,c,d)
        self.faces.append((face,part))
        if uv: self.uvs[face]=uv

    def _prism(self,p,part,bevel=0,through=None):
        sides=((0,2,3,1),(4,5,7,6),(0,4,6,2),(1,3,7,5),(0,1,5,4),(2,6,7,3))
        if not bevel:
            # A tenon passing into solid timber has no visible end grain.
            for axis,f in zip("zzxxyy",sides):
                if axis!=through:
                    self.quad(*(p[i] for i in f),part)
            return
        # Keep each broad face flat. The normal rolls only across the
        # narrow chamfer between the two matching inset edges.
        edges=[sub(p[1<<j],p[0]) for j in range(3)]
        width=min(bevel,.42*min(hypot(*edge) for edge in edges))
        corners=[[] for _ in p]
        pairs={}
        for ids in sides:
            face=[]
            for k,i in enumerate(ids):
                nxt=ids[(k+1)%4]
                a,b=(unit(sub(p[j],p[i])) for j in (nxt,ids[k-1]))
                q=tuple(v+width*(u+w) for v,u,w in zip(p[i],a,b))
                self.normals[q]=cross(a,b)
                face.append(q)
                corners[i].append(q)
            self.quad(*face,part)
            for j,i in enumerate(ids):
                a,b=ids[j-1],i
                q,r=face[j-1],face[j]
                if (b,a) in pairs:
                    u,v=pairs[b,a]
                    self.quad(r,q,v,u,part)
                else:
                    pairs[a,b]=q,r
        for a,b,c in corners:
            if dot(cross(sub(b,a),sub(c,a)),self.normals[a])<0: b,c=c,b
            self.tri(a,b,c,part)

    def box(self,center,size,part,tilt=0,yaw=0,roll=0,bevel=0,through=None):
        cx,cy,cz=center
        p=[]
        for i in range(8):
            x,y,z=[d*(.5 if i&(1<<j) else -.5) for j,d in enumerate(size)]
            y,z=y*cos(tilt)-z*sin(tilt),z*cos(tilt)+y*sin(tilt)
            x,z=x*cos(yaw)+z*sin(yaw),z*cos(yaw)-x*sin(yaw)
            x,y=x*cos(roll)-y*sin(roll),y*cos(roll)+x*sin(roll)
            p.append((x+cx,y+cy,z+cz))
        self._prism(p,part,bevel,through)

    def beam(self,a,b,width,depth,part,bevel=0):
        y=unit(sub(b,a))
        x=unit(cross(y,(0,0,1) if abs(y[2])<.999 else (0,1,0)))
        z=cross(x,y)
        p=[]
        for i in range(8):
            base=b if i&2 else a
            p.append(tuple(base[k]+x[k]*width*(.5 if i&1 else -.5)+z[k]*depth*(.5 if i&4 else -.5) for k in range(3)))
        self._prism(p,part,bevel)

    def profile(self,x,z,rings,part,steps=16,turned=False):
        prev=None
        # Parameterize turned surfaces in metres, including the rolled lip.
        # Restarting the grain on every facet made the rim look fluted.
        girth=tau*max(r for _,r in rings)
        travel=0.
        if turned:
            # Revolve the meridian normal too. Narrow spindles keep a
            # continuous highlight without needing a dense angular mesh.
            slopes=[unit((b-a,c-d)) for (a,c),(b,d) in zip(rings,rings[1:])]
        for j,(y,r) in enumerate(rings):
            layer=[(x+r*cos(t*tau/steps),y,z+r*sin(t*tau/steps)) for t in range(steps)]
            if turned and r:
                radial,up=unit(tuple(map(sum,zip(slopes[max(0,j-1)],slopes[min(j,len(slopes)-1)]))))
                for t,pt in enumerate(layer):
                    self.normals[pt]=(cos(t*tau/steps)*radial,up,sin(t*tau/steps)*radial)
            if prev:
                height=hypot(y-rings[j-1][0],r-rings[j-1][1])
                for i in range(steps):
                    lo,hi=i*girth/steps,(i+1)*girth/steps
                    self.quad(prev[i-1],layer[i-1],layer[i],prev[i],part,
                              uv=((travel,lo),(travel+height,lo),(travel+height,hi),(travel,hi)))
                travel+=height
            prev=layer

    def bake(self, weld=False):
        pts=[p for poly,_ in self.faces for p in poly]
        self.center=tuple((min(axis)+max(axis))*.5 for axis in zip(*pts))
        self.size=tuple(max(axis)-min(axis) for axis in zip(*pts))
        vertices=bytearray()
        indices=[]
        shared={}
        # Smooth across UV/finish splits, but respect hard corners. Quad
        # diagonals are never counted, so triangulation can't bias the rim.
        def key(p): return tuple(round(x*1e6) for x in p)
        adjacent={}
        faces=[]
        for face,part in self.faces:
            a,b,c=face[:3]
            u=unit(sub(b,a))
            n=unit(cross(u,sub(c,a)))
            if hypot(*n)<.5:
                if len(face)==4: a,b,c=face[0],face[2],face[3]
                u=unit(sub(b,a))
                n=unit(cross(u,sub(c,a)))
                if hypot(*n)<.5: continue
            v=cross(n,u)
            if len(face)==4:
                # Use both diagonals to estimate the normal on twisted cloth.
                mean=unit(cross(sub(face[2],face[0]),sub(face[3],face[1])))
                if dot(n,mean)>.5: n=mean
            faces.append((face,part,a,u,v,n))
            for j,pt in enumerate(face):
                # Weight smooth normals by corner angle so subdividing one
                # side of a surface doesn't change its highlights.
                l=unit(sub(face[j-1],pt))
                r=unit(sub(face[(j+1)%len(face)],pt))
                angle=acos(max(-1.,min(1.,dot(l,r))))
                adjacent.setdefault(key(pt),[]).append((n,max(.001,angle)))
        for face,part,a,u,v,n in faces:
            coords=self.uvs.get(face)
            # Carry the grain along the long edge of a rail, stile or plank.
            if not coords and part in (6,8,9,10,27,31) and len(face)==4:
                edge=sub(face[3],a)
                if hypot(*edge)>hypot(*sub(face[1],a)):
                    u=unit(edge)
                    v=cross(n,u)
            ids=[]
            # Stone courses and paving are sampled in world coordinates.
            # Their face seams carry no UV information, even under stretch.
            projected=part in (2,3,41)
            for j,pt in enumerate(face):
                rel=sub(pt,a)
                neighbors=adjacent[key(pt)]
                smooth=n if len(neighbors)==1 else unit(tuple(map(sum,zip(
                        *(tuple(c*w for c in d) for d,w in neighbors if dot(d,n)>.735)))))
                smooth=self.normals.get(pt,smooth)
                st=coords[j] if coords else (dot(rel,u),dot(rel,v))
                if projected: st=(0.,0.)
                # Door assets reserve the cap byte for the leaf index. Keep
                # the original face UVs, including both sides of the glass.
                high=self.hinges.get(face,round(self.cap*100))
                packed=struct.pack("<8fI",*sub(pt,self.center),*smooth,*st,part+256*high)
                # Furniture shares identical packed vertices. Keep separate
                # texture bases for stretched faces, except their invariant
                # zero origin and the world-projected finishes above.
                idx=shared.get(packed)
                if idx is None:
                    idx=len(vertices)//36
                    if weld or st==(0.,0.): shared[packed]=idx
                    vertices.extend(packed)
                ids.append(idx)
            for j in range(1,len(face)-1):
                if len({key(face[0]),key(face[j]),key(face[j+1])})==3:
                    indices.extend((ids[0],ids[j],ids[j+1]))
        if len(vertices)>36*16384 or len(indices)>49152:
            raise ValueError(f"Mesh exceeds OWM budget: {len(vertices)//36} vertices, {len(indices)} indices")
        return (struct.pack("<4sII",b"OWM1",len(vertices)//36,len(indices))+vertices+
                struct.pack("<%dH"%len(indices),*indices))

    def icon(self):
        # Orthographic thumbnails from the same faces as the placed model.
        w=192
        pix=bytearray(w*w*4)
        depth=[-1.e9]*(w*w)
        eye=unit((.49,.37,1))
        right=unit(cross((0,1,0),eye))
        top=cross(eye,right)
        pts=[sub(pt,self.center) for face,_ in self.faces for pt in face]
        rx,ry=([dot(v,d) for v in pts] for d in (right,top))
        scale=.90*w/max(max(rx)-min(rx),max(ry)-min(ry))
        ox,oy=(max(rx)+min(rx))*.5,(max(ry)+min(ry))*.5
        def proj(pt):
            p=sub(pt,self.center)
            return (w*.5+scale*(dot(right,p)-ox),w*.5-scale*(dot(top,p)-oy),dot(eye,p))
        for f,part in self.faces:
            n=unit(cross(sub(f[1],f[0]),sub(f[2],f[0])))
            light=.65+.38*max(0,dot(n,(-.48,.63,.62)))
            rgba=bytes([min(255,round(c*light)) for c in bytes.fromhex(palette[part])]+[200 if not part else 255])
            for j in range(2,len(f)):
                (x,y,z),(p,q,r),(l,m,k)=map(proj,(f[0],f[j-1],f[j]))
                d=(p-x)*(m-y)-(q-y)*(l-x)
                if abs(d)<1.e-7: continue
                for b in range(max(0,ceil(min(y,q,m))),min(w,1+floor(max(y,q,m)))):
                    for a in range(max(0,ceil(min(x,p,l))),min(w,1+floor(max(x,p,l)))):
                        u=((a-x)*(m-y)-(b-y)*(l-x))/d
                        v=((b-y)*(p-x)-(a-x)*(q-y))/d
                        if min(u,v,1-u-v)<-1.e-6: continue
                        t=z+u*(r-z)+v*(k-z)
                        i=a+b*w
                        if t>depth[i]:
                            depth[i]=t
                            pix[i*4:i*4+4]=rgba
        def chunk(key,data):
            return struct.pack(">I",len(data))+key+data+struct.pack(">I",zlib.crc32(key+data))
        # Downsample premultiplied coverage so thin rails and foliage keep
        # clean silhouettes over both dark and light inventory backgrounds.
        raw=bytearray()
        for y in range(0,w,2):
            raw.append(0)
            for x in range(0,w,2):
                i=(y*w+x)*4
                taps=(i,i+4,i+w*4,i+w*4+4)
                alpha=sum(pix[t+3] for t in taps)
                if alpha:
                    raw.extend(round(sum(pix[t+c]*pix[t+3] for t in taps)/alpha) for c in range(3))
                    raw.append(round(alpha*.25))
                else:
                    raw.extend(b'\0'*4)
        return (bytes.fromhex("89504e470d0a1a0a")+chunk(b"IHDR",struct.pack(">IIBBBBB",w//2,w//2,8,6,0,0,0))+
                chunk(b"IDAT",zlib.compress(raw,9))+chunk(b"IEND",b""))
