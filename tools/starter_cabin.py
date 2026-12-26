"""Hand-built wood, enamel and iron pieces for an alpine lodge. Units are metres."""
from math import cos, sin, sqrt, pi, tau
from random import Random

from venice_cafe import add, blossom, lathe, leaf, sweep
from starter_villa import Mesh, pad, pin


def _stud(m,x,y,z,r=.016,part=11):
    """Small domed fastener on a face looking toward +Z."""
    sweep(m,[(x,y,z-r*.28),(x,y,z+r*.14),(x,y,z+r*.52)],
          [r,r,r*.56],part,8,True)


def _rosette(m,x,y,z,r,part):
    # A six-spoke inlay with paired dovetail cuts at each branch.
    for i in range(6):
        t=pi/2+i*pi/3
        def at(a,b=0):
            return (x+r*(a*cos(t)-b*sin(t)),y+r*(a*sin(t)+b*cos(t)),z)
        m.beam(at(.075),at(1),.097*r,.085*r,part,.012*r)
        for s in (-1,1):
            m.beam(at(.52),at(.78,.235*s),.082*r,.079*r,part,.011*r)
    _stud(m,x,y,z,.181*r)


def crest():
    m=Mesh()
    # Raised snowflake against spruce enamel, turned brass rim and a
    # faceted oak backing plate, like a carved guild sign.
    for z,r,depth,p,n in ((-.043,.595,.08,9,12),(.018,.562,.061,11,24),
                          (.048,.534,.034,8,32),(.068,.472,.016,31,32)):
        sweep(m,[(0,0,z-depth*.5),(0,0,z+depth*.5)],[r,r-.008],p,n,True)
    _rosette(m,0,0,.105,.438,24)
    # A stepped recess sits under the carved snowflake.
    sweep(m,[(0,0,.074),(0,0,.083),(0,0,.09)],[.167,.167,.152],9,20,True)
    for i in range(12):
        t=tau*i/12
        _stud(m,.504*cos(t),.504*sin(t),.067,.014)
    return m


def festoon():
    m=Mesh()
    rng=Random(122)
    def wire(u):
        return (u*1.915,.17+.37*u*u,.009*sin(u*9))
    sweep(m,[wire(i/32) for i in range(-32,33)],.019,8,6,True)
    # Layer alternating sprays along the sag. Individual drooping bulbs
    # have brass ferrules and a warm luminous core.
    for i in range(-29,30):
        p=wire(i/30)
        for j in range(5):
            a=(0 if i>0 else pi)+rng.uniform(-.51,.51)
            leaf(m,p,a,rng.uniform(.104,.195),rng.uniform(-.074,.126),
                 rng.uniform(.021,.044),rng.choice((8,31,31,13,5)))
    for i in range(-6,7):
        x,y,z=wire(i/6.5)
        d=.052 if i%2 else .087
        m.profile(x,z+.035,[(y-d-.011,.026),(y-d+.024,.028),(y+.019,.014)],11,8)
        m.profile(x,z+.035,[(y-d-.086,0),(y-d-.071,.029),(y-d-.042,.039),
                           (y-d-.017,.031),(y-d,.018)],35,10,True)
    for s in (-1,1):
        m.box((1.908*s,.55,.002),(.069,.135,.079),7,bevel=.012)
        _stud(m,1.908*s,.57,.043)
    return m


