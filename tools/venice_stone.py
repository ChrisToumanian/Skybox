"""Carved Istrian stonework, fired clay and the timberwork of the lagoon."""
from math import cos, sin, pi
from venice_mesh import Mesh


def lathe(m, path, finish, sides=16, x=0, z=0, angle=0):
    """Open section. Paths returning down the inside make a hollow bell or pot."""
    def vertex(t, r, y):
        return (x+r*cos(t), y, z+r*sin(t))
    radius=max(r for _,r in path)
    for k in range(sides):
        a, b = angle+2*pi*k/sides, angle+2*pi*(k+1)/sides
        for (y,r),(h,s) in zip(path,path[1:]):
            p, q, u, v = vertex(a,r,y),vertex(a,s,h),vertex(b,s,h),vertex(b,r,y)
            # Run grain up a post and follow the circumference of a
            # turned metal moulding. Never restart the texture each facet.
            face=(p,q,u,v)
            if not r or not s or abs(s-r)>abs(y-h):
                coords=[(px,pz) for px,_,pz in face]
            else:
                coords=[(radius*a,y),(radius*a,h),(radius*b,h),(radius*b,y)]
                if finish in (9,10,27):
                    coords=[(v,u) for u,v in coords]
            if r == 0:
                m.tri(p,q,u,finish,uv=coords[:3])
            elif s == 0:
                m.tri(p,q,v,finish,uv=(coords[0],coords[1],coords[3]))
            else:
                m.quad(p,q,u,v,finish,uv=coords)


def course(m, y, h, w, d, bevel=.025, finish=1, x=0, z=0):
    """Cut-back lower arris and thin chamfer on a projecting square course."""
    a, b = w*.5, d*.5
    def ring(lift,inset):
        u, v = a-inset, b-inset
        return [(x+dx,y+lift,z+dz) for dx,dz in ((u,v),(-u,v),(-u,-v),(u,-v))]
    rows = [ring(0,bevel),ring(bevel,0),ring(h-bevel*.45,0),ring(h,bevel*.45)]
    m.quad(*rows[0],finish)
    for lo, hi in zip(rows,rows[1:]):
        for i in range(4):
            m.quad(lo[i-1],hi[i-1],hi[i],lo[i],finish)
    m.quad(*reversed(rows[-1]),finish)


def roundel(m, center, radius, angle, ground, petals, eye, lobes=6):
    """Low relief rosette. Stone beads read even at a shallow viewing angle."""
    x,y,z=center
    def ring(i, r, depth):
        t=i*pi/lobes
        a,b=r*cos(t)*radius,depth*radius
        return (x+a*cos(angle)+b*sin(angle),y+r*sin(t)*radius,z-a*sin(angle)+b*cos(angle))
    for i in range(2*lobes):
        r,s=(.55,.90) if i%2 else (.90,.55)
        m.quad(ring(i,1,-.06),ring(i+1,1,-.06),ring(i+1,s,.19),ring(i,r,.19),ground)
        m.quad(ring(i,r,.19),ring(i+1,s,.19),ring(i+1,.3,.32),ring(i,.3,.32),
               petals if i%2 else ground)
        m.tri(ring(i,.3,.32),ring(i+1,.3,.32),ring(i,0,.47),eye)


def volute(m,center,angle,radius,side):
    """Mirrored scroll, with a raised arris along a chiseled spiral."""
    x,y,z=center
    def point(t,rad,h):
        dx=side*rad*cos(t)*radius
        return x+dx*cos(angle)+h*sin(angle),y+rad*sin(t)*radius,z-dx*sin(angle)+h*cos(angle)
    for i in range(17):
        t=i*pi/7
        r=.14+i*.045
        s=t+pi/7
        for sign,part in [(-1,2),(1,24)]:
            p=[point(t,r,.022),point(s,r+.045,.022),
               point(s,r+.045+sign*.132,-.004),point(t,r+sign*.132,-.004)]
            m.quad(*(p if sign*side<0 else reversed(p)),part)


