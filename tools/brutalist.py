"""Original metre-scale civic architecture and exhibition pieces for Skybox."""
from math import cos, sin, hypot, pi, tau, radians
from pathlib import Path
import sys
sys.path.insert(0,str(Path(__file__).resolve().parent))
from venice_mesh import Mesh, unit, sub, cross

# Stone, pale arrises, zinc roofs, bronze metalwork, blackened steel and glass.
STONE, LIGHT, ZINC, BRASS, BLACK, GLASS, RED, BULB = 45, 64, 45, 11, 7, 60, 21, 35


def strip(m, a, b, width, z, part, depth=.04):
    m.beam((*a, z), (*b, z), width, depth, part)


def ring(m, x, y, rings, part, n=48):
    """Turn a bezel or an engine nacelle about the horizontal axis."""
    prev = None
    for z, r in rings:
        row = [(x+r*cos(tau*i/n), y+r*sin(tau*i/n), z) for i in range(n)]
        if prev:
            for i in range(n):
                if prev[0] == prev[1]:
                    m.tri(prev[i], row[i], row[i-1], part)
                elif row[0] == row[1]:
                    m.tri(prev[i-1], prev[i], row[i], part)
                else:
                    m.quad(prev[i-1], prev[i], row[i], row[i-1], part)
        prev = row


def badge(m, x, y, z, r, part=RED, depth=.055):
    pts = [(x+sin(i*pi/5)*r*k, y+cos(i*pi/5)*r*k, z)
           for i in range(10) for k in [1 if i%2 == 0 else .43]]
    for i in range(10):
        m.tri(pts[i], pts[i-1], (x,y,z+depth), part)


def slab():
    m = Mesh()
    m.box((0,0,0),(3.,2.,.7),45)
    return m


def pier():
    m = Mesh()
    m.cap = .54
    for y,w,h,p in [(.075,1.18,.15,ZINC),(.25,1.06,.20,STONE),(.386,.99,.072,LIGHT),
                    (2.1,.86,3.36,STONE),(3.8,.976,.18,LIGHT),(3.97,1.09,.16,STONE),
                    (4.125,1.21,.15,LIGHT)]:
        m.box((0,y,0),(w,h,w),p,bevel=.023)
    for s in (-1,1):
        for k in (-1,1):
            m.box((.352*k,2.1,.434*s),(.116,3.4,.042),LIGHT)
            m.box((.434*s,2.1,.352*k),(.042,3.4,.116),LIGHT)
    return m


def bay():
    """Recessed upper window with a real opening and slender relief coffers."""
    m = Mesh()
    m.cap = .82
    for s in (-1,1):
        m.box((1.66*s,2.7,-.14),(1.68,5.4,.6),STONE)
        for x in (.91,2.37):
            m.box((s*x,2.67,.217),(.14,4.91,.146),LIGHT)
        for y in (.27,5.07):
            m.box((s*1.64,y,.219),(1.34,.11,.144),LIGHT)
        # A bevelled inner frame around the recessed field.
        for x in (1.063,2.215):
            m.box((s*x,2.67,.186),(.068,4.43,.059),1)
        for y in (.48,4.86):
            m.box((s*1.64,y,.186),(1.09,.064,.059),1)
        m.box((s*.79,2.84,-.09),(.085,3.79,.5),ZINC)
        m.box((s*.738,2.84,-.175),(.058,3.79,.094),BLACK)
    for y,h in ((.475,.95),(5.07,.66)):
        m.box((0,y,-.14),(1.64,h,.6),STONE)
    m.quad((-.736,.932,-.195),(.736,.932,-.195),(.736,4.76,-.195),(-.736,4.76,-.195),0)
    for y,w,h,d,p in [(.936,1.87,.125,.79,LIGHT),(.795,1.64,.141,.62,ZINC),
                      (4.746,1.87,.119,.78,LIGHT),(4.857,1.81,.11,.68,1),
                      (.09,5.,.18,.82,1),(5.314,5.,.172,.9,LIGHT)]:
        m.box((0,y,-.047),(w,h,d),p)
    return m