def pendant():
    m=Mesh()
    # Copper umbrella shade with a rolled lip and a six-sided wire cage.
    lathe(m,[(0,0),(.021,.036),(.051,.037),(.099,.134),(.124,.147),
             (.139,.147),(.144,0)],7,12)
    lathe(m,[(.117,.148),(.132,.151),(.141,.143)],11,24)
    m.profile(0,0,[(.133,.105),(.17,.122),(.344,.151),(.372,.15)],35,12,True)
    for i in range(6):
        a=tau*i/6
        sweep(m,[(r*cos(a),h,r*sin(a)) for h,r in ((.13,.134),(.2,.146),(.364,.178))],
              .013,7,6)
    lathe(m,[(.35,0),(.35,.183),(.368,.195),(.382,.23),(.397,.226),
             (.41,.174),(.481,.089),(.49,.072),(.49,0)],7,24)
    lathe(m,[(.381,.231),(.39,.235),(.4,.232),(.413,.176)],11,24)
    m.profile(0,0,[(.463,.073),(.486,.077),(.499,.051),(.527,.053),(.548,.033),
                   (.558,.021),(.794,.016),(.839,.081),(.868,.081),(.868,0)],7,16,True)
    lathe(m,[(.501,.054),(.511,.058),(.521,.055)],11)
    lathe(m,[(.201,.146),(.206,.15),(.218,.15),(.222,.146)],11,18)
    lathe(m,[(.788,.018),(.806,.041),(.813,.041)],11)
    for i in range(6):
        a=tau*i/6
        pin(m,(.148*cos(a),.212,.148*sin(a)),(cos(a),0,sin(a)),.009)
    return m


def windowbox():
    m=Mesh()
    rng=Random(513)
    for s in (-1,1):
        for i in range(3):
            m.box((0,.076+i*.081,s*.143),(1.56,.078,.041),10 if i!=1 else 6,bevel=.005)
        m.box((s*.767,.172,0),(.052,.261,.347),9,bevel=.007)
        m.box((0,.294,s*.148),(1.61,.041,.066),6,bevel=.007)
        for j in (-1,1):
            m.box((.561*s,.155,j*.169),(.057,.282,.019),7,bevel=.003)
        m.box((.561*s,.022,0),(.055,.039,.347),7,bevel=.004)
        for y in (.073,.245):
            _stud(m,.561*s,y,.18)
    m.box((0,.137,0),(1.53,.222,.263),15)
    for i in range(13):
        x=(i-6)*.108
        for j in range(14):
            t=rng.uniform(0,tau)
            leaf(m,(x,.242,.05),t,rng.uniform(.105,.248),rng.uniform(.062,.307),
                 rng.uniform(.023,.061),rng.choice((31,13,30,8,13)))
        for k in range(3):
            p=x+rng.uniform(-.084,.084),rng.uniform(.411,.56),rng.uniform(.098,.224)
            sweep(m,[(x,.24,0),p],.007,13,4)
            blossom(m,p,rng.uniform(.036,.068),rng.choice((40,40,12,28)),22)
    return m


def runner():
    m=Mesh()
    m.box((0,.011,0),(1.72,.022,1.124),21,bevel=.006)
    for s in (-1,1):
        for d,w,p in ((.505,.024,40),(.453,.044,20),(.397,.011,26)):
            m.box((0,.023,d*s),(1.68,.003,w),p)
        for j in range(39):
            x=(j-19)*.042
            m.beam((x,.01,.55*s),(x+.004*cos(j),.009,(.617+.006*sin(j*4))*s),.014,.009,40)
    # Alternating nested lozenges woven into the central band.
    for i in range(-3,4):
        x=i*.232
        for r,p in ((1.,40),(.67,20),(.41,26)):
            for s in (-1,1):
                for sign in (-1,1):
                    m.beam((x+s*.118*r,.024,0),(x,.024,sign*.334*r),.015,.006,p)
    return m


