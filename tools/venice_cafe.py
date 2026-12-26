"""Carved and planted courtyard pieces for the Venetian collection."""
from math import cos, sin, pi, tau, hypot
from random import Random
from venice_mesh import Mesh, unit, cross, sub

def add(a,b):
    return tuple(x+y for x,y in zip(a,b))

def mul(a,s):
    return tuple(x*s for x in a)

def disk(r,t,y):
    return r*cos(t),y,r*sin(t)

def lathe(m, section, part, n=16, x=0, z=0):
    # Unroll the curved side as one surface. Project saucers, seats and
    # bowls from above to avoid radial pinching where a ring closes.
    stride=max(r for _,r in section)*tau/n
    for i in range(n):
        def p(y,r,j):
            t=j*tau/n
            return x+r*cos(t),y,z+r*sin(t)
        for (y,r),(h,s) in zip(section,section[1:]):
            a,b,c,d=p(y,r,i),p(h,s,i),p(h,s,i+1),p(y,r,i+1)
            if not r or not s or abs(s-r)>abs(h-y):
                tex=[(u,w) for u,_,w in (a,b,c,d)]
            else:
                tex=[(i*stride,y),(i*stride,h),((i+1)*stride,h),((i+1)*stride,y)]
            if not r: m.tri(a,b,c,part,uv=tex[:3])
            elif not s: m.tri(a,b,d,part,uv=(tex[0],tex[1],tex[3]))
            else: m.quad(a,b,c,d,part,uv=tex)

def sweep(m, path, radius, part, n=6, caps=False):
    """Parallel transported circular section, with optional taper."""
    prev=None
    length=0.
    radii=radius if isinstance(radius,(list,tuple)) else [radius]*len(path)
    stride=tau*max(radii)/n
    for i,p in enumerate(path):
        lo,hi=max(i-1,0),min(i+1,len(path)-1)
        tangent=unit(sub(path[hi],path[lo]))
        if not i:
            side=(0,0,1) if abs(tangent[2])<.9 else (1,0,0)
        edge=unit(cross(tangent,side))
        side=cross(edge,tangent)
        taper=(radii[lo]-radii[hi])/max(hypot(*sub(path[hi],path[lo])),1.e-6)
        row=[]
        for k in range(n):
            normal=add(mul(side,cos(k*tau/n)),mul(edge,sin(k*tau/n)))
            v=add(p,mul(normal,radii[i]))
            row.append(v)
            m.normals[v]=unit(add(normal,mul(tangent,taper)))
        if prev:
            start=length
            length+=hypot(*sub(path[i],path[i-1]))
            for j in range(n):
                a,b=(j-1)*stride,j*stride
                m.quad(prev[j-1],prev[j],row[j],row[j-1],part,
                       uv=((start,a),(start,b),(length,b),(length,a)))
        if caps and i in (0,len(path)-1):
            for j in range(n):
                a,b=row[j-1],row[j]
                m.tri(a if i else b,b if i else a,p,part)
        prev=row

def leaf(m,p,t,r,h,half,part):
    # The central rib projects gently toward the sun, so even the large
    # folded leaves have a single highlight running along the blade.
    q=add(p,disk(r,t+.086,h))
    center=unit(cross(disk(1,t+pi/2,0),sub(q,p)))
    m.normals[p]=(0,1,0)
    m.normals[q]=unit(add(center,disk(.51,t,.23)))
    for sign in (1,-1):
        def edge(u,w,bend):
            return add(add(p,disk(r*u,t,u*h+bend*half)),disk(sign*half*w,t+pi/2,0))
        a=edge(.285,.87,.65)
        b=edge(.664,.76,.55)
        m.normals[a]=unit(add(center,disk(-.43*sign,t+pi/2,0)))
        m.normals[b]=unit(add(center,disk(-.29*sign,t+pi/2,.13)))
        if sign==1: m.quad(p,a,b,q,part)
        else: m.quad(q,b,a,p,part)

def blossom(m,p,s,petal,heart):
    # Vary the tilt and petal count a little as the stem turns to the sun.
    turn=sin(p[0]*24+7*p[1])
    out=unit((turn*.64,.46+.26*turn,1))
    right=unit(cross((0,1,0),out))
    up=cross(out,right)
    def at(a,r,d):
        return add(p,add(mul(out,s*d),add(mul(right,s*r*cos(a)),mul(up,s*r*sin(a)))))
    n=7 if turn>0 else 8
    for k in range(n):
        t=k*tau/n+turn
        tip=.94+.08*sin(7*t)
        a,b=at(t-.44,.73,.21),at(t-.24,tip,.17)
        c,d=at(t+.21,tip,.15),at(t+.43,.66,.13)
        m.quad(p,a,b,c,petal)
        m.tri(p,c,d,petal)
        m.tri(at(0,0,.3),at(t,.278,.14),at(t+tau/n,.278,.14),heart)