def screen():
    m = Mesh()
    for x in (-2.,-1.,0.,1.,2.):
        m.box((x,2,0),(.087,4,.24),7)
        m.box((x,2,.132),(.035,4,.029),11)
    for y,d in ((.10,.2),(3.07,.108),(3.94,.12)):
        m.box((0,y,0),(4.04,d,.21),7)
    for i in range(4):
        x=i-2
        m.quad((x,.1,0),(x+1,.1,0),(x+1,3.94,0),(x,3.94,0),0)
    return m


def clock():
    m = Mesh()
    m.box((0,5.4,-.32),(5,10.8,.64),STONE)
    for s in (-1,1):
        for x,w,z,d,p in ((2.31,.38,.115,.33,LIGHT),(2.04,.106,.055,.18,1),
                          (2.39,.089,.301,.058,1)):
            m.box((s*x,5.4,z),(w,10.8,d),p,bevel=.022)
    for y in (.16,1.51,2.94,4.38,5.78,9.76,10.64):
        m.box((0,y,.055),(4.2,.128,.182),LIGHT,bevel=.022)
        m.box((0,y-.079,.04),(4,.029,.11),ZINC)
    # Central panel and chased bronze bezel, enamel dial and sixty minute studs.
    cy=7.66
    m.box((0,cy,.018),(3.914,3.78,.128),3)
    ring(m,0,cy,[(.062,1.835),(.149,1.91),(.237,1.88),(.28,1.808)],1,80)
    ring(m,0,cy,[(.265,1.828),(.328,1.79),(.35,1.715),(.31,1.66),(.26,1.65)],7,80)
    ring(m,0,cy,[(.337,1.772),(.361,1.737),(.345,1.707)],BRASS,80)
    ring(m,0,cy,[(.266,1.685),(.266,0)],BULB,80)
    ring(m,0,cy,[(.271,1.142),(.271,1.127)],3,64)
    for k in range(60):
        a=k*tau/60
        m.box((1.589*sin(a),cy+1.589*cos(a),.28),
              (.045 if k%5==0 else .021,.129 if k%5==0 else .065,.021),7,roll=-a)
    glyph={
        '0':'15 24 44 55 5B 4C 2C 1B 15', '1':'26 44 4C/2C 6C',
        '2':'16 25 34 54 65 67 1C 6C 6B','3':'15 24 44 55 57 38 58 69 6B 5C 2C 1B',
        '4':'5C 54 19 69','5':'64 24 17 47 68 6B 5C 2C 1B',
        '6':'64 44 25 17 1B 2C 4C 5B 59 48 28 19',
        '7':'16 14 64 3C','8':'28 17 15 24 54 65 67 58 28 19 1B 2C 5C 6B 69 58',
        '9':'1C 3C 5A 65 54 24 15 17 28 48 68'}
    for i in range(1,13):
        a=tau*i/12
        for j,num in enumerate(str(i)):
            ox=1.349*sin(a)+.237*(j-(len(str(i))-1)*.5)
            oy=cy+1.349*cos(a)
            for path in glyph[num].split('/'):
                pts=[(ox+.037*(int(u)-3.5),oy+.042*(8-int(v,16))) for u,v in path.split()]
                for pt,q in zip(pts,pts[1:]):
                    strip(m,pt,q,.036,.286,BLACK,.027)
    for a,r,w,z in ((0.,1.52,.042,.398),(tau*8/12,1.05,.075,.37)):
        def point(t,s=0):
            return (t*sin(a)+s*cos(a),cy+t*cos(a)-s*sin(a))
        strip(m,point(-.25),point(r),w,z,BLACK)
        for s in (-1,1):
            strip(m,point(.22),point(.52,.11*s),.036,z,BLACK)
            strip(m,point(.52,.11*s),point(r*.87),.036,z,BLACK)
    ring(m,0,cy,[(.336,.119),(.43,.119),(.45,0)],11,22)
    for i,y in enumerate((10.36,10.19,10.02)):
        m.box((0,y,.334),(1.37-.22*i,.058,.46),35)
    for j in range(4):
        y=.875+1.418*j
        for side in (-1,1):
            for k in range(6):
                a=(k-2.5)*.335
                x=side*(.66+.39*cos(a))
                m.box((x,y+.59*sin(a),.107),(.242,.058,.05),3,roll=side*(.56+a))
        if j%2:
            badge(m,0,y,.121,.52,BRASS)
        else:
            for x in range(-3,4):
                m.box((x*.143,y,.102),(.087,.89-abs(x)*.16,.094),3)
    return m


