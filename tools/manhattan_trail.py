"""Trail 4x4. Y-up, nose along +Z and driver at +X. Dimensions in metres."""
from math import copysign, cos, sin, tau

from manhattan_street import (
    Mesh, TYRE, HEAD, TAIL, GLASS, CHROME, WHITE, SAGE, ONYX, NAVY, AMBER, HIDE, SADDLE,
    _disc, _end, _face, _rolling, _round_section, _section, _side, _skin,
)
from venice_mesh import cross, sub, unit


def _tube(m, a, b, radius, finish, sides=8):
    """Open-ended tube with continuous normals. Ends fit inside the joints."""
    axis = unit(sub(b, a))
    u = unit(cross(axis, (0, 0, 1) if abs(axis[2]) < .93 else (0, 1, 0)))
    v = cross(axis, u)
    stations = []
    for j in range(sides):
        t = tau*j/sides
        n = tuple(x*cos(t)+y*sin(t) for x, y in zip(u, v))
        pair = [tuple(x+radius*y for x, y in zip(p, n)) for p in (a, b)]
        for p in pair:
            m.normals[p] = n
        stations.append(pair)
    for j, (a, b) in enumerate(stations):
        c, d = stations[j-1]
        m.quad(c, a, b, d, finish)


def _wheel(m, point, normal):
    """Shoulder lugs, recessed machined rim and six contrasting spokes.

    The same radial section is used by the spare and the four driven wheels.
    Local Z is the outward normal, zero on the face of the tyre.
    """
    count = 32

    def polar(t, r, d):
        return point(r*cos(t), r*sin(t), d)

    def profile(stations, n=count):
        outer = []
        for r, depth, paint in stations:
            ring = [polar(i*tau/n, r, depth) for i in range(n)]
            if outer:
                for i, p in enumerate(ring):
                    _face(m, paint, sub(polar((i-.5)*tau/n, .4, .05), point(0, 0, -.25)),
                          outer[i-1], outer[i], p, ring[i-1])
            outer = ring

    profile(((.349,-.259,TYRE), (.392,-.224,TYRE), (.392,-.056,TYRE),
             (.374,-.022,TYRE), (.358,-.009,TYRE), (.291,.002,TYRE),
             (.248,-.002,TYRE), (.218,-.024,TYRE), (.215,-.003,CHROME),
             (.203,.001,CHROME), (.193,-.014,CHROME)))
    for r, d, finish, n in ((.195,-.043,TYRE,24), (.351,-.258,TYRE,16),
                             (.159,-.038,ONYX,20),
                             (.073,.008,CHROME,12), (.043,.012,ONYX,10)):
        _disc(m, lambda u, v: point(u,v,d), r, finish,
              normal if d>-.2 else tuple(-x for x in normal), n)
    for j in range(6):
        t = j*tau/6
        for s in (-1,1):
            _face(m, CHROME, normal, polar(t,.068,.009), polar(t+s*.39,.061,.004),
                  polar(t+s*.188,.203,-.013), polar(t,.206,-.005))
        _face(m, TYRE, normal, *(polar(t+dt,r,.013) for dt,r in
                                 ((-.125,.056),(0,.047),(.125,.056),(0,.067))))
        for angle in (t,t+tau/12):
            _disc(m,lambda u,v:point(.209*cos(angle)+u,.209*sin(angle)+v,.003),
                  .006,TYRE,normal,6)
    # Raised chevron tread rolls past the outer sidewall. Each lug drops
    # back towards the shoulder and disappears into the tyre casing.
    for j in range(count):
        t = j*tau/count+.05
        l = polar(t-.05,.407,-.07)
        r = polar(t+.079,.407,-.07)
        a = polar(t-.074,.34,-.004)
        b = polar(t+.041,.34,-.004)
        n = sub(polar(t,1.,0.), point(0,0,0))
        mid = polar(t-.011,.401,-.15)
        _face(m,TYRE,n,a,l,r,b)
        _face(m,TYRE,n,l,mid,polar(t+.116,.401,-.15),r)
        _face(m,TYRE,n,mid,polar(t-.05,.395,-.238),polar(t+.079,.395,-.238),
              polar(t+.116,.401,-.15))
        _face(m,TYRE,n,r,polar(t+.078,.387,-.065),b)


