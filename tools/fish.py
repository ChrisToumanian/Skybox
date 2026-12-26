"""Build original saltwater fish skins and data-only wildlife packs.

python -B tools/fish.py
Use --output to generate test sources elsewhere. No art tools or network
dependencies. The silhouette, skin atlas and rig all share the same stations.
"""
import argparse
from dataclasses import dataclass
import json
from math import cos, sin, pi, tau, hypot, sqrt, floor, acos
from pathlib import Path
import struct
import zlib


@dataclass(frozen=True)
class Species:
    model: str
    name: str
    length: float
    waters: str
    rate: float
    group: tuple
    depth: tuple
    swim: float
    sprint: float
    # Shoulder half-width and crest height in fractions of adult length.
    beam: float
    height: float
    # Eye position from rostrum, elevation and radius.
    eye: tuple
    # Back, lateral line, belly, fin root, fin edge.
    pigments: str


shelf = 'coast alpine'
reef = 'island jungle'
offshore = 'coast island jungle'
species = (
    Species('sardine', 'Pacific Sardine', .21, shelf, .21, (5, 8), (.8, 6.), .48, 1.8,
            .061, .102, (.116, .015, .023), '214D69 66B8C6 E5F4F3 35657A 9ABEB8'),
    Species('anchovy', 'Silver Anchovy', .145, 'coast alpine island', .19, (6, 8), (.6, 4.), .45, 1.65,
            .046, .067, (.104, .008, .020), '153A52 3E9199 EBF6EE 537882 E1CA94'),
    Species('mackerel', 'Atlantic Mackerel', .38, shelf, .16, (4, 7), (1.5, 11.), .82, 2.9,
            .072, .112, (.118, .018, .023), '114664 4EBAB5 D1E1E9 1F435C 97ABAC'),
    Species('snapper', 'Yellowtail Snapper', .32, offshore, .17, (3, 6), (1., 7.), .52, 2.2,
            .074, .142, (.124, .038, .025), '735861 C58272 FBD9A7 EA8537 FFDC5F'),
    Species('butterflyfish', 'Reef Butterflyfish', .17, reef, .17, (3, 5), (.85, 5.), .31, 1.1,
            .073, .261, (.14, .037, .033), 'F3B632 FFF9DC F8E9CA FCB122 FFE263'),
    Species('tang', 'Blue Tang', .23, reef, .20, (4, 7), (1.25, 7.), .47, 1.55,
            .072, .202, (.132, .041, .026), '182C81 236AE1 6EB5ED FBB528 FFE34D'),
    Species('grouper', 'Coral Grouper', .94, reef, .054, (1, 1), (2., 13.), .48, 2.45,
            .108, .175, (.139, .065, .023), '713438 C55339 F0AD67 992E28 E37E49'),
    Species('barracuda', 'Great Barracuda', 1.22, offshore, .038, (1, 1), (1.4, 10.), 1.26, 4.45,
            .042, .066, (.151, .015, .014), '22484D 7EADAC EBF1DD 263B47 6C927B'),
    Species('mahi', 'Mahi Mahi', .97, offshore, .045, (1, 1), (2., 12.), 1.12, 3.6,
            .061, .111, (.09, .005, .018), '174683 28B991 FFDD54 174C8B 2BBFAF'),
    Species('ray', 'Spotted Eagle Ray', 1.50, reef, .042, (1, 1), (1., 9.), .78, 2.75,
            .412, .066, (.094, .046, .012), '17314C 306786 85A7B8 294963 24354B'),
)


def metadata(f):
    area = f.waters.split()
    return dict(format=1, id='skybox.'+f.model, name=f.name, kind='critter', config='critter.json'), dict(
        model=f.model, biomes=area, spawnrate=f.rate, schoolSize=f.group, depth=f.depth,
        temperament='shy', hopSpeed=f.swim,
        runSpeed=f.sprint, fleeDistance=3 if f.group[0]>1 else 2.5,
        roamRadius=10 if f.group[0]>1 else 18, runChance=.04, size=1,
        coats={name:'FFFFFF' for name in area})


def saturate(t):
    return min(1., max(0., t))


def smooth(a,b,x):
    t = saturate((x-a)/(b-a))
    return t*t*(3-2*t)