def column():
    m = Mesh()
    m.cap = .56
    course(m,-1.6,.098,.56,.56,.021,25)
    course(m,-1.502,.042,.546,.546,.01,1)
    lathe(m,[(-1.46,.25),(-1.42,.255),(-1.391,.242),(-1.367,.20),
             (-1.33,.196),(-1.30,.212),(-1.275,.213),(-1.255,.181),
             (-1.20,.16),(-1.04,.154)],1,24)
    lathe(m,[(-1.371,.212),(-1.36,.22),(-1.328,.216),(-1.318,.203)],25,16)
    lathe(m,[(-1.26,.19),(-1.24,.195),(-1.218,.173)],23,16)
    # Fine astragals catch a line of light beneath the shaft and capital.
    lathe(m,[(-1.207,.16),(-1.193,.171),(-1.181,.171),(-1.166,.159)],24,20)
    # Entasis and shallow longitudinal fluting catch glancing light.
    for k in range(48):
        def point(i,h,r):
            t = i*pi/24
            if i%3 == 1 and abs(h)<1.04:
                r -= .014
            return r*cos(t), h, r*sin(t)
        for (y,r),(v,s) in [((-1.04,.154),(-.993,.154)),
                            ((-.993,.154),(-.49,.158)),
                            ((-.49,.158),(.978,.139)),
                            ((.978,.139),(1.04,.138))]:
            m.quad(point(k,y,r),point(k,v,s),point(k+1,v,s),point(k+1,y,r),(2,1,24)[k%3])
    lathe(m,[(1.04,.138),(1.065,.157),(1.095,.16),(1.11,.145),
             (1.22,.163),(1.27,.199),(1.325,.192),(1.40,.217),(1.425,.228),
             (1.445,.217),(1.475,.253),(1.49,.253)],25,20)
    lathe(m,[(1.055,.157),(1.066,.18),(1.093,.179),(1.108,.15)],23,16)
    # Two staggered crowns of acanthus, each leaf folded on its midrib.
    for row in range(2):
        for i in range(12):
            def petal(rad, y, side):
                t = (i+row*.5)*pi/6
                return rad*cos(t)-side*sin(t), y, rad*sin(t)+side*cos(t)
            leaves = []
            for h,r,w in [(0,.142,.021),(.082,.172,.039),(.146,.204,.047),
                          (.157,.222,.042),(.133,.224,.035),(.11,.189,.018)]:
                r += .012*row
                y = 1.115+h+row*.11
                leaves.append((petal(r,y,-w),petal(r+.013,y,0),petal(r,y,w)))
            for lo,hi in zip(leaves,leaves[1:]):
                for j in range(2):
                    m.quad(lo[j],hi[j],hi[j+1],lo[j+1],(24,2)[j] if row else (1,23)[j])
    for i in range(4):
        a=i*pi/2
        for side in (-1,1):
            x,z=.174*side,.232
            cx,cz=x*cos(a)+z*sin(a),z*cos(a)-x*sin(a)
            m.box((cx,1.42,cz),(.15,.158,.042),2,yaw=a,bevel=.008)
            volute(m,(cx+.021*sin(a),1.419,cz+.021*cos(a)),a,.081,side)
        roundel(m,(.251*sin(a),1.469,.251*cos(a)),.059,a,2,24,11)
    course(m,1.49,.051,.54,.54,.014,23)
    course(m,1.541,.059,.56,.56,.02,24)
    return m


