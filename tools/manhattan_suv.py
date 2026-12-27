"""Hand-built touring SUV. Road at Y=0, grille at +Z, driver at +X."""
from math import cos, sin, pi, sqrt, tau

from venice_mesh import Mesh
from manhattan_street import (
    _face, _disc, _rolling, _section, _skin,
    TYRE, HEAD, TAIL, GLASS, CHROME, WHITE, ONYX, NAVY, HIDE, SADDLE, AMBER, YELLOW,
)


AXLE = 1.493
RADIUS = .409
ARCH = .493
SILL = .415
BELT = 1.169
HINGE = .88
LATCH = -.156
REAR_HINGE = LATCH-.081
REAR_LATCH = -1.194
END = 2.145
STATIONS = (0., .47, .737, .837, .919, .964, .991, 1.)
# Match the wheel opening exactly on both the inside and outside skins.
DOOR_LEVELS = (SILL, *(RADIUS + ARCH*sin(pi*i/16) for i in range(1,9)),
               .925,1.011,1.082,1.113,1.144,BELT)


def _hinged(m, start, side, rear=False):
    # Positive U stores the hinge distance and seat, V the longitudinal
    # pivot. X and Z are already centred on the baked bounding box.
    seat = (2 if rear else 0) + (side<0)
    pivot = (20.+6*seat+.978, REAR_HINGE if rear else HINGE)
    for polygon, _ in m.faces[start:]:
        m.uvs[polygon] = (pivot,)*len(polygon)


def _gap(y):
    return sqrt(max(0.,ARCH**2-max(0.,y-RADIUS)**2)) if y<RADIUS+ARCH else 0.


def _rear_edge(y):
    # A narrow fixed flange follows the front of the rear wheel arch.
    return max(REAR_LATCH,-AXLE+_gap(y)+.037)


def _mix(a,b,t):
    return tuple(x+(y-x)*t for x,y in zip(a,b))


def _profile(y, rows):
    for (lo,a),(hi,b) in zip(rows,rows[1:]):
        if y <= hi:
            return a+(b-a)*(y-lo)/(hi-lo)
    return rows[-1][1]


def _width(y):
    # A turned-under sill, a hollow waist and a paired shoulder crease.
    return _profile(y, ((.19,.83),(.257,.939),(.311,.969),(.367,.962),
                        (SILL,.946),(.505,.962),(.683,.957),(.83,.969),
                        (.925,.986),(1.011,.992),(1.082,.984),
                        (1.113,.972),(1.144,.943),(BELT,.894)))


def _side_point(sign,y,z,rise=0.):
    lift = min(1.,max(0.,(y-.92)/(BELT-.92)))
    rake = -.069*max(0.,min(1.,(z-AXLE)/(END-AXLE)))+.017*max(0.,min(1.,(-z-AXLE)/(END-AXLE)))
    return sign*(_width(y)+rise),y+lift*rake,z


def _end_point(sign,u,y,rise=0.):
    # All badges, lenses and splitters use this same curved mounting surface.
    station = _profile(y, ((.19,2.31),(.257,2.418),(.311,2.451),(.367,2.46),
                           (SILL,2.486),(.505,2.492),(.683,2.48),(.83,2.464),
                           (.925,2.468),(1.082,2.462),(1.113,2.453),
                           (1.144,2.427),(BELT,2.35)))
    turn = max(0., (abs(u)-.737)/.263)
    crown = sqrt(max(0.,1.-turn*turn))*(1.-.073*u*u)
    x, h, _ = _side_point(1,y,sign*END)
    return u*x,h,sign*(END+(station-END)*crown+rise)