def cross(a,b):
    return (a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0])


def sub(a,b):
    return tuple(i-j for i,j in zip(a,b))


def unit(p):
    h = hypot(*p)
    return tuple(v/h for v in p)


# Stations run nose to tail. Each gives the half-beam, upper and lower
# silhouette relative to the nominal shoulder height. The differently shaped
# jaws, foreheads, caudal peduncles and keel carry through to every LOD.
def stations(f):
    if f.model=='ray':
        return [(0,.012,.06,-.055),(.03,.073,.41,-.315),(.086,.15,.87,-.63),
                (.12,.22,1.,-.69),(.18,.51,.93,-.61),(.255,.90,.79,-.53),
                (.285,1.,.62,-.48),(.307,.83,.55,-.43),(.35,.42,.425,-.374),
                (.41,.136,.34,-.265),(.47,.048,.235,-.185),(.54,.021,.129,-.095),
                (.65,.012,.08,-.059),(.84,.007,.047,-.037),(1.,.003,.018,-.017)]
    if f.model in ('butterflyfish','tang'):
        tip = f.model=='butterflyfish'
        return [(0,.092,-.098,-.189),(.016,.181,-.063,-.213),
                (.048,.282,-.032 if tip else .125,-.246),
                (.082,.431,.131 if tip else .246,-.315),(.155,.728,.477,-.554),
                (.265,.931,.847,-.805),(.401,1.,1.,-.958),(.514,.945,.945,-.916),
                (.619,.774,.781,-.73),(.736,.466,.459,-.394),(.806,.30,.245,-.232),
                (.854,.215,.207,-.185),(.898,.064,.139,-.121)]
    if f.model=='mahi':
        return [(0,.08,-.314,-.383),(.025,.486,.033,-.515),(.044,.64,.564,-.607),
                (.085,.805,.985,-.708),(.181,.991,1.133,-.795),(.296,1.,1.087,-.812),
                (.465,.866,.929,-.732),(.619,.567,.645,-.501),(.765,.28,.316,-.245),
                (.835,.159,.15,-.122),(.88,.074,.133,-.09)]
    if f.model=='grouper':
        return [(0,.151,-.091,-.243),(.029,.512,.026,-.512),(.094,.811,.478,-.68),
                (.174,.93,.811,-.817),(.317,1.,1.,-.886),(.457,.974,.958,-.835),
                (.609,.807,.79,-.687),(.756,.528,.484,-.382),(.82,.451,.383,-.331),
                (.863,.225,.363,-.30)]
    if f.model in ('anchovy','barracuda'):
        # A projecting lower jaw on the barracuda. The anchovy has a short
        # round nose over a wide mouth, with the eye set just above the jaw.
        if f.model=='barracuda':
            head=[(0,.124,-.048,-.21),(.014,.268,-.036,-.323),(.027,.327,.102,-.348),
                  (.076,.467,.262,-.423),(.135,.658,.492,-.536),(.199,.806,.694,-.655)]
        else:
            head=[(0,.163,.054,-.148),(.012,.352,.208,-.263),(.033,.451,.314,-.331),
                  (.078,.597,.462,-.452),(.114,.661,.552,-.513),(.193,.825,.739,-.699)]
        return head+[(.285,.936,.947,-.819),(.402,1.,1.,-.932),
                     (.544,.92,.942,-.875),(.665,.745,.771,-.74),(.764,.536,.563,-.51),
                     (.843,.287,.282,-.247),(.89,.166,.232,-.199)]
    return [(0,.118,.021,-.134),(.012,.247,.112,-.204),(.044,.386,.235,-.319),
            (.097,.579,.455,-.463),(.168,.763,.687,-.679),(.242,.904,.847,-.803),
            (.337,1.,1.,-.944),(.458,.95,.973,-.951),(.577,.781,.815,-.758),
            (.706,.507,.532,-.463),(.816,.245,.251,-.212),(.857,.139,.186,-.153),
            (.887,.053,.144,-.123)]


