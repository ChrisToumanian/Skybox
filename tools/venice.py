"""Author the individual Venetian .skypacks and the collection ZIP."""
import json
import sys
import zipfile
from pathlib import Path
sys.dont_write_bytecode=True
sys.path.insert(0,str(Path(__file__).resolve().parent))
from venice_mesh import *
import pack

def boat(launch):
    from venice_cafe import sweep
    m=Mesh()
    half=3.45 if launch else 2.2
    def pt(t,u):
        breadth=(1-abs(t)**2.4)**.71
        if launch and t<0: breadth=1-.265*t*t
        x=(1.11 if launch else .47)*sin(u*1.37)*breadth
        y=(.42 if launch else .195)*(1-2*cos(u*pi*.5)) + (.20 if launch else .192)*t**4
        if launch: y+=.163*u*u
        # Lift the keel where it meets the stem. The gunwale and waterline
        # stay in place but the bow no longer ends in a vertical blade.
        y+=(.47 if launch else .305)*max(t if launch else abs(t),0)**8*cos(u*pi*.5)
        return x,y,half*t
    # Continuous profile sweeps keep reflected highlights unbroken along
    # the sheer. The narrow lower stripe is inlaid just outside the hull.
    def trim(t,s,u,profile):
        x,y,z=pt(t,s*u)
        return [(x+s*r,y+h,z) for r,h in profile]
    for j in range(32):
        a,b=j/16-1,(j+1)/16-1
        for i in range(-7,7):
            u,v=i/7,(i+1)/7
            # The canoe has a varnished cedar interior and a darker keel.
            finish=9 if abs(i+.5)>4 else 7
            if launch: finish=9 if abs(i+.5)>5 else 1 if abs(i+.5)>3 else 20
            girth=1.38 if launch else .625
            m.quad(pt(a,u),pt(b,u),pt(b,v),pt(a,v),finish,
                   uv=[(t*half,w*girth) for t,w in ((a,u),(b,u),(b,v),(a,v))])
        for s in (-1,1):
            for u,profile,finish in [
                    (1,[(-.02,-.018),(-.02,.008),(-.012,.02),(.012,.02),
                        (.018,.012),(.018,-.01),(.012,-.018)],10 if launch else 6),
                    (.85,[(.005,.009),(.009,.004),(.009,-.008)],11)]:
                first=trim(a,s,u,profile)
                last=trim(b,s,u,profile)
                for k in range(1,len(first)):
                    face=first[k-1],last[k-1],last[k],first[k]
                    face=face if s>0 else face[::-1]
                    m.quad(*face,finish,uv=[(z,y) for x,y,z in face])
        if abs((a+b)*.5)>.70 or launch:
            deck=pt(a,-1),pt(b,-1),pt(b,1),pt(a,1)
            m.quad(*deck,10,uv=[(z,x) for x,y,z in deck])
    # Painted cove line widens into a pinstriped swallowtail at each end.
    # Follow the hull station for station to keep it flush, even at the bow.
    for side in (-1,1):
        for sign in ((1,) if launch else (-1,1)):
            def fillet(j,w):
                t=sign*j/16
                x,y,z=pt(t,side*.85)
                return x+side*.012,y+w,z
            for j in range(9,15):
                a=.051*sin((j-9)*pi/6)
                b=.051*sin((j-8)*pi/6)
                for s in (-1,1):
                    m.quad(fillet(j,s*a),fillet(j+1,s*b),fillet(j+1,s*(b+.008)),
                           fillet(j,s*(a+.008)),11)
            m.quad(fillet(11,0),fillet(12,.022),fillet(13,0),fillet(12,-.022),24)
    if launch:
        # Crown the coach roof and roll both edges down into the drip rails.
        cross_section=[(-.905,1.044),(-.905,1.072),(-.894,1.086)]
        cross_section += [(i*.108,1.181-.084*(i/8)**2) for i in range(-8,9)]
        cross_section += [(.894,1.086),(.905,1.072),(.905,1.044)]
        for (x,y),(q,r) in zip(cross_section,cross_section[1:]):
            m.quad((x,y,-2.29),(x,y,1.85),(q,r,1.85),(q,r,-2.29),1,
                   uv=((x,-2.29),(x,1.85),(q,1.85),(q,-2.29)))
            for z in (-2.29,1.85):
                face=((x,y,z),(q,r,z),(q,1.041,z),(x,1.041,z))
                m.quad(*(face if z<0 else reversed(face)),2)
        m.box((0,1.039,-.22),(1.811,.025,4.14),9,bevel=.01)
        m.box((0,.651,-.06),(1.783,.139,3.91),9,bevel=.024)
        m.box((0,.702,-.07),(1.833,.046,4.04),10,bevel=.012)
        # Recessed roof hatch in a polished brass and teak surround.
        m.box((0,1.18,-.91),(.884,.075,1.044),9,bevel=.024)
        m.box((0,1.218,-.91),(.811,.015,.954),11,bevel=.006)
        m.box((0,1.226,-.91),(.768,.012,.91),8,bevel=.004)
        for z in (-1.066,-.754):
            m.box((0,1.236,z),(.791,.021,.028),10,bevel=.008)
        # Twin teak roof rails on short cast-brass shoes. Each rail
        # bends down to its own supports rather than passing through glass.
        for s in (-1,1):
            x=.614*s
            for z in (-1.795,.079,1.425):
                m.box((x,1.155,z),(.079,.087,.106),11,bevel=.012)
            sweep(m,[(x,1.184,-1.882),(x,1.21,-1.745),(x,1.21,1.366),
                     (x,1.184,1.474)],[.014,.021,.021,.014],10,8,True)
        # Coaming and staggered caulking follow the raised foredeck.
        # Interpolate the same stations as the hull, including the last
        # few millimetres of curvature at the bow.
        for j in range(10,16):
            def plank(k,t):
                x,y,z=pt(k/16,1)
                return t*x,y+.003,z
            for i in range(-4,5):
                u=i*.2
                m.quad(plank(j,u-.006),plank(j+1,u-.006),
                       plank(j+1,u+.006),plank(j,u+.006),27)
        # Recess the cabin behind actual glazing. In profile, the seat
        # backs and the opposite set of mullions give the panes depth.
        def pane(lo,hi,post):
            def p(x,y):
                return tuple((a+(b-a)*x)*(1-y)+(c+(d-c)*x)*y
                             for a,b,c,d in zip(lo,hi,post(lo),post(hi)))
            for y,h,finish in ((0,.078,7),(.078,.947,0),(.947,1,7)):
                m.quad(p(0,y),p(1,y),p(1,h),p(0,h),finish)
            m.beam(lo,post(lo),.053,.047,10)
            m.beam(p(0,.028),p(1,.028),.021,.022,11)
        m.box((0,.732,-.104),(1.708,.017,3.782),9)
        m.box((0,1.014,-.14),(1.598,.027,3.842),9)
        for z in (-1.651,-.693,.285,1.134):
            for s in (-1,1):
                m.box((s*.462,.783,z),(.544,.169,.105),9,tilt=-.15,bevel=.031)
                m.box((s*.462,.889,z-.016),(.269,.092,.109),21,bevel=.029)
        for s in (-1,1):
            def high(v): return s*.814,1.039,v[2]-.156
            for j in range(5):
                a=-2.05+j*.81
                pane((s*.90,.715,a),(s*.90,.715,a+.81),high)
            m.beam((s*.90,.715,2.),(s*.814,1.039,1.844),.079,.058,9)
            m.box((s*.902,1.067,-.225),(.016,.015,4.115),11)
            m.box((s*.916,.698,-.07),(.013,.009,3.986),11)
            # Deck handrails and raised chromed mooring cleats.
            rails=[]
            for x,z in ((.817,-2.64),(.939,-1.46),(.98,-.3),(.98,.83),(.925,1.79)):
                rail=(s*x,.764,z)
                sweep(m,[(s*x,pt(z/half,1)[1]-.015,z),rail],.016,11)
                rails.append(rail)
            sweep(m,rails,.019,24,8)
            # Short mooring line over the stern rail, with a cast eye
            # and a two-tone fender hanging just outside the tumblehome.
            x,z=s*1.005,-2.683
            sweep(m,[(s*.828,.742,-2.6),(s*.834,.792,-2.6),
                     (s*.961,.736,-2.659),(x,.659,z),(x,.524,z)],.013,23,6)
            m.profile(x,z,[(.176,.025),(.188,.053),(.213,.077),(.242,.085),
                           (.467,.085),(.502,.076),(.523,.048),(.525,.024)],24,10,True)
            for y in (.244,.434):
                m.profile(x,z,[(y,.084),(y+.007,.087),(y+.027,.087),(y+.034,.084)],8,10,True)
            m.profile(x,z,[(.519,.031),(.552,.031),(.559,0)],11,8)
            for z in (-3.1,2.52):
                x=s*(.671 if z<0 else .495)
                y=pt(z/half,1)[1]
                m.box((x,y+.034,z),(.055,.083,.078),7)
                m.box((x,y+.082,z),(.048,.036,.231),1,bevel=.012)
            m.profile(s*.684,2.143,[(.592,.07),(.694,.07),(.709,.051)],11,12)
            m.profile(s*.684,2.143,[(.709,.051),(.744,.05),(.764,.019),(.767,0)],12 if s<0 else 8,12)
        for z in (-2.05,2.):
            for j in range(3):
                pane((-.9+j*.6,.715,z),(-.3+j*.6,.715,z),lambda v:(v[0]*.9044,1.039,z-.156))
        # Small pivoting wipers are mounted on the raked forward screen.
        for s in (-1,1):
            sweep(m,[(s*.728,.718,2.024),(s*.505,.814,1.972)],.009,7,6)
            sweep(m,[(s*.327,.819,1.969),(s*.726,.793,1.985)],.011,7,6)
        # Rounded transom capped in mahogany; match the changing hull section.
        for i in range(-7,7):
            a,b=pt(-1,i/7),pt(-1,(i+1)/7)
            m.quad(a,b,(b[0],.783,-3.45),(a[0],.783,-3.45),9)
        m.box((0,.568,-3.467),(.42,.158,.05),1)
        m.box((0,.568,-3.492),(.326,.076,.006),8)
        for i in range(-3,4):
            m.box((i*.154,.722,-2.894),(.151,.079,.447),21,tilt=.135,bevel=.03)
        for s in (-1,1):
            m.box((s*.57,.731,-2.893),(.059,.121,.504),10,tilt=.135)
            m.beam((s*.62,.768,-3.185),(s*.62,.93,-3.252),.029,.029,11)
            m.profile(s*.65,-3.374,[(.77,.066),(.807,.066),(.822,0)],12,10)
        m.box((0,.908,-3.247),(1.395,.225,.106),10,tilt=-.31,bevel=.026)
        m.box((0,.912,-3.196),(1.193,.173,.085),21,tilt=-.31,bevel=.035)
        # Tapering roof beacon over a brass foot.
        m.profile(0,.83,[(1.169,.124),(1.213,.12),(1.246,.077),(1.258,.045)],11,16)
        m.beam((0,1.247,.83),(0,1.491,.79),.033,.033,7)
        m.profile(0,.79,[(1.467,.021),(1.481,.057),(1.501,.057)],11,12)
        m.profile(0,.79,[(1.50,.043),(1.56,.043),(1.582,.027),(1.586,0)],35,12)
    else:
        # Piped oxblood leather cushions with shallow buttoned channels.
        for z in (-1.18,0,.94):
            # The ends of a rectangular thwart previously pierced the hull.
            # Scribe each end to the hull at the lowest point of the timber.
            spans=[2*abs(pt((z+dz)/half,.713)[0]) for dz in (-.14,.14)]
            span=min(spans)
            plank=[(spans[i>>2]*(.5 if i&1 else -.5),.074+.044*bool(i&2),
                    z+(.14 if i&4 else -.14)) for i in range(8)]
            m._prism(plank,10,0)
            for x in (-.24,.24): m.box((x,.04,z),(.046,.12,.20),9)
            for i in range(6):
                x=(i-2.5)*span*.144
                section=[(-1,0),(-.94,.59),(-.75,.91),(0,1),(.75,.91),(.94,.59),(1,0)]
                def seat(u,v,s):
                    return x+u*span*.068,.113+v*.034,z+.115*s
                for (a,b),(c,d) in zip(section,section[1:]):
                    m.quad(seat(a,b,-1),seat(a,b,1),seat(c,d,1),seat(c,d,-1),21)
                    for s in (-1,1):
                        m.tri(seat(a,b,s),seat(c,d,s),seat(0,0,s),21)
            for s in (-1,1):
                sweep(m,[(-span*.44,.119,z+.119*s),(span*.44,.119,z+.119*s)],.005,11)
        for z in (-1.31,-.76,-.42,.42,.76,1.31):
            def rib(i):
                x,y,v=pt(z/half,i)
                return x*.89,y+.016,v
            for side in (-1,1):
                sweep(m,[rib(.2*side*i) for i in range(5)],.018,10)
        for side in (-1,1):
            for z in (-.22,.24):
                m.profile(side*.441,z,[(.169,.022),(.208,.032),(.222,.02),(.222,0)],11,10)
        for j in range(-3,4):
            m.box((j*.062,-.093,0),(.057,.021,2.44),9,bevel=.006)
        # A stowed ash paddle, clear of both the centre seat and the
        # painter. The spoon blade is cambered above the floor boards.
        sweep(m,[(-.225,-.038,-.376),(-.197,-.054,.661),(-.196,-.047,.746)],
              [.022,.015,.019],10,8,True)
        sweep(m,[(-.254,-.048,.744),(-.22,-.046,.751),(-.172,-.046,.751),
                 (-.139,-.048,.744)],[.012,.02,.02,.012],10,8,True)
        previous=None
        for z,w,cy in ((-.305,.018,-.039),(-.412,.035,-.042),(-.562,.076,-.05),
                       (-.769,.082,-.045),(-.848,.069,-.036),(-.88,.038,-.024)):
            row=[(-.215+w*i,cy+i*i*.012,z) for i in (-1.,-.18,.18,1.)]
            if previous:
                for j,mat in enumerate((10,23,10)):
                    m.quad(previous[j],previous[j+1],row[j+1],row[j],mat)
            previous=row
        # A continuous coil of braided painter in the bow footwell, with
        # a loop up to the brass fairlead. Keep the middle seat clear.
        line=[]
        for i in range(51):
            t=i*tau/14
            radius=.036+i*.0014
            line.append((.053+radius*cos(t),-.073+.0002*i,1.102+radius*sin(t)))
        line.extend([(.196,-.052,1.20),(.274,.074,1.274),(.32,.177,1.316),
                     (.293,.21,1.41),(.226,.228,1.58),(.143,.25,1.678)])
        sweep(m,line,.009,23,6,True)
        m.profile(.143,1.678,[(.251,.014),(.274,.014),(.28,.021),(.284,0)],11,8)
        for s in (-1,1):
            m.beam((0,.27,s*2.05),(0,.40,s*2.2),.056,.074,6)
            m.beam((0,.40,s*2.2),(0,.463,s*2.18),.035,.062,11)
            # Small brass compass rose inlaid into each foredeck.
            def inlay(t,r):
                z=1.79+r*sin(t)
                return r*.71*cos(t),pt(z/half,1)[1]+.007,z*s
            for i in range(16):
                t=i*pi/8
                r=.125 if i%2==0 else .052
                q=.052 if i%2==0 else .125
                m.tri(inlay(t,r),inlay(t+pi/8,q),inlay(0,0),11 if i%2 else 23)
            for i in range(24):
                a,b=i*tau/24,(i+1)*tau/24
                m.quad(inlay(a,.133),inlay(b,.133),inlay(b,.143),inlay(a,.143),11)
    return m

