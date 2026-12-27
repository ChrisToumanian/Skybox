"""The sun court. Sandstone, indigo and enamel fittings for a desert observatory."""
from math import sin, cos, pi, tau

from venice_cafe import lathe, sweep
from starter_villa import Mesh, pad, pin


def hoop(m, p, r, gauge, part, tilt=0., yaw=0., steps=32):
    """A rolled band in the picture plane, tilted about its local X axis."""
    def point(t):
        x,y,z=r*cos(t),r*sin(t)*cos(tilt),r*sin(t)*sin(tilt)
        return p[0]+x*cos(yaw)+z*sin(yaw), p[1]+y, p[2]+z*cos(yaw)-x*sin(yaw)
    sweep(m,[point(k*tau/steps) for k in range(steps+1)],gauge,part,8)


def star(m,x,y,z,r,part):
    # Raised, folded eight-point rosette with individually lit facets.
    pts=[(x+cos(i*pi/8)*r*s,y+sin(i*pi/8)*r*s,z)
         for i in range(16) for s in (.56 if i%2 else 1.,)]
    for i,p in enumerate(pts):
        m.tri(pts[i-1],p,(x,y,z+.19*r),part)


def arch():
    m=Mesh()
    # Segmental archivolt. Individual tapered voussoirs turn into the soffit.
    def p(t,r,z):
        return (1.21*r*cos(t),.73*r*sin(t),z)
    for i in range(19):
        a,b=pi*i/19,pi*(i+1)/19
        top=1.31 if i==9 else 1.24
        depth=.258 if i==9 else .217
        for lo,hi,z,mat in ((1,1.05,.234,1),(1.05,1.197,depth,23 if i%2 else 2),
                            (1.197,top,.232,1)):
            # Build a tapered brick in the same corner order as Mesh.box.
            corners=[p(t,r,f) for f in (-z,z) for r in (lo,hi) for t in (b,a)]
            m._prism(corners,mat,.008)
    for sign in (-1,1):
        m.box((1.351*sign,.045,0),(.335,.115,.493),2,bevel=.019)
        m.box((1.351*sign,.128,0),(.355,.058,.514),1,bevel=.011)
    star(m,0,.837,.26,.088,11)
    # Glazed lozenges under the stone moulding. Lay them directly on
    # the flat front of each voussoir rather than floating a separate rail.
    for i in (2,4,6,8,10,12,14,16):
        a=pi*(i+.5)/19
        m.quad(p(a-.036,1.12,.218),p(a,1.064,.218),p(a+.036,1.12,.218),p(a,1.178,.218),31)
    return m




def trellis():
    m=Mesh()
    for s in (-1,1):
        m.box((s*.308,.646,0),(.083,1.292,.133),8,bevel=.012)
    for y in (.041,.645,1.251):
        m.box((0,y,0),(.63,.081,.13),8,bevel=.009)
    for y in (.341,.949):
        for i in range(8):
            a=pi*i/4
            x,v=.177*cos(a),y+.177*sin(a)
            for s in (-1,1):
                b=a+s*pi/4
                m.beam((x,v,.024),(.306*cos(b),y+.306*sin(b),.024),.019,.04,6)
            m.box((.235*cos(a),y+.235*sin(a),.016),(.164,.164,.04),
                  11 if i%2 else 10,roll=a+pi/4,bevel=.008)
        hoop(m,(0,y,.04),.139,.019,10,steps=16)
        star(m,0,y,.057,.151,11)
    for x in (-.308,.308):
        for y in (.041,.645,1.251):
            pin(m,(x,y,.065),(0,0,1),.017)
    return m


def valance():
    m=Mesh()
    # Shallow catenary awning with scalloped hems and rolled brass edging.
    for i in range(12):
        x=(i-6)*.2
        mat=40 if i%2 else 21
        def pt(u,t):
            return x+u*.2,.77-.45*t-.131*sin(pi*t)+.014*sin(pi*u),t*1.05
        for j in range(5):
            for k in range(2):
                a,b=j/5,(j+1)/5
                u,v=k/2,(k+1)/2
                m.quad(pt(u,a),pt(u,b),pt(v,b),pt(v,a),mat,
                       uv=[(x+.2*r,t*1.17) for r,t in ((u,a),(u,b),(v,b),(v,a))])
        trim=[(x+j*.025,.147-.088*sin(j*pi/8),1.05+.018*sin(j*pi/8)) for j in range(9)]
        for j in range(8):
            panel=(pt(j/8,1),trim[j],trim[j+1],pt((j+1)/8,1))
            m.quad(*panel,mat,uv=[(px,.32-py) for px,py,_ in panel])
        sweep(m,trim,.011,11)
    for s in (-1,1):
        m.beam((s*1.15,0,.01),(s*1.15,.31,1.05),.033,.031,7,.005)
        m.box((s*1.15,.375,0),(.081,.75,.079),9,bevel=.012)
    sweep(m,[(-1.26,.305,1.045),(1.26,.305,1.045)],.03,11,10,True)
    return m


