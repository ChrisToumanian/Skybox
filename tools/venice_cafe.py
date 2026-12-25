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
    for i in range(n):
        def p(y,r,j):
            t=j*tau/n
            return x+r*cos(t),y,z+r*sin(t)
        for (y,r),(h,s) in zip(section,section[1:]):
            a,b,c,d=p(y,r,i),p(h,s,i),p(h,s,i+1),p(y,r,i+1)
            if not r: m.tri(a,b,c,part)
            elif not s: m.tri(a,b,d,part)
            else: m.quad(a,b,c,d,part)

def sweep(m, path, radius, part, n=6):
    """Parallel transported circular section, with optional taper."""
    prev=None
    for i,p in enumerate(path):
        tangent=unit(sub(path[min(i+1,len(path)-1)],path[max(i-1,0)]))
        if not i:
            side=(0,0,1) if abs(tangent[2])<.9 else (1,0,0)
        edge=unit(cross(tangent,side))
        side=cross(edge,tangent)
        r=radius[i] if isinstance(radius,(list,tuple)) else radius
        row=[add(p,add(mul(side,r*cos(k*tau/n)),mul(edge,r*sin(k*tau/n)))) for k in range(n)]
        if prev:
            for j in range(n):
                m.quad(prev[j-1],prev[j],row[j],row[j-1],part)
        prev=row

def leaf(m,p,t,r,h,half,part):
    # Fold both sides about the midrib and curl the blade at its tip.
    q=add(p,disk(r,t+.086,h))
    for sign in (1,-1):
        def edge(u,w,bend):
            return add(add(p,disk(r*u,t,u*h+bend*half)),disk(sign*half*w,t+pi/2,0))
        a=edge(.285,.87,.65)
        b=edge(.664,.76,.55)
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
    return m

def table():
    m=Mesh()
    lathe(m,[(0,.255),(.036,.255),(.067,.17),(.114,.064),(.63,.043),(.727,.26)],7)
    # Gravity gathers the drape into deep, uneven flutes beneath the table edge.
    rows=[]
    n=80
    for h,r,fold,part in [(.127,.532,1,2),(.146,.533,.998,2),(.157,.534,.993,11),
                          (.183,.535,.976,1),(.193,.536,.965,2),(.35,.538,.73,1),
                          (.583,.558,.41,1),(.724,.581,.093,1),(.755,.579,0,1),(.77,.555,0,1)]:
        row=[]
        for k in range(n):
            t=k*tau/n
            a=sin(9*t+.79*fold)+.49*cos(16*t-.56*fold)+.34*sin(6*t)
            sag=.046*cos(4*t)+.033*a-.026*sin(7*t)
            row.append(disk(r+.049*a*fold,t,h+sag*fold*fold))
        if rows:
            for k in range(n):
                m.quad(rows[-1][k-1],row[k-1],row[k],rows[-1][k],40 if part in (1,2) else part)
        rows.append(row)
    for i in range(n):
        m.tri(rows[-1][i-1],(0,.77,0),rows[-1][i],40)
    # Two gold-rimmed porcelain services with matching saucers and handles.
    for s in (-1,1):
        x,z=.31*s,.08*s
        lathe(m,[(.77,.073),(.783,.132),(.79,.136),(.79,.111),(.778,.074),(.778,0)],24,20,x,z)
        lathe(m,[(.791,.131),(.791,.126)],11,20,x,z)
        lathe(m,[(.779,.046),(.81,.063),(.88,.07),(.886,.062),(.867,.059)],26,16,x,z)
        lathe(m,[(.875,.071),(.885,.071),(.887,.064)],11,16,x,z)
        lathe(m,[(.87,.062),(.87,0)],27,16,x,z)
        sweep(m,[(x+s*(.05+.051*sin(t*pi/8)),.836+.031*cos(t*pi/8),z) for t in range(9)],.008,26)
        m.box((x*.85,.779,z-s*.197),(.192,.016,.082),34,yaw=.24)
        m.box((x*.85,.79,z-s*.197),(.031,.012,.09),11,yaw=.24)
    lathe(m,[(.771,.035),(.814,.054),(.866,.028),(.89,.025),(.895,.033)],5,14,0,-.04)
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
    lathe(m,[(.394,.201),(.4,.224),(.449,.224),(.46,.209)],9,26)
    lathe(m,[(.443,.225),(.45,.225)],11,26)
    lathe(m,[(.45,.213),(.477,.2),(.486,.159),(.486,0)],20,26)
    for j in range(20):
        p=disk(.186,j*tau/20,.481)
        lathe(m,[(.479,.005),(.483,0)],11,6,p[0],p[2])
    for r,h,part in ((.195,.735,9),(.126,.689,27)):
        rail=[(-r*.78,.424,-.145),(-r,.585,-.195)]
        rail.extend((-r*cos(i*pi/20),h+r*sin(i*pi/20),-.224-.036*sin(i*pi/20)) for i in range(21))
        rail.extend([(r,.585,-.195),(r*.78,.424,-.145)])
        sweep(m,rail,.019 if part==9 else .013,part,8)
    for s in (-1,1):
        sweep(m,[(s*.171,.51,-.177),(s*.189,.564,-.192)],.023,11,8)
        sweep(m,[(s*.068,.818,-.248),(s*.044,.837,-.259),(s*.032,.891,-.258),
                 (0,.909,-.26)],.012,10,7)
    m.box((0,.874,-.238),(.039,.039,.029),11,roll=pi/4)
    return m