def wings():
    m=Mesh()
    for s in (-1,1):
        for i in range(4):
            lo,hi=1.04-i*.07,5.89-i*.865
            y=.77-.32*i
            # Stepped, swept-back carved pinions.
            p=[(lo*s,y,.0),(hi*s,y+.34,0),((hi-.96)*s,y-.079,0),(lo*s,y-.405,0)]
            q=[(x,b,.28+.07*i) for x,b,_ in p]
            m.quad(*p,STONE)
            m.quad(*q[::-1],LIGHT)
            for j in range(4):
                m.quad(p[j-1],q[j-1],q[j],p[j],1 if j!=3 else ZINC)
    ring(m,0,.06,[(-.07,0),(-.07,1.47),(.42,1.47),(.53,1.34),(.53,1.233),(.46,1.201),(.46,0)],LIGHT,48)
    ring(m,0,.06,[(.508,1.302),(.559,1.271),(.546,1.242)],3)
    badge(m,0,.06,.555,1.174,RED,.216)
    return m


def drum():
    m=Mesh()
    # A complete rotunda storey. Stack below the shallow metal cap.
    for h,r,p in [(0,5.82,STONE),(.1,5.905,1),(3.58,5.855,LIGHT),(3.69,5.955,1)]:
        m.profile(0,0,[(h,0),(h,r-.055),(h+.032,r),(h+.093,r),(h+.117,r-.034),(h+.117,0)],p,64)
    for i in range(24):
        a=tau*i/24
        for delta,r,w,h,y,d,p in [(0,5.48,1.465,3.47,1.9,.14,GLASS),
                                  (pi/24,5.66,.435,3.44,1.9,.376,STONE),
                                  (pi/24,5.845,.34,3.398,1.9,.044,LIGHT),
                                  (0,5.69,1.502,.172,.284,.25,LIGHT),
                                  (0,5.69,1.504,.174,3.492,.25,LIGHT)]:
            b=a+delta
            m.box((r*sin(b),y,r*cos(b)),(w,h,d),p,yaw=b)
    return m


def cupola():
    m=Mesh()
    rings=[(0,0),(0,5.79),(.08,5.96),(.25,5.96),(.305,5.83),(.35,5.65)]
    cap=[(.35+1.596*sin(i*pi/24),5.65*cos(i*pi/24)) for i in range(13)]
    m.profile(0,0,rings,LIGHT,64)
    m.profile(0,0,cap,ZINC,64,True)
    for i in range(24):
        a=i*tau/24
        old=None
        for y,r in cap[:-1:2]:
            p=(r*cos(a),y+.014,r*sin(a))
            if old: m.beam(old,p,.049,.068,62)
            old=p
    m.profile(0,0,[(1.825,1.317),(2.,1.317),(2.08,1.05),(2.33,1.05),(2.384,1.147),(2.49,1.147),(2.49,0)],LIGHT,40)
    return m


def loft(m, sections, material, n=12, along=False, flute=0):
    """Sections (x,y,z,radius x,radius z or y) along a sculpted silhouette."""
    last=None
    for j,(x,y,z,w,d) in enumerate(sections):
        row=[]
        for i in range(n):
            a=tau*i/n
            k=1+(flute if i%2 else -flute)
            row.append((x+w*cos(a)*k,y-d*sin(a)*k,z) if along else (x+w*cos(a)*k,y,z+d*sin(a)*k))
        if last:
            for i in range(n):
                p=material[j-1] if type(material)==list else material
                m.quad(last[i-1],row[i-1],row[i],last[i],p)
        last=row