def _wing(m, s, z):
    """Roll a formed wheel flare back over the tyre to meet the shoulder."""
    prev = None
    steps = 22
    for i in range(steps+1):
        angle = (i/steps-.5)*3.39
        y, dz = cos(angle), sin(angle)
        def p(x, radius):
            return s*x, .407+y*radius, z+dz*radius
        strip = (p(.864,.341), p(.864,.44), p(1.037,.44), p(1.044,.489),
                 p(1.012,.523), p(.806,.542))
        if prev:
            for k, paint in enumerate((TYRE,TYRE,TYRE,ONYX,SAGE)):
                _face(m,paint,(s*.42,y,dz),prev[k],strip[k],strip[k+1],prev[k+1])
        if i in (0,steps):
            _face(m,TYRE,(0,-1,0),strip[1],strip[2],strip[3],strip[5])
        prev = strip


def _body(m):
    # A solid frame with a genuinely open door aperture on either side.
    _skin(m, [(_section(.227,.684,-1.788,1.928), TYRE),
              (_section(.341,.739,-1.849,1.954), TYRE),
              (_section(.442,.752,-1.844,1.955), ONYX)], floor=True)
    # The rear tub returns along the inside of the cabin. A separate
    # top pad shades the cargo compartment behind the bucket seats.
    for tail, nose in ((-1.867,-.534),(.628,1.995)):
        def ring(y,w,back=0.,front=0.):
            return _round_section(y,w,tail+back,nose-front,.092,.095)
        _skin(m,[(ring(.33,.82),TYRE), (ring(.436,.842),SAGE),
                 (ring(.622,.841),SAGE), (ring(1.026,.858),SAGE),
                 (ring(1.074,.852,.004,.004),SAGE),
                 (ring(1.109,.815,.019,.019),SAGE)],roof=False)
        if tail<0:
            _skin(m,[(ring(1.109,.815,.019,.019),SAGE),
                     (ring(1.109,.742,.235,.067),SAGE),
                     (ring(1.08,.721,.253,.082),TYRE),
                     (ring(.434,.721,.253,.082),TYRE)])
            _skin(m,[(_section(1.096,.759,-1.824,-1.39,.052,.041),TYRE),
                     (_section(1.167,.743,-1.802,-1.405,.045,.047),HIDE),
                     (_section(1.193,.7,-1.787,-1.421,.046,.047),SADDLE)])
            for s in (-1,1):
                m.box((s*.465,1.185,-1.6),(.057,.033,.392),TYRE)
                m.box((s*.465,1.206,-1.672),(.074,.013,.081),CHROME)
        else:
            _skin(m,[(ring(1.109,.815,.019,.019),SAGE),
                     (ring(1.117,.696,.083,.067),SAGE)])
    # Tapered hood with a pressed-in power bulge and inset cooling vents.
    for x in (-.704,.704):
        m.box((x,1.117,1.376),(.012,.004,.98),TYRE)
    _skin(m,[(_round_section(1.116,.552,.921,1.893,.112,.167),SAGE),
             (_round_section(1.155,.475,.972,1.787,.135,.156),SAGE),
             (_round_section(1.166,.391,1.012,1.679,.119,.147),SAGE)])
    for s in (-1,1):
        for i in range(5):
            m.box((s*.303,1.167,1.08+.045*i),(.154,.006,.02),TYRE)
        m.box((s*.637,1.132,.957),(.094,.028,.199),ONYX)
        m.box((s*.637,1.148,.918),(.102,.023,.043),CHROME)
        for y,thick,paint in ((1.044,.115,TYRE),(1.053,.077,CHROME)):
            m.box((s*(.854+.004*(paint==CHROME)),y,1.664),(.024,thick,.068),paint)
        for z in (-1.244,1.339):
            _wing(m,s,z)
        # Deep rocker sill, steps with ribs and aluminium tread edging.
        m.box((s*.777,.39,.033),(.124,.109,1.493),SAGE)
        m.box((s*.901,.334,.041),(.229,.077,1.46),TYRE,bevel=.019)
        _tube(m,(s*.999,.291,-.546),(s*.999,.291,.622),.027,ONYX,10)
        for z in (-.549,.625):
            _tube(m,(s*.999,.291,z),(s*.769,.29,z),.027,ONYX,8)
        _side(m,s*1.016,.041,.346,1.27,.013,CHROME)
        for j in range(6):
            m.box((s*.937,.374,-.36+.16*j),(.12,.009,.052),ONYX)
        _side(m,s*.852,1.807,.727,.128,.055,AMBER)