def flag():
    m=Mesh()
    m.profile(0,0,[(0,0),(0,.164),(.08,.164),(.129,.107),(.24,.072),
                   (2.43,.029),(2.46,.057),(2.51,.059),(2.54,0)],9)
    m.profile(0,0,[(2.51,.036),(2.571,.063),(2.614,.068),(2.72,0)],11,16,True)
    for y in (1.63,2.36):
        m.profile(0,0,[(y,.034),(y+.01,.057),(y+.069,.052),(y+.077,.033)],11)
    rows=[0,.073,.41,.5,.59,.927,1]
    def cloth(t,u):
        return (.021+t*(1.88-.55*(1-abs(2*u-1))),
                2.418-.748*u-.196*t+.05*sin(7*t)*t,
                t*.24*sin(8*t+.51*u)+.032*sin(pi*u))
    for j in range(20):
        for k,(u,v) in enumerate(zip(rows,rows[1:])):
            a,b=j/20,(j+1)/20
            m.quad(cloth(a,u),cloth(a,v),cloth(b,v),cloth(b,u),
                   (40,21,40,40,21,40)[k] if j!=2 else 22,
                   uv=[(r*1.88,s*.748) for r,s in ((a,u),(a,v),(b,v),(b,u))])
    lathe(m,[(.072,.16),(.081,.164),(.099,.144),(.102,.142)],11,20)
    return m


def telescope():
    m=Mesh()
    for i in range(3):
        c,s=cos(tau*i/3),sin(tau*i/3)
        a,b=(.48*c,.04,.48*s),(.077*c,1.22,.077*s)
        m.beam(a,b,.073,.067,9,.009)
        m.profile(a[0],a[2],[(0,0),(0,.062),(.064,.053),(.082,.042),(.082,0)],11,10)
        sweep(m,[(.333*c,.46,.333*s),(0,.61,0)],.014,11)
    m.profile(0,0,[(1.13,0),(1.13,.156),(1.216,.156),(1.26,.09),
                   (1.285,.059),(1.472,.052)],11)
    def p(t):
        return 0,1.468+.24*t,t
    for a,b,r,part in ((-.61,-.39,.045,7),(-.479,-.25,.062,11),(-.27,.542,.094,10),
                      (.49,.685,.119,11),(.685,.694,.098,31),(-.625,-.58,.053,11),
                      (-.258,-.223,.106,11),(.238,.27,.111,11),(-.063,.063,.12,7)):
        sweep(m,[p(a),p(b)],r,part,24,True)
    # Stepped lens ferrules and a knurled focus wheel on the side of
    # the slide. The eyepiece keeps its original clearance to the mount.
    for z,r in ((-.424,.066),(-.292,.066),(.532,.123),(.641,.123)):
        sweep(m,[p(z-.011),p(z-.008),p(z+.008),p(z+.011)],[r-.006,r,r,r-.006],9,24)
    for side in (-1,1):
        sweep(m,[(x*side,1.468,0) for x in (.084,.131,.135,.147)],
              [.047,.047,.061,.059],11,16,True)
        pin(m,(.149*side,1.468,0),(side,0,0),.025)
    for z in (-.19,-.129,.145,.205):
        sweep(m,[p(z-.004),p(z+.004)],.096,11,20)
    sweep(m,[p(.685),p(.692)],[.108,.104],7,24)
    return m


