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
    m=Mesh()
    half=3.45 if launch else 2.2
    def pt(t,u):
        breadth=(1-abs(t)**2.4)**.71
        if launch and t<0: breadth=1-.265*t*t
        x=(1.11 if launch else .47)*sin(u*1.37)*breadth
        y=(.42 if launch else .195)*(1-2*cos(u*pi*.5)) + (.20 if launch else .192)*t**4
        if launch: y+=.163*u*u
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
            finish=7
            if launch: finish=9 if abs(i+.5)>5 else 1 if abs(i+.5)>3 else 20
            m.quad(pt(a,u),pt(b,u),pt(b,v),pt(a,v),finish)
        for s in (-1,1):
            for u,profile,finish in [
                    (1,[(-.02,-.018),(-.02,.008),(-.012,.02),(.012,.02),
                        (.018,.012),(.018,-.01),(.012,-.018)],10 if launch else 6),
                    (.85,[(.005,.009),(.009,.004),(.009,-.008)],11)]:
                first=trim(a,s,u,profile)
                last=trim(b,s,u,profile)
                for k in range(1,len(first)):
                    face=first[k-1],last[k-1],last[k],first[k]
                    m.quad(*(face if s>0 else reversed(face)),finish)
        if abs((a+b)*.5)>.70 or launch:
            m.quad(pt(a,-1),pt(b,-1),pt(b,1),pt(a,1),10)
    if launch:
        # Crown the coach roof and roll both edges down into the drip rails.
        cross_section=[(-.905,1.044),(-.905,1.082),(-.884,1.113)]
        cross_section += [(i*.108,1.181-.084*(i/8)**2) for i in range(-8,9)]
        cross_section += [(.884,1.113),(.905,1.082),(.905,1.044)]
        for (x,y),(q,r) in zip(cross_section,cross_section[1:]):
            m.quad((x,y,-2.29),(x,y,1.85),(q,r,1.85),(q,r,-2.29),1)
            for z in (-2.29,1.85):
                face=((x,y,z),(q,r,z),(q,1.041,z),(x,1.041,z))
                m.quad(*(face if z<0 else reversed(face)),2)
        m.box((0,1.039,-.22),(1.811,.025,4.14),9)
        m.box((0,.651,-.06),(1.783,.139,3.91),9)
        m.box((0,.702,-.07),(1.833,.046,4.04),10)
        # Two-tone smoked glass with a narrow band of reflected sky.
        def pane(lo,hi,post):
            def p(x,y):
                return tuple((a+(b-a)*x)*(1-y)+(c+(d-c)*x)*y
                             for a,b,c,d in zip(lo,hi,post(lo),post(hi)))
            for y,h,finish in ((0,.30,7),(.30,.79,8),(.79,.86,5),(.86,1,7)):
                m.quad(p(0,y),p(1,y),p(1,h),p(0,h),finish)
            m.beam(lo,post(lo),.053,.047,10)
        for s in (-1,1):
            def high(v): return s*.814,1.039,v[2]-.156
            for j in range(5):
                a=-2.05+j*.81
                pane((s*.90,.715,a),(s*.90,.715,a+.81),high)
            m.beam((s*.90,.715,2.),(s*.814,1.039,1.844),.079,.058,9)
            m.box((s*.902,1.067,-.225),(.016,.015,4.115),11)
            m.box((s*.916,.698,-.07),(.013,.009,3.986),11)
            # Deck handrails and raised chromed mooring cleats.
            last=None
            for x,z in ((.817,-2.64),(.939,-1.46),(.98,-.3),(.98,.83),(.925,1.79)):
                rail=(s*x,.764,z)
                m.beam((s*x,pt(z/half,1)[1]-.015,z),rail,.028,.03,11)
                if last:
                    m.beam(last,rail,.032,.029,2)
                last=rail
            for z in (-3.1,2.52):
                x=s*(.671 if z<0 else .495)
                y=pt(z/half,1)[1]
                m.box((x,y+.034,z),(.055,.083,.078),7)
                m.box((x,y+.082,z),(.048,.036,.231),1)
            m.profile(s*.684,2.143,[(.592,.07),(.694,.07),(.709,.051)],11,12)
            m.profile(s*.684,2.143,[(.709,.051),(.744,.05),(.764,.019),(.767,0)],12 if s<0 else 8,12)
        for z in (-2.05,2.):
            for j in range(3):
                pane((-.9+j*.6,.715,z),(-.3+j*.6,.715,z),lambda v:(v[0]*.9044,1.039,z-.156))
        # Rounded transom capped in mahogany; match the changing hull section.
        for i in range(-7,7):
            a,b=pt(-1,i/7),pt(-1,(i+1)/7)
            m.quad(a,b,(b[0],.783,-3.45),(a[0],.783,-3.45),9)
        m.box((0,.568,-3.467),(.42,.158,.05),1)
        m.box((0,.568,-3.492),(.326,.076,.006),8)
        for i in range(-3,4):
            m.box((i*.154,.722,-2.894),(.146,.079,.447),21,tilt=.135)
        for s in (-1,1):
            m.box((s*.57,.731,-2.893),(.059,.121,.504),10,tilt=.135)
            m.beam((s*.62,.768,-3.185),(s*.62,.93,-3.252),.029,.029,11)
            m.profile(s*.65,-3.374,[(.77,.066),(.807,.066),(.822,0)],12,10)
        m.box((0,.908,-3.247),(1.395,.225,.106),10,tilt=-.31)
        m.box((0,.912,-3.196),(1.193,.173,.085),21,tilt=-.31)
        # Tapering roof beacon over a brass foot.
        m.profile(0,.83,[(1.169,.124),(1.213,.12),(1.246,.077),(1.258,.045)],11,16)
        m.beam((0,1.247,.83),(0,1.491,.79),.033,.033,7)
        m.profile(0,.79,[(1.467,.021),(1.481,.057),(1.501,.057)],11,12)
        m.profile(0,.79,[(1.50,.043),(1.56,.043),(1.582,.027),(1.586,0)],35,12)
    else:
        # Piped oxblood leather cushions with shallow buttoned channels.
        for z in (-1.18,0,.94):
            span=.72 if z else .846
            m.box((0,.096,z),(span,.044,.28),10)
            for x in (-.24,.24): m.box((x,.04,z),(.046,.12,.20),9)
            for i in range(6):
                x=(i-2.5)*span*.144
                section=[(-.99,0),(-.98,.59),(-.83,.91),(-.54,1),(.54,1),(.83,.91),(.98,.59),(.99,0)]
                def seat(u,v,s):
                    return x+u*span*.068,.113+v*.034,z+.115*s
                for (a,b),(c,d) in zip(section,section[1:]):
                    m.quad(seat(a,b,-1),seat(a,b,1),seat(c,d,1),seat(c,d,-1),21)
                for s in (-1,1):
                    m.box((x,.127,z+.116*s),(span*.138,.028,.008),21)
            for s in (-1,1):
                m.box((0,.117,z+.124*s),(span*.889,.009,.011),11)
        for z in (-1.31,-.76,-.42,.42,.76,1.31):
            def rib(i):
                x,y,v=pt(z/half,i)
                return x*.89,y+.016,v
            for side in (-1,1):
                m.beam(rib(.82*side),rib(.46*side),.026,.034,10)
                m.beam(rib(.46*side),rib(0),.026,.034,10)
        for side in (-1,1):
            for z in (-.22,.24):
                m.profile(side*.441,z,[(.169,.022),(.208,.032),(.222,.02),(.222,0)],11,10)
        for j in range(-3,4):
            m.box((j*.062,-.093,0),(.057,.021,2.44),9)
        for s in (-1,1):
            m.beam((0,.27,s*2.05),(0,.40,s*2.2),.056,.074,6)
            m.beam((0,.40,s*2.2),(0,.463,s*2.18),.035,.062,11)
            # Small brass compass rose inlaid into each foredeck.
            def inlay(t,r):
                z=1.79+r*sin(t)
                return r*.71*cos(t),pt(z/half,1)[1]+.004,z*s
            for i in range(16):
                t=i*pi/8
                r=.125 if i%2==0 else .052
                q=.052 if i%2==0 else .125
                m.tri(inlay(t,r),inlay(t+pi/8,q),inlay(0,0),11 if i%2 else 23)
    return m