def _body(m):
    # Matching stations on the cutout and outside lip make a real empty
    # wheelwell. The steering wheel can turn into the shadow behind it.
    heights = (.19,.257,.311,.367,*DOOR_LEVELS)
    for s in (-1,1):
        def limits(y):
            g = _gap(y)
            rear = _rear_edge(y)
            return ((-END,-AXLE-g),(-AXLE+g,rear),(rear,REAR_HINGE),
                    (REAR_HINGE,LATCH),(LATCH,HINGE),(HINGE,AXLE-g),(AXLE+g,END))
        for lo,hi in zip(heights,heights[1:]):
            mat = TYRE if hi<=.311 else ONYX
            for j,((a,b),(c,d)) in enumerate(zip(limits(lo),limits(hi))):
                start=len(m.faces)
                _face(m,mat,(s,0,0),_side_point(s,lo,a),_side_point(s,lo,b),
                      _side_point(s,hi,d),_side_point(s,hi,c))
                if j in (2,4) and lo>=SILL:
                    _hinged(m,start,s,rear=j==2)
            for half in (-1,1):
                for a,b in zip(STATIONS,STATIONS[1:]):
                    _face(m,mat,(half*a,0,s),
                          _end_point(s,half*a,lo),_end_point(s,half*b,lo),
                          _end_point(s,half*b,hi),_end_point(s,half*a,hi))

        for z in (-AXLE,AXLE):
            arch = [(RADIUS, -1.,0.)]
            arch += [(y,-_gap(y)/ARCH,max(0.,y-RADIUS)/ARCH) for y in heights
                     if RADIUS<y<=RADIUS+ARCH]
            arch += [(y,-a,b) for y,a,b in reversed(arch[:-1])]
            def loop(y,t,v):
                lip = z+t*ARCH
                def at(x,r):
                    return (s*x,y-v*r,lip-t*r)
                return (_side_point(s,y,lip),at(1.006,.018),at(1.009,.041),
                        at(.982,.053),at(.704,.053))
            for (y,t,v),(h,j,k) in zip(arch,arch[1:]):
                low,high=loop(y,t,v),loop(h,j,k)
                for i,mat in enumerate((ONYX,ONYX,TYRE,TYRE)):
                    direction=(s,0,0) if i<3 else (0,-v-k,-t-j)
                    _face(m,mat,direction,low[i],low[i+1],high[i+1],high[i])
                _face(m,TYRE,(s,0,0),low[-1],high[-1],(s*.704,.283,z))
            for flank in (-1,1):
                a=z+flank*ARCH
                b=z+flank*(ARCH-.053)
                _face(m,TYRE,(s,0,0),_side_point(s,.257,a),_side_point(s,RADIUS,a),
                      (s*.982,RADIUS,b),(s*.96,.257,b))
                _face(m,TYRE,(0,0,-flank),(s*.704,.257,b),(s*.704,RADIUS,b),
                      (s*.982,RADIUS,b),(s*.96,.257,b))
    _face(m,TYRE,(0,-1,0),(-.715,.19,-2.3),(.715,.19,-2.3),
          (.715,.19,2.3),(-.715,.19,2.3))


def _wheels(m):
    # Dish the split spokes toward the centre of the hub. Wheel tags cover
    # only the moving surfaces, including the polished inner lip.
    count = 36
    for z in (-AXLE,AXLE):
        for side in (-1,1):
            start=len(m.faces)
            def pt(angle,r,x):
                return side*x,RADIUS+r*cos(angle),z+r*sin(angle)
            profile=((.37,.721),(RADIUS,.756),(RADIUS,.943),(.404,.965),
                     (.386,.983),(.355,.993),(.303,.991),(.29,.988),
                     (.284,.995),(.274,.994),(.264,.974))
            for j, (a,b) in enumerate(zip(profile,profile[1:])):
                for i in range(count):
                    lo,hi=tau*i/count,tau*(i+1)/count
                    angle=(lo+hi)*.5
                    sign=(side*(a[0]-b[0]),cos(angle)*(b[1]-a[1]),sin(angle)*(b[1]-a[1]))
                    _face(m,CHROME if j>=7 else TYRE,sign,
                          pt(lo,*a),pt(hi,*a),pt(hi,*b),pt(lo,*b))
            for x,r,finish,n in ((.721,.37,TYRE,16),(.939,.278,TYRE,32),
                                 (.948,.208,NAVY,24),(.952,.148,TYRE,20),
                                 (.988,.084,CHROME,20),(.992,.069,TYRE,16),
                                 (.996,.034,CHROME,12),(.998,.026,ONYX,12)):
                _disc(m,lambda u,v:(side*x,RADIUS+u,z+v),r,finish,
                      (side if x>.8 else -side,0,0),n)
            # The rotor turns behind the machined face, with a recess
            # around each lug and a fine dark reveal on the inner blade.
            for j in range(5):
                a=j*tau/5
                _disc(m,lambda u,v:(side*.996,RADIUS+.052*cos(a)+u,z+.052*sin(a)+v),
                      .009,CHROME,(side,0,0),6)
            for j in range(7):
                a=j*tau/7
                for s in (-1,1):
                    def blade(r,x,w):
                        return pt(a+s*w,r,x)
                    _face(m,CHROME,(side,0,0),blade(.074,.984,.003),blade(.074,.984,.35),
                          blade(.27,.98,.332),blade(.27,.981,.233))
                    _face(m,NAVY,(side,0,0),blade(.074,.984,.003),blade(.074,.961,-.01),
                          blade(.27,.961,.197),blade(.27,.981,.233))
                    _face(m,CHROME,(side,0,0),blade(.074,.984,.35),blade(.074,.967,.415),
                          blade(.27,.971,.353),blade(.27,.98,.332))
            _rolling(m,start,RADIUS,z)