def sphere():
    m=Mesh()
    m.profile(0,0,[(0,0),(0,.282),(.073,.273),(.107,.189),(.164,.168),(.218,.072),
                   (.53,.061),(.608,.14),(.652,.14),(.672,0)],3,24)
    center=(0,1.085,0)
    hoop(m,center,.453,.03,11)
    hoop(m,center,.42,.018,11,0,pi/2)
    hoop(m,center,.493,.023,11,pi/2)
    hoop(m,center,.39,.025,31,1.17,.6)
    for s in (-1,1):
        hoop(m,(0,1.085+s*.209,0),.316,.011,11,pi/2)
    m.profile(0,0,[(.966,0),(1,.087),(1.085,.121),(1.17,.087),(1.204,0)],22,20,True)
    sweep(m,[(0,.59,0),(0,1.657,0)],.016,11)
    for i in range(24):
        a=i*tau/24
        m.box((.491*cos(a),1.087,.491*sin(a)),(.089 if i%3==0 else .061,.021,.018),7,yaw=-a)
    return m


def agave():
    m=Mesh()
    m.profile(0,0,[(0,0),(0,.2),(.065,.22),(.13,.347),(.25,.393),(.328,.404),
                   (.359,.393),(.36,.361),(.247,.355),(.229,0)],31,24,True)
    for y,r in ((.245,.394),(.307,.406),(.376,.403)):
        m.profile(0,0,[(y-.012,r-.012),(y-.008,r+.01),(y+.008,r+.01),(y+.012,r-.012)],11,24)
    m.profile(0,0,[(.314,.362),(.32,0)],15,24)
    # Leaves fold across the central keel and curl towards the tips.
    for i in range(32):
        a=i*2.39996
        fall=i/32
        reach=.109+fall*.58+.07*sin(11*a)
        height=1.024-.674*fall+.08*cos(9*a)
        def point(t,u):
            r=.044+reach*t**1.45
            width=.093*(.4+sin(pi*t)**.7)*(1-t**5)
            p=a+.267*t
            return (r*cos(p)-width*u*sin(p),
                    .27+t*height+.152*sin(pi*t)+abs(u)*width*.32,
                    r*sin(p)+width*u*cos(p))
        for j in range(6):
            a0,a1=j/6,(j+1)/6
            for u,v in ((-1,0),(0,1)):
                m.quad(point(a0,u),point(a0,v),point(a1,v),point(a1,u),
                       (13,31,13,30,31,13)[i%6])
    return m


def urn():
    m=Mesh()
    m.profile(0,0,[(0,0),(0,.185),(.06,.195),(.081,.156),(.183,.239),
                   (.518,.337),(.67,.348),(.816,.311),(.944,.182),(.993,.145),
                   (1.099,.154),(1.124,.188),(1.178,.184),(1.19,.14),
                   (1.077,.121),(.939,.127),(.88,.229),(.86,0)],32,56,True)
    for y,r,d,mat in ((.581,.35,.017,24),(.655,.355,.045,31),(.735,.344,.014,24),
                      (1.148,.188,.024,31)):
        m.profile(0,0,[(y-d,r-.009),(y-d,r),(y+d,r),(y+d,r-.009)],mat,56)
    for s in (-1,1):
        # A pulled strap, pinched at the crown and pressed into the clay at
        # both roots. Cubic spans share a tangent at the outside of the bend.
        points, gauges = [], []
        for i in range(21):
            t = i/10
            if i<=10:
                knots = ((.135,1.064),(.206,1.08),(.339,1.076),(.339,.967))
            else:
                t -= 1
                knots = ((.339,.967),(.339,.899),(.282,.873),(.236,.858))
            q = 1-t
            x,y = (sum(a*b for a,b in zip(column,(q**3,3*t*q*q,3*q*t*t,t**3))) for column in zip(*knots))
            points.append((s*x,y,0))
            gauges.append(.026+.011*((i-10)/10)**2)
        # Stay inside the handle clearance recorded by existing worlds.
        gauges[10]=.02619074
        sweep(m,points,gauges,32,12)
    lathe(m,[(.061,.19),(.071,.19),(.078,.159)],31,56)
    lathe(m,[(.977,.165),(.983,.166),(.991,.151)],11,56)
    # Brush diamonds on the central band, inset from the handles.
    for i in range(28):
        a=(i+.5)*tau/28
        def at(j,y):
            t=a+j*tau/28
            r=.355*cos(pi/56)/cos((abs(j)-.25)*tau/28)+.00047
            return r*cos(t),.655+y,r*sin(t)
        m.tri(at(-.36,0),at(0,.034),at(0,-.034),24 if i%2 else 11)
        m.tri(at(0,.034),at(.36,0),at(0,-.034),24 if i%2 else 11)
    return m