def chair():
    m=Mesh()
    # Fan the back slats and stagger their crowns. The seat falls away
    # toward the rake of the back, between two wide flat armrests.
    for s in (-1,1):
        m.beam((s*.305,.044,-.49),(s*.305,.405,.333),.046,.087,6,.007)
        m.box((s*.325,.316,.275),(.063,.632,.101),10,bevel=.008)
        m.beam((s*.303,.145,-.246),(s*.303,.704,-.393),.056,.048,9,.006)
        m.box((s*.35,.626,.012),(.134,.051,.84),10,tilt=.038,bevel=.015)
        # Raised through-tenons and leather cuffs wrap the end grain of
        # each arm. A tapered brace carries the load to the front upright.
        m.box((s*.325,.43,.279),(.077,.099,.111),9,bevel=.008)
        m.beam((s*.316,.427,.297),(s*.318,.306,.129),.041,.05,6,.006)
        m.box((s*.35,.613,.37),(.123,.058,.049),9,tilt=.038,bevel=.008)
        pin(m,(s*.35,.642,.371),(0,1,0),.012)
        pin(m,(s*.364,.427,.279),(s,0,0),.015)
        m.box((s*.325,.047,.275),(.071,.036,.105),9,bevel=.004)
        m.beam((s*.327,.483,.281),(s*.327,.603,.414),.048,.033,6,.003)
        for h in (.358,.552):
            _stud(m,.322*s,h,.326,.011)
    # Carry the rear seat edge and the fan of back slats on the same
    # stretcher, mortised into both sloping runners.
    m.box((0,.243,-.164),(.624,.163,.102),6,bevel=.007)
    m.box((0,.351,.326),(.608,.103,.056),6,bevel=.009)
    m.box((0,.129,.26),(.614,.055,.043),10,bevel=.006)
    for s in (-1,1):
        m.beam((s*.304,.167,.268),(s*.169,.312,.314),.044,.049,9,.005)
        _stud(m,s*.254,.352,.354,.014)
    for i in range(7):
        m.box((0,.338+i*.014,-.161+i*.087),(.584,.038,.08),10 if i%3 else 6,
              tilt=-.152,bevel=.007)
    for i in (-3,-2,-1,0,1,2,3):
        h=1.132-.012*i*i
        a=(i*.071,.295,-.196+.002*i*i)
        b=(i*.086,h,-.198-.377*(h-.295)+.006*i*i)
        m.beam(a,b,.065,.046,10 if i%2 else 6,.008)
        _stud(m,i*.078,.701,-.323+.004*i*i,.008)
    m.box((0,.685,-.374),(.724,.084,.052),9,tilt=-.334,bevel=.007)
    # Soft seat pad and piping contrast with the warm stained timber.
    pad(m,(0,.439,.063),(.535,.087,.437),20,tilt=-.154,welt=40)
    for s in (-1,1):
        x=s*.215
        sweep(m,[(x,.394,-.111),(x,.427,-.156),(x,.45,-.22)],.009,20)
    return m


def drum():
    m=Mesh()
    # Individually cupped barrel staves with inset gaps, keyed iron hoops
    # and a breadboard top with rounded ends.
    for i in range(18):
        a=i*tau/18
        def p(t,h,r):
            return (r*cos(a+t),h,r*sin(a+t))
        for y,r,h,s in ((0,.214,.211,.25),(.211,.25,.446,.219)):
            w=pi/18-.006
            m.quad(p(-w,y,r),p(-w,h,s),p(w,h,s),p(w,y,r),10 if i%3 else 6)
            for side in (-1,1):
                u=side*w
                m.quad(p(u,y,r),p(u,h,s),p(u,h,.197),p(u,y,.194),9)
    lathe(m,[(0,0),(0,.213),(.21,.235),(.442,.209)],9,18)
    for y,r in ((.042,.227),(.216,.254),(.396,.232)):
        lathe(m,[(y-.021,r-.006),(y-.016,r+.004),(y+.018,r+.004),(y+.022,r-.004)],7,24)
        for i in range(6):
            t=(i+.5)*tau/6
            pin(m,(r*cos(t),y,r*sin(t)),(cos(t),0,sin(t)),.009)
    lathe(m,[(.439,0),(.439,.301),(.452,.315),(.473,.315),(.48,.303),(.48,0)],9,28)
    for i in range(-4,5):
        m.box((0,.49,i*.069),(2*sqrt(.317**2-(abs(i)*.069+.019)**2),.038 if i%2==0 else .033,.066),
              10 if i%3 else 6,bevel=.006)
    # Exposed end grain of dowels, inset into the wider breadboards.
    for i in (-3,-1,1,3):
        for s in (-1,1):
            x=s*sqrt(.262**2-(i*.069)**2)
            lathe(m,[(.505,.012),(.507,.012),(.509,.009),(.509,0)],9,8,x,i*.069)
    return m