def _end_band(m, end, cuts, lo, hi, offset, finish):
    for a,b in zip(cuts,cuts[1:]):
        _face(m,finish,(a,0,end),_end_point(end,a,lo,offset),_end_point(end,b,lo,offset),
              _end_point(end,b,hi,offset),_end_point(end,a,hi,offset))


def _plate(m,end,center):
    # Pressed, numbered plate with a blue enamel header and two fixings.
    # Both faces are planar, with the lettering at the extremity of the box.
    m.box((0,center,2.498*end),(.475,.164,.038),ONYX)
    def panel(x,y,w,h,rise,part):
        _face(m,part,(0,0,end),*((u,v+center,end*rise) for u,v in
              ((x-w,y-h),(x+w,y-h),(x+w,y+h),(x-w,y+h))))
    panel(0,0,.218,.069,2.518,CHROME)
    panel(0,0,.211,.063,2.52,YELLOW if end<0 else WHITE)
    panel(0,.051,.211,.012,2.521,NAVY)
    for x in (-.191,.191):
        panel(x,.018,.006,.006,2.521,TYRE)
    # Small block capitals, drawn with strokes to remain legible at distance.
    strokes=(((2,2,0,2),(0,2,0,1),(0,1,2,1),(2,1,2,0),(2,0,0,0)),
             ((0,0,0,2),(0,1,2,2),(0,1,2,0)),
             ((1,0,1,1),(0,2,1,1),(2,2,1,1)),
             ((0,0,0,2),(0,2,2,2),(2,2,2,0),(0,0,2,0)),
             ((0,2,2,2),(2,2,.4,0)))
    for x,letter in zip((-.138,-.078,-.018,.071,.131),strokes):
        def point(u,v):
            return end*(x+(u-1)*.019),center-.043+.033*v,2.522*end
        for a,b,c,d in letter:
            dx,dy=(0,.157) if abs(c-a)>abs(d-b) else (.27,0)
            _face(m,NAVY,(0,0,end),point(a-dx,b-dy),point(a+dx,b+dy),
                  point(c+dx,d+dy),point(c-dx,d-dy))
    panel(.029*end,-.009,.011,.005,2.522,NAVY)