def _door(m,s):
    start = len(m.faces)
    # Side skins have their own thickness, a dark gasket and a saddle pad.
    def section(y,w,back,front,span):
        return tuple((s*w+x,y,z) for x,y,z in _section(y,span,back,front,.017,.046))
    _skin(m,[(section(.441,.792,-.517,.612,.052),TYRE),
             (section(.486,.795,-.526,.62,.053),SAGE),
             (section(.611,.797,-.526,.62,.054),SAGE),
             (section(.634,.804,-.526,.62,.056),SAGE),
             (section(.94,.806,-.526,.62,.057),SAGE),
             (section(.962,.802,-.526,.62,.056),SAGE),
             (section(1.05,.795,-.525,.62,.058),SAGE),
             (section(1.08,.791,-.51,.604,.052),SAGE),
             (section(1.093,.788,-.506,.599,.05),TYRE)],floor=True)
    m.box((s*.726,.819,.036),(.058,.382,.997),HIDE,bevel=.026)
    m.box((s*.676,.867,-.027),(.111,.07,.39),SADDLE)
    _side(m,s*.864,.052,.672,1.033,.019,WHITE)
    _side(m,s*.864,.052,.703,1.033,.014,AMBER)
    _side(m,s*.858,.044,.552,1.004,.061,TYRE)
    _side(m,s*.859,.044,.573,.975,.009,CHROME)
    m.box((s*.868,.946,-.337),(.026,.088,.226),TYRE,bevel=.01)
    m.box((s*.894,.959,-.337),(.036,.032,.207),CHROME,bevel=.009)
    for y in (.574,.924):
        m.box((s*.865,y,.564),(.027,.058,.105),ONYX)
        for bolt in (.535,.576):
            _disc(m,lambda u,v:(s*.88,y+v,bolt+u),.009,CHROME,(s,0,0),6)
    # The shell is centred on both axes. Leave the body-side hinge pins
    # and cowl-mounted mirrors fixed when either door swings out.
    seat = 0 if s>0 else 1
    for face,_ in m.faces[start:]:
        m.uvs[face] = ((20.+6*seat+.876,.63),)*len(face)
    for y in (.574,.924):
        m.box((s*.862,y,.689),(.032,.058,.123),ONYX)
        for bolt in (.672,.718):
            _disc(m,lambda u,v:(s*.88,y+v,bolt+u),.009,CHROME,(s,0,0),6)
        m.profile(s*.876,.63,[(y-.044,.023),(y+.044,.023)],CHROME,8,turned=True)


def _bumper(m, s):
    def edge(y,w):
        return _section(y,w,1.897,2.129,.135,.079) if s>0 else _section(y,w,-2.025,-1.79,.135,.08)
    _skin(m,[(edge(.337,.871),TYRE),(edge(.378,.933),TYRE),
             (edge(.501,.937),TYRE),(edge(.537,.89),ONYX)],floor=True)
    for side in (-1,1):
        m.box((side*.437,.423,2.12 if s>0 else -2.016),(.091,.166,.08),ONYX,bevel=.013)
        _end(m,2.16 if s>0 else -2.057,side*.437,.433,.047,.036,CHROME)