def tree():
    m=Mesh()
    rng=Random(1843)
    # A limestone surround with a broad seat, recessed foot, cap and keyed joints.
    lathe(m,[(0,.98),(.055,1.03),(.11,1.03),(.13,.98),(.38,.965),(.42,1.015),
             (.45,1.015),(.47,.83),(.335,.83)],2,32)
    lathe(m,[(.12,.982),(.145,.989),(.17,.98)],25,32)
    lathe(m,[(.337,.835),(.337,0)],27,24)
    for i in range(18):
        for j in range(2):
            a=i*tau/18+j*tau/36+.004
            b=a+tau/36-.008
            for y,r,h,s in ((.43,1.04,.49,1.04),(.49,1.04,.51,1.02),(.51,1.02,.51,.797)):
                m.quad(disk(r,a,y),disk(s,a,h),disk(s,b,h),disk(r,b,y),1 if i%4 else 23)
    # Cap the exposed inner edge so the soil is enclosed when looking
    # down between the leaves. The front of each coping ends in a drip.
    lathe(m,[(.433,1.024),(.418,1.017),(.406,.996)],23,36)
    lathe(m,[(.506,.798),(.475,.807),(.329,.822)],25,36)
    # Low brush under the spreading crown.
    for i in range(23):
        a=i*tau/23
        p=disk(rng.uniform(.31,.69),a,.35)
        for j in range(9):
            leaf(m,p,rng.uniform(0,tau),rng.uniform(.085,.31),rng.uniform(.12,.50),
                 rng.uniform(.023,.082),rng.choice([37,38,38,39] if i%4 else [31,30,13]))
    trunk=[(0,.32,0),(-.066,.62,.03),(-.135,1.19,.066),(-.045,2.01,.13),
           (.14,2.69,.08),(.05,3.27,.065),(.17,4.02,.04),(.38,4.68,0),(.36,5.27,.05)]
    sweep(m,trunk,[.256,.167,.137,.115,.096,.08,.066,.034,.009],27,12)
    # The exposed buttress roots flare into the planting bed rather than
    # ending in a cylindrical post. Keep their tips buried in the soil.
    for i in range(5):
        a=i*2.4
        sweep(m,[(-.11,1.,.051),add(trunk[1],disk(.096,a,0)),
                 disk(.289,a,.413),disk(.48,a+.16,.311)],[.036,.086,.076,.011],9,6)
    def crown(p,r):
        # One branchlet per spray. Low branches turn out and down, higher
        # branches reach up. Leave actual gaps through the crown for sunlight.
        offset=rng.uniform(0,3)
        for i in range(13):
            a=offset+i*2.4
            level=(i-6)/6
            reach=r*(1.-.52*level**2)*rng.uniform(.56,.91)
            twig=disk(reach,a,r*(.39*level+rng.uniform(-.063,.083)))
            base=add(p,disk(.015,a+pi/2,0))
            m.tri(p,base,add(p,twig),9)
            for j in range(5):
                origin=add(p,mul(twig,.38+.15*j))
                t=a+(1 if j%2 else -1)*(4-j)*.43
                length=r*rng.uniform(.37,.53)
                slope=length*(level*.43+rng.uniform(-.5,.24))
                part=rng.choice([37,37,39,39] if i>=7 else [38,38,37,37,39])
                # Two asymmetrical lobes meet on a drooping central vein.
                tip=add(origin,disk(length,t,slope))
                for sign in (1,-1):
                    side=t+sign*.88
                    a1=add(origin,disk(length*.36,side+.19*sign,slope*.3+length*.18))
                    b1=add(origin,disk(length*.79,side-.24*sign,slope*.7+length*.22))
                    coords=((0,0),(.86,.29),(1.,.65),(0,1))
                    if sign==1: m.quad(origin,a1,b1,tip,part+5,uv=coords)
                    else: m.quad(tip,b1,a1,origin,part+5,uv=coords[::-1])
    for i in range(9):
        a=i*2.39
        start=trunk[3+i//3]
        reach=1.62-.067*i
        p=add(start,disk(reach*.36,a,.46))
        q=add(start,disk(reach*.77,a+.12,.96))
        end=add(start,disk(reach,a,1.35+rng.uniform(-.24,.22)))
        sweep(m,[start,p,q,end],[.078,.056,.033,.012],27,7)
        crown(end,.77-.014*i)
        twig=add(p,disk(.62,a-.61,.84))
        sweep(m,[p,add(p,disk(.38,a-.41,.22)),twig],[.038,.023,.009],9,5)
        crown(twig,.64)
    crown(trunk[-1],.84)
    crown((.1,4.83,-.34),.72)
    # A few curled leaves caught between the capstones. Keep this seeded
    # independently of the crown so changing it cannot move the branches.
    fallen=Random(251)
    for i in range(13):
        t=fallen.uniform(0,tau)
        p=disk(fallen.uniform(.87,.959),t,.513)
        leaf(m,p,t+pi*.5,fallen.uniform(.044,.113),.007,.029,37+i%3)
    return m

def table():
    m=Mesh()
    lathe(m,[(0,.255),(.036,.255),(.067,.17),(.114,.064),(.63,.043),(.727,.26)],7)
    # Gravity gathers the drape into deep, uneven flutes beneath the table edge.
    rows=[]
    n=80
    for h,r,fold,part in [(.127,.532,1,40),(.146,.533,.998,40),(.157,.534,.993,11),
                          (.183,.535,.976,40),(.193,.536,.965,5),(.35,.538,.73,40),
                          (.583,.558,.41,40),(.724,.581,.093,40),(.755,.579,0,40),
                          (.766,.57,0,40),(.77,.555,0,40)]:
        row=[]
        for k in range(n):
            t=k*tau/n
            a=sin(9*t+.79*fold)+.49*cos(16*t-.56*fold)+.34*sin(6*t)
            sag=.046*cos(4*t)+.033*a-.026*sin(7*t)
            row.append(disk(r+.049*a*fold,t,h+sag*fold*fold))
        if rows:
            for k in range(n):
                face=rows[-1][k-1],row[k-1],row[k],rows[-1][k]
                # One continuous warp over the entire skirt.
                a,b=(k-1)*tau*.574/n,k*tau*.574/n
                m.quad(*face,part,uv=[(u,p[1]) for u,p in zip((a,a,b,b),face)])
        rows.append(row)
    for i in range(n):
        face=rows[-1][i-1],(0,.77,0),rows[-1][i]
        m.tri(*face,40,uv=[(x,z) for x,y,z in face])
    # Turn the hem back over itself so there is a real fabric edge, even
    # when looking up the skirt. Follow the existing fold stations.
    for k in range(n):
        a,b=rows[0][k-1],rows[0][k]
        def fold(p):
            return p[0]*.978,p[1]+.007,p[2]*.978
        m.quad(a,b,fold(b),fold(a),24)
    # Two gold-rimmed porcelain services with matching saucers and handles.
    for s in (-1,1):
        x,z=.31*s,.08*s
        lathe(m,[(.77,.073),(.783,.132),(.79,.136),(.79,.111),(.778,.074),(.778,0)],24,24,x,z)
        lathe(m,[(.791,.131),(.791,.126)],11,24,x,z)
        lathe(m,[(.778,.036),(.788,.036),(.796,.048),(.815,.062),(.84,.069),
                 (.88,.07),(.886,.062),(.867,.059)],26,24,x,z)
        lathe(m,[(.875,.071),(.884,.071),(.887,.067),(.886,.062)],11,24,x,z)
        lathe(m,[(.87,.062),(.87,.054)],10,20,x,z)
        lathe(m,[(.87,.054),(.87,0)],27,20,x,z)
        # A pale spiral of steamed milk on the coffee. Several tapered
        # arcs sit just inside the darker meniscus and porcelain lip.
        for i in range(24):
            def foam(j,f):
                t=j/24
                a=t*tau*1.44+s
                r=.006+.039*t+f*.006*sin(pi*t)
                return x+r*cos(a),.871,z+r*sin(a)
            m.quad(foam(i,-1),foam(i,1),foam(i+1,1),foam(i+1,-1),23)
        sweep(m,[(x+s*(.062+.047*sin(t*pi/10)),.84+.029*cos(t*pi/10),z) for t in range(11)],.008,26)
        # Folded linen, a gilt napkin band and a silver demitasse spoon.
        m.box((x*.85,.779,z-s*.197),(.192,.016,.082),34,yaw=.24,bevel=.007)
        m.box((x*.85,.789,z-s*.197),(.181,.011,.063),24,yaw=.24,bevel=.004)
        m.box((x*.85,.789,z-s*.197),(.032,.022,.09),11,yaw=.24,bevel=.005)
        m.box((x-s*.015,.794,z+s*.092),(.127,.007,.012),45,yaw=-.18,bevel=.003)
        lathe(m,[(.788,.006),(.795,.018),(.797,.016),(.791,0)],45,12,x-s*.086,z+s*.08)
    # A leather-bound bill wallet with a folded ivory insert and brass
    # catch. Leave both place settings clear of the little centre vase.
    m.box((-.042,.778,.34),(.142,.015,.198),27,yaw=-.154,bevel=.005)
    m.box((-.042,.787,.34),(.128,.008,.178),24,yaw=-.154,bevel=.003)
    m.box((-.043,.795,.34),(.141,.012,.198),9,yaw=-.154,bevel=.004)
    m.box((.014,.802,.347),(.051,.009,.039),10,yaw=-.154,bevel=.004)
    lathe(m,[(.806,.008),(.809,.007),(.811,0)],11,8,.004,.346)
    lathe(m,[(.77,.033),(.778,.037),(.796,.05),(.817,.054),(.834,.052),
             (.866,.028),(.89,.025),(.895,.033)],5,20,0,-.04)
    lathe(m,[(.89,.026),(.894,.034),(.899,.031)],11,16,0,-.04)
    for i in range(6):
        p=disk(.049,i*2.4,.953+.051*sin(i*8))
        sweep(m,[(0,.88,-.04),p],.003,31,4)
        blossom(m,p,.042,28 if i%2 else 29,11)
        leaf(m,(0,.88,-.04),i*2.4,.071,.049,.02,30)
    return m

def chair():
    m=Mesh()
    # Bentwood back, internal teardrop and stretcher ring.
    for s in (-1,1):
        for d in (1,-1):
            sweep(m,[(s*.178,.01,d*.176),(s*.174,.113,d*.161),(s*.145,.335,d*.137),
                     (s*.149,.444,d*.148)],[.013,.016,.019,.025],27,8)
            lathe(m,[(0,.015),(.035,.017),(.041,.015)],11,8,s*.178,d*.176)
    sweep(m,[disk(.221,i*tau/24,.205) for i in range(25)],.011,9)
    lathe(m,[(.394,0),(.394,.201),(.4,.218),(.409,.224),(.441,.224),
             (.449,.221),(.46,.209)],9,32)
    lathe(m,[(.407,.223),(.412,.225),(.418,.224)],27,32)
    lathe(m,[(.443,.225),(.45,.225)],11,32)
    lathe(m,[(.45,.213),(.464,.211),(.477,.2),(.486,.159),(.494,.063),
             (.489,.026),(.482,.016),(.482,0)],20,32)
    lathe(m,[(.482,.017),(.488,.013),(.49,0)],5,12)
    lathe(m,[(.461,.212),(.464,.214),(.467,.211)],5,32)
    for j in range(20):
        p=disk(.186,j*tau/20,.481)
        lathe(m,[(.479,.006),(.485,0)],11,6,p[0],p[2])
    for r,h,part in ((.195,.735,9),(.126,.689,27)):
        rail=[(-r*.78,.424,-.145),(-r,.585,-.195)]
        rail.extend((-r*cos(i*pi/20),h+r*sin(i*pi/20),-.224-.036*sin(i*pi/20)) for i in range(21))
        rail.extend([(r,.585,-.195),(r*.78,.424,-.145)])
        sweep(m,rail,.019 if part==9 else .013,part,8)
    for s in (-1,1):
        sweep(m,[(s*.171,.51,-.177),(s*.189,.564,-.192)],.023,11,8)
        sweep(m,[(s*.068,.818,-.248),(s*.044,.837,-.259),(s*.032,.891,-.258),
                 (0,.909,-.26)],.012,10,7)
        # Knee braces carry the seat load into the splayed legs.
        for d in (-1,1):
            sweep(m,[(s*.155,.308,d*.142),(s*.118,.359,d*.175),
                     (s*.068,.394,d*.191)],[.012,.014,.012],9,6)
    # Upholstered back sling. Follow the curve of the inner hoop and
    # roll the edges into brass piping. The centre bows away from the rider.
    def sling(u,v):
        return .125*u,.685+.047*v+.013*(1.-u*u),-.218-.013*v-.018*(1.-u*u)
    for j in range(8):
        a,b=j*.25-1.,j*.25-.75
        for v,w in ((-1.,-.81),(-.81,.81),(.81,1.)):
            face=sling(a,v),sling(b,v),sling(b,w),sling(a,w)
            m.quad(*face,20,uv=[(x,y) for x,y,z in face])
    for s in (-1,1):
        sweep(m,[sling(i*.25-1.,s) for i in range(9)],.0045,11,6)
        for v in (-.62,.62):
            x,y,z=sling(.77*s,v)
            sweep(m,[(x,y,z-.004),(x,y,z+.006),(x,y,z+.009)],[.007,.007,.003],11,7,True)
    m.box((0,.874,-.238),(.039,.039,.029),11,roll=pi/4,bevel=.006)
    return m

def lattice():
    m=Mesh()
    rng=Random(241)
    # Slatted cedar trough, riveted end staves and copper lined rim.
    for i in range(5):
        h=.094+i*.094
        m.box((0,h,0),(2.08,.088,.51),10 if i%3 else 9,bevel=.009)
    for x in (-1.003,1.003):
        m.box((x,.257,0),(.082,.514,.58),27,bevel=.009)
        for i in range(4):
            m.box((x,.119+i*.095,.298),(.026,.026,.018),11,roll=pi/4)
    m.box((0,.516,0),(2.14,.055,.61),5,bevel=.011)
    m.box((0,.542,0),(1.99,.024,.511),27)
    for x in (-1.,1.):
        m.box((x,1.28,-.205),(.098,1.54,.098),27)
        for dx in (-.025,.025):
            m.box((x+dx,1.276,-.153),(.011,1.252,.01),10,through='y')
        for y in (.63,1.92,2.015):
            m.box((x,y,-.205),(.14,.04,.14),10,bevel=.007)
            m.box((x,y-.021,-.205),(.112,.009,.112),5,through='y')
        lathe(m,[(2.05,.033),(2.099,.061),(2.174,0)],11,8,x,-.205)
    m.box((0,1.967,-.21),(2.03,.104,.09),9)
    m.box((0,2.018,-.21),(2.21,.043,.142),10,bevel=.01)
    for j in range(-8,9):
        m.box((j*.107,1.965,-.158),(.053,.048,.023),10)
    # Interwoven diagonal strips with half-lap reveals at crossings.
    for s in (-1,1):
        for i in range(-8,8):
            x=i*.223
            left,right=max(-.966,x-.623),min(.966,x+.623)
            if left>=right: continue
            m.beam((left,1.239+s*(left-x)*1.123,-.225+.014*s),
                   (right,1.239+s*(right-x)*1.123,-.225+.014*s),.034,.023,9 if s==1 else 10)
    # Climbing side tendrils arch towards a light gap in the middle.
    for s in (-1,1):
        vine=[]
        for i in range(22):
            h=.555+.071*i
            x=s*(.85+.123*sin(i*.531)-.476*(i/21)**5)
            p=(x,h,-.083+.056*cos(.813*i))
            vine.append(p)
            for j in range(5):
                leaf(m,p,j*2.4+i*.376,.173,rng.uniform(-.094,.157),.097,rng.choice([31,13,30,13]))
            if i%4==2 or (i%4==1 and i>15):
                blossom(m,(x,h,p[2]+.123),.082,29 if i%8 else 37,32)
        sweep(m,vine,.012,13,5)
    for i in range(22):
        p=(-.917+i*.0873,.553,.071+.092*cos(i*6))
        for j in range(11):
            leaf(m,p,i+j*2.394,rng.uniform(.08,.226),rng.uniform(.056,.348),
                 rng.uniform(.034,.063),rng.choice([30,13,13,31]))
        if i%3:
            blossom(m,(p[0],.768+.116*cos(i*2),p[2]+.108),.067,29 if i%2 else 28,11)
    for i in range(7):
        x=.87*sin(i*2.4)
        base=(x,.617,.163)
        for j in range(6):
            p=(x+.056*cos(j*.84+i),.623-j*(.051+.027*sin(i*2.3)),.31)
            sweep(m,[base,p],.007,13,4)
            leaf(m,p,.64 if j%2 else 2.48,.086,-.05,.04,13 if j%3 else 30)
            base=p
    return m

def lantern():
    m=Mesh()
    # Swan-neck scroll and riveted backplate. The lamp hangs along the street.
    m.box((0,.659,.026),(.118,.449,.052),7,bevel=.016)
    m.box((0,.659,.057),(.065,.533,.018),6,bevel=.007)
    for y in (.451,.878):
        m.box((0,y,.077),(.044,.044,.022),11,roll=pi/4)
    arm=[(0,.742,.063),(0,.824,.212),(0,.889,.418),(0,.89,.559),
         (0,.853,.64),(0,.789,.647),(0,.752,.576),(0,.784,.552)]
    sweep(m,arm,.024,7,8)
    sweep(m,[(0,.497,.055),(0,.525,.197),(0,.612,.327),(0,.744,.416),
             (0,.852,.463)],.014,7,6)
    sweep(m,[(0,.824,.342),(0,.747,.224),(0,.661,.198),(0,.633,.269),
             (0,.682,.302),(0,.704,.269)],.011,6)
    # A warm six-panel glass cage between flared enamel cornices.
    z=.575
    lathe(m,[(0,.004),(.032,.028),(.042,.032),(.058,.018),(.086,.031),(.127,.082),
             (.146,.126),(.181,.126),(.196,.105)],7,20,0,z)
    lathe(m,[(.144,.125),(.148,.13),(.158,.13),(.161,.126)],11,20,0,z)
    lathe(m,[(.061,.019),(.069,.026),(.077,.026),(.082,.022)],11,16,0,z)
    lathe(m,[(.179,.092),(.55,.182),(.567,.163)],35,6,0,z)
    for i in range(6):
        def p(u,y,r):
            return add((0,0,z),disk(r,u*pi/3,y))
        sweep(m,[p(i,.167,.101),p(i,.559,.188)],.009,7,6)
        # Clipped corners and a second glazed tier below the canopy.
        def rail(u,h):
            return p(u,h,.097+.089*(h-.179)/.371)
        sweep(m,[rail(i,.46),rail(i+1,.46)],.005,6,5)
        sweep(m,[rail(i,.289),rail(i+.5,.222),rail(i+1,.289)],.005,7,5)
        # Amber kite-shaped corner ornaments.
        m.tri(p(i-.20,.538,.169),p(i,.487,.174),p(i,.55,.191),11)
        m.tri(p(i,.55,.191),p(i,.487,.174),p(i+.20,.538,.169),11)
        sweep(m,[p(i,.572,.199),p(i,.602,.181),p(i,.677,.057)],.009,6,5)
    lathe(m,[(.541,.192),(.561,.214),(.576,.213),(.601,.177),(.635,.112),
             (.656,.084),(.677,.064),(.693,.028),(.708,.018)],7,6,0,z)
    lathe(m,[(.562,.219),(.574,.219)],11,6,0,z)
    lathe(m,[(.686,.046),(.698,.046),(.729,.018)],11,8,0,z)
    sweep(m,[(0,.745+.04*cos(i*tau/12),z+.04*sin(i*tau/12)) for i in range(13)],.009,7)
    return m

def shade():
    m=Mesh()
    lathe(m,[(0,.265),(.04,.265),(.072,.223),(.104,.092),(.165,.058),(.181,.039)],7,20)
    lathe(m,[(.144,.035),(2.797,.028),(2.83,.045),(2.861,0)],10,12)
    lathe(m,[(1.58,.045),(1.608,.045),(1.626,.035)],11,12)
    lathe(m,[(.058,.246),(.066,.235),(.071,.226)],11,20)
    lathe(m,[(1.49,.036),(1.492,.042),(1.58,.045)],9,12)
    lathe(m,[(1.479,.036),(1.491,.045),(1.499,.044)],11,12)
    lathe(m,[(2.66,.062),(2.738,.057),(2.771,.051)],6,12)
    # Winding collar and folded crank, clear of the canvas struts.
    lathe(m,[(1.282,.032),(1.295,.047),(1.378,.047),(1.39,.033)],6,12)
    sweep(m,[(.027,1.33,0),(.072,1.33,0),(.083,1.244,0),(.116,1.244,0)],.009,11,7)
    sweep(m,[(.104,1.244,0),(.139,1.244,0)],[.017,.014],9,8,True)
    # Tension along the ribs, fabric sags between them. The valance hangs
    # vertically, with a scalloped bottom edge and a sewn contrast binding.
    n=12
    for i in range(n):
        part=23 if i%2 else 24
        def point(u,r):
            t=tau*(i+u)/n
            sag=sin(pi*u)
            return disk(r*(1-.046*sag),t,2.783-.317*r-(.013+.043*r)*sag)
        rib=[add(point(0,r),(0,-.015,0)) for r in (0,.8,1.565)]
        sweep(m,rib,.015,6,5)
        sweep(m,[(0,1.605,0),point(0,.893)],.014,10,5)
        for j in range(8):
            a,b=j/8,(j+1)/8
            for l,h in ((.021,.48),(.48,1.08),(1.08,1.59)):
                face=point(a,l),point(b,l),point(b,h),point(a,h)
                m.quad(*face,part,uv=[(x,z) for x,y,z in face])
            def hem(u,v):
                x,y,z=point(u,1.59)
                return x,y-.119-.066*sin(pi*u)+v,z
            m.quad(hem(a,.043),point(a,1.59),point(b,1.59),hem(b,.043),part)
            m.quad(hem(a,.034),hem(a,.043),hem(b,.043),hem(b,.034),11)
            m.quad(hem(a,.018),hem(a,.034),hem(b,.034),hem(b,.018),part)
            m.quad(hem(a,0),hem(a,.018),hem(b,.018),hem(b,0),32)
        x,y,z=point(0,1.59)
        lathe(m,[(y-.162,.014),(y-.151,.022),(y-.124,.007),(y-.108,.008)],11,7,x,z)
    return m

def cafe():
    m=Mesh()
    # Hand-painted enamel cartouche with a raised porcelain cup and steam.
    # The two rear wall plates support slim cantilevered hooks.
    for s in (-1,1):
        x=.364*s
        m.box((x,.901,.024),(.111,.306,.048),7,bevel=.014)
        m.box((x,.924,.064),(.056,.156,.042),6,bevel=.009)
        for h in (.787,1.015):
            sweep(m,[(x,h,.046),(x,h,.058),(x,h,.064)],[.011,.011,.005],11,8,True)
        sweep(m,[(x,.806,.049),(x,.946,.169),(x,1.012,.279),(x,1.006,.393),
                 (x,.978,.423),(x,.938,.387),(x,.973,.365)],.017,7)
        sweep(m,[(x,.704,.371),(x,.972,.384)],.014,11)
        for y in (.81,.909):
            lathe(m,[(y,.021),(y+.019,.021)],6,8,x,.377)
    sweep(m,[(-.65,.992,.36),(.65,.992,.36)],.023,9,8,caps=True)
    for side in (-1,1):
        sweep(m,[(s*side,.992,.36) for s in (.582,.596,.624,.637,.649)],
              [.024,.033,.041,.037,.022],11,10,caps=True)
    lathe(m,[(1.013,.034),(1.037,.039),(1.065,.066),(1.085,.076),
             (1.099,.068),(1.131,.022),(1.147,0)],11,16,0,.36)
    # Stripe the rim between two turned gilt lips.
    def oval(t,r,d):
        return .623*r*cos(t),.411+.4*r*sin(t),d
    for i in range(48):
        a,b=i*tau/48,(i+1)*tau/48
        for r,z,u,w,part in ((1,.31,1,.404,27),(1,.404,.965,.432,11),
                             (.965,.432,.915,.432,2 if i%2 else 21),(.915,.432,.874,.433,11),
                             (.874,.433,.855,.418,6)):
            m.quad(oval(a,r,z),oval(b,r,z),oval(b,u,w),oval(a,u,w),part)
        face=oval(a,.855,.418),oval(b,.855,.418),(0,.411,.418)
        m.tri(*face,31,uv=[(x,y) for x,y,z in face])
        face=oval(b,1,.31),oval(a,1,.31),(0,.411,.31)
        m.tri(*face,9,uv=[(x,y) for x,y,z in face])
        m.quad(oval(a,.801,.419),oval(b,.801,.419),oval(b,.784,.419),oval(a,.784,.419),11)
    # Enameled cup silhouette, an elliptical opening and three curls of steam.
    for i in range(18):
        a,b=i*pi/18,(i+1)*pi/18
        def contour(t):
            return -.028+.216*cos(t),.436-.195*sin(t),.447
        m.tri(contour(b),contour(a),(-.028,.436,.447),24)
    for y,w,h,r,part in ((.444,.212,.035,.453,11),(.444,.19,.023,.457,9),
                         (.238,.283,.035,.453,1),(.196,.185,.008,.453,11)):
        for j in range(24):
            def point(i):
                return -.028+w*cos(i*tau/24),y+h*sin(i*tau/24),r
            m.tri(point(j),point(j+1),(-.028,y,r),part)
    sweep(m,[(.143+.13*sin(i*pi/12),.359+.068*cos(i*pi/12),.437) for i in range(13)],.021,1)
    for j in range(-1,2):
        sweep(m,[(j*.081-.027+.024*sin(.66*i),.493+(.018-.004*abs(j))*i,.454)
                 for i in range(11)],[.003+.012*sin(i*pi/10) for i in range(11)],2)
    for s in (-1,1):
        x=.392*s
        m.quad((x-.042,.419,.43),(x,.34,.43),(x+.042,.419,.43),(x,.498,.43),11)
        for d in (-1,1):
            # Laurel sprigs flanking the cup on the enamel.
            path=[(s*(.395-.139*u*u),.411+d*(.08+.14*u),.426) for u in (0,.25,.5,.75,1)]
            sweep(m,path,.004,11,5)
            for a,b in zip(path,path[1:]):
                x,y,z=a
                m.quad(a,(x-s*.042,y+.017*d,z),add(b,(-s*.027,0,0)),b,11)
    return m

def fountain():
    m=Mesh()
    lathe(m,[(0,1.355),(.053,1.407),(.1,1.407),(.136,1.355),(.182,1.288),
             (.245,1.251),(.384,1.238),(.423,1.332),(.47,1.332),(.485,1.13),
             (.282,1.064),(.24,.391)],2,48)
    lathe(m,[(.142,1.35),(.169,1.329),(.176,1.306)],25,48)
    # Individually cut surround voussoirs and inset bronze rosettes.
    for i in range(24):
        a=i*tau/24+.003
        b=(i+1)*tau/24-.003
        t=(a+b)/2
        for y,r,h,s in ((.439,1.336,.511,1.337),(.511,1.337,.54,1.307),
                        (.54,1.307,.54,1.123),(.54,1.123,.51,1.103),(.51,1.103,.437,1.105)):
            for left,right in ((a,t),(t,b)):
                m.quad(disk(r,left,y),disk(s,left,h),disk(s,right,h),
                       disk(r,right,y),23 if i%6==2 else 1)
        if i%2:
            # Cast rosettes sunk into the face of the lower pool.
            def boss(j,r,d):
                angle=j*pi/6
                return disk(d,t+r*cos(angle)/d,.309+r*sin(angle))
            for j in range(12):
                m.quad(boss(j,.055 if j%2 else .078,1.235),
                       boss(j+1,.078 if j%2 else .055,1.235),
                       boss(j+1,.024,1.266),boss(j,.024,1.266),5 if j%2 else 6)
                m.tri(boss(j,.024,1.266),boss(j+1,.024,1.266),disk(1.277,t,.309),11)
    lathe(m,[(.418,1.13),(.423,.353),(.412,.322)],36,40)
    lathe(m,[(.219,.396),(.483,.368),(.507,.339),(.531,.292),(.556,.275),
             (.577,.214),(.671,.168),(.861,.154),(.95,.244),(1.025,.357)],1,24)
    lathe(m,[(.519,.326),(.537,.326),(.55,.301)],11,24)
    # Folded acanthus leaves around the slender pedestal. The high point
    # of the leaf runs down the spine and catches grazing light.
    for i in range(12):
        a=i*tau/12
        ribs=[(.211,.589,.104),(.174,.702,.192),(.185,.805,.165),
              (.232,.892,.068),(.208,.921,.004)]
        for (r,y,w),(q,h,v) in zip(ribs,ribs[1:]):
            for sign in (-1,1):
                face=(disk(r+.016,a,y),disk(q+.016,a,h),disk(q,a+sign*v,h),disk(r,a+sign*w,y))
                m.quad(*(face if sign>0 else face[::-1]),5 if sign<0 else 6)
    lathe(m,[(.929,.224),(.985,.346),(1.04,.464),(1.115,.618),(1.179,.696),
             (1.224,.731),(1.271,.746),(1.288,.705),(1.168,.486),(1.13,.132)],5,48)
    for i in range(16):
        # Raised bronze veins fan into shallow overlapping lotus petals.
        t=i*tau/16
        ribs=[(.215,.921,.016),(.453,1.014,.157),(.628,1.095,.18),(.728,1.219,.003)]
        for s in (-1,1):
            for (r,y,w),(q,h,v) in zip(ribs,ribs[1:]):
                m.quad(disk(r,t,y),disk(r,t+s*w,y+.017),
                       disk(q,t+s*v,h+.017),disk(q,t,h),5)
        sweep(m,[disk(r,t,y) for r,y,w in ribs],[.007,.015,.012,.004],6,5)
    lathe(m,[(1.229,.744),(1.272,.757),(1.283,.747)],11,48)
    lathe(m,[(1.266,.712),(1.266,.112)],36,40)
    lathe(m,[(1.173,.145),(1.316,.141),(1.345,.176),(1.409,.126),(1.472,.078),
             (1.574,.07),(1.71,.163),(1.768,.154),(1.814,.081),(1.874,.033)],6,20)
    lathe(m,[(1.327,.168),(1.343,.182),(1.362,.158)],11,20)
    lathe(m,[(1.73,.159),(1.755,.165),(1.766,.157)],11,20)
    lathe(m,[(1.834,.066),(1.864,.052),(1.884,.058),(1.896,.032)],11,16)
    for i in range(8):
        t=i*tau/8
        lip=disk(.74,t,1.25)
        tip=disk(.813,t,1.241)
        sweep(m,[lip,disk(.788,t,1.244),tip],[.069,.042,.047],6,8)
        sweep(m,[tip,disk(.824,t,1.24),disk(.828,t,1.24)],[.047,.05,.031],11,8)
        for h,d,reach,water in ((1.235,.817,.208,.42),(1.801,.091,.441,1.266)):
            # Accelerating water: a thicker crest draws out into a narrow
            # stream, then spreads and breaks into a pale collar on impact.
            rise=(.085 if d>.8 else .289)+.014*sin(i*5.)
            path=[disk(d+reach*f,t,h+rise*f-(rise+h-water)*f*f)
                  for f in (j/10 for j in range(11))]
            sweep(m,path,[.023,.021,.019,.017,.015,.013,.012,.011,.012,.015,.021],36,6)
            x,y,z=path[-1]
            lathe(m,[(y-.004,.069),(y+.012,.048),(y+.018,.019),(y+.012,.013)],26,10,x,z)
            # A ring of tiny droplets breaks the regular arc just as it
            # strikes the surface. Keep each splash radius inside the rim.
            for k in range(3):
                t=i*1.93+k*2.4
                u,v=x+.046*cos(t),z+.046*sin(t)
                height=y+.032+.021*(.5+.5*cos(3.*t))
                lathe(m,[(height-.011,0),(height,.008),(height+.012,0)],26,5,u,v)
            for k in range(7):
                a=(k+.91)*tau/9+i
                b=a+.54
                m.quad(add(path[-1],disk(.104,a,.004)),add(path[-1],disk(.088,a,.004)),
                       add(path[-1],disk(.088,b,.004)),add(path[-1],disk(.104,b,.004)),26)
    lathe(m,[(1.852,.026),(2.053,.015),(2.108,.041),(2.145,.026),(2.157,0)],36,10)
    return m

def pieces():
    yield "tree","Amber Plane Tree",tree()
    yield "table","Coffee for Two",table()
    yield "chair","Bentwood Chair",chair()
    yield "lattice","Blossom Trellis",lattice()
    yield "lantern","Canal Lantern",lantern()
    yield "shade","Lido Parasol",shade()
    yield "cafe","Espresso Sign",cafe()
    yield "fountain","Lotus Fountain",fountain()