def profile(rows,t):
    i=0
    while i+2<len(rows) and rows[i+1][0]<t:
        i+=1
    a,b=rows[i:i+2]
    l,r=rows[max(0,i-1)],rows[min(len(rows)-1,i+2)]
    u=saturate((t-a[0])/(b[0]-a[0]))
    def hermite(k):
        d=(b[k]-a[k])
        p=(b[k]-l[k])*(b[0]-a[0])/(b[0]-l[0]) if d*(a[k]-l[k])>0 else 0.
        q=(r[k]-a[k])*(b[0]-a[0])/(r[0]-a[0]) if d*(r[k]-b[k])>0 else 0.
        if i==0: p=d
        if i==len(rows)-2: q=d
        return a[k]+u*(p+u*(3*d-2*p-q+u*(p+q-2*d)))
    return tuple(hermite(k) for k in (1,2,3))


class Fish:
    def __init__(self,f,lod):
        self.f=f
        self.rows=stations(f)
        self.vertices=[]
        self.indices=[]
        self.lod=lod
        self.ray=f.model=='ray'
        self.body()
        if not self.ray: self.fins()
        if lod<2:
            for side in (-1,1): self.eye(side)

    def point(self,p,n,uv,fin=0.):
        t=.5-p[2]
        weights=(smooth(.394,.174,t),smooth(.12,1.,t),saturate(fin),smooth(.65,1.,t))
        i=len(self.vertices)
        self.vertices.append(struct.pack('<8f4B',*(v*self.f.length for v in p),*unit(n),
                                         *uv,*(round(a*255) for a in weights)))
        return i

    def quad(self,a,b,c,d):
        self.indices.extend((a,b,c, a,c,d))

    def save(self,file):
        assert len(self.indices)<65536 and len(self.vertices)<32768
        with file.open('wb') as out:
            out.write(struct.pack('<4sII',b'OWM1',len(self.vertices),len(self.indices)))
            out.writelines(self.vertices)
            out.write(struct.pack('<%dH'%len(self.indices),*self.indices))

    def skin(self,t,a):
        f=self.f
        w,top,base=profile(self.rows,t)
        x=sin(a)*f.beam*w
        y=((top+base)+(top-base)*cos(a))*.5*f.height
        if self.ray:
            # Thick central mantle falls away into very thin, slightly
            # recurved wing tips. The narrow tail remains circular.
            edge=smooth(.034,.122,abs(x))
            y=y*(1-.76*edge)+.038*(x/f.beam)**4-.012*edge
            y+=.005*edge*sin(40.*t)
        return x,y,.5-t

    def body(self):
        f=self.f
        segments=(16,10,6)[self.lod] if not self.ray else (32,20,12)[self.lod]
        samples=[]
        for i,(t,*_) in enumerate(self.rows):
            if self.lod==0 and i:
                samples.append((t+self.rows[i-1][0])*.5)
            if self.lod==2 and i not in (0,2,4,5,6,8,len(self.rows)-2,len(self.rows)-1):
                continue
            samples.append(t)
        sections=[]
        for t in samples:
            ring=[]
            belly=[]
            for j in range(segments):
                a=tau*j/segments
                x,y,z=p=self.skin(t,a)
                du=sub(self.skin(t,a+.001),self.skin(t,a-.001))
                dv=sub(self.skin(t+.0001,a),self.skin(t-.0001,a))
                v=.349-.284*(x/f.beam if self.ray else y/f.height)
                fin=smooth(.037,.398,abs(x)) if self.ray else 0.
                ring.append(self.point(p,cross(du,dv),(.016+.968*t,v),fin))
                if self.ray:
                    # Separate atlas islands meet exactly along the trailing
                    # edges. Interpolating across them streaks the white belly.
                    if segments//4<=j<=3*segments//4:
                        uv=(.08+.58*t,.794+.16*abs(x/f.beam))
                        belly.append(self.point(p,cross(du,dv),uv,fin))
                    else:
                        belly.append(ring[-1])
            if sections:
                prev=sections[-1]
                for j in range(segments):
                    if self.ray and segments//4<j<=3*segments//4:
                        self.quad(prev_belly[j-1],prev_belly[j],belly[j],belly[j-1])
                    else:
                        self.quad(prev[j-1],prev[j],ring[j],ring[j-1])
            sections.append(ring)
            prev_belly=belly
        for t,section,n in [(samples[0],sections[0],1),(samples[-1],sections[-1],-1)]:
            _,y,z=self.skin(t,pi*.5)
            v=.349 if self.ray else .349-.284*y/f.height
            center=self.point((0.,y,z),(0.,0.,n),(.016+.968*t,v))
            for j in range(segments):
                self.indices.extend((center,section[j],section[j-1]) if n>0 else
                                    (center,section[j-1],section[j]))

    def eye(self,side):
        t,y,r=self.f.eye
        w,top,base=profile(self.rows,t)
        if self.ray:
            x=.042
            a=acos(sqrt(1-(x/(w*self.f.beam))**2))
            _,y,z=self.skin(t,a)
            axis=unit((side*.48,1.,.26))
        else:
            a=acos((2*y/self.f.height-base-top)/(top-base))
            x,y,z=self.skin(t,a)
            axis=unit((side*1.,.19,.27))
        right=unit(cross((0,1,0),axis))
        up=cross(axis,right)
        center=(side*x,y,z)
        n=(14,8)[self.lod]
        def vertex(u,v,amount):
            off=tuple(u*a+v*b for a,b in zip(right,up))
            p=tuple(c+r*(o+a*amount) for c,o,a in zip(center,off,axis))
            return self.point(p,tuple(a+o*.56 for a,o in zip(axis,off)),(.861+.101*u,.852-.101*v))
        pupil=vertex(0.,0.,.266)
        for k,(radius,z) in enumerate(((.77,.163),(1.14,-.34))):
            ring=[vertex(radius*cos(j*tau/n),radius*sin(j*tau/n),z) for j in range(n)]
            for j in range(n):
                if not k: self.indices.extend((pupil,ring[j-1],ring[j]))
                else: self.quad(prev[j-1],ring[j-1],ring[j],prev[j])
            prev=ring

    def fan(self,n,curve,paddle=False,secondary=False):
        # Each row runs root to free edge; a central ridge bends reflected
        # light across the membrane. No shell or back faces are needed.
        steps=(n,max(3,n//2),max(2,n//4))[self.lod]
        cols=2 if not self.lod else 1
        grid=[]
        for j in range(steps+1):
            u=j/steps
            a,b=curve(u)
            row=[]
            for k in range(cols+1):
                v=k/cols
                x,y,z=(p+(q-p)*v for p,q in zip(a,b))
                if not paddle: x+=.003*sin(pi*v)
                row.append((x,y,z))
            grid.append(row)
        for j,row in enumerate(grid):
            strip=[]
            for k,p in enumerate(row):
                u,v=j/steps,k/cols
                du=sub(grid[min(j+1,steps)][k],grid[max(j-1,0)][k])
                dv=sub(row[min(k+1,cols)],row[max(k-1,0)])
                n=cross(du,dv)
                if n[0]<0: n=tuple(-q for q in n)
                uv=(.026+.661*u, (.872 if secondary else .72)+(.103 if secondary else .114)*v)
                strip.append(self.point(p,n,uv,v if paddle else 0.))
            if j:
                for k in range(cols):
                    a,b,c,d=prev[k],strip[k],strip[k+1],prev[k+1]
                    du=sub(row[k],grid[j-1][k])
                    dv=sub(row[k+1],row[k])
                    if cross(du,dv)[0]<0: self.quad(d,c,b,a)
                    else: self.quad(a,b,c,d)
            prev=strip

    def fins(self):
        f=self.f
        m=f.model
        depth,fork={
            'sardine':(.123,.086), 'anchovy':(.091,.064), 'mackerel':(.152,.106),
            'snapper':(.172,.087), 'butterflyfish':(.133,-.021), 'tang':(.155,.024),
            'grouper':(.139,-.041),'barracuda':(.128,.084),'mahi':(.186,.107)
        }[m]
        def tail(u):
            s=2*u-1
            rounded=fork<0.
            t=1.-(abs(s)**2*(-fork) if rounded else (1.-abs(s)**1.4)*fork)
            sy=s*(1.13-.13*s*s) if rounded else s
            return ((0.,s*f.height*.11,-.327),(0.,sy*depth,.5-t))
        self.fan(16,tail)

        def comb(start,end,h,crest,sweep,dorsal=True,points=10):
            def fin(u):
                t=start+(end-start)*u
                offset=u**.67
                _,top,base=profile(self.rows,t)
                y=(top if dorsal else base)*f.height
                peak=(u/crest)**.57 if u<crest else (1.-(u-crest)/(1.-crest))**1.52
                if m in ('mahi','grouper','tang','butterflyfish'):
                    peak=.58*peak+.54*sin(u*pi)**.39
                wave=.93+.07*cos(u*tau*4.) if m=='grouper' else 1.
                extra= (.123 if m=='butterflyfish' and dorsal else 0.)*smooth(.72,.94,u)
                z=.5-t-sweep*(.13+.87*sin(offset*pi))-extra
                return (0.,y*.79,.5-t),(0.,y+(1 if dorsal else -1)*h*(.034+peak*wave),z)
            self.fan(points,fin,secondary=True)
        if m in ('sardine','anchovy'):
            comb(.335,.536,.063,.24,.069)
            comb(.637,.761,.029,.22,.044,False,6)
        elif m in ('mackerel','barracuda'):
            comb(.343,.492,.063,.24,.067)
            comb(.611,.751,.043,.26,.06)
            comb(.618,.769,.041,.29,.059,False,6)
            if m=='mackerel' and self.lod<2:
                for i in range(4):
                    for d in (True,False):
                        comb(.755+i*.021,.771+i*.021,.014,.40,.011,d,3)
        elif m=='grouper':
            comb(.199,.756,.078,.72,.059,True,22)
            comb(.554,.782,.065,.58,.041,False)
        elif m=='mahi':
            comb(.083,.807,.069,.22,.046,True,20)
            comb(.462,.775,.032,.28,.041,False)
        elif m=='snapper':
            comb(.267,.735,.079,.31,.039,True,14)
            comb(.577,.748,.052,.29,.039,False)
        else:
            comb(.182,.767,.055,.604,.078,True,16)
            comb(.301,.772,.058,.54,.076,False,14)

        for side in (-1,1):
            def pectoral(u):
                t=.268+.058*u
                h=f.height*(.12-.47*u)
                w,_,_=profile(self.rows,t)
                angle=u*pi*.63-.32
                return ((side*f.beam*w*.83,h,.5-t),
                        (side*(f.beam+.049+.024*cos(angle)),
                         f.height*(-.44-.48*sin(angle)),.5-t-.136-.036*cos(angle)))
            self.fan(9,pectoral,paddle=True,secondary=True)
            if self.lod<2:
                def pelvic(u):
                    t=.365+.072*u
                    w,_,base=profile(self.rows,t)
                    reach=.029 if m in ('anchovy','barracuda') else .048
                    return ((side*.012,f.height*base*.85,.5-t),
                            (side*.037,f.height*base-reach*(1-u**2),.5-t-.064-.017*sin(pi*u)))
                self.fan(4,pelvic,paddle=True,secondary=True)

def mix(a,b,w):
    w=saturate(w)
    return (a[0]+(b[0]-a[0])*w,a[1]+(b[1]-a[1])*w,a[2]+(b[2]-a[2])*w)


def pearl(t,h,cols,rows,seed=0):
    # Non-repeating freckles packed with a little local jitter.
    x,y=t*cols,h*rows
    i,j=floor(x),floor(y)
    v=sin(87.*i+137.*j+seed*13.3)
    dx=x-i-.5+.222*v
    dy=y-j-.5-.21*cos(i*27.-j*18.)
    return hypot(dx,dy),v


def pattern(f,t,h,paint):
    m=f.model
    back,side,belly,root,edge=paint
    if m=='ray':
        d,s=pearl(t,h,27,20)
        blue=mix(back,side,.5+.19*sin(t*26.)+.12*cos(h*16.))
        blue=mix(blue,back,smooth(.64,1.,abs(h)))
        dots=smooth(.19+.06*s,.09+.06*s,d)*smooth(.026,.121,t)
        blue=mix(blue,(208,236,229),dots)
        # Spiracles behind the eyes and markings down the whip tail.
        dark=hypot((t-.127)*1.8,abs(h)-.115)
        blue=mix(blue,(12,27,44),smooth(.026,.021,dark))
        return mix(blue,back,smooth(.405,.495,t)*(.86+.14*cos(t*91.)))
    line=.09+.078*cos((t-.21)*5.)-.07*t
    off=h-line
    blue=mix(belly,side,smooth(-.59,.07,off))
    blue=mix(blue,back,smooth(.02,.75,off))
    if m in ('sardine','anchovy','barracuda'):
        # A clean, silver flash on the flanks. Small dark spots follow the
        # curved sensory canal of sardines, short saddles on the barracuda.
        blue=mix(blue,(228,247,242),.91*smooth(.145,.046,abs(off+.138)))
        blue=mix(blue,back,.7*smooth(.043,.01,abs(off-.022)))
        if m=='sardine' and .23<t<.63:
            d=hypot((t*20.-round(t*20.))*.43,off-.144)
            blue=mix(blue,(26,55,73),smooth(.098,.065,d))
        if m=='barracuda':
            notch=sin(t*87.+h*1.6)+.35*sin(t*18.+h*3.)
            blue=mix(blue,(23,55,71),.78*smooth(.2,.94,notch)*smooth(-.08,.4,h))
            d,s=pearl(t,h,14.,4.)
            if s>.41 and t>.4 and h<-.131:
                blue=mix(blue,back,smooth(.205,.113,d))
    elif m=='mackerel':
        ribs=t*108.+2.63*sin(h*6.+t*31.)+.97*sin(t*24.+h*4.)
        black=smooth(.21,.61,sin(ribs))*smooth(.05,.28,off)
        blue=mix(blue,(14,45,67),black*.91)
        blue=mix(blue,(232,239,213),.83*smooth(.065,.014,abs(off+.076)))
    elif m=='snapper':
        d,s=pearl(t,h,20.,7.)
        blue=mix(blue,(252,198,90),smooth(.24,.148,d)*smooth(.196,.62,h))
        blue=mix(blue,(255,230,79),smooth(.108,.045,abs(off+.034)))
        blue=mix(blue,(211,81,34),smooth(.054,.018,abs(off+.143))*.61)
    elif m=='butterflyfish':
        blue=mix((252,249,221),(254,182,29),smooth(.48,.65,t+.156*h))
        stripes=smooth(.44,.92,cos(t*94.-abs(h-.08)*16.))
        blue=mix(blue,(56,53,46),stripes*.82*smooth(.22,.256,t)*smooth(.657,.5,t+.142*h))
        blue=mix(blue,(24,30,46),smooth(.071,.052,abs(t-.138-.063*h)))
        blue=mix(blue,(24,30,46),smooth(.165,.105,hypot((t-.591)*3.,h-.562)))
    elif m=='tang':
        blue=mix(side,back,smooth(.16,.95,h))
        blue=mix(blue,(80,188,238),smooth(-.3,-1.,h))
        navy=(10,25,57)
        blue=mix(blue,navy,smooth(.72,.81,h))
        band=.5+.16*sin(7.*t)-.39*t
        width=.105+.146*smooth(.27,.7,t)
        blue=mix(blue,navy,smooth(width+.043,width,abs(h-band))*smooth(.156,.24,t))
        fork=h-(.36-1.73*(t-.283))
        blue=mix(blue,navy,smooth(.15,.094,abs(fork))*smooth(.296,.366,t)*smooth(.78,.571,t))
        blue=mix(blue,edge,smooth(.778,.826,t-.197*abs(h)))
    elif m=='grouper':
        d,s=pearl(t,h,25.,9.)
        blue=mix(blue,(113,34,27),.25*smooth(.1,.81,sin(t*39.+h*2.1)))
        blue=mix(blue,(54,31,54),smooth(.253+s*.04,.176+s*.04,d))
        blue=mix(blue,(75,188,227),smooth(.177+s*.04,.086+s*.04,d))
    elif m=='mahi':
        blue=mix(blue,(255,216,63),smooth(.46,.86,t))
        d,s=pearl(t,h,27.,6.)
        blue=mix(blue,(21,68,119),smooth(.227+s*.081,.132+s*.081,d)*smooth(-.77,-.32,h))
        blue=mix(blue,(22,122,179),.62*smooth(.083,.028,abs(h-.62+.32*t)))
    # Fine operculum edge, cheek highlight and a tapered mouth just below
    # the eye. All three follow the same landmarks at every level of detail.
    eye,y,r=f.eye
    gill=t-eye-.112+.118*(h-.045)**2
    if -.63<h<.59 and t<.35:
        rim=smooth(.63,.35,abs(h))
        blue=mix(blue,(255,244,198),.47*smooth(.013,.003,abs(gill+.014))*rim)
        blue=mix(blue,(35,37,44),.81*smooth(.012,.003,abs(gill))*rim)
    if t<eye+.018:
        lip=-.083-.13*sin(pi*t/(eye+.034))
        if m=='mahi': lip-=.262
        if m in ('butterflyfish','tang'): lip-=.054
        blue=mix(blue,(39,28,32),smooth(.044,.012,abs(h-lip))*smooth(eye+.018,eye-.031,t))
    center=hypot((t-eye)/r,(h*f.height-y)/r)
    blue=mix(blue,(40,35,33),.4*smooth(1.46,.89,center))
    return blue


def pixel(f,paint,x,y):
    u,v=(x+.5)/512,(y+.5)/512
    back,side,belly,root,edge=paint
    if v>.697:
        if u>.723:
            # Gloss painted beneath the lens, with a gold iris, deep pupil
            # and a broad cool sky reflection along the upper lid.
            a,b=(u-.861)/.101,(.852-v)/.101
            r=hypot(a,b)
            iris=mix((233,190,87),(165,107,43),smooth(.65,.83,r))
            iris=mix(iris,(29,35,45),smooth(.77,.89,r))
            iris=mix(iris,(10,16,27),smooth(.595,.53,r))
            iris=mix(iris,(115,176,205),smooth(.19,.56,b)*smooth(.67,.5,r)*.72)
            return mix(iris,(255,255,235),smooth(.159,.089,hypot(a+.255,b-.277)))
        if f.model=='ray':
            return mix((232,226,210),(139,176,184),smooth(.79,.95,v))
        secondary=v>.852
        t=(u-.026)/.661
        h=(v-.872)/.103 if secondary else (v-.72)/.114
        a,b=root,edge
        if secondary and f.model=='tang':
            a,b=back,side
        if not secondary and f.model=='mahi':
            a,b=(196,149,25),(255,231,78)
        streaks=cos(t*116.+.6*sin(h*3.1))
        col=mix(a,b,.12+.76*h+.108*streaks+.054*cos(39.*t))
        margin=(25,44,59) if f.model in ('tang','barracuda') else a
        return mix(col,margin,smooth(.893,.985,h)*.73)
    t=(u-.016)/.968
    h=(.349-v)/.284
    # Broken scalloped scale edges and broad brush highlights. Scale rows
    # converge gently around the lateral line, rather than an even grid.
    blue=pattern(f,t,h,paint)
    r=h*10.+1.84*t-.65*sin(t*6.)
    glint=sin(43.*t+1.5*h)+.48*sin(142.*t-2.04*h)
    if f.model!='ray':
        tooth=sin(t*329.+floor(r)*pi)
        glint+=smooth(.73,1.,cos(tau*r+tooth))*1.51-.21
    return tuple(ch*(1.+.039*glint) for ch in blue)


def coat(f):
    paint=[bytes.fromhex(s) for s in f.pigments.split()]
    rows=bytearray()
    for y in range(512):
        rows.append(0)
        for x in range(512):
            for c in pixel(f,paint,x,y):
                rows.append(min(255,max(0,round(c))))
    def chunk(tag,data):
        return struct.pack('>I',len(data))+tag+data+struct.pack('>I',zlib.crc32(tag+data))
    return (b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>2I5B',512,512,8,2,0,0,0))+
            chunk(b'IDAT',zlib.compress(rows,9))+chunk(b'IEND',b''))


def build(root,f):
    out=root/f.model
    out.mkdir(exist_ok=True,parents=True)
    for file,record in zip(('asset.json','critter.json'),metadata(f)):
        (out/file).write_text(json.dumps(record,indent=2)+'\n',newline='\n')
    for i,name in enumerate(('body','middle','far')):
        Fish(f,i).save(out/(name+'.owm'))
    (out/'coat.png').write_bytes(coat(f))
    print(f.name,flush=True)


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output',type=Path,default=Path(__file__).resolve().parents[1]/'server/assets')
    args=parser.parse_args()
    for item in species:
        build(args.output,item)