def lattice():
    m=Mesh()
    rng=Random(241)
    # Slatted cedar trough, riveted end staves and copper lined rim.
    for i in range(5):
        h=.094+i*.094
        m.box((0,h,0),(2.08,.088,.51),10 if i%3 else 9)
    for x in (-1.003,1.003):
        m.box((x,.257,0),(.082,.514,.58),27)
        for i in range(4):
            m.box((x,.119+i*.095,.298),(.026,.026,.018),11,roll=pi/4)
    m.box((0,.516,0),(2.14,.055,.61),5)
    m.box((0,.542,0),(1.99,.024,.511),27)
    for x in (-1.,1.):
        m.box((x,1.28,-.205),(.098,1.54,.098),27)
        for y in (.63,1.92,2.015):
            m.box((x,y,-.205),(.14,.04,.14),10)
        lathe(m,[(2.05,.033),(2.099,.061),(2.174,0)],11,8,x,-.205)
    m.box((0,1.967,-.21),(2.03,.104,.09),9)
    m.box((0,2.018,-.21),(2.21,.043,.142),10)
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
    m.box((0,.659,.026),(.118,.449,.052),7)
    m.box((0,.659,.057),(.065,.533,.018),6)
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
    lathe(m,[(0,.004),(.042,.032),(.058,.018),(.086,.031),(.127,.082),
             (.146,.126),(.181,.126),(.196,.105)],7,12,0,z)
    lathe(m,[(.146,.13),(.158,.13)],11,12,0,z)
    lathe(m,[(.179,.092),(.55,.182),(.567,.163)],35,6,0,z)
    for i in range(6):
        def p(u,y,r):
            return add((0,0,z),disk(r,u*pi/3,y))
        sweep(m,[p(i,.167,.101),p(i,.559,.188)],.009,7,6)
        # Amber kite-shaped corner ornaments.
        m.tri(p(i-.20,.538,.169),p(i,.487,.174),p(i,.55,.191),11)
        m.tri(p(i,.55,.191),p(i,.487,.174),p(i+.20,.538,.169),11)
        sweep(m,[p(i,.572,.199),p(i,.602,.181),p(i,.677,.057)],.009,6,5)
    lathe(m,[(.541,.192),(.561,.214),(.576,.213),(.61,.166),(.656,.084),
             (.677,.064),(.693,.028),(.708,.018)],7,6,0,z)
    lathe(m,[(.562,.219),(.574,.219)],11,6,0,z)
    lathe(m,[(.686,.046),(.698,.046),(.729,.018)],11,8,0,z)
    sweep(m,[(0,.745+.04*cos(i*tau/12),z+.04*sin(i*tau/12)) for i in range(13)],.009,7)
    return m

def shade():
    m=Mesh()
    lathe(m,[(0,.265),(.04,.265),(.072,.223),(.104,.092),(.165,.058),(.181,.039)],7,20)
    lathe(m,[(.144,.035),(2.797,.028),(2.83,.045),(2.861,0)],10,12)
    lathe(m,[(1.58,.045),(1.608,.045),(1.626,.035)],11,12)
    lathe(m,[(2.66,.062),(2.738,.057),(2.771,.051)],6,12)
    # Tension along the ribs, fabric sags between them. The valance hangs
    # vertically, with a scalloped bottom edge and a sewn contrast binding.
    n=12
    for i in range(n):
        part=23 if i%2 else 24
        def point(u,r):
            t=tau*(i+u)/n
            sag=sin(pi*u)
            return disk(r*(1-.046*sag),t,2.783-.317*r-(.013+.043*r)*sag)
        sweep(m,[point(0,r) for r in (0,.8,1.565)],.014,6,5)
        sweep(m,[(0,1.605,0),point(0,.893)],.014,10,5)
        for j in range(8):
            a,b=j/8,(j+1)/8
            for l,h in ((.021,.48),(.48,1.08),(1.08,1.59)):
                m.quad(point(a,l),point(b,l),point(b,h),point(a,h),part)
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
        m.box((x,.901,.024),(.111,.306,.048),7)
        m.box((x,.924,.064),(.056,.156,.042),6)
        sweep(m,[(x,.806,.049),(x,.946,.169),(x,1.012,.279),(x,1.006,.393),
                 (x,.978,.423),(x,.938,.387),(x,.973,.365)],.017,7)
        sweep(m,[(x,.704,.371),(x,.972,.384)],.014,11)
        for y in (.81,.909):
            lathe(m,[(y,.021),(y+.019,.021)],6,8,x,.377)
    sweep(m,[(-.65,.992,.36),(.65,.992,.36)],.023,9)
    lathe(m,[(1.013,.034),(1.085,.076),(1.147,0)],11,10,0,.36)
    # Stripe the rim between two turned gilt lips.
    def oval(t,r,d):
        return .623*r*cos(t),.411+.4*r*sin(t),d
    for i in range(48):
        a,b=i*tau/48,(i+1)*tau/48
        for r,z,u,w,part in ((1,.31,1,.404,27),(1,.404,.965,.432,11),
                             (.965,.432,.915,.432,2 if i%2 else 21),(.915,.432,.874,.433,11),
                             (.874,.433,.855,.418,6)):
            m.quad(oval(a,r,z),oval(b,r,z),oval(b,u,w),oval(a,u,w),part)
        m.tri(oval(a,.855,.418),oval(b,.855,.418),(0,.411,.418),31)
        m.tri(oval(b,1,.31),oval(a,1,.31),(0,.411,.31),9)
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
    return m