def divan():
    m=Mesh()
    for x in (-.903,.903):
        for z in (-.31,.31):
            lathe(m,[(0,0),(0,.069),(.018,.069),(.059,.044),(.078,.045),
                     (.104,.065),(.215,.078)],9,12,x,z)
            lathe(m,[(.072,.048),(.079,.055),(.09,.055),(.098,.06)],11,12,x,z)
    m.box((0,.205,0),(2.19,.165,.926),9,bevel=.035)
    m.box((0,.23,0),(2.201,.021,.94),11,bevel=.007)
    m.box((0,.525,-.395),(2.16,.629,.144),10,tilt=-.16,bevel=.048)
    # Dark shadow line under the brass fillet and repeated diamond
    # inlay on the front rail. Leave the hidden tenons unmodelled.
    m.box((0,.17,.457),(2.023,.057,.019),10,bevel=.007)
    for j in range(-7,8):
        x=j*.13
        m.quad((x-.044,.17,.469),(x,.153,.469),(x+.044,.17,.469),
               (x,.187,.469),11 if j%2 else 31)
    for s in (-1,1):
        m.box((s*1.028,.382,.03),(.125,.341,.828),9,bevel=.024)
        m.box((s*1.028,.544,.025),(.139,.037,.859),10,bevel=.012)
        m.box((s*1.028,.394,.44),(.076,.207,.021),10,bevel=.009)
        for height in (.319,.469):
            pin(m,(s*1.028,height,.447),(0,0,1),.014)
        pad(m,(s*.48,.389,.038),(.956,.221,.814),40,welt=21)
        # Keep the piping level with the original 941.53 mm back.
        pad(m,(s*.48,.679709,-.218),(.953,.246,.51),21,tilt=pi/2-.23,welt=40)
        pad(m,(s*.708,.675,.038),(.423,.229,.423),20,
            tilt=pi/2-.35,roll=-s*.194,welt=26)
        star(m,s*.71,.683,.166,.105,40)
        pin(m,(s*.71,.684,.181),(0,0,1),.015)
    return m


def carpet():
    m=Mesh()
    m.box((0,.012,0),(2.96,.024,1.954),21,bevel=.008)
    # Inlaid stepped diamonds and a continuous indigo border.
    def lozenge(x,z,w,h,y,mat):
        m.quad((x-w,y,z),(x,y,z+h),(x+w,y,z),(x,y,z-h),mat)
    for k in (-1,0,1):
        for n,mat in enumerate((40,34,20,40,21)):
            lozenge(k*.8,0,.395-.068*n,.652-.116*n,.026+.001*n,mat)
    for s in (-1,1):
        m.box((0,.022,.815*s),(2.81,.009,.164),34)
        m.box((1.326*s,.022,0),(.164,.009,1.641),34)
        for i in range(-7,8):
            lozenge(.172*i,.815*s,.072,.055,.029,40 if i%2 else 37)
        for i in range(-4,5):
            lozenge(1.326*s,.161*i,.059,.058,.029,37 if i%2 else 40)
        for i in range(-19,20):
            m.box((1.529*s,.009,i*.049),(.108,.014,.024),40,yaw=.081*sin(i))
    return m