def cornice():
    m=Mesh()
    m.cap=.14
    # A continuous section along X. The back sits flat against the facade.
    path=[(-.245,-.22),(-.245,-.08),(-.216,-.038),(-.179,-.038),
          (-.156,-.088),(-.133,-.088),(-.127,-.03),(-.106,-.03),
          (-.106,-.054),(.024,-.054),(.055,.053),(.070,.106),
          (.102,.106),(.126,.08),(.158,.145),(.176,.207),(.2,.22),
          (.245,.22),(.245,-.22)]
    for i,((y,z),(yy,zz)) in enumerate(zip(path,path[1:]+path[:1])):
        part = (25,2,1,2,25,23,1,2,25,2,1,24,25,23,2,1,24,1,25)[i]
        if i==16:
            # Hand-set joints along the cap sit directly over the brackets.
            rim=[(-1.5,z)]
            for j in range(1,20,4):
                x=-1.425+j*.15
                rim.extend(((x-.006,z),(x,z-.009),(x+.006,z)))
            rim.append((1.5,z))
            for (x,a),(u,b) in zip(rim,rim[1:]):
                m.quad((x,y,a),(u,y,b),(u,yy,b),(x,yy,a),25 if u-x<.02 else part)
        else:
            m.quad((-1.5,y,z),(1.5,y,z),(1.5,yy,zz),(-1.5,yy,zz),part)
        for x in (-1.5,1.5):
            t=[(x,0,-.16),(x,y,z),(x,yy,zz)]
            m.tri(*(t if x<0 else reversed(t)),1)
    for i in range(20):
        x=-1.425+i*.15
        if i%4==1:
            course(m,-.163,.223,.134,.221,.025,2,x,.043)
            volute(m,(x,-.043,.154),0,.071,1 if i%8==1 else -1)
            m.box((x,.065,.149),(.149,.055,.064),23,bevel=.009)
        else:
            course(m,-.103,.167,.097,.169,.016,1,x,.019)
            m.box((x,.074,.127),(.127,.04,.045),2,through='x')
        if i%4==3:
            roundel(m,(x,-.034,.105),.047,0,2,24,23)
        if i%2==0:
            # Small incised palmettes on the alternate plain dentils.
            for s in (-1,1):
                tip=(x+s*.032,.024,.106)
                root=(x,-.072,.106)
                mid=(x+s*.014,-.022,.122)
                m.tri(root,mid,tip,24)
                m.tri(root,tip,(x+s*.033,-.048,.107),25)
    # Shadow groove and narrow bead returning around the stone cap.
    for j in range(6):
        def bead(t,side):
            return (side*1.5,.143+.017*sin(t),.128+.025*cos(t))
        a,b=pi*(j/6-.5),pi*((j+1)/6-.5)
        m.quad(bead(a,-1),bead(a,1),bead(b,1),bead(b,-1),24)
    return m