def _front(m):
    _bumper(m,1)
    # Narrow rolled grille surround, recessed fin pockets and a cross brace.
    def frame(z,w,h,corner):
        return tuple((x,.826+y,z) for x,_,y in _section(0,w,-h,h,corner,corner))
    prev = None
    for z,w,h,c,paint in ((1.996,.423,.232,.05,SAGE),(2.023,.408,.221,.046,CHROME),
                           (2.024,.386,.198,.04,ONYX),(2.007,.378,.19,.032,TYRE)):
        rim=frame(z,w,h,c)
        if prev:
            for j in range(len(rim)):
                _face(m,paint,(0,0,1),prev[j-1],prev[j],rim[j],rim[j-1])
        prev=rim
    _end(m,2.005,0,.826,.756,.382,TYRE)
    for j in range(-3,4):
        x = .103*j
        h = .178-.003*j*j
        for s in (-1,1):
            _face(m,SAGE,(0,0,1),(x,.826-h,2.036),(x,.826+h,2.036),
                  (x+s*.023,.826+h,2.007),(x+s*.023,.826-h,2.007))
    # Satin fins deep in the grille. The leading ribs stay body coloured.
    for h in (.722,.77,.818,.866,.914):
        _end(m,2.009,0,h,.744,.009,NAVY)
    for s in (-1,1):
        # Recessed lamp with a machined stepped bezel, a narrow daylight
        # ring, dark reflector and warm inset projector.
        def point(i,r,z):
            t=i*tau/24
            return s*.596+r*cos(t),.846+r*sin(t),z
        prev = None
        for r,z,paint in ((.163,1.993,TYRE),(.153,2.021,ONYX),(.143,2.032,TYRE),
                          (.127,2.035,CHROME),(.113,2.035,HEAD),(.098,2.018,ONYX)):
            rim = [point(j,r,z) for j in range(24)]
            if prev:
                for j in range(24):
                    _face(m,paint,(0,0,1),prev[j-1],prev[j],rim[j],rim[j-1])
            prev=rim
        for r,z,paint in ((.101,2.019,TYRE),(.071,2.024,CHROME),
                          (.062,2.028,GLASS),(.042,2.03,HEAD)):
            _disc(m,lambda u,v:(s*.596+u,.846+v,z),r,paint,(0,0,1),20)
        # A narrow bridge shades the top half of the projector.
        _end(m,2.033,s*.596,.899,.163,.009,CHROME)
        _end(m,2.002,s*.598,.614,.216,.083,TYRE)
        _end(m,2.007,s*.598,.614,.193,.059,AMBER)
        _end(m,2.009,s*.635,.623,.096,.021,WHITE)
        _end(m,2.133,s*.678,.437,.184,.086,CHROME)
        _end(m,2.136,s*.678,.437,.161,.069,TYRE)
        _end(m,2.139,s*.678,.437,.138,.034,HEAD)
        # Bent nudge bar with a replaceable rubber top strip.
        _tube(m,(s*.38,.514,2.092),(s*.316,.704,2.095),.024,ONYX)
        _tube(m,(s*.319,.695,2.095),(s*.27,.728,2.095),.024,ONYX)
    _tube(m,(-.283,.725,2.095),(.283,.725,2.095),.024,ONYX)