def _grille(m):
    # Floating, tapered mask and an inset bank of upright nickel blades.
    silhouette = ((-.443,1.075),(.443,1.075),(.465,1.052),(.43,.792),
                  (.39,.747),(-.39,.747),(-.43,.792),(-.465,1.052))
    def lip(u,y,scale,offset):
        return _end_point(1,u*scale,.915+(y-.915)*scale,offset)
    for i,(u,y) in enumerate(silhouette):
        a,h=silhouette[i-1]
        for outer,inner,mat in (((1.04,.01),(1.0,.034),ONYX),
                                ((1.,.034),(.92,.04),CHROME),
                                ((.92,.04),(.87,.016),NAVY)):
            _face(m,mat,(0,0,1),lip(u,y,*outer),lip(a,h,*outer),
                  lip(a,h,*inner),lip(u,y,*inner))
        _face(m,TYRE,(0,0,1),lip(u,y,.87,.016),lip(a,h,.87,.016),(0,.915,2.49))
    for j in range(-7,8):
        x = j*.052
        lo=.782+abs(j)**3*.00010
        for a,b,d,e,mat in ((-.012,-.005,.026,.04,NAVY),(-.005,.007,.04,.037,CHROME),
                            (.007,.013,.037,.024,ONYX)):
            _face(m,mat,(0,0,1),_end_point(1,x*.945+a,lo,d),_end_point(1,x*.945+b,lo,e),
                  _end_point(1,x+b,1.057,e),_end_point(1,x+a,1.057,d))
    for h in (.851,.943):
        _end_band(m,1,(-.365,0,.365),h,h+.009,.027,NAVY)
    # Two distinct optical barrels in a smoked housing, flanked by an
    # amber side repeater and a hooked white daytime running light.
    for s in (-1,1):
        def strip(a,lo,hi,offset,mat):
            _end_band(m,1,[s*u for u in a],lo,hi,offset,mat)
        strip((.47,.737,.837,.919,.964,.991),.854,1.074,.009,TYRE)
        strip((.48,.737,.837,.919,.964),.872,1.056,.014,GLASS)
        for x in (.565,.713):
            for r,d,mat in ((.071,.028,CHROME),(.062,.033,NAVY),
                            (.045,.038,HEAD),(.027,.043,WHITE)):
                _disc(m,lambda u,v:_end_point(1,s*(x+u),.956+v,d),r,mat,(s*.25,0,1),12)
        strip((.47,.737,.837,.919,.964,.991),1.036,1.066,.022,HEAD)
        strip((.833,.855),.915,1.037,.024,HEAD)
        strip((.727,.834),.887,.91,.025,HEAD)
        _face(m,HEAD,(s,0,1),*(_end_point(1,s*x,h,.024) for x,h in
              ((.833,.887),(.855,.915),(.833,.943),(.805,.91))))
        strip((.888,.919,.964,.991,1.),.942,.974,.021,AMBER)
        # Wrap the lens around the front corner, matching the marker on
        # the fender. The nose offsets longitudinally and the side laterally.
        _face(m,AMBER,(s,0,1),_end_point(1,s,.942,.021),_end_point(1,s,.974,.021),
              _side_point(s,.974,END,.008),_side_point(s,.942,END,.008))
        strip((.857,.919,.964),.893,.904,.018,CHROME)
        strip((.554,.737,.837),.434,.714,.017,TYRE)
        strip((.582,.737,.808),.455,.692,.021,NAVY)
        for h in (.486,.55,.614):
            lip=(.585,.737,.80)
            strip(lip,h,h+.028,.031,TYRE)
            for a,b in zip(lip,lip[1:]):
                _face(m,CHROME,(s*.3,1,1),_end_point(1,s*a,h+.028,.031),
                      _end_point(1,s*b,h+.028,.031),_end_point(1,s*b,h+.036,.022),
                      _end_point(1,s*a,h+.036,.022))
        strip((.612,.737,.773),.659,.673,.028,WHITE)
        strip((.552,.737,.841),.701,.717,.03,CHROME)
    _end_band(m,1,(-.509,0,.509),.409,.65,.015,TYRE)
    _end_band(m,1,(-.493,0,.493),.425,.639,.02,ONYX)
    for s in (-1,1):
        for h in (.454,.495,.536,.577):
            _end_band(m,1,(s*.276,s*.48),h,h+.016,.026,TYRE)
    _plate(m,1,.537)
    _end_band(m,1,(-.824,-.737,-.41,0,.41,.737,.824),.331,.364,.027,CHROME)