def belfry():
    m=Mesh()
    m.cap=.49
    for y,h,w,part in [(-2.5,.17,3.8,1),(-2.33,.13,3.46,25),(-2.20,.09,3.63,24),
                       (1.94,.15,3.29,25),(2.09,.10,3.52,24),(2.19,.13,3.39,23),
                       (2.32,.18,3.8,1)]:
        course(m,y,h,w,w,.045,part)
    for x in (-1.34,1.34):
        for z in (-1.34,1.34):
            m.box((x,-1.68,z),(.51,.90,.51),2,bevel=.029)
            course(m,-1.25,.13,.59,.59,.026,24,x,z)
            lathe(m,[(-1.12,.25),(-1.03,.264),(-.95,.198),(.65,.172),
                     (.7,.207),(.74,.202),(.87,.273)],1,12,x,z)
            lathe(m,[(.65,.17),(.69,.228),(.76,.228),(.8,.236)],23,12,x,z)
            course(m,.87,.12,.59,.59,.022,24,x,z)
    # Four open arcades, with a recessed arch soffit and raised archivolt.
    for k in range(4):
        u,v = ((1,0),(0,1),(-1,0),(0,-1))[k]
        def point(x,y,z):
            return (u*x-v*z,y,v*x+u*z)
        def arch(t,r,z):
            return point(cos(t)*r,.97+sin(t)*r*.8,z)
        for j in range(12):
            a,b = j*pi/12,(j+1)*pi/12
            m.quad(arch(a,1.05,1.12),arch(a,1.05,1.63),
                   arch(b,1.05,1.63),arch(b,1.05,1.12),25)
            for z in (1.12,1.62):
                pa,pb=arch(a,1.05,z),arch(b,1.05,z)
                face=(pa,point(1.59*cos(a),1.94,z),point(1.59*cos(b),1.94,z),pb)
                m.quad(*(face if z>1.5 else reversed(face)),2)
            for r,s,z,zz,part in [(1.05,1.09,1.63,1.69,23),(1.09,1.19,1.69,1.69,24),
                                  (1.19,1.21,1.69,1.625,2)]:
                m.quad(arch(a,r,z),arch(a,s,zz),arch(b,s,zz),arch(b,r,z),part)
        m.box(point(0,1.864,1.682),(.22,.25,.21),1,bevel=.014)
        roundel(m,point(0,1.866,1.80),.112,-k*pi/2,23,24,11)
        for s in (-1,1):
            m.box(point(s*1.335,1.455,1.38),(.51,.97,.51),2)
            roundel(m,point(s*1.32,1.61,1.644),.186,-k*pi/2,25,24,23,8)
            m.box(point(s*1.32,-1.7,1.597),(.31,.47,.04) if u else (.04,.47,.31),23)
            roundel(m,point(s*1.32,-1.7,1.62),.151,-k*pi/2,2,24,11)
        for j in range(-4,5):
            m.box(point(.36*j,2.241,1.723),(.195,.155,.158),24)
        m.box(point(0,-1.42,1.48),(2.34,.112,.21) if u else (.21,.112,2.34),1)
        for j in range(-3,4):
            x,_,z=point(j*.302,0,1.48)
            lathe(m,[(-2.11,.085),(-1.97,.052),(-1.84,.098),(-1.67,.04),
                     (-1.46,.068)],1,5,x,z)
    # Timber yoke and the vertical, pierced bell wheel on its axle.
    m.box((0,1.045,0),(.26,.28,2.66),27)
    m.box((0,.84,0),(1.43,.16,.23),7,bevel=.018)
    def wheel(t,r,z):
        return (r*cos(t),.855+r*sin(t),z)
    for i in range(28):
        a,b=i*pi/14,(i+1)*pi/14
        for r,s,z,w,part in [
                (.618,.618,.967,.887,7),(.618,.553,.887,.887,6),
                (.553,.553,.887,.967,7),(.553,.607,.967,.967,7),
                (.607,.618,.967,.967,11),(.136,.136,.883,.992,6),(.136,0,.992,.992,11)]:
            if s:
                m.quad(wheel(a,r,z),wheel(b,r,z),wheel(b,s,w),wheel(a,s,w),part)
            else:
                m.tri(wheel(a,r,z),wheel(b,r,z),wheel(a,s,w),part)
    for i in range(8):
        a=i*pi/4
        m.beam(wheel(a,.095,.927),wheel(a,.582,.927),.054,.061,7)
        # Bronze spoke shoes and the pin through each one.
        m.box(wheel(a,.492,.927),(.094,.084,.075),6,roll=a)
        m.box(wheel(a,.492,.967),(.034,.034,.016),11,roll=a+pi/4)
    m.box((0,.855,.556),(.146,.146,1.006),7)
    m.beam((-.62,.86,.927),(-.634,-2.11,.928),.029,.029,9)
    for s in (-1,1):
        # Diagonal king-post braces springing from the back columns.
        m.beam((1.34*s,.49,-1.34),(.067*s,1.123,-1.34),.094,.096,27)
        m.box((.551*s,.83,0),(.119,.202,.29),11)
    for side in (-1,1):
        m.beam((.437*side,.83,0),(.28*side,.47,0),.068,.094,7)
        m.beam((.61*side,.84,0),(1.34*side,1.47,0),.08,.127,27)
    lathe(m,[(-.50,.79),(-.45,.8),(-.31,.625),(-.25,.588),(-.126,.544),
             (.04,.51),(.43,.45),(.56,.29),(.58,.11),(.82,.10)],6,28)
    lathe(m,[(-.48,.8),(-.454,.825),(-.397,.8),(-.37,.698)],11,28)
    lathe(m,[(.303,.485),(.32,.5),(.398,.499),(.409,.45)],5,28)
    for y,r in ((-.276,.62),(-.21,.592),(.235,.488)):
        lathe(m,[(y-.019,r-.025),(y,r),(y+.014,r),(y+.028,r-.03)],11,24)
    for i in range(4):
        a=i*pi/2
        roundel(m,(.54*sin(a),.022,.54*cos(a)),.127,a,6,11,5)
    lathe(m,[(.44,0),(.295,.39),(-.34,.58),(-.5,.71),(-.5,.79)],15,20)
    lathe(m,[(-.8,0),(-.74,.119),(-.58,.124),(-.52,.05),(.47,.04)],7,10)
    return m