def coffee():
    m=Mesh()
    # Tapered speckled-enamel pot with an arched bail and two open cups.
    x,z=-.052,-.075
    # Unwrap each enameled body as a single strip. Resetting the glaze
    # for each angular facet repeats the same row of pinpricks around it.
    lathe(m,[(0,0),(0,.097),(.012,.102),(.038,.103),(.184,.086),
             (.205,.072),(.216,.072)],31,24,x,z)
    lathe(m,[(.208,.073),(.215,.08),(.221,.08),(.222,.068),(.244,.046),
             (.25,0)],7,24,x,z)
    m.profile(x,z,[(.246,.016),(.261,.018),(.27,.026),(.282,.023),(.285,0)],10,12,True)
    sweep(m,[(x-.091*cos(i*pi/14),.174+.172*sin(i*pi/14),z) for i in range(15)],.006,7,8)
    lathe(m,[(.034,.102),(.038,.103),(.043,.102)],11,24,x,z)
    lathe(m,[(.181,.087),(.186,.09),(.19,.084)],24,24,x,z)
    for s in (-1,1):
        pin(m,(x+s*.09,.176,z),(s,0,0),.012)
    sweep(m,[(x-.068,.116,z),(x-.12,.156,z),(x-.15,.205,z),(x-.174,.211,z)],
          [.041,.03,.023,.022],31,12)
    sweep(m,[(x-.165,.21,z),(x-.176,.212,z)],.023,7,12,True)
    for x,z,c,d in ((-.105,.093,12,-1),(.111,.042,24,1)):
        lathe(m,[(0,0),(0,.046),(.007,.05),(.104,.051),(.105,.046),(.079,.046)],
              c,16,x,z)
        lathe(m,[(.098,.052),(.105,.053),(.108,.05),(.106,.046),(.102,.045)],7,16,x,z)
        lathe(m,[(.086,.047),(.086,0)],15,16,x,z)
        lathe(m,[(.017,.05),(.021,.052),(.024,.05)],11,16,x,z)
        sweep(m,[(x+d*(.046+.038*sin(i*pi/10)),.054+.032*cos(i*pi/10),z)
                 for i in range(11)],.007,c,7)
    return m


def skis():
    m=Mesh()
    for x in (-.446,.446):
        m.box((x,.413,-.08),(.078,.826,.074),9,bevel=.008)
        m.box((x,.054,0),(.106,.106,.462),6,bevel=.008)
        m.beam((x,.089,.144),(x,.315,-.07),.045,.053,10,.006)
        for y in (.095,.762):
            _stud(m,x,y,.006,.018)
    for y in (.095,.762):
        m.box((0,y,-.024),(.995,.13,.056),10,bevel=.008)
        for i in range(-2,3):
            m.box((i*.208,y,.069),(.029,.044,.165),9,bevel=.004)
    # Curved tips taper from a broad shoulder. Two contrasting pairs,
    # with individual leather heel plates and metal toe bindings.
    for i in range(4):
        x=(i-1.5)*.206
        h=1.74 if i<2 else 1.92
        part=12 if i<2 else 31
        rows=[(.025,.061,.099),(.32,.073,.088),(.813,.061,.062),
              (h-.236,.082,.028),(h-.123,.085,.046),(h-.056,.077,.086),
              (h-.014,.049,.145),(h,.021,.174)]
        for (u,r,z),(v,s,d) in zip(rows,rows[1:]):
            points=[(x+side*w,y,q+t) for t in (-.01,.01)
                    for y,w,q in ((u,r,z),(v,s,d)) for side in (-1,1)]
            m._prism(points,part,through='y')
        for y,w,z in (rows[0],rows[-1]):
            m.box((x,y,z),(w*2,.013,.023),7,bevel=.003)
        for j in range(3):
            y=h-.303-j*.054
            m.box((x,y,.04+.0019*j),(.148,.032 if j!=1 else .011,.013),24 if j!=1 else 11)
        # Edge rail and narrow waist stripe between the bindings.
        m.beam((x,.651,.079),(x,.811,.073),.021,.006,24)
        for y in (.568,.895):
            z=.061-(y-.81)*.03
            m.box((x,y,z+.024),(.097,.132,.038),7,bevel=.008)
            m.box((x,y+.019,z+.057),(.109,.056,.05),45,bevel=.009)
            m.box((x,y+.019,z+.086),(.049,.034,.014),11,bevel=.003)
    return m