def _rear(m):
    _bumper(m,-1)
    _end(m,-1.869,0,.795,1.08,.51,TYRE)
    _end(m,-1.872,0,.795,1.052,.487,SAGE)
    _end(m,-1.876,0,.624,1.03,.018,WHITE)
    # Wheel mount, twin hinges and a tailgate latch.
    m.box((0,.857,-1.904),(.347,.309,.088),ONYX)
    for y in (.703,.936):
        m.box((.502,y,-1.902),(.177,.053,.047),ONYX)
        m.profile(.538,-1.919,[(y-.04,.018),(y+.04,.018)],CHROME,6)
    m.box((-.464,.918,-1.899),(.102,.042,.049),TYRE)
    for s in (-1,1):
        # Twin stop lights in rubber housings and clear reverse lenses.
        m.box((s*.682,.816,-1.889),(.195,.309,.083),TYRE,bevel=.024)
        for y in (.748,.897):
            for r,z,paint in ((.068,-1.932,CHROME),(.058,-1.935,TAIL),
                              (.039,-1.937,GLASS),(.021,-1.94,TAIL if y>.8 else WHITE)):
                _disc(m,lambda a,b:(s*.682+a,y+b,z),r,paint,(0,0,-1),16)
        for a in (-1,1):
            for b in (-1,1):
                _disc(m,lambda u,v:(s*.682+.073*a+u,.816+.134*b+v,-1.932),
                      .007,CHROME,(0,0,-1),6)
        _end(m,-1.935,s*.682,.821,.094,.013,AMBER)
        _side(m,s*.86,-1.724,.739,.112,.051,TAIL)
        _end(m,-2.03,s*.706,.433,.145,.038,TAIL)
    plate=len(m.faces)
    _end(m,-2.033,.138,.437,.524,.159,TYRE)
    _end(m,-2.037,.138,.437,.489,.13,WHITE)
    # A stamped TR-04 plate. Each vertical/horizontal is a single face.
    lines = dict(a=(0,.04,.072,.013), t=(0,0,.013,.082), b=(0,0,.072,.013),
                 l=(-.03,.021,.013,.042), r=(.03,.021,.013,.042),
                 e=(.03,-.021,.013,.042), c=(0,-.04,.072,.013), f=(-.03,-.021,.013,.042))
    for x,strokes in ((-.023,'at'),(.079,'abrdlf'),(.23,'arecfl'),(.327,'lrbe')):
        # X increases to the left when following the vehicle from behind.
        x=.276-x
        for k in strokes:
            if k=='d':
                _face(m,ONYX,(0,0,-1),(x+.004,.437,-2.04),(x-.012,.437,-2.04),
                      (x-.04,.393,-2.04),(x-.023,.393,-2.04))
            else:
                u,v,w,h = lines[k]
                _end(m,-2.04,x-u,.437+v,w,h,ONYX)
    _end(m,-2.04,.121,.437,.038,.012,ONYX)
    # Offset rear mount, centred front mount. Turn the same stamping
    # around so it reads correctly when approached from either direction.
    for face,part in m.faces[plate:]:
        _face(m,part,(0,0,1),*((.138-x,y,.097-z) for x,y,z in face))
    _wheel(m,lambda u,v,d:(u,.956+v,-2.147-d),(0,0,-1))


def _cargo(m):
    # A snug canvas roll held by two leather cinches sits behind the seats.
    # Slight differences in the end turns suggest fabric rolled by hand.
    old = None
    for x,r,finish in ((-.644,.104,SADDLE),(-.616,.141,HIDE),(-.56,.162,SADDLE),
                       (0,.152,SADDLE),(.526,.164,SADDLE),(.61,.147,SADDLE),(.652,.109,HIDE)):
        ring = []
        for i in range(12):
            t=i*tau/12
            dy,dz = cos(t),sin(t)
            ring.append((x,1.059+r*dy,-1.214+r*dz))
        if old:
            for i in range(12):
                m.quad(old[i-1],old[i],ring[i],ring[i-1],finish)
        old=ring
    for s in (-1,1):
        _disc(m,lambda u,v:(s*(.644 if s<0 else .652),1.059+u,-1.214+v),.105,HIDE,(s,0,0),12)
        _tube(m,(s*.32,1.059,-1.214),(s*.38,1.059,-1.214),.17,TYRE,12)
        m.box((s*.35,1.226,-1.213),(.084,.024,.069),CHROME)
        m.box((s*.35,1.238,-1.213),(.055,.007,.045),HIDE)
        # Steel buckle tongue and two polished leather fasteners.
        m.box((s*.35,1.243,-1.22),(.009,.006,.038),CHROME)
        for z in (-1.283,-1.145):
            _disc(m,lambda u,v:(s*.35+u,1.216,z+v),.012,CHROME,(0,1,0),8)
    _skin(m,[(_section(.433,.57,-1.378,-.723,.065,.065),TYRE),
             (_section(.869,.57,-1.378,-.723,.065,.065),HIDE),
             (_section(.920,.532,-1.342,-.759,.065,.065),TYRE)])