def spire():
    m=Mesh()
    m.cap=1.65
    # Low hipped plinth, octagonal brick drum and white corner strips.
    course(m,-3,.14,3.5,3.5,.05)
    lathe(m,[(-2.86,1.75),(-2.29,1.47),(-2.23,1.47)],2,8,angle=pi/8)
    for x in (-1.43,1.43):
        for z in (-1.43,1.43):
            # Carved corner pinnacles around the base of the lantern.
            course(m,-2.86,.25,.45,.45,.036,2,x,z)
            course(m,-2.61,.09,.5,.5,.024,1,x,z)
            lathe(m,[(-2.52,.19),(-2.46,.192),(-2.35,.098),(-2.29,.115),
                     (-2.21,.162),(-2.13,.143),(-2.025,.037),(-1.93,0)],24,10,x,z)
    lathe(m,[(-2.23,1.46),(-2.10,1.56),(-2,1.53),(-1.92,1.31)],24,8,angle=pi/8)
    lathe(m,[(-1.92,1.31),(-.32,1.31)],32,8,angle=pi/8)
    for i in range(8):
        a=pi/8+i*pi/4
        m.box((1.275*sin(a),-1.12,1.275*cos(a)),(.22,1.6,.19),24,yaw=a,bevel=.019)
        for y in (-1.845,-.418):
            m.box((1.291*sin(a),y,1.291*cos(a)),(.286,.159,.216),23,yaw=a,bevel=.014)
        a=i*pi/4
        m.box((1.212*sin(a),-1.12,1.212*cos(a)),(.65,1.29,.04),4,yaw=a)
        for y in (-1.76,-.48):
            m.box((1.24*sin(a),y,1.24*cos(a)),(.735,.078,.073),1,yaw=a)
        roundel(m,(1.248*sin(a),-1.121,1.248*cos(a)),.194,a,25,23,11,8)
    lathe(m,[(-.32,1.33),(-.27,1.42),(-.2,1.35),(-.09,1.48),
             (.04,1.51),(.135,1.35)],1,8,angle=pi/8)
    lathe(m,[(-.18,1.401),(-.16,1.51),(-.079,1.52),(-.06,1.475)],11,8,angle=pi/8)
    # Hammered metal sheets with convex lobes and standing seams. Varying
    # radius around the drum gives each sheet a separate grazing highlight.
    dome=[(.135,1.35),(.24,1.417),(.42,1.443),(.57,1.402),(.69,1.311),
          (.815,1.142),(.95,.816),(1.07,.558),(1.22,.363),(1.392,.251),
          (1.606,.172),(1.741,.16),(1.84,.17)]
    def sheet(j,y,r):
        a=j*pi/32
        d=r*(.974-.026*cos(16*a))
        return d*cos(a),y,d*sin(a)
    for i in range(64):
        for p,q in zip(dome,dome[1:]):
            m.quad(sheet(i,*p),sheet(i,*q),sheet(i+1,*q),sheet(i+1,*p),45,
                   uv=[(j*pi/32,h) for j,h in ((i,p[0]),(i,q[0]),(i+1,q[0]),(i+1,p[0]))])
    lathe(m,[(.135,1.35),(.185,1.427),(.254,1.443),(.267,1.4)],3,32)
    for i in range(8):
        a=pi/8+i*pi/4
        def seam(y,r): return r*.957*cos(a),y,r*.957*sin(a)
        for p,q in zip(dome,dome[1:]):
            m.beam(seam(*p),seam(*q),.039,.039,25)
    lathe(m,[(1.84,.18),(1.91,.26),(2,.161),(2.14,.145),(2.20,.06),
             (2.24,.14),(2.34,.19),(2.45,.13),(2.50,.025)],11,12)
    lathe(m,[(1.818,.163),(1.843,.212),(1.868,.216),(1.882,.226)],6,16)
    lathe(m,[(2.28,.15),(2.299,.188),(2.332,.196),(2.348,.176)],7,16)
    lathe(m,[(2.456,.06),(2.55,.041),(2.922,.026),(2.962,.053),(3.,0)],7,12)
    m.box((0,2.779,0),(.593,.044,.047),7)
    for x in (-.287,.287):
        lathe(m,[(2.711,0),(2.768,.061),(2.79,.061),(2.846,0)],11,8,x)
    for i in range(16):
        def halo(t):
            return (.142*cos(t),2.779+.142*sin(t),-.022)
        m.beam(halo(i*pi/8),halo((i+1)*pi/8),.015,.019,11)
    return m