def firewood():
    m=Mesh()
    rng=Random(234)
    for s in (-1,1):
        for t in (-1,1):
            x,z=s*.552,t*.159
            m.box((x,.404,z),(.066,.808,.065),7,bevel=.007)
            m.box((x,.79,z),(.087,.037,.083),11,bevel=.004)
        m.box((.552*s,.725,0),(.033,.047,.355),7,bevel=.006)
        m.box((0,.096,.157*s),(1.175,.072,.072),6,bevel=.007)
    for j in range(4):
        for i in range(6-j%2):
            x=(i-2.5+j%2*.5)*.171
            y=.219+j*.151+rng.uniform(-.004,.004)
            r=rng.uniform(.078,.088)
            z=rng.uniform(.216,.265)
            bark=rng.choice([6,9,27])
            sweep(m,[(x,y,-.226),(x,y,z)],r,bark,9)
            for side,p in ((z,1),(-.226,-1)):
                # A fresh sawn end is flat. The rounded normals on a second
                # capped cylinder carried the bark shadow right over the cut.
                cut=rng.choice((23,10,23))
                end=side+.004*p
                ring=[(r*cos(k*tau/9),r*sin(k*tau/9)*p) for k in range(9)]
                outer=[(x+a,y+b,side) for a,b in ring]
                inner=[(x+.882*a,y+.882*b,end) for a,b in ring]
                for k in range(9):
                    m.quad(outer[k-1],outer[k],inner[k],inner[k-1],bark)
                    face=((x,y,end),inner[k-1],inner[k])
                    m.tri(*face,cut,uv=[(a,b) for a,b,_ in face])
                    m.normals[inner[k]]=(0,0,p)
            # Off-centre radial checking crack.
            a=rng.uniform(0,tau)
            m.tri((x-.008,y,z+.007),(x+r*.82*cos(a),y+r*.82*sin(a),z+.007),
                  (x+r*.75*cos(a+.063),y+r*.75*sin(a+.063),z+.007),9)
    return m


def sled():
    m=Mesh()
    # Steam-bent ash runners curl over the nose into the tow bar.
    for x in (-.216,.216):
        rail=[(x,.041,-.709),(x,.028,-.62),(x,.028,.414)]
        rail.extend((x,.208-.18*cos(i*pi/14),.414+.18*sin(i*pi/14)) for i in range(1,15))
        sweep(m,rail,.028,10,9,True)
        sweep(m,[(a,y-.021,z) for a,y,z in rail[:8]],.011,45,6,True)
        for z in (-.484,.014,.368):
            m.beam((x,.045,z-.036),(x,.231,z),.034,.044,12,.004)
            pin(m,(x,.209,z),(1 if x>0 else -1,0,0),.014)
        m.beam((x,.055,-.498),(x,.204,-.274),.018,.031,9,.003)
        m.beam((x,.055,.328),(x,.204,.114),.018,.031,9,.003)
    for i in range(-2,3):
        m.box((i*.095,.244,-.091),(.087,.034,1.098),10 if i%2 else 6,bevel=.008)
        for z in (-.47,.368):
            m.profile(i*.095,z,[(.259,.007),(.263,.007),(.265,0)],11,7)
    for z in (-.484,.014,.368):
        m.box((0,.211,z),(.51,.041,.047),12,bevel=.005)
    sweep(m,[(-.26,.39,.412),(.26,.39,.412)],.025,12,10,True)
    for s in (-1,1):
        sweep(m,[(s*.181,.39,.412),(s*.201,.39,.412)],.026,11,10)
    sweep(m,[(-.19*cos(i*pi/18),.391-.196*sin(i*pi/18),.414+.307*sin(i*pi/18))
             for i in range(19)],.011,40,6)
    return m