def fountain():
    m=Mesh()
    lathe(m,[(0,1.355),(.053,1.407),(.1,1.407),(.136,1.355),(.182,1.288),
             (.245,1.251),(.384,1.238),(.423,1.332),(.47,1.332),(.485,1.13),
             (.282,1.064),(.24,.391)],2,36)
    lathe(m,[(.142,1.35),(.169,1.329),(.176,1.306)],25,36)
    # Individually cut surround voussoirs and inset bronze rosettes.
    for i in range(24):
        a=i*tau/24+.003
        b=(i+1)*tau/24-.003
        for y,r,h,s in ((.439,1.336,.511,1.337),(.511,1.337,.54,1.307),
                        (.54,1.307,.54,1.123),(.54,1.123,.51,1.103),(.51,1.103,.437,1.105)):
            m.quad(disk(r,a,y),disk(s,a,h),disk(s,b,h),disk(r,b,y),23 if i%6==2 else 1)
        if i%2:
            t=(a+b)/2
            p=disk(1.273,t,.309)
            for j in range(6):
                m.tri(p,disk(1.238,t+.053*cos(j*pi/3),.309+.067*sin(j*pi/3)),
                      disk(1.238,t+.053*cos((j+1)*pi/3),.309+.067*sin((j+1)*pi/3)),6)
    lathe(m,[(.418,1.13),(.423,.353),(.412,.322)],36,40)
    lathe(m,[(.219,.396),(.483,.368),(.507,.339),(.531,.292),(.556,.275),
             (.577,.214),(.671,.168),(.861,.154),(.95,.244),(1.025,.357)],1,24)
    lathe(m,[(.519,.326),(.537,.326),(.55,.301)],11,24)
    lathe(m,[(.929,.224),(.985,.346),(1.04,.464),(1.115,.618),(1.179,.696),
             (1.224,.731),(1.271,.746),(1.288,.705),(1.168,.486),(1.13,.132)],5,32)
    for i in range(16):
        # Bronze lotus ribs catch light on the underside of the bowl.
        t=i*tau/16
        sweep(m,[disk(.209,t,.912),disk(.526,t,1.045),disk(.72,t,1.192)],
              [.008,.024,.012],6)
    lathe(m,[(1.229,.744),(1.272,.757),(1.283,.747)],11,32)
    lathe(m,[(1.266,.712),(1.266,.112)],36,32)
    lathe(m,[(1.173,.145),(1.316,.141),(1.345,.176),(1.409,.126),(1.472,.078),
             (1.574,.07),(1.71,.163),(1.768,.154),(1.814,.081),(1.874,.033)],6,20)
    lathe(m,[(1.327,.168),(1.343,.182),(1.362,.158)],11,20)
    for i in range(8):
        t=i*tau/8
        lip=disk(.74,t,1.25)
        tip=disk(.813,t,1.241)
        sweep(m,[lip,tip],.049,6,8)
        for h,d,reach in ((1.235,.81,.208),(1.829,.064,.467)):
            path=[disk(d+reach*f,t,h+.18*f-(.18+h-(.421 if d>.8 else 1.272))*f*f)
                  for f in (j/12 for j in range(13))]
            sweep(m,path,[.021-.008*sin(j*pi/11) for j in range(13)],36,5)
            x,y,z=path[-1]
            lathe(m,[(y,.079),(y+.008,.065),(y,.052)],26,9,x,z)
    lathe(m,[(1.852,.026),(2.053,.015),(2.126,.031),(2.157,0)],36,8)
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