def _bucket(m,x):
    """Round off the bolsters, then roll the leather over the shoulders."""
    def cushion(sections, panel=False, closed_base=False):
        rings = []
        count = 24
        def rounded(v):
            return copysign(abs(v)**.65,v)
        for y,w,z,d in sections:
            rings.append([(x+w*rounded(cos(tau*i/count)), y, z+d*rounded(sin(tau*i/count)))
                          for i in range(count)])
        for j,ring in enumerate(rings):
            for i,p in enumerate(ring):
                if j==0 or j==len(rings)-1:
                    m.normals[p]=(0.,-1. if j==0 else 1.,0.)
                else:
                    before=unit(sub(p,rings[j-1][i]))
                    after=unit(sub(rings[j+1][i],p))
                    slope=tuple(a+b for a,b in zip(before,after))
                    m.normals[p]=unit(cross(slope,sub(ring[(i+1)%count],ring[i-1])))
                if j:
                    paint=SADDLE if panel and (4<=i<=9 or 16<=i<=21) else HIDE
                    m.quad(rings[j-1][i-1],ring[i-1],p,rings[j-1][i],paint,
                           uv=((0.,0.),)*4)
        if panel:
            # Piped leather where the lighter inset meets each bolster.
            # Trace the cushion itself so the seams follow its shoulder.
            for index in (3,9,15,21):
                previous=None
                for ring in rings:
                    p=ring[index]
                    n=m.normals[p]
                    edge=tuple(v+.0017*d for v,d in zip(p,n))
                    if previous:
                        _tube(m,previous,edge,.0034,HIDE,5)
                    previous=edge
        for j in ((0,-1) if closed_base else (-1,)):
            ring=rings[j]
            for i in range(2,count):
                _face(m,HIDE,(0,-1 if j==0 else 1,0),ring[0],ring[i],ring[i-1])

    # The driver sits at .79 m, centered .05 m behind the origin.
    m.box((x,.533,.037),(.451,.216,.425),TYRE)
    cushion([(.629,.221,.034,.24),(.732,.271,.044,.297),(.79,.217,.04,.253)])
    cushion([(.723,.214,-.213,.055),(.78,.268,-.219,.081),(.981,.247,-.239,.092),
             (1.13,.262,-.261,.097),(1.221,.228,-.277,.089),
             (1.276,.183,-.295,.076),(1.291,.137,-.297,.051)],panel=True)
    for u in (-.068,.068):
        _tube(m,(x+u,1.261,-.296),(x+u,1.361,-.306),.012,CHROME,6)
    cushion([(1.318,.097,-.301,.047),(1.327,.121,-.304,.061),
             (1.348,.137,-.306,.073),(1.382,.143,-.309,.079),
             (1.426,.141,-.314,.079),(1.457,.133,-.316,.074),
             (1.483,.112,-.317,.064),(1.498,.081,-.318,.046),
             (1.503,.052,-.318,.03)],closed_base=True)


# On motor vehicles these finishes use local coordinates, including after
# a turn. They never sample the world-space paving or grass projections.
MIRROR, PAD = 66, 67