def chimney():
    m=Mesh()
    m.cap=.54
    course(m,-1.05,.16,.80,.80,.045,33)
    lathe(m,[(-.89,.265),(-.71,.27),(-.66,.237),(.19,.23),
             (.27,.251),(.79,.387),(.85,.387)],32,28)
    # Two struck courses and a soot-dark lip break up the long clay shaft.
    for y,r,p in [(-.814,.31,4),(-.66,.27,33),(-.225,.253,4),(.18,.264,33),(.76,.4,4)]:
        lathe(m,[(y,r-.043),(y+.022,r),(y+.063,r),(y+.073,r-.035)],p)
    for i in range(8):
        t=i*pi/4
        def rib(y,r,w):
            return r*sin(t)+w*cos(t),y,r*cos(t)-w*sin(t)
        for side in (-1,1):
            pts=(rib(.284,.269,0),rib(.788,.396,0),
                 rib(.788,.37,.046*side),rib(.284,.239,.027*side))
            m.quad(*(pts if side<0 else reversed(pts)),4 if side>0 else 18)
    lathe(m,[(.85,.37),(.85,.262),(.49,.19),(.43,0)],15)
    for i in range(12):
        a=i*pi/6
        m.box((.33*sin(a),.93,.33*cos(a)),(.077,.165,.095),18,yaw=a,bevel=.009)
    lathe(m,[(.983,.32),(.99,.39),(1.002,.40),(1.032,.4),
             (1.048,.382),(1.05,.275),(1.,.275)],33,28)
    # Terra cotta slip at the vent and rolled, smoke-stained rim.
    lathe(m,[(.967,.363),(.976,.376),(.991,.376)],14,28)
    for i in range(8):
        a=i*pi/4
        roundel(m,(.242*sin(a),.081,.242*cos(a)),.059,a,4,18,23,4)
    return m