def victory():
    # A patinated winged bearer holding a torch aloft. Pleated robes,
    # individual primary feathers and trailing ribbons read at roof height.
    m=Mesh()
    bronze=5
    m.profile(0,0,[(0,0),(0,.75),(.13,.75),(.21,.635),(.36,.565),(.36,0)],3,24)
    loft(m,[(0,.31,-.21,.61,.55),(.03,.6,-.14,.582,.435),(.08,1.46,-.045,.347,.266),
            (.005,1.91,0,.285,.193),(-.044,2.09,0,.23,.17),(-.035,2.41,.029,.357,.228),
            (0,2.564,.02,.391,.158),(0,2.63,.04,.125,.115),(0,2.8,.05,.115,.109)],bronze,24,flute=.085)
    loft(m,[(0,2.675,.165,.063,.09),(0,2.737,.092,.143,.178),(0,2.913,.076,.177,.196),
            (0,3.04,.044,.15,.174),(0,3.117,.035,.074,.074),(0,3.134,0,0,0)],bronze)
    for s in (-1,1):
        elbow=(s*.658,2.697+s*.227,.062)
        hand=(s*(.97-.14*s),2.961+s*.539,.2)
        m.beam((s*.264,2.45,.026),elbow,.183,.214,bronze,.051)
        m.beam(elbow,hand,.139,.164,bronze,.045)
        x,y,z=hand
        loft(m,[(x,y-.08,z,.069,.069),(x,y+.034,z,.095,.087),(x,y+.112,z,.018,.037)],bronze,8)
        for k in range(12):
            u=k/11
            a=(s*.18,2.269-u*.54,-.069)
            b=(s*(1.21-.37*u),3.16-u*1.35,-.396)
            c=(s*(2.361-1.41*u),4.34-2.94*u,-.87-u*.257)
            m.beam(a,b,.245,.187,bronze,.048)
            left=(b[0]+s*.109,b[1]-.114,b[2])
            right=(b[0]-s*.109,b[1]+.114,b[2])
            top=(b[0],b[1],b[2]+.122)
            back=(b[0],b[1],b[2]-.07)
            for p,q in [(left,top),(top,right),(right,back),(back,left)]:
                m.tri(p,c,q,bronze)
                m.tri(p,q,a,bronze)
    m.profile(.83,.2,[(3.166,.052),(3.761,.061),(3.944,.148),(3.977,.148)],11,12)
    loft(m,[(.83,3.971,.2,.112,.124),(.81,4.13,.2,.127,.115),(.946,4.413,.2,0,0)],35)
    return m


def pennant():
    m=Mesh()
    m.box((0,5.922,0),(2.6,.092,.083),11,bevel=.02)
    def cloth(t,u):
        return (t*1.16,5.886-5.83*u+.238*u*abs(t),.058+.066*sin(9*t+u)*(.24+u))
    ts=[-1,-.955,-.941]+[i/10 for i in range(-9,10)]+[.941,.955,1]
    for i,(a,b) in enumerate(zip(ts,ts[1:])):
        for j in range(7):
            u,v=j/7,(j+1)/7
            m.quad(cloth(a,u),cloth(a,v),cloth(b,v),cloth(b,u),BRASS if i in (1,len(ts)-3) else RED)
    badge(m,0,4.591,.172,.541,BRASS)
    for i in (-1,1):
        for k in range(6):
            a=k*.234
            m.box((i*.72*cos(a),4.522-.723*sin(a),.157),(.257,.048,.03),11,roll=i*(.643-a))
    return m


def monument():
    m=Mesh()
    for h,w,y,p in ((.225,2.8,.1125,3),(.223,2.433,.337,1),(.204,2.153,.55,STONE),
                    (.984,1.82,1.144,ZINC),(.16,2.,1.71,LIGHT),(.25,1.644,1.915,STONE)):
        m.box((0,y,0),(w,h,w),p,bevel=.032)
    for k in range(4):
        def pt(x,y,r):
            a=k*pi/2
            return (x*cos(a)+r*sin(a),y,r*cos(a)-x*sin(a))
        m.quad(pt(-.573,2,.573),pt(.573,2,.573),pt(.242,9.58,.242),pt(-.242,9.58,.242),LIGHT)
        m.tri(pt(-.242,9.58,.242),pt(.242,9.58,.242),(0,10.31,0),BRASS)
    badge(m,0,1.155,.918,.371,11)
    for i in range(3):
        m.box((0,2.986+.14*i,.558),(.63-.072*i,.071,.039),11)
    return m


def airfoil(m, sections, top, bottom):
    # Swept, tapered airfoil sections. Leading and trailing edges are separate.
    last=None
    for x,y,z,chord,h in sections:
        row=[(x,y+h*w,z+chord*t) for t,w in
             [(.5,0),(.44,.65),(.22,1),(-.45,.18),(-.51,0),(-.4,-.3),(.25,-.62),(.445,-.43)]]
        if last:
            for k in range(len(row)):
                m.quad(last[k-1],last[k],row[k],row[k-1],top if k in (1,2,3,4) else bottom)
        last=row