def _mirror_glass(m, x, y, z, w, h):
    # Rounded silver, thin aluminium edge and an inward bevel set in rubber.
    # Give the glass a shallow convex normal field to widen the horizon.
    previous = []
    for inset, depth, part in ((0,.003,TYRE),(.003,0,CHROME),(.005,.001,ONYX)):
        ring=[]
        for i in range(4):
            a=(i+.5)*tau/4
            cx=x+copysign(w*.5-.014,cos(a))
            cy=y+copysign(h*.5-.014,sin(a))
            for j in range(4):
                t=i*tau/4+j*tau/12
                ring.append((cx+(.014-inset)*cos(t),cy+(.014-inset)*sin(t),z+depth))
        if previous:
            for i,p in enumerate(ring):
                _face(m,part,(0,0,-1),previous[i-1],previous[i],p,ring[i-1])
        previous=ring
    # Bisect the angle between the driver's eye and the rearward sightline.
    eye=unit((.4-x,1.466-y,-.117-z))
    pole=unit((eye[0]+.12*x,eye[1],eye[2]-1.))
    center=(x,y,z+.001)
    m.normals[center]=pole
    for i,p in enumerate(ring):
        m.normals[p]=unit((pole[0]+.26*(p[0]-x)/w,pole[1]+.205*(p[1]-y)/h,pole[2]))
        _face(m,MIRROR,(0,0,-1),ring[i-1],p,center)


def _dashboard(m):
    # A padded dashboard, inset instruments and the centre console.
    m.box((0,.968,.735),(1.594,.294,.343),TYRE)
    m.box((0,1.113,.719),(1.616,.071,.368),PAD,bevel=.019)
    m.box((0,1.076,.549),(1.596,.009,.012),CHROME)
    # Shallow defroster slats and brushed end caps near the glass.
    for x in (-.505,0.,.505):
        for k in range(3):
            m.box((x,1.147,.765+k*.018),(.32,.006,.012),TYRE)
        for s in (-1,1):
            m.box((x+s*.163,1.148,.783),(.005,.006,.048),CHROME)
    # Hood over both moving dials. Leave the gauge faces clear of the
    # lower lip, even at the edge of the passenger's field of view.
    def hood(t,r,z):
        return .4+r*.182*cos(t),1.123+r*.149*sin(t),z
    for i in range(16):
        a,b=i*tau/32,(i+1)*tau/32
        n=(cos(a),sin(a),0)
        _face(m,PAD,n,hood(a,1.,.603),hood(b,1.,.603),hood(b,.95,.73),hood(a,.95,.73))
        _face(m,TYRE,(0,0,-1),hood(a,1.,.603),hood(b,1.,.603),hood(b,.938,.603),hood(a,.938,.603))
        _face(m,TYRE,(-n[0],-n[1],0),hood(a,.938,.603),hood(b,.938,.603),
              hood(b,.90,.73),hood(a,.90,.73))
        _face(m,TYRE,(0,0,1),hood(a,.95,.73),hood(b,.95,.73),(.4,1.123,.73))
    m.box((0,.965,.55),(.308,.234,.085),CHROME)
    _face(m,GLASS,(0,0,-1),(-.13,.901,.502),(.13,.901,.502),
          (.13,1.057,.502),(-.13,1.057,.502))
    for x in (.314,.486):
        _disc(m,lambda u,v:(x+u,1.036+v,.557),.074,CHROME,(0,0,-1),10)
        _disc(m,lambda u,v:(x+u,1.036+v,.552),.064,GLASS,(0,0,-1),10)
    m.box((0,.629,-.023),(.189,.568,.724),TYRE)
    m.box((0,.919,-.177),(.194,.046,.387),HIDE)
    _tube(m,(0,.879,.229),(0,1.013,.19),.017,CHROME)
    m.box((0,1.026,.188),(.072,.056,.072),TYRE,bevel=.02)

    # The rim is raked through the gloved contacts in steeringGrip.
    def wheel(u,v,d=0.):
        return .4+u,1.14+.958*v-.287*d,.42+.287*v+.958*d
    rims = []
    for i in range(24):
        angle = tau*i/24
        ring = []
        for j in range(6):
            c,s = cos(tau*j/6),sin(tau*j/6)
            r = .175+.019*c
            point = wheel(r*cos(angle),r*sin(angle),.019*s)
            m.normals[point]=unit(sub(point,wheel(.175*cos(angle),.175*sin(angle))))
            ring.append(point)
        rims.append(ring)
    for i,ring in enumerate(rims):
        for j in range(6):
            m.quad(rims[i-1][j-1],ring[j-1],ring[j],rims[i-1][j],TYRE,
                   uv=((0.,0.),)*4)
    _tube(m,(.4,1.047,.592),(.4,1.14,.412),.037,TYRE,6)
    for a in (0,tau/2,.75*tau):
        _face(m,CHROME,(0,0,-1),
              *(wheel(r*cos(a)-h*sin(a),r*sin(a)+h*cos(a))
                for r,h in ((.03,-.029),(.03,.029),(.16,.016),(.16,-.016))))
    _disc(m,lambda u,v:wheel(u,v,-.017),.061,TYRE,(0,0,-1),12)