def roof():
    m=Mesh()
    m.cap=.12
    m.box((0,-.895,0),(7.94,.11,5.94),27,bevel=.022)
    for k in range(4):
        # Each side is generated in a frame facing the gutter.
        u,v=((1,0),(0,1),(-1,0),(0,-1))[k]
        def point(x,y,z):
            return u*x-v*z, y, v*x+u*z
        half,out,n=(4,3,42) if u else (3,4,32)
        left,right = point(-half,-.84,out),point(half,-.84,out)
        if u:
            m.quad(left,right,point(1,.84,0),point(-1,.84,0),14)
        else:
            m.tri(left,right,point(0,.84,1),14)
        m.quad(point(-half,-.913,out-.04),point(half,-.913,out-.04),right,left,33)
        # Small offsets and staggered warm ridges soften the roofline.
        for i in range(n):
            mid=(i+.5)*2*half/n-half
            run=min(2.992,half-abs(mid)-.044)
            slip=.012*(1+sin(7.4*i+k))
            lip=.072+.011*cos(18*i-k)
            def end(a,offset):
                return point(mid+.074*cos(a),-.838+lip*sin(a)+.56*offset,out-offset)
            ware=(14,14,32,18,14,14,4,14,14,32,14)[(i+3*k)%11]
            # Four strips per tile. Revolve smooth normals so the
            # cylindrical highlight is independent of the tessellation.
            rim=[]
            for j in range(5):
                a=pi*j/4
                lo,hi=end(a,slip),end(a,run)
                nx,ny,nz=cos(a),sin(a),.56*sin(a)
                normal=(u*nx-v*nz,ny,v*nx+u*nz)
                scale=sum(x*x for x in normal)**-.5
                m.normals[lo]=m.normals[hi]=tuple(x*scale for x in normal)
                if rim:
                    # Give one tile exactly one cylindrical UV span and
                    # align its transverse laps across all adjacent strips.
                    m.quad(rim[-1],last,hi,lo,ware,
                           uv=[((k-2)*.25/6.3,t*1.146)
                               for k,t in ((j-1,slip),(j-1,run),(j,run),(j,slip))])
                rim.append(lo)
                last=hi
            # Recessed dark throat behind each projecting barrel tile.
            inset=[(x+v*.011,y,z-u*.011) for x,y,z in rim]
            m.quad(*inset[:4],15)
            m.tri(inset[0],inset[3],inset[4],15)
        # Raised hip caps follow the exact slope of each diagonal.
        def hip(t,j):
            a=j*pi/6
            off=.078*cos(a)
            return point(half-.084-2.916*t-off,-.825+1.67*t+.094*sin(a),out-.084-2.916*t+off)
        for j in range(6):
            m.quad(hip(0,j),hip(1,j),hip(1,j+1),hip(0,j+1),32)
        # Tapered overlapping joints in the hip tiles.
        for i in range(10):
            for j in range(4):
                def collar(t,a):
                    x,y,z=hip(t,1.5*a)
                    return x,y+.016,z
                a=(i+.15)*.1
                m.quad(collar(a,j),collar(a+.014,j),collar(a+.014,j+1),collar(a,j+1),4)
    for i in range(7):
        x=-1.09+i*2.18/7.
        def ridge(a,dx,r):
            return x+dx,.837+r*sin(a),r*cos(a)
        for j in range(6):
            a,b=pi*j/6,pi*(j+1)/6
            m.quad(ridge(a,0,.113),ridge(a,.326,.10),ridge(b,.326,.10),ridge(b,0,.113),32)
        if i in (0,6):
            dx, r = (0,.113) if i==0 else (.326,.10)
            for j in range(6):
                m.tri(ridge(0,dx,0),ridge(pi*j/6,dx,r),ridge(pi*(j+1)/6,dx,r),4)
    return m


def jetty():
    m=Mesh()
    m.cap=.39
    # Cross-joists and diagonal braces, with exposed drift pins in each plank.
    for x in (-1.17,0,1.17):
        m.box((x,.133,0),(.138,.183,2.465),27,bevel=.016)
        for s in (-1,1):
            m.beam((x,-.39,s*.97),(x,.137,s*.31),.095,.115,10,bevel=.012)
    for s in (-1,1):
        m.box((0,.14,s*1.18),(2.96,.177,.103),10,bevel=.014)
        # Iron edge protectors with brass rivets, just below the deck.
        for x in (-.96,.96):
            m.box((x,.142,s*1.234),(.13,.194,.016),7,bevel=.004)
            for y in (.091,.199):
                m.box((x,y,s*1.243),(.036,.036,.006),11)
        # Green-black scuff at the waterline of the braces.
        m.beam((s*1.247,-.238,-.956),(s*1.247,.117,-.117),.082,.061,27)
        m.beam((s*1.247,-.238,.956),(s*1.247,.117,.117),.082,.061,27)
    for i in range(17):
        z=2.5*((i+.5)/17-.5)
        y=.3-.004*(i*i%3)
        length=(2.479 if abs(z)>.866 else 2.986)-.013*(i%3)
        course(m,y-.076,.076,length,.142,.016,9 if i%7==3 else 10,0,z)
        for x in (-1.144,1.144):
            lathe(m,[(y,.019),(y+.002,.015),(y+.002,0)],7,8,x,z)
        if i%3==1:
            x=length*(.5 if i%2 else -.5)
            m.tri((x,y+.001,z-.022),(x,y+.001,z-.012),
                  (.59*x,y+.001,z-.018),27)
    for x in (-1.373,1.373):
        for z in (-1.069,1.069):
            lathe(m,[(-.6,.119),(-.064,.124)],27,12,x,z)
            lathe(m,[(.018,.119),(.268,.126),(.29,.116),(.30,.100),(.30,0)],9,12,x,z)
            lathe(m,[(.268,.126),(.289,.118),(.3,.103),(.301,.075)],10,12,x,z)
            for i in range(3):
                y=.117+.032*i
                lathe(m,[(y,.12),(y+.014,.127),(y+.029,.12)],23 if i==1 else 2,12,x,z)
            lathe(m,[(-.078,.122),(-.055,.126),(.043,.126),(.046,.122)],7,12,x,z)
            for i in range(4):
                # Copper dogs fixed into the end grain at the top of each piling.
                t=pi*i/2
                lathe(m,[(.298,.011),(.302,.009),(.302,0)],6,6,x+.053*cos(t),z+.053*sin(t))
    return m