def transport(jet=False):
    m=Mesh()
    paint=64 if jet else 8
    trim=45 if jet else 1
    # A panelled fuselage with a swept canopy and a glazed nose.
    sections=[(-4.91,1.708,.04,.05),(-4.55,1.651,.148,.215),(-2.89,1.486,.268,.35),
              (-1.37,1.32,.412,.533),(.8,1.288,.497,.57),(1.641,1.326,.48,.585),
              (2.31,1.302,.452,.54),(2.965,1.274,.39,.443),(3.37,1.24,.261,.286),
              (3.526,1.238,.008,.018)]
    n=20
    for j in range(1,len(sections)):
        for i in range(n):
            def pt(j,i):
                z,y,w,h=sections[j]
                a=tau*i/n
                return (w*cos(a),y+h*sin(a),z)
            a,b,c,d=pt(j-1,i),pt(j-1,i+1),pt(j,i+1),pt(j,i)
            shade=paint if i<10 else trim
            if j>=7 and i<10 and not jet:
                shade=GLASS
                m.beam(b,c,.023,.021,paint)
                m.beam(c,d,.021,.022,paint)
                if j==9 and i in (4,5):
                    m.beam((0,1.373,3.378),(0,1.617,4.197),.058,.063,7)
            if j==7 and i in (0,9):
                m.beam(a,b,.026,.034,ZINC)
            m.quad(a,b,c,d,shade)
    loft(m,[(0,1.709,-.26,.19,.041),(0,1.71,.69,.393,.464),(0,1.699,1.443,.39,.47),
            (0,1.648,1.987,.33,.321),(0,1.598,2.337,.246,.111)],GLASS,16,True)
    for z in (.663,1.427):
        ring(m,0,1.692,[(z,.48),(z+.05,.48)],paint,18)
    m.beam((0,2.183,.684),(0,2.183,1.47),.054,.064,paint)
    m.beam((0,2.183,1.47),(0,1.75,2.31),.049,.055,paint)
    m.box((0,2.169,1.056),(.329,.028,.758),paint)
    for s in (-1,1):
        airfoil(m,[(0,1.191,.233,2.687,.195),(s*1.592,1.22,.214,2.39,.17),
                   (s*4.953,1.458,-1.49 if jet else -.141,1.18,.074),
                   (s*5.679,1.551,-1.86 if jet else -.231,.831,.058),
                   (s*5.815,1.562,-1.92 if jet else -.271,.54,.032),
                   (s*5.839,1.565,-1.965 if jet else -.28,.009,.015)],paint,trim)
        airfoil(m,[(0,1.719,-3.961,1.226,.102),(s*1.94,1.838,-4.328,.733,.048),
                   (s*2.079,1.841,-4.359,.507,.042),(s*2.13,1.85,-4.39,.02,.003)],paint,trim)
        x=s*1.494
        if jet:
            # Long smooth turbofan pods set below the wing.
            ring(m,x,.913,[(-1.174,.199),(-1.048,.296),(.491,.352),(.671,.33)],64,24)
            ring(m,x,.913,[(.67,.33),(.777,.335),(.791,.286)],62,24)
            ring(m,x,.913,[(.789,.286),(.647,.264),(.637,.001)],69,24)
        else:
            nacelle(m,x)
        m.beam((x,.96,.693),(x,.249,.86),.101,.107,ZINC)
        m.beam((x,.789,.202),(x,.312,.869),.064,.066,7)
        for k in range(20):
            a=k*tau/20
            m.box((x,.239+.179*cos(a),.858+.179*sin(a)),(.178,.13,.073),7,tilt=a)
        m.box((x,.239,.858),(.175,.26,.26),45,bevel=.076)
        for i in range(6):
            m.box((s*(.461-.023*i),1.527,.215-i*.26),(.066,.155,.137),60,bevel=.029)
        if not jet:
            for k in range(10):
                def tip(t):
                    a=t*pi/5
                    r=.473 if t%2==0 else .212
                    u=4.22+r*sin(a)
                    return (s*u,1.595+.047*(u-4.22),-.137+r*cos(a))
                m.tri(tip(k),tip(k+1),(s*4.22,1.612,-.137),RED)
    loft(m,[(0,1.566,-3.794,.14,.991),(0,1.98,-4.,.118,.822),(0,2.988,-4.49,.055,.429),
            (0,3.091,-4.53,.034,.345),(0,3.123,-4.54,.005,.05)],paint,12)
    for s in (-1,1):
        m.box((s*.061,2.748,-4.383),(.034,.109,.693),RED)
    m.beam((0,1.586,-3.765),(0,.151,-3.884),.069,.068,45)
    m.box((0,.144,-3.885),(.133,.288,.276),7,bevel=.064)
    return m