def _hatch(m):
    def strip(a,lo,hi,d,mat):
        _end_band(m,-1,a,lo,hi,d,mat)
    # One uninterrupted smoked insert with a hairline brushed lower edge.
    # Keep this dark when re-spraying the body or swinging the rear doors.
    strip((-.737,0,.737),.89,1.086,.012,TYRE)
    strip((-.595,0,.595),1.04,1.055,.024,TAIL)
    strip((-.45,0,.45),.897,.915,.029,CHROME)
    for radius,d,mat in ((.049,.029,CHROME),(.039,.033,NAVY)):
        _disc(m,lambda u,v:_end_point(-1,u,.957+v,d),radius,mat,(0,0,-1),16)
    strip((-.28,0,.28),.805,.829,.025,CHROME)
    _plate(m,-1,.671)
    for s in (-1,1):
        def cuts(*a):
            return [s*x for x in a]
        strip(cuts(.595,.737,.837,.919,.964,.991,1.),.862,1.093,.015,TYRE)
        strip(cuts(.595,.737,.837,.919,.964,.991,1.),1.032,1.063,.024,TAIL)
        strip(cuts(.827,.854),.917,1.032,.025,TAIL)
        strip(cuts(.854,.881,.919,.964,.991),.917,.938,.022,TAIL)
        strip(cuts(.627,.737,.827),.919,.937,.026,TAIL)
        strip(cuts(.628,.768),.877,.893,.025,CHROME)
        # Fine internal light guides sit behind the main outline.
        for u in (.644,.701,.758):
            strip(cuts(u,u+.029),.962,1.002,.019,TAIL)
        for u,v in ((.809,.817),(.861,.869)):
            strip(cuts(u,v),.648,.864,.011,TYRE)
        strip(cuts(.599,.611),.534,.86,.012,TYRE)
        strip(cuts(.625,.737,.812),.509,.539,.033,TAIL)
        strip(cuts(.406,.717),.322,.431,.027,CHROME)
        strip(cuts(.423,.70),.336,.417,.036,TYRE)
        strip(cuts(.44,.683),.346,.355,.039,NAVY)
    strip((-.73,0,.73),.441,.457,.032,CHROME)
    for u in (-.25,-.09,.09,.25):
        strip((u-.012,u+.012),.282,.366,.032,TYRE)


def _side_window(s,t,z):
    width=.894-.124*t+.013*sin(pi*t)
    y0=_side_point(s,BELT,z)[1]
    return s*width,y0+(1.731-y0)*t,z


def _glass(end,u,t):
    # Curved screen with an almost vertical rear hatch and a long A-pillar.
    z = 1.092-.569*t if end>0 else -END+.22*t
    x,y,_=_side_window(u,t,z)
    wrap = (.18-.058*t) if end>0 else (.155-.049*t)
    return x,y,z+end*wrap*(1.-u*u)