def mooring():
    m=Mesh()
    m.cap=.33
    lathe(m,[(-1.55,.098),(-1.09,.101),(-.914,.094)],27,12)
    lathe(m,[(-.914,.094),(-.722,.098)],31,12)
    # Paint is cut as helical strips on the timber, with no overlaid shells.
    def stripe(i,j):
        t=pi*i/6+j*pi/7.5
        p=.094*cos(t),-.725+j*1.97/27,.094*sin(t)
        m.normals[p]=(cos(t),0,sin(t))
        return p
    for i in range(12):
        for j in range(27):
            m.quad(stripe(i,j),stripe(i,j+1),stripe(i+1,j+1),stripe(i+1,j),
                   (31,20,20)[i%3] if (i//3)%2 else (23,24,24)[i%3],
                   uv=[(b*1.97/27,a*pi*.094/6) for a,b in ((i,j),(i,j+1),(i+1,j+1),(i+1,j))])
    # Turned bands separate the boot from the painted part of the stave.
    lathe(m,[(-.673,.094),(-.667,.101),(-.649,.101),(-.643,.094)],6,12)
    lathe(m,[(-.756,.094),(-.749,.105),(-.69,.105),(-.678,.094)],7,12)
    lathe(m,[(1.13,.094),(1.145,.102),(1.19,.102),(1.199,.094)],11,12)
    lathe(m,[(1.22,.094),(1.23,.11),(1.26,.11),(1.27,.097)],31,12)
    # Bronze collar and a turned, ribbed onion finial. The fillets
    # remain round up close when the player boards the adjoining canoe.
    lathe(m,[(1.27,.097),(1.286,.116),(1.305,.116),(1.318,.103),
             (1.329,.078),(1.334,.062),(1.349,.049)],11,24)
    lathe(m,[(1.331,.073),(1.339,.076),(1.346,.073),(1.349,.056)],7,24)
    for i in range(48):
        def top(k,y,r):
            a=k*pi/24
            d=r*(.948+.052*cos(8*a))
            return d*cos(a),y,d*sin(a)
        rings=[(1.349,.049),(1.37,.07),(1.40,.079),(1.43,.074),
               (1.45,.063),(1.482,.029),(1.501,.013)]
        for (y,r),(h,s) in zip(rings,rings[1:]):
            m.quad(top(i,y,r),top(i,h,s),top(i+1,h,s),top(i+1,y,r),11)
    lathe(m,[(1.501,.014),(1.509,.023),(1.524,.023),(1.538,.015),(1.55,0)],23,16)
    return m


def pieces():
    yield 'column','Istrian Column',column()
    yield 'cornice','Dentil Cornice',cornice()
    yield 'belfry','Campanile Belfry',belfry()
    yield 'spire','Copper Lantern',spire()
    yield 'chimney','Fired Clay Chimney',chimney()
    yield 'roof','Coppi Hip Roof',roof()
    yield 'jetty','Lagoon Landing',jetty()
    yield 'mooring','Gilt Mooring Pole',mooring()