def nacelle(m,x):
    s=1 if x>0 else -1
    ring(m,x,1.246,[(-1.241,.011),(-.789,.192),(.197,.364),(1.262,.439),(1.46,.416)],8,24)
    ring(m,x,1.246,[(1.46,.416),(1.749,.421),(1.795,.385),(1.787,.337)],RED,32)
    ring(m,x,1.246,[(1.786,.338),(1.758,0)],BLACK,32)
    for i in range(16):
        a=i*tau/16
        m.box((x+.224*cos(a),1.246+.224*sin(a),1.797),(.198,.049,.036),45,roll=a)
    ring(m,x,1.246,[(1.76,.164),(1.919,.141),(2.071,.061),(2.09,0)],ZINC,18)
    for i in range(3):
        a=tau*i/3+.392*s
        for r,w,h,p in ((.532,.121,.836,7),(.98,.117,.094,11)):
            m.box((x-r*sin(a),1.246+r*cos(a),1.92),(w,h,.059),p,roll=a,bevel=.018)


def submarine():
    m=Mesh()
    loft(m,[(0,.65,z,w,h) for z,w,h in [(-5.92,.015,.016),(-5.41,.17,.164),(-4.34,.341,.336),
         (-2.77,.491,.435),(2.74,.5,.453),(4.42,.466,.42),(5.08,.373,.35),
         (5.54,.25,.242),(5.717,.133,.137),(5.757,0,0)]],65,24,True)
    loft(m,[(0,1.02,.96,.202,.832),(0,1.13,.96,.192,.695),(0,1.653,1.134,.137,.486),
            (0,1.708,1.134,.132,.487),(0,1.72,1.139,0,0)],7,18)
    for z in (.918,1.238,1.471):
        m.profile(0,z,[(1.65,.031),(2.042-z*.088,.023),(2.05-z*.088,0)],45,8)
    for z in (-5.142,1.211):
        m.box((0,.814,z),(1.908,.067,.394),65,bevel=.029)
    m.box((0,.742,-5.172),(.077,.92,.514),7,bevel=.034)
    for z in (-3.,0.,3.):
        m.box((0,.171,z),(.835,.342,.315),3,bevel=.04)
    return m


def pieces():
    yield "slab","Cast Concrete","architecture",slab()
    yield "pier","Channelled Pier","architecture",pier()
    yield "bay","Civic Window Bay","architecture",bay()
    yield "screen","Bronze Shopfront","architecture",screen()
    yield "clock","Faculty Clock","architecture",clock()
    yield "crest","Winged Star","architecture",wings()
    yield "drum","Rotunda Storey","architecture",drum()
    yield "cupola","Ribbed Cupola","architecture",cupola()
    yield "victory","Torchbearer","decor",victory()
    yield "banner","Ceremonial Banner","decor",pennant()
    yield "obelisk","Memorial Obelisk","architecture",monument()
    yield "plane","Twin Prop Exhibit","decor",transport()
    yield "jet","Silver Jet Exhibit","decor",transport(True)
    yield "sub","Submarine Exhibit","decor",submarine()


if __name__ == '__main__':
    import json
    import pack
    out = Path(sys.argv[1])
    for key,label,kind,model in pieces():
        name = 'brutalist.'+key
        folder = out/'civic-source'/name
        folder.mkdir(parents=True,exist_ok=True)
        manifest = dict(format=1,id=name,kind=kind,name=label,color='BFBAB2',
                        model='model.owm',icon='icon.png')
        (folder/'model.owm').write_bytes(model.bake(weld=True))
        (folder/'icon.png').write_bytes(pack.preview(name,model))
        (folder/'asset.json').write_text(json.dumps(manifest,indent=2))
        pack.pack(folder,out/'assets'/(label.replace(' ','-')+'.skypack'))