def tray():
    m=Mesh()
    # Splayed carved legs and a rolled rim around a removable brass tray.
    for i in range(6):
        t=i*tau/6
        p=(.359*cos(t),.008,.359*sin(t))
        m.beam(p,(.326*cos(t),.47,.326*sin(t)),.052,.052,9,.008)
        pin(m,(.369*cos(t),.13,.369*sin(t)),(cos(t),0,sin(t)),.014)
        sweep(m,[(r*cos(t),y,r*sin(t)) for y,r in ((.03,.357),(.067,.354))],.038,11,8)
    m.profile(0,0,[(.112,.355),(.147,.355),(.147,.316),(.112,.316),(.112,.355)],9,18)
    m.profile(0,0,[(.397,0),(.397,.396),(.434,.41),(.459,.393),(.463,0)],10,24)
    m.profile(0,0,[(.46,0),(.46,.405),(.494,.465),(.523,.465),(.526,.449),
                   (.482,.41),(.482,0)],11,32)
    # A lidded hammered coffee pot with a curved spout.
    m.profile(-.11,-.078,[(.48,.069),(.527,.116),(.596,.124),(.681,.083),
                         (.764,.063),(.78,.094),(.837,.035),(.889,0)],11,18,True)
    sweep(m,[(-.175,.654,-.078),(-.273,.711,-.078),(-.313,.806,-.078)],
          [.046,.027,.018],11,10,True)
    hoop(m,(-.001,.674,-.078),.071,.011,9,steps=16)
    lathe(m,[(.749,.072),(.76,.074),(.768,.069)],9,18,-.11,-.078)
    lathe(m,[(.819,.064),(.829,.058),(.832,.039)],9,18,-.11,-.078)
    for x,z in ((.207,.071),(.028,.234),(.142,-.205)):
        lathe(m,[(.482,.048),(.502,.057),(.562,.068),(.569,.062),(.552,.061)],24,16,x,z)
        lathe(m,[(.555,.063),(.555,0)],27,16,x,z)
        lathe(m,[(.543,.065),(.549,.067),(.56,.068)],31,16,x,z)
        lathe(m,[(.483,.046),(.49,.073),(.498,.084),(.501,.079),(.49,.054)],11,16,x,z)
    return m


def lamp():
    m=Mesh()
    # Freestanding pierced brasswork over a core of warm diffusing glass.
    m.profile(0,0,[(0,0),(0,.198),(.064,.2),(.087,.167),(.143,.192),
                   (.172,.158),(.176,0)],11,12)
    m.profile(0,0,[(.147,.159),(.538,.159)],35,12)
    m.profile(0,0,[(.51,.185),(.567,.2),(.594,.189),(.614,.149),(.692,.111),
                   (.768,.036),(.794,.043),(.836,0)],11,12)
    for i in range(12):
        t=i*tau/12
        x,z=.172*cos(t),.172*sin(t)
        m.box((x,.338,z),(.025,.385,.025),7,yaw=-t,bevel=.006)
        for s in (-1,1):
            a=t+s*pi/12
            m.beam((x,.337,z),(.174*cos(a),.476,.174*sin(a)),.012,.012,11)
            m.beam((x,.337,z),(.174*cos(a),.21,.174*sin(a)),.012,.012,11)
    hoop(m,(0,.871,0),.078,.011,7,steps=20)
    for i in range(12):
        a=i*tau/12
        pin(m,(.181*cos(a),.337,.181*sin(a)),(cos(a),0,sin(a)),.012)
    lathe(m,[(.724,.082),(.734,.084),(.745,.063)],7,18)
    lathe(m,[(.043,.199),(.054,.199)],9,12)
    return m


def fountain():
    m=Mesh()
    m.profile(0,0,[(0,0),(0,.682),(.082,.682),(.108,.602),(.198,.589),
                   (.242,.644),(.302,.637),(.327,.591),(.327,.522),(.147,.452),
                   (.146,0)],2,12)
    m.profile(0,0,[(.121,.618),(.197,.611)],31,12)
    m.profile(0,0,[(.284,.514),(.284,0)],36,36)
    m.profile(0,0,[(.251,.143),(.342,.155),(.41,.078),(.618,.077),
                   (.677,.162),(.741,.309),(.806,.336),(.835,.313),
                   (.836,.273),(.781,.243),(.78,0)],31,24,True)
    m.profile(0,0,[(.812,.277),(.812,0)],36,24)
    m.profile(0,0,[(.792,.11),(.886,.047),(.916,.069),(.991,0)],11,18,True)
    for i in range(6):
        a=i*tau/6
        sweep(m,[((.255+.218*t)*cos(a),.821+.116*t-.665*t*t,(.255+.218*t)*sin(a))
                 for j in range(10) for t in [j/9]],.009,36)
        # Small rings of disturbed water receive the six arcs.
        for r,y in ((.03,.288),(.058,.286)):
            lathe(m,[(y,r-.004),(y+.002,r),(y,r+.004)],36,12,.441*cos(a),.441*sin(a))
    return m