def _roll_bar(m):
    """Bend a single padded tube across the cabin with swept corner normals."""
    half = [(.729,1.042,-.598,1.,0.)]
    for i in range(5):
        t = i*tau/16
        half.append((.582+.112*cos(t),1.695+.112*sin(t),-.625,cos(t),sin(t)))
    previous = None
    for x,y,z,dx,dy in half+[(-x,y,z,-dx,dy) for x,y,z,dx,dy in reversed(half)]:
        ring=[]
        for j in range(10):
            u,v=cos(j*tau/10),sin(j*tau/10)
            normal=(u*dx,u*dy,v)
            p=(x+.053*normal[0],y+.053*normal[1],z+.053*v)
            m.normals[p]=normal
            ring.append(p)
        if previous:
            for j in range(10):
                m.quad(previous[j-1],ring[j-1],ring[j],previous[j],TYRE,
                       uv=((0.,0.),)*4)
        previous=ring


def _cab(m):
    _dashboard(m)
    _roll_bar(m)
    # Single lightly tinted windscreen between the raked A pillars.
    m.quad((-.776,1.118,.867),(.776,1.118,.867),(.7,1.813,.59),(-.7,1.813,.59),0)
    m.box((0,1.802,.594),(1.472,.089,.089),SAGE,tilt=-.379,bevel=.017)
    m.box((0,1.129,.862),(1.595,.048,.075),TYRE)
    m.box((0,1.696,.587),(.276,.073,.048),TYRE,bevel=.012)
    _mirror_glass(m,0,1.696,.556,.254,.059)
    _tube(m,(0,1.69,.6),(0,1.805,.588),.016,TYRE)
    for s in (-1,1):
        _bucket(m,s*.4)
        m.beam((s*.786,1.102,.862),(s*.706,1.809,.588),.098,.091,SAGE,bevel=.016)
        m.beam((s*.734,1.135,.855),(s*.655,1.79,.592),.023,.027,TYRE)
        # Wipers sit against the glazing with their pivots below the glass.
        m.beam((s*.574,1.127,.912),(s*.312,1.206,.849),.013,.016,TYRE)
        m.beam((s*.591,1.216,.846),(s*.106,1.193,.856),.018,.018,TYRE)
        _tube(m,(s*.635,1.791,-.624),(s*.68,1.791,.606),.043,TYRE,10)
        _tube(m,(s*.677,1.756,-.618),(s*.701,1.142,-1.557),.045,TYRE,10)
        _tube(m,(s*.68,1.689,-.72),(s*.682,1.621,-.824),.052,CHROME,6)
        # Mirror on a swept stalk with a light strip on the leading edge.
        _tube(m,(s*.798,1.129,.769),(s*.97,1.276,.72),.027,ONYX)
        m.box((s*.973,1.288,.731),(.254,.164,.112),TYRE,bevel=.033)
        _end(m,.788,s*.973,1.272,.182,.019,WHITE)
        _mirror_glass(m,s*.973,1.288,.668,.194,.109)


def trail():
    m = Mesh()
    _body(m)
    _cab(m)
    _front(m)
    _rear(m)
    _cargo(m)
    for s in (-1,1):
        _door(m,s)
    for z in (-1.244,1.339):
        for s in (-1,1):
            start = len(m.faces)
            _wheel(m,lambda u,v,d:(s*(1.021+d),.407+u,z+v),(s,0,0))
            _rolling(m,start,.407,z)
    return m