def _upper(m):
    for s in (-1,1):
        # The pinched waist opens into a full-width window, with separate
        # satin trim, quarter glass and raked pillars. Cut at the door jamb.
        def posts(t):
            return (-END+.22*t,-2.017+.223*t,-1.345-.093*t,REAR_LATCH-.093*t,
                    REAR_HINGE,LATCH,LATCH+.066,HINGE-.47*t,.992-.501*t,1.092-.569*t)
        # Clear side lights, split at mid-height to retain the convex
        # bow in the glass and the matching reflection on all three panes.
        for a,b in ((0,.032),(.032,.49),(.49,.944),(.944,1)):
            trims=(TYRE,0,TYRE,0,TYRE,TYRE,0,TYRE,TYRE)
            left,right=posts(a),posts(b)
            for i,mat in enumerate(trims):
                start=len(m.faces)
                _face(m,CHROME if a==0 else TYRE if b==1 else mat,(s,0,0),
                      _side_window(s,a,left[i]),_side_window(s,a,left[i+1]),
                      _side_window(s,b,right[i+1]),_side_window(s,b,right[i]))
                if i in (3,5,6):
                    _hinged(m,start,s,rear=i==3)

    for end in (-1,1):
        for s in (-1,1):
            def bonnet(u,t):
                x,y,z=_mix(_glass(end,u,0),_end_point(end,u,BELT),t)
                if end>0:
                    # Long shoulder blisters, peaked around the outer lamp.
                    ridge=_profile(abs(u),((0,.03),(.47,.024),(.737,.058),(.837,.047),(1,0)))
                    y=_side_point(s,BELT,z)[1]+ridge*sin(pi*t)
                return x,y,z
            def roof(u,t):
                x,y,z=_glass(end,u,1)
                if t==0: return x,y,z
                if t==1: return x*1.022,y+.032,z+.025*end
                return x*.968,1.769+.06*sqrt(max(0.,1.-u**4)),z-.047*end
            for a,b in zip(STATIONS,STATIONS[1:]):
                lo,hi=s*a,s*b
                cuts=(0,.31,.65,.898,1.) if end>0 else (0,1)
                for u,v in zip(cuts,cuts[1:]):
                    patch=(bonnet(lo,u),bonnet(lo,v),bonnet(hi,v),bonnet(hi,u))
                    # The rear hatch closes to a point against the D-pillar.
                    _face(m,ONYX,(0,1,0),*patch[:3 if patch[2]==patch[3] else 4])
                for u,v,part in ((0,.054,TYRE),(.054,.49,0),(.49,.929,0),(.929,1.,TYRE)):
                    _face(m,part,(0,0,end),_glass(end,lo,u),_glass(end,hi,u),
                          _glass(end,hi,v),_glass(end,lo,v))
                for t in range(2):
                    _face(m,TYRE if not t else ONYX,(0,1,end),roof(lo,t),roof(hi,t),
                          roof(hi,t+1),roof(lo,t+1))
            if end>0:
                def wiper(u,t):
                    x,y,z=_glass(end,s*u,t)
                    return x,y+.009,z+.012
                for u,v in ((.053,.25),(.25,.47),(.47,.72)):
                    a,b=.041+.055*u,.041+.055*v
                    _face(m,TYRE,(0,1,1),wiper(u,a),wiper(v,b),
                          wiper(v,b+.021),wiper(u,a+.021))
                # Fine cut line behind the nose and at each hood return.
                def seam(u,t):
                    x,y,z=bonnet(s*u,t)
                    return x,y+.003,z
                for u,v in zip(cuts,cuts[1:]):
                    _face(m,TYRE,(0,1,0),seam(.738,u),seam(.747,u),seam(.747,v),seam(.738,v))
        if end<0:
            # Cache the rear points; the front and rear outlines differ.
            rear={(s*u,t):roof(s*u,t) for s in (-1,1) for u in STATIONS for t in range(3)}
    for s in (-1,1):
        for t in range(2):
            _face(m,TYRE if not t else ONYX,(s,0,0),roof(s,t),rear[s,t],
                  rear[s,t+1],roof(s,t+1))
        for a,b in zip(STATIONS,STATIONS[1:]):
            u,v=s*a,s*b
            for t,h in ((0,.177),(.177,.567),(.567,.589),(.589,.886),(.886,1)):
                def cap(q,k):
                    return _mix(roof(q,2),rear[q,2],k)
                part=GLASS if b<=.737 and t in (.177,.589) else ONYX
                _face(m,part,(0,1,0),cap(u,t),cap(u,h),cap(v,h),cap(v,t))
        m.box((s*.616,1.822,-.73),(.038,.054,2.19),ONYX,bevel=.009)
    # Overhanging roof spoiler and its high-mounted third brake light.
    _skin(m,[(_section(1.718,.694,-2.112,-1.926,.069,.046),TYRE),
             (_section(1.776,.706,-2.146,-1.923,.07,.047),ONYX),
             (_section(1.797,.652,-2.108,-1.947,.07,.047),ONYX)],floor=True)
    m.box((0,1.741,-2.139),(.751,.026,.025),TAIL)
    m.beam((.18,1.242,-2.295),(-.478,1.286,-2.268),.021,.028,TYRE)