def waypost():
    m=Mesh()
    m.box((0,1.22,0),(.181,2.44,.181),6,bevel=.012)
    for h in (.19,.82,2.37):
        m.box((0,h,0),(.195,.066,.195),7,bevel=.006)
    m.profile(0,0,[(2.419,.163),(2.464,.163),(2.553,.021),(2.561,0)],9,4)
    for s,h,p in ((-1,2.136,8),(1,1.732,12)):
        m.box((s*.295,h,.125),(1.062,.301,.084),p,bevel=.012)
        m.box((s*.819,h,.125),(.211,.211,.081),p,roll=pi/4,bevel=.005)
        for d in (-1,1):
            _stud(m,0,h+d*.083,.173,.016)
            m.beam((s*.714,h+.089*d,.173),(s*.815,h,.173),.031,.013,24,.003)
            m.box((s*.326,h+d*.129,.168),(.74,.009,.006),11)
        for j in range(3):
            y=h-.081
            x=s*(.206+j*.143)
            r=.137 if j==1 else .086
            m.tri((x-r,y,.175),(x+r,y,.175),(x,y+r*1.42,.175),24)
            m.tri((x,y+r*1.42,.176),(x+r,y,.176),(x+.14*r,y,.176),23)
    return m


def beacon():
    m=Mesh()
    m.box((0,.051,0),(.238,.102,.238),3,bevel=.015)
    m.box((0,.244,0),(.187,.309,.187),3,bevel=.013)
    m.box((0,.394,0),(.216,.069,.216),7,bevel=.009)
    m.box((0,.448,0),(.228,.043,.228),11,bevel=.005)
    m.box((0,.579,0),(.181,.242,.181),35,bevel=.008)
    for s in (-1,1):
        for t in (-1,1):
            m.box((s*.09,.575,t*.09),(.023,.237,.023),8,bevel=.003)
            m.beam((s*.084,.465,t*.099),(-s*.084,.691,t*.099),.01,.01,7)
    m.box((0,.703,0),(.258,.048,.258),7,bevel=.008)
    for y in (.112,.351):
        m.box((0,y,0),(.199,.018,.199),11,bevel=.004)
    for s in (-1,1):
        for t in (-1,1):
            # Folded sheet-metal return and bright rivets on the hood.
            m.beam((s*.136,.731,t*.136),(s*.027,.836,t*.027),.014,.014,11)
            pin(m,(s*.078,.701,t*.127),(0,0,t),.009)
    # Align the four roof vertices to the corners of the glazing below.
    for s in (-1,1):
        m.quad((-.139,.725,s*.139),(.139,.725,s*.139),(.027,.837,s*.027),(-.027,.837,s*.027),8)
        m.quad((s*.139,.725,-.139),(s*.139,.725,.139),(s*.027,.837,.027),(s*.027,.837,-.027),8)
    m.box((0,.726,0),(.278,.026,.278),7,bevel=.006)
    # Broad copper drip lip preserves the original lantern clearance.
    lathe(m,[(.702,.135),(.71,.19),(.714,.197),(.721,.197),(.733,.138)],11,24)
    m.profile(0,0,[(.83,.041),(.841,.041),(.841,0)],11,12)
    m.profile(0,0,[(.826,.024),(.856,.035),(.88,.032),(.903,0)],11,12,True)
    return m


def cowl():
    m=Mesh()
    # Clear the chimney throat with a ventilated hood, overhanging the
    # masonry on four sides. Each roof plane has a standing copper seam.
    for s in (-1,1):
        for t in (-1,1):
            x,z=s*.309,t*.314
            m.box((x,.205,z),(.062,.41,.062),7,bevel=.006)
            m.beam((x,.462,z),(s*.041,.695,t*.042),.038,.037,11,.004)
        for h in (.034,.376):
            m.box((0,h,.346*s),(.731,.064,.055),7,bevel=.006)
            m.box((.341*s,h,0),(.054,.064,.654),7,bevel=.006)
    m.box((0,.399,0),(1.019,.039,1.019),9,bevel=.008)
    # Louvred spark screen returns into the upright on either side.
    for side in (-1,1):
        for h in (.128,.209,.29):
            m.box((0,h,.312*side),(.58,.018,.089),7,tilt=side*.33,bevel=.003)
            m.box((.308*side,h,0),(.58,.018,.089),7,tilt=side*.33,yaw=pi/2,bevel=.003)
    for s in (-1,1):
        for t in (-1,1):
            m.beam((s*.511,.422,t*.511),(s*.038,.679,t*.038),.046,.043,11,.004)
    for s in (-1,1):
        m.quad((-.517,.419,s*.517),(-.041,.676,s*.041),(.041,.676,s*.041),(.517,.419,s*.517),8)
        m.quad((s*.517,.419,.517),(s*.041,.676,.041),(s*.041,.676,-.041),(s*.517,.419,-.517),8)
    lathe(m,[(.661,.082),(.696,.082),(.704,.031),(.751,.022),(.779,0)],11,12)
    return m