def pieces():
    for key,name,part in [('stucco','Lime Stucco',16),('sienna','Sienna Stucco',18),
                          ('ochre','Ochre Stucco',17),('rose','Rose Stucco',19)]:
        m=Mesh()
        m.box((0,0,0),(2,3,.34),part)
        yield key,name,m
    m=Mesh()
    m.cap=.23
    for y,h,d,p in ((.06,.12,.55,3),(.52,.80,.45,2),(.95,.10,.49,1),(1.04,.08,.58,41)):
        m.box((0,y,0),(2,h,d),p)
    yield 'plinth','Lagoon Plinth',m
    m=Mesh()
    for i in range(12):
        x=(i-5.5)*.225
        p=21 if i%2 else 40
        # Tensioned canvas, dropped scallops and an embroidered hem.
        def edge(s,t):
            return x+s*.1125, .422-.388*t-.087*sin(pi*t),t*1.033-.516
        for j in range(8):
            t=j/8
            m.quad(edge(-1,t),edge(-1,t+.125),edge(1,t+.125),edge(1,t),p)
            if not i%3:
                m.beam(edge(-1,t),edge(-1,t+.125),.009,.012,23)
        m.box((x,-.055,.51),(.225,.16,.036),p)
        for j in range(8):
            a,b=j*pi/8,(j+1)*pi/8
            m.beam((x-.112*cos(a),-.13-.089*sin(a),.528),
                   (x-.112*cos(b),-.13-.089*sin(b),.528),.011,.009,11)
            m.tri((x,-.13,.526),(x-.112*cos(a),-.13-.089*sin(a),.526),
                  (x-.112*cos(b),-.13-.089*sin(b),.526),p)
    for x in (-1.31,1.31):
        m.beam((x,-.2,-.5),(x,.02,.5),.032,.032,7)
    m.box((0,.431,-.514),(2.725,.056,.073),9)
    for x in (-1.317,1.317):
        m.box((x,-.035,-.519),(.066,.46,.05),7)
        m.box((x,.032,.512),(.079,.078,.08),11,roll=.785)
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
            (folder/'model.owm').write_bytes(m.bake())
            (folder/'icon.png').write_bytes(m.icon())
            kind={"canoe":"canoe","tree":"planter","shade":"parasol"}.get(key,
                   "decor" if key in {"chair","table","cafe","lantern","lattice","fountain","flowers","launch"} else "architecture")
            manifest=dict(format=1,id="venice."+key,name=name,kind=kind,
                          model="model.owm",color="E2BA8A",icon="icon.png")
            (folder/'asset.json').write_text(json.dumps(manifest,indent=2))
            path=dest/(name.replace(" ","-")+".skypack")
            pack.pack(folder,path)
            bundle.writestr(zipfile.ZipInfo(path.name),path.read_bytes())

if __name__=="__main__":
    build(Path(sys.argv[1]))