def _mirror(m,s):
    m.beam((s*.865,1.191,.772),(s*1.002,1.252,.739),.065,.079,TYRE)
    # A teardrop shell with a wrapping LED repeater and recessed rear glass.
    def loop(y,w,d,z):
        return [(s*(1.015+w*cos(i*tau/10)),y,z+d*sin(i*tau/10)) for i in range(10)]
    prev=None
    for y,w,d,z,mat in ((1.227,.063,.057,.756,TYRE),(1.255,.132,.084,.762,TYRE),
                        (1.273,.1345,.093,.768,CHROME),(1.343,.116,.081,.759,ONYX),
                        (1.365,.073,.051,.751,ONYX)):
        ring=loop(y,w,d,z)
        for i in range(10):
            a=(i-.5)*tau/10
            if prev:
                _face(m,mat,(s*cos(a),0,sin(a)),prev[i-1],prev[i],ring[i],ring[i-1])
            else:
                _face(m,TYRE,(0,-1,0),ring[i-1],ring[i],(s*1.015,y,z))
        prev=ring
    for i in range(10):
        _face(m,ONYX,(0,1,0),ring[i-1],ring[i],(s*1.015,y,z))
    _face(m,GLASS,(0,0,-1),*((s*x,h,.672) for x,h in
          ((.926,1.261),(1.116,1.261),(1.105,1.328),(.935,1.328))))


def _sides(m):
    for s in (-1,1):
        def panel(a,b,lo,hi,offset,part):
            _face(m,part,(s,0,0),_side_point(s,lo,a,offset),_side_point(s,lo,b,offset),
                  _side_point(s,hi,b,offset),_side_point(s,hi,a,offset))
        # Flushed pull handles and a run of satin trim above the rockers.
        panel(-.983,.969,.315,.361,.003,TYRE)
        panel(-.952,.936,.328,.346,.004,CHROME)
        for z in (-.947,-.036):
            start=len(m.faces)
            panel(z-.09,z+.117,.973,1.021,.006,TYRE)
            m.box((s*1.008,.997,z+.014),(.024,.032,.191),CHROME,bevel=.01)
            panel(z+.072,z+.079,.991,1.004,.031,TYRE)
            left,right=(-.978,REAR_HINGE-.016) if z<REAR_HINGE else (LATCH+.011,HINGE-.021)
            panel(left,right,.494,.518,.006,TYRE)
            panel(left,right,.512,.52,.008,CHROME)
            _hinged(m,start,s,rear=z<REAR_HINGE)
        for a,b in zip(DOOR_LEVELS,DOOR_LEVELS[1:]):
            for z in (REAR_HINGE,LATCH,HINGE):
                panel(z-.005,z+.005,a,b,.003,TYRE)
            lo,hi=_rear_edge(a),_rear_edge(b)
            _face(m,TYRE,(s,0,0),_side_point(s,a,lo-.005,.003),_side_point(s,a,lo+.005,.003),
                  _side_point(s,b,hi+.005,.003),_side_point(s,b,hi-.005,.003))
        panel(.896,.982,.628,.894,.013,TYRE)
        # A slim satin surround with louvers tucked behind the centre blade.
        for edge in (.893,.981):
            panel(edge,edge+.006,.622,.9,.016,CHROME)
        for lip in (.626,.895):
            panel(.894,.985,lip,lip+.006,.016,CHROME)
        panel(.927,.948,.648,.871,.018,CHROME)
        for i in range(5):
            panel(.902,.924,.677+i*.038,.687+i*.038,.017,NAVY)
            panel(.95,.977,.677+i*.038,.687+i*.038,.017,NAVY)
        panel(.975,1.164,.934,.962,.008,CHROME)
        panel(2.021,END,.942,.974,.008,AMBER)
        # The return meets the lens along the same two corner stations,
        # tapering into the belt rather than projecting a red block.
        for a,b,d,mat in ((.904,1.089,.005,TYRE),(1.032,1.063,.011,TAIL)):
            _face(m,mat,(s,0,0),_side_point(s,a,-END,d),_side_point(s,b,-END,d),
                  _side_point(s,b,-1.878,d),_side_point(s,b-.016,-1.878,d))
            _face(m,mat,(s,0,-1),_side_point(s,a,-END,d),_side_point(s,b,-END,d),
                  _end_point(-1,s,b,.024 if mat==TAIL else .015),
                  _end_point(-1,s,a,.024 if mat==TAIL else .015))
        start=len(m.faces)
        _mirror(m,s)
        _hinged(m,start,s)