def pieces():
    yield 'crest','Snowflake Crest','decor',crest()
    yield 'festoon','Evergreen Lights','decor',festoon()
    yield 'pendant','Copper Pendant','decor',pendant()
    yield 'windowbox','Alpine Window Box','planter',windowbox()
    yield 'runner','Wool Runner','decor',runner()
    yield 'chair','Adirondack Chair','decor',chair()
    yield 'drum','Stave Table','decor',drum()
    yield 'coffee','Enamel Coffee Set','decor',coffee()
    yield 'skis','Ski Rack','decor',skis()
    yield 'logs','Firewood Crib','decor',firewood()
    yield 'sled','Ash Toboggan','decor',sled()
    yield 'waypost','Trail Waypost','decor',waypost()
    yield 'beacon','Path Lantern','decor',beacon()
    yield 'cowl','Chimney Cowl','architecture',cowl()
    from entrances import model
    yield 'door','Chalet Double Door','door',model('cabin.door')


descriptions = {
    'crest': 'A six-branch snowflake on a spruce green medallion edged in brass and oak.',
    'festoon': 'A gently draped evergreen garland with thirteen glowing amber bulbs.',
    'pendant': 'A copper shade shelters a warm six-sided lantern for porch beams and high eaves.',
    'windowbox': 'A cedar trough with iron straps, red alpine blossoms and cream flowers.',
    'runner': 'A fringed red wool rug with a repeating cream and green diamond weave.',
    'chair': 'A wooden deck chair with broad armrests, a fan-shaped back and a piped teal cushion.',
    'drum': 'A low round table built from barrel staves and dark iron hoops.',
    'coffee': 'An evergreen enamel coffee pot with an arched handle and two full cups.',
    'skis': 'A freestanding timber rack with two pairs of curved red and blue touring skis.',
    'logs': 'A low iron rack of cut firewood with brass caps and visible end grain.',
    'sled': 'A wooden toboggan with curved ash runners, red braces and a loop of tow rope.',
    'waypost': 'Two painted arrows with mountain motifs point to opposite ends of the trail.',
    'beacon': 'A small glowing path light on a stone base with crossed iron guards.',
    'cowl': 'A vented chimney hood with a steep green roof and raised brass seams.',
    'door': 'Twin timber doors with clear upper lights and wrought iron straps.',
}


def layout(put):
    # The deck surface is at zero. Keep a clear path to the double doors.
    put('door',0.,0.,2.12)
    put('crest',0,3.695,4.75)
    put('cowl',-2.62,7.104,-1.66)
    for s in (-1,1):
        put('festoon',1.92*s,2.062,4.695)
        put('pendant',2.54*s,2.971,5.185)
        put('windowbox',2.548*s,.768,4.741)
        for step in (0,4):
            put('beacon',1.32*s,-.053-.195*step,4.94+.36*step,0,.83)
    put('runner',0,.001,3.254)
    put('chair',-2.695,0,3.24,.358)
    put('drum',-1.582,0,3.658)
    put('coffee',-1.582,.508,3.658,-.385)
    put('skis',3.462,0,3.053,-pi/2)
    put('logs',2.15,0,3.047,.054)
    put('sled',2.372,0,3.942,pi/2)
    put('waypost',2.331,-1.83,6.605,-.295)