def pieces():
    from entrances import model
    yield 'arch','Sandstone Arch','architecture',arch()
    yield 'gate','Caravan Door','door',model('desert.gate')
    yield 'trellis','Star Screen','architecture',trellis()
    yield 'valance','Oasis Awning','parasol',valance()
    yield 'flag','Dune Pennant','decor',flag()
    yield 'telescope','Brass Spyglass','decor',telescope()
    yield 'sphere','Armillary','decor',sphere()
    yield 'agave','Agave Bowl','planter',agave()
    yield 'urn','Water Amphora','decor',urn()
    yield 'divan','Oasis Divan','decor',divan()
    yield 'carpet','Kilim Rug','decor',carpet()
    yield 'tray','Tea Table','decor',tray()
    yield 'lamp','Pierced Lantern','decor',lamp()
    yield 'fountain','Courtyard Basin','decor',fountain()


descriptions = {
    'arch': 'A segmented sandstone arch with a carved sunburst keystone and pale limestone trim.',
    'gate': 'Twin enamel doors with raised star motifs, studded rails and brass ring handles.',
    'trellis': 'An open timber screen with interlocking stars for shuttered windows or shaded courtyards.',
    'valance': 'Striped canvas hangs over slim iron brackets with a scalloped, gold-trimmed edge.',
    'flag': 'A forked crimson pennant on a tapered pole with a turned brass finial.',
    'telescope': 'A brass and hardwood telescope on a braced three-legged field stand.',
    'sphere': 'An armillary sphere traces the path of the sun in brass and turquoise hoops.',
    'agave': 'A rosette of blue-green agave leaves in a low glazed bowl with brass bands.',
    'urn': 'A tall terracotta water jar with loop handles and painted turquoise stripes.',
    'divan': 'A low timber divan with linen seat cushions and embroidered turquoise pillows.',
    'carpet': 'A fringed crimson rug with a stepped diamond pattern and indigo borders.',
    'tray': 'A carved tea table with a rolled brass tray, a lidded pot and three cups.',
    'lamp': 'A warm lantern with pierced metalwork, a tapered cap and a hanging ring.',
    'fountain': 'A fluted turquoise fountain spills six slender streams into a cut stone basin.',
}


def layout(put):
    # The arch modules clear a walking player, even across the narrow last bay.
    for x,span in ((-4.13,3.02),(-1.11,3.02),(1.91,3.02),(4.53,2.22)):
        scale=span/3.02
        put('arch',x,3.04-.96*scale,3.416,0,scale)
    put('gate',-1.11,0.,-.42)
    for x in (-4.14,1.86):
        put('divan',x,.003,1.76,-.09 if x<0 else .09,.94)
        put('agave',x-1.15,.003,2.77,0,.67)
        put('urn',x+1.03,.003,2.59,.44,.63)
    put('carpet',-1.11,.004,1.88,pi/2,.86)
    put('fountain',4.52,.002,1.86)
    put('agave',5.38,.003,.37)
    put('urn',3.63,.003,2.43,.6,.86)
    # The roof deck faces the valley. Keep an open aisle to the stair landing.
    y=3.425
    for x in (-4.19,-1.77):
        put('valance',x,5.15,1.968)
    put('carpet',-3.01,y+.002,-.39)
    put('divan',-3.18,y,-1.857,.065,1.09)
    put('divan',-4.72,y,-.224,pi/2,.864)
    put('tray',-3.035,y+.032,-.518,.372,1.08)
    put('lamp',-1.671,y,-.974,0,.779)
    put('agave',-1.071,y,-2.09)
    put('urn',-4.86,y,1.006,-.45)
    put('urn',-4.405,y,1.323,.36,.54)
    put('agave',-5.133,y,2.761)
    put('fountain',-.016,y,.09)
    put('telescope',-1.576,y,2.509,-.51)
    put('sphere',.594,y,2.337)
    for x in (2.2,3.35,4.5):
        put('trellis',x,4.51,1.965)
    for z in (-1.39,.68):
        put('trellis',5.448,4.44,z,pi/2,1.18)
    for x in (1.919,4.916):
        put('agave',x,y,2.453,0,.813)
    for x in (-5.37,-.543,2.151,5.521):
        put('lamp',x,3.935,3.561,0,.617)
    # The pennant pivot is inset from its cloth's bounding-box center.
    put('flag',4.435,9.427,1.184,-.212,1.19)
    put('telescope',4.202,6.725,.781,.686)
    put('valance',3.338,7.957,2.14,0,1.255)
    put('valance',5.732,7.957,-.278,pi/2,1.255)