def _door_card(m,s,rear):
    # Close each shell around its actual outline. The bottom of a rear
    # panel is shorter so that it clears the fixed wheel-arch moulding.
    start=len(m.faces)
    hinge=REAR_HINGE if rear else HINGE
    def edge(y):
        return _rear_edge(y) if rear else LATCH
    x=s*.845
    for a,b in zip(DOOR_LEVELS,DOOR_LEVELS[1:]):
        for lo,hi,sign in ((edge(a),edge(b),-1),(hinge,hinge,1)):
            _face(m,TYRE,(0,0,sign),(x,a,lo),_side_point(s,a,lo),
                  _side_point(s,b,hi),(x,b,hi))
        _face(m,TYRE,(-s,0,0),(x,a,edge(a)),(x,b,edge(b)),(x,b,hinge),(x,a,hinge))
    for y,sign in ((SILL,-1),(BELT,1)):
        _face(m,ONYX,(0,sign,0),(x,y,edge(y)),_side_point(s,y,edge(y)),
              _side_point(s,y,hinge),(x,y,hinge))
    z=-.653 if rear else .334
    m.box((s*.839,.89,z),(.027,.351,.71 if rear else .88),SADDLE)
    m.box((s*.806,.789,z),(.086,.076,.59 if rear else .697),ONYX)
    m.box((s*.811,1.002,z+.194),(.038,.036,.172),CHROME)
    _hinged(m,start,s,rear)


def _inside(m):
    # The floor, B-pillars and all seats stay in the vehicle.
    m.box((0,.39,-.014),(1.87,.049,1.975),TYRE)
    m.box((0,.39,-1.546),(1.39,.049,1.102),TYRE)
    m.box((0,.785,.991),(1.85,.755,.215),ONYX)
    m.box((0,1.017,.794),(1.69,.224,.292),TYRE)
    m.box((0,1.05,.644),(1.409,.028,.023),CHROME)
    m.box((0,.607,.184),(.227,.365,.986),ONYX)
    m.box((.421,1.13,.82),(.482,.124,.208),TYRE,bevel=.049)
    m.box((0,1.046,.626),(.351,.192,.04),TYRE,bevel=.019)
    _face(m,GLASS,(0,0,-1),(-.154,.971,.605),(.154,.971,.605),
          (.154,1.12,.605),(-.154,1.12,.605))
    m.box((0,.819,.101),(.234,.134,.439),SADDLE,bevel=.039)
    m.box((0,1.636,.652),(.264,.086,.049),TYRE,bevel=.017)
    m.box((0,1.706,.66),(.032,.115,.024),TYRE)
    m.box((0,1.02,-1.735),(1.561,.036,.832),TYRE)
    for s in (-1,1):
        _door_card(m,s,False)
        _door_card(m,s,True)
        m.box((s*.819,.791,(LATCH+REAR_HINGE)*.5),(.211,.749,.077),TYRE)
        m.beam((s*.842,BELT,LATCH-.04),(s*.745,1.72,LATCH-.04),.084,.067,TYRE)
        x=s*.421
        for z in (.15,-.85):
            m.box((x,.529,z+.061),(.56,.213,.536),TYRE)
            m.box((x,.681,z+.049),(.571,.126,.551),SADDLE,bevel=.037)
            m.box((x,.932,z-.248),(.549,.524,.134),SADDLE,tilt=-.132,bevel=.049)
            m.box((x,.931,z-.179),(.346,.392,.065),HIDE,tilt=-.132,bevel=.027)
            for side in (-1,1):
                m.box((x+side*.211,.936,z-.171),(.112,.478,.15),SADDLE,tilt=-.132,bevel=.052)
                m.box((x+.072*side,1.218,z-.281),(.018,.087,.018),CHROME)
            m.box((x,1.294,z-.294),(.286,.177,.166),SADDLE,tilt=.116,bevel=.053)
    for i in range(14):
        def at(j,r):
            t=j*tau/14
            return .421+r*cos(t),1.+r*sin(t),.512+.064*sin(t)
        _face(m,TYRE,(0,0,-1),at(i,.168),at(i,.145),at(i+1,.145),at(i+1,.168))
    m.box((.421,1.,.515),(.309,.061,.041),ONYX)


def rover():
    m=Mesh()
    _body(m)
    _upper(m)
    _grille(m)
    _hatch(m)
    _sides(m)
    _inside(m)
    _wheels(m)
    return m
