"""Mesh and icon authoring helpers for the Venetian collection. Units are metres."""
import math
from math import *
import struct
import zlib

palette = "8baaaa f4e2cb e5caa8 958878 b0553d 53776e 735135 28262a 2b4b40 593324 966345 c38b37 d03428 466436 b75230 302327 f4dfc8 d58b48 b95839 d5927b 337475 802a27 eeb038 d89a62 fff3d4 a67760 85c6c6 4b2926 d74029 fbb53b 83a452 285744 bd5931 815343 373455 ffe59a 43afac e38726 be4620 ffc74e f9dbb2 d2b89c e58b28 ba3520 ffbf3d 999794".split()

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
        self.uvs={}

    def tri(self,a,b,c,part): self.faces.append(((a,b,c),part))
    def quad(self,a,b,c,d,part,uv=None):
        face=(a,b,c,d)
        self.faces.append((face,part))
        if uv: self.uvs[face]=uv

    def _prism(self,p,part):
        for f in ((0,2,3,1),(4,5,7,6),(0,4,6,2),(1,3,7,5),(0,1,5,4),(2,6,7,3)):
            self.quad(*(p[i] for i in f),part)

    def box(self,center,size,part,tilt=0,yaw=0,roll=0):
        cx,cy,cz=center
        p=[]
        for i in range(8):
            x,y,z=[d*(.5 if i&(1<<j) else -.5) for j,d in enumerate(size)]
            y,z=y*cos(tilt)-z*sin(tilt),z*cos(tilt)+y*sin(tilt)
            x,z=x*cos(yaw)+z*sin(yaw),z*cos(yaw)-x*sin(yaw)
            x,y=x*cos(roll)-y*sin(roll),y*cos(roll)+x*sin(roll)
            p.append((x+cx,y+cy,z+cz))
        self._prism(p,part)

    def beam(self,a,b,width,depth,part):
        y=unit(sub(b,a))
        x=unit(cross(y,(0,0,1) if abs(y[2])<.999 else (0,1,0)))
        z=cross(x,y)
        p=[]
        for i in range(8):
            base=b if i&2 else a
            p.append(tuple(base[k]+x[k]*width*(.5 if i&1 else -.5)+z[k]*depth*(.5 if i&4 else -.5) for k in range(3)))
        self._prism(p,part)

    def profile(self,x,z,rings,part,steps=16):
        prev=None
        for y,r in rings:
            layer=[(x+r*cos(t*tau/steps),y,z+r*sin(t*tau/steps)) for t in range(steps)]
            if prev:
                for i in range(steps):
                    self.quad(prev[i-1],layer[i-1],layer[i],prev[i],part)
            prev=layer

    def bake(self):
        pts=[p for poly,_ in self.faces for p in poly]
        self.center=tuple((min(axis)+max(axis))*.5 for axis in zip(*pts))
        self.size=tuple(max(axis)-min(axis) for axis in zip(*pts))
        vertices=bytearray()
        indices=[]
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
            for pt in face:
                adjacent.setdefault(key(pt),[]).append(n)
        for face,part,a,u,v,n in faces:
            i=len(vertices)//36
            coords=self.uvs.get(face)
            for j,pt in enumerate(face):
                rel=sub(pt,a)
                neighbors=adjacent[key(pt)]
                smooth=n if len(neighbors)==1 else unit(tuple(map(sum,zip(
                        *(d for d in neighbors if dot(d,n)>.735)))))
                st=coords[j] if coords else (dot(rel,u),dot(rel,v))
                vertices.extend(struct.pack("<8fI",*sub(pt,self.center),*smooth,*st,part+256*round(self.cap*100)))
            indices.extend((i,i+1,i+2))
            if len(face)==4: indices.extend((i,i+2,i+3))
        return (struct.pack("<4sII",b"OWM1",len(vertices)//36,len(indices))+vertices+
                struct.pack("<%dH"%len(indices),*indices))

    def icon(self):
        # Orthographic thumbnails from the same faces as the placed model.
        w=96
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
        raw=b"".join(b"\0"+pix[i:i+4*w] for i in range(0,len(pix),4*w))
        return (bytes.fromhex("89504e470d0a1a0a")+chunk(b"IHDR",struct.pack(">IIBBBBB",w,w,8,6,0,0,0))+
                chunk(b"IDAT",zlib.compress(raw,9))+chunk(b"IEND",b""))