def pieces():
    for key,name,part in [('stucco','Lime Stucco',16),('sienna','Sienna Stucco',18),
                          ('ochre','Ochre Stucco',17),('rose','Rose Stucco',19)]:
        m=Mesh()
        m.box((0,0,0),(2,3,.34),part)
        yield key,name,m
    m=Mesh()
    m.cap=.23
    for y,h,d,p in ((.06,.12,.55,3),(.52,.80,.45,2),(.95,.10,.49,1)):
        m.box((0,y,0),(2,h,d),p)
    for s in (-1,1):
        # Undercut the coping on both sides with a continuous drip mould.
        # Leave flush square ends for adjoining lengths of canal wall.
        lip=((.858,.224),(.898,.253),(.91,.253),(.929,.244))
        for (y,z),(h,d) in zip(lip,lip[1:]):
            a,b=-s,s
            m.quad((a,y,s*z),(b,y,s*z),(b,h,s*d),(a,h,s*d),23 if d>.25 else 25)
            for x in (-1,1):
                face=((x,y,s*.219),(x,h,s*.219),(x,h,s*d),(x,y,s*z))
                m.quad(*(face if x==s else face[::-1]),23)
    # Ease just the two long edges of the coping. Square ends still meet
    # flush when several stretches are joined along a canal.
    cap=[(1.,-.29),(1.068,-.29),(1.08,-.285),(1.08,.285),(1.068,.29),(1.,.29)]
    for i,(a,b) in enumerate(cap):
        u,v=cap[i-1]
        m.quad((-1,u,v),(-1,a,b),(1,a,b),(1,u,v),41)
    for x in (-1,1):
        for i in range(1,len(cap)-1):
            m.tri((x,*cap[0]),(x,*cap[i]),(x,*cap[i+1]),41)
    yield 'plinth','Lagoon Plinth',m
    m=Mesh()
    for i in range(12):
        x=(i-5.5)*.225
        p=21 if i%2 else 40
        # Tensioned canvas, dropped scallops and an embroidered hem.
        def edge(s,t):
            y=.422-.388*t-(.087+.015*(1-s*s))*sin(pi*t)
            return x+s*.1125,y,t*1.033-.516
        for j in range(8):
            t=j/8
            for s in (-1,0):
                face=edge(s,t),edge(s,t+.125),edge(s+1,t+.125),edge(s+1,t)
                m.quad(*face,p,uv=[(u,w) for u,v,w in face])
            if not i%3:
                m.beam(edge(-1,t),edge(-1,t+.125),.007,.009,23)
        # A single continuous valance. The rolled piping and inset stripe
        # follow the scallop instead of a row of overlapping straight rods.
        prev=None
        for j in range(11):
            u=j*pi/10
            y=-.131-.092*sin(u)
            sway=.012*sin(u)**2
            section=[(.034,.517),(.026,.525),(.011,.528),
                     (y+.031,.521+sway),(y+.024,.521+sway),
                     (y+.009,.521+sway),(y+.004,.526+sway),(y,.52+sway)]
            row=[(x-.1125*cos(u),h,d) for h,d in section]
            if prev:
                for k,finish in enumerate((p,p,p,11,p,11,11)):
                    face=prev[k],prev[k+1],row[k+1],row[k]
                    m.quad(*face,finish,uv=[(a,b) for a,b,c in face])
            prev=row
    for x in (-1.31,1.31):
        m.beam((x,-.2,-.5),(x,.02,.5),.032,.032,7)
        m.beam((x,.16,-.483),(x,-.074,.079),.022,.023,6)
        m.box((x,-.074,.08),(.047,.047,.056),11,tilt=.22,bevel=.006)
    m.box((0,.431,-.514),(2.725,.056,.073),9,bevel=.013)
    for x in (-1.317,1.317):
        m.box((x,-.035,-.519),(.066,.46,.05),7)
        for y in (-.216,.144):
            m.box((x,y,-.489),(.033,.033,.014),11,roll=pi/4)
        m.box((x,.032,.507),(.079,.078,.075),11,roll=.785)
        m.box((x,.032,.546),(.049,.049,.012),6,roll=.785)
    yield 'awning','Striped Awning',m
    yield 'launch','Water Taxi',boat(True)
    yield 'canoe','Lagoon Canoe',boat(False)
    from venice_windows import pieces as windows
    from venice_stone import pieces as stone
    yield from windows()
    yield from stone()
    from venice_cafe import pieces as cafe
    yield from cafe()

def build(dest):
    dest.mkdir(exist_ok=True,parents=True)
    with zipfile.ZipFile(dest.parent/'Waterfront-Collection.zip','w') as bundle:
        for key,name,m in pieces():
            folder=dest.parent/'venetian-source'/key
            folder.mkdir(parents=True,exist_ok=True)
            kind={"canoe":"canoe","tree":"planter","shade":"parasol","portal":"door"}.get(key,
                   "decor" if key in {"chair","table","cafe","lantern","lattice","fountain","flowers","launch"} else "architecture")
            (folder/'model.owm').write_bytes(m.bake(weld=kind!="architecture"))
            (folder/'icon.png').write_bytes(pack.preview('venice.'+key, m))
            manifest=dict(format=1,id="venice."+key,name=name,kind=kind,
                          model="model.owm",color="C8B09A" if kind=="door" else "E2BA8A",icon="icon.png")
            (folder/'asset.json').write_text(json.dumps(manifest,indent=2))
            path=dest/(name.replace(" ","-")+".skypack")
            pack.pack(folder,path)
            if kind!="door":
                bundle.writestr(zipfile.ZipInfo(path.name),path.read_bytes())

if __name__=="__main__":
    build(Path(sys.argv[1]))
