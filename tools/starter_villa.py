"""Lagoon house. Teak joinery, ivory canvas and glazed sea-green ceramics."""
from math import cos, pi, sin, tau

from venice_mesh import Mesh, unit
from venice_cafe import lathe, sweep

descriptions = {
    "chaise": "An angled teak sun lounger with piped cushions and a striped towel draped over the end.",
    "side": "A round teak table set with an espresso and two beach reads.",
    "shade": "Scalloped canvas panels alternate between teal and ivory over a timber frame.",
    "sofa": "A wide teak sofa with deep linen cushions and coral and teal throw pillows.",
    "coffee": "Two fluted stone pedestals support a low travertine top with a thin brass reveal.",
    "palm": "Upright orange heliconia blooms rise from a glazed turquoise planter.",
    "board": "A timber stand holds a pair of pinstriped surfboards with contrasting painted noses.",
    "stool": "A curved cane back and brass footrest frame a round teal seat.",
    "light": "An amber pendant with a woven shade and exposed ribs for a covered terrace or bar.",
    "tray": "A handled teak tray carries a pitcher, two drinks and a bowl of citrus.",
    "lantern": "A warm glass lantern with a swing handle, brass bands and a dark metal cap.",
    "screen": "Angled timber fins on brass pivots make a slim privacy screen for an open room.",
    "drape": "A pleated ivory curtain gathered with a tasseled blue tieback.",
    "rail": "Slender tension cables and a teak handrail keep the view open along a balcony.",
    "rug": "A low ivory rug with a woven diamond border and short fringed ends.",
    "door": "A pair of glazed teak doors with louvered panels and brass levers.",
}


def pad(m, center, size, part, tilt=0, yaw=0, welt=None):
    """Gently crowned upholstery with a rounded rectangular perimeter."""
    w, h, d = (a * .5 for a in size)
    radius = min(.113, w * .45, d * .45)
    rim = []
    for k in range(4):
        a = (k + .5)*pi/2
        x = (w-radius) * (1 if cos(a)>0 else -1)
        z = (d-radius) * (1 if sin(a)>0 else -1)
        for j in range(4):
            t = (k+j/3)*pi/2
            rim.append((x, z, cos(t), sin(t)))

    def point(x, y, z):
        y,z = y*cos(tilt)-z*sin(tilt), z*cos(tilt)+y*sin(tilt)
        return (center[0]+x*cos(yaw)+z*sin(yaw), center[1]+y,
                center[2]+z*cos(yaw)-x*sin(yaw))

    previous = None
    for i, (height, width) in enumerate([(-.91,.39),(-.67,.89),(-.18,1.),
                                        (.2,1.),(.74,.88),(.94,.44)]):
        row = [point(x+u*radius*width, h*height, z+v*radius*width) for x,z,u,v in rim]
        for k in range(len(row)):
            if previous:
                m.quad(previous[k-1],row[k-1],row[k],previous[k],part)
            if i==0:
                m.tri(point(0,-h,0),row[k-1],row[k],part)
            if i==5:
                m.tri(point(0,h,0),row[k],row[k-1],part)
        if i==4 and welt is not None:
            sweep(m,row+[row[0]],.006,welt,5)
        previous = row


def chaise():
    m=Mesh()
    for x in (-.419,.419):
        m.box((x,.224,0),(.065,.108,2.1),10,bevel=.012)
        for z in (-.827,.827):
            m.box((x,.097,z),(.068,.194,.09),6,bevel=.009)
            m.box((x,.032,z),(.073,.029,.095),11)
        m.beam((x,.255,-.91),(x,.598,-.698),.034,.046,6)
        m.beam((x,.25,-.25),(x,.665,-.863),.055,.055,10,bevel=.006)
    for i in range(13):
        m.box((0,.245,-.968+i*.161),(.794,.049,.146),6,through="x")
    pad(m,(0,.35,.36),(.862,.166,1.338),40,welt=1)
    pad(m,(0,.579,-.598),(.862,.167,.822),40,.585,welt=1)
    pad(m,(0,.778,-.706),(.68,.133,.246),20,.585,welt=26)
    # A striped Turkish towel falling over the front edge.
    stations=[(-.323,20),(-.284,26),(-.252,40),(-.233,26),(-.2,20),
              (.193,26),(.221,40),(.24,26),(.27,20),(.307,None)]
    def towel(x):
        return [(x,y+.006*cos(24*x),z) for z,y in [( .574,.449),(.931,.445),
                (1.027,.416),(1.068,.375),(1.078,.277),(1.09,.168+.012*sin(14*x))]]
    for (x,finish),(x1,_) in zip(stations,stations[1:]):
        a,b=towel(x),towel(x1)
        for j in range(1,len(a)):
            m.quad(a[j-1],a[j],b[j],b[j-1],finish)
    return m


def sofa():
    m=Mesh()
    m.box((0,.229,0),(3.06,.166,.925),10,bevel=.028)
    m.box((0,.161,.001),(2.96,.086,.82),9,bevel=.017)
    m.box((0,.54,-.401),(3.04,.59,.085),6,bevel=.017)
    for s in (-1,1):
        x=1.432*s
        for z in (-.321,.35):
            m.box((x,.118,z),(.095,.236,.093),6,bevel=.01)
        pad(m,(x,.466,0),(.211,.421,.903),40)
        pad(m,(s*.665,.422,.043),(1.321,.248,.815),40,welt=1)
        pad(m,(s*.665,.732,-.223),(1.318,.206,.62),40,1.382,welt=1)
        pad(m,(s*1.021,.767,.036),(.481,.204,.513),20,1.257,-s*.325,26)
        pad(m,(s*.68,.692,.114),(.375,.168,.341),28,1.246,-s*.194,40)
    return m


def side():
    m=Mesh()
    lathe(m,[(.363,0),(.363,.243),(.375,.278),(.404,.278),(.414,.267),(.414,0)],10,24)
    lathe(m,[(.39,.279),(.399,.279)],11,24)
    for i in range(3):
        a=tau*i/3
        def leg(r,h):
            return (r*cos(a),h,r*sin(a))
        sweep(m,[leg(.209,0),leg(.129,.37)],[.019,.028],6,8)
        sweep(m,[leg(.21,0),leg(.2,.043)],.021,11,8,True)
    # Two beach reads and an espresso cup.
    for j,c in enumerate((20,28)):
        for dh,t,part in [(0,.006,c),(.017,.028,24),(.034,.006,c)]:
            m.box((-.057,.417+.041*j+dh,.091),(.19,t,.133),part,yaw=.22-.328*j)
    lathe(m,[(.415,0),(.415,.051),(.462,.063),(.531,.072),(.534,.064),(.515,.06)],24,16,.084,-.113)
    lathe(m,[(.515,.061),(.515,0)],9,16,.084,-.113)
    sweep(m,[(.142+.052*sin(j*pi/7),.476+.033*cos(j*pi/7),-.113) for j in range(8)],.008,24)
    return m


def coffee():
    m=Mesh()
    for x in (-.419,.419):
        lathe(m,[(0,.195),(.013,.206),(.315,.145),(.346,.179)],2,22,x)
        for j in range(18):
            t=tau*j/18
            sweep(m,[(x+.202*cos(t),.012,.202*sin(t)),
                     (x+.141*cos(t),.318,.141*sin(t))],.012,1,5)
    m.box((0,.348,0),(1.426,.04,.625),11,bevel=.012)
    m.box((0,.39,0),(1.54,.072,.74),2,bevel=.024)
    return m


def shade():
    m=Mesh()
    lathe(m,[(0,0),(0,.27),(.044,.27),(.081,.24),(.081,.076),(.192,.076),(.202,.036)],2,24)
    lathe(m,[(.179,.043),(2.402,.038)],10)
    lathe(m,[(1.507,.044),(1.514,.062),(1.589,.062),(1.609,.043)],11)
    lathe(m,[(2.365,.108),(2.399,.103),(2.419,.054),(2.464,.039),(2.483,0)],11)
    n=12
    for i in range(n):
        def pt(k,r,h):
            t=(i+k)*tau/n
            return r*cos(t),h,r*sin(t)
        sweep(m,[pt(0,.04,2.366),pt(0,.73,2.248),pt(0,1.358,2.002)],.013,6)
        sweep(m,[pt(0,.039,1.558),pt(0,.678,2.253)],.011,10)
        prev=None
        for j in range(5):
            k=j/4
            sag=sin(k*pi)
            r=1.365-.051*sag
            row=[pt(k,.041,2.382),pt(k,.72,2.271-.026*sag),pt(k,r,2.016-.03*sag),
                 pt(k,r+.012,1.932-.069*sag),pt(k,r+.014,1.917-.069*sag)]
            if prev:
                for ix in range(1,len(row)):
                    m.quad(prev[ix-1],row[ix-1],row[ix],prev[ix],1 if ix==4 else (40,20)[i%2])
            prev=row
    return m


def heliconia():
    m=Mesh()
    lathe(m,[(0,0),(0,.18),(.04,.194),(.178,.269),(.43,.3),(.511,.288),
             (.521,.278),(.515,.251),(.46,.238)],20,24)
    lathe(m,[(.456,.298),(.482,.294)],26,24)
    lathe(m,[(.427,.301),(.439,.301)],11,24)
    lathe(m,[(.465,.247),(.465,0)],9)
    for i in range(19):
        a=2.4*i
        r=.32+.345*(i/19)+.064*cos(7*a)
        rise=1.272-.676*(i/19)+.081*sin(a*3)
        def pos(t,b=0):
            w=.129*sin(t*pi)**.66*b
            radius=r*(.231+t*.84)
            y=.485+rise*(.29+1.2*t-.65*t*t)+.04*abs(b)*sin(t*pi)
            return (radius*cos(a)+w*sin(a),y,radius*sin(a)-w*cos(a))
        sweep(m,[(.09*cos(a),.44,.09*sin(a)),pos(0),pos(.246)],[.011,.009,.006],13,5)
        for j in range(6):
            t,u=j/6,(j+1)/6
            for s in (-1,1):
                m.quad(pos(t),pos(t,s),pos(u,s),pos(u),[31,13,30,8,31][(i+(s<0))%5])
    for k in range(4):
        a=k*2.14
        def point(r,h):
            return (r*cos(a),h+.133*sin(a),r*sin(a))
        sweep(m,[(0,.45,0),point(.167,1.02),point(.271,1.375)],.012,13)
        for j in range(5):
            h=1.213+j*.043
            s=(-1)**j
            sweep(m,[point(.236+j*.01,h),point(.248+.061*s,h+.039),
                     point(.255+.114*s,h+.128)],[.014,.033,.003],(28,28,12,37,29)[j],6)
    return m


def board():
    m=Mesh()
    m.box((0,.075,0),(1.42,.15,.542),6,bevel=.024)
    for x in (-.631,.631):
        m.beam((x,.143,-.122),(x,1.17,-.176),.065,.07,10,bevel=.009)
    m.box((0,1.101,-.154),(1.34,.067,.07),10,bevel=.009)
    # Foiled edges, stringer, painted nose and tapering deck pinstripes.
    for i,s in enumerate((-1,1)):
        col=(36,28)[i]
        prev=None
        for j,(h,r) in enumerate([(0,.116),(.05,.159),(.2,.231),(.39,.275),(.62,.291),
                                  (.74,.279),(.83,.241),(.91,.168),(.976,.089),(1,.014)]):
            row=[]
            for k in range(24):
                t=k*tau/24
                x=.332*s+r*sin(t)+.054*s*h
                y=.149+h*(2.22-i*.368)
                z=.054-.142*h+.067*h**6+(.051+.026*sin(h*pi))*cos(t)
                row.append((x,y,z))
            if prev:
                for k in range(24):
                    band=min(k,23-k)
                    part=col if j>6 or band in (2,9) else 40
                    if j==6: part=11
                    if j==1: part=20
                    m.quad(prev[k],prev[(k+1)%24],row[(k+1)%24],row[k],part)
            else:
                for k in range(1,23): m.tri(row[0],row[k+1],row[k],20)
            prev=row
        for k in range(1,23): m.tri(row[0],row[k],row[k+1],col)
        m.box((.332*s,.201,.166),(.37,.145,.074),10,bevel=.012)
        m.box((.332*s,.224,.204),(.183,.015,.007),11)
    return m


def stool():
    m=Mesh()
    for i in range(4):
        t=(i+.5)*pi/2
        def at(h,r):
            return (r*cos(t),h,r*sin(t))
        sweep(m,[at(0,.289),at(.715,.227)],[.022,.03],10,8,True)
        sweep(m,[at(.003,.29),at(.069,.284)],.024,11,8)
    lathe(m,[(.208,.268),(.208,.284),(.236,.284),(.236,.268),(.208,.268)],11,24)
    lathe(m,[(.692,0),(.692,.252),(.736,.285),(.757,.281),(.757,0)],6,24)
    lathe(m,[(.753,.251),(.77,.277),(.824,.273),(.848,.231),(.853,0)],20,24)
    lathe(m,[(.813,.276),(.82,.276)],26,24)
    # Open cane back with a swept top rail.
    pts=[]
    for i in range(13):
        t=(i-6)*.203
        top=(.302*sin(t),1.046+.044*cos(t),-.302*cos(t))
        sweep(m,[(.262*sin(t),.73,-.262*cos(t)),top],.017 if i%6==0 else .009,10,6)
        pts.append(top)
    sweep(m,pts,.028,6,8,True)
    return m


def light():
    m=Mesh()
    lathe(m,[(.05,.083),(.083,.139),(.282,.154),(.403,.094),(.419,0)],35,18)
    lathe(m,[(.552,.036),(1.074,.012),(1.074,.009)],7,9)
    lathe(m,[(1.054,.014),(1.067,.088),(1.12,.088),(1.12,0)],11)
    lathe(m,[(.433,.058),(.487,.126),(.569,.074),(.596,0)],6)
    lathe(m,[(.025,.245),(.041,.256),(.216,.327),(.33,.296),(.456,.135)],23,28)
    for y,r in [(0,.249),(.058,.28),(.181,.334),(.283,.323),(.456,.164),(.478,.13)]:
        lathe(m,[(y,r-.006),(y,r+.006),(y+.017,r+.006),(y+.017,r-.006)],6,28)
    for i in range(28):
        t=i*tau/28
        path=[(r*cos(t+a),y,r*sin(t+a)) for y,r,a in (
            (.009,.246,-.12),(.188,.338,0),(.289,.327,.04),(.483,.133,.21))]
        sweep(m,path,.009,10,5)
    return m


def tray():
    m=Mesh()
    m.box((0,.025,0),(.71,.05,.369),10,bevel=.012)
    for x in (-.331,.331):
        sweep(m,[(x,.036,-.124),(x,.1,-.106),(x,.1,.106),(x,.036,.124)],.011,11,7)
    for z in (-.177,.177):
        m.box((0,.06,z),(.695,.041,.013),6)
    lathe(m,[(.05,.068),(.069,.097),(.191,.105),(.277,.062),(.31,.058),
             (.365,.071),(.375,.063),(.356,.056),(.29,.047)],26,18,-.191,-.009)
    lathe(m,[(.295,.054),(.295,0)],37,16,-.191,-.009)
    sweep(m,[(-.267-.066*sin(a*pi/9),.201+.094*cos(a*pi/9),-.006)
             for a in range(10)],.012,20)
    for x,z in [(-.013,-.069),(.009,.069)]:
        lathe(m,[(.054,.041),(.074,.05),(.213,.056),(.218,.05),(.205,.05)],24,14,x,z)
        lathe(m,[(.206,.051),(.206,0)],37,14,x,z)
    lathe(m,[(.051,.063),(.076,.104),(.131,.128),(.134,.115),(.095,.081),(.095,0)],20,16,.192,.011)
    for x,z,h,c in [(.137,.031,.134,29),(.216,-.04,.133,37),(.211,.065,.142,30),(.193,.026,.207,22)]:
        lathe(m,[(h+sin(i*pi/4)*.043,.044*cos(i*pi/4)) for i in range(-2,3)],c,10,x,z)
    return m


def lantern():
    m=Mesh()
    lathe(m,[(0,0),(0,.189),(.034,.202),(.082,.173),(.089,0)],6,18)
    lathe(m,[(.084,.133),(.106,.137),(.433,.115),(.456,.092),(.499,.068),(.512,0)],35,18)
    for i in range(8):
        a=i*tau/8
        sweep(m,[(r*cos(a),y,r*sin(a)) for r,y in [(.165,.074),(.156,.415),(.118,.48)]],.012,7,6)
    for h,r in [(.072,.176),(.165,.164),(.38,.164),(.426,.164)]:
        lathe(m,[(h,r-.007),(h,r+.007),(h+.016,r+.007),(h+.016,r-.007)],11,18)
    lathe(m,[(.451,.14),(.474,.158),(.544,.079),(.601,.076),(.617,0)],7,18)
    lathe(m,[(.538,.088),(.553,.089),(.561,.079)],11)
    sweep(m,[(.164*cos(i*pi/12),.48+.289*sin(i*pi/12),0) for i in range(13)],.013,10,8)
    return m


def screen():
    m=Mesh()
    for y in (.039,2.861):
        m.box((0,y,0),(1.592,.078,.269),6,bevel=.009)
        m.box((0,y,.137),(1.582,.013,.008),11)
    for i in range(8):
        x=-.697+.199*i
        for z in (-.062,.062):
            lathe(m,[(.066,.021),(2.84,.021)],11,8,x,z)
        m.box((x,1.45,0),(.085,2.692,.252),10,yaw=.431,bevel=.009)
    m.cap=.14
    return m


def drape():
    m=Mesh()
    def cloth(u,y,width,dx,bow):
        return (dx+u*width,y+.012*cos(5*pi*u), bow+.073*cos(5*pi*u+.43*y))
    path=[(.012,.431,-.115,.019),(.156,.397,-.095,.037),(.572,.272,-.16,.075),
          (.88,.118,-.237,.004),(.927,.14,-.24,.015),(1.21,.28,-.229,.066),
          (1.79,.404,-.171,.061),(2.55,.553,-.043,.04),(2.752,.576,0,0)]
    for j,(y,w,x,z) in enumerate(path):
        row=[cloth(i/15,y,w,x,z) for i in range(-15,16)]
        if j:
            for k in range(30):
                m.quad(prev[k],prev[k+1],row[k+1],row[k],40 if 0<k<29 else 1)
        else:
            for i,(a,b,c) in enumerate(row):
                sweep(m,[(a,b,c),(a,b+.064,c+.003)],.004,20,4)
        prev=row
    m.box((0,2.795,0),(1.218,.087,.159),10,bevel=.009)
    lathe(m,[(.855,.169),(.867,.19),(.94,.19),(.958,.142)],20,16,-.237,.017)
    for i in range(2):
        x=-.249+i*.059
        h=.697-.115*i
        sweep(m,[(-.27,.894,.193),(x,h,.215)],.009,11)
        lathe(m,[(h-.106,.031),(h,.015),(h+.012,0)],23,8,x,.215)
    return m


def rail():
    m=Mesh()
    for x in (-.965,.965):
        m.box((x,.05,0),(.109,.1,.145),7,bevel=.009)
        m.box((x,.521,0),(.058,1.025,.067),7,bevel=.008)
        m.box((x,.999,0),(.081,.031,.083),11)
    for j in range(6):
        y=.172+.147*j
        sweep(m,[(-.961,y,0),(.961,y,0)],.008,45,5)
        for s in (-1,1):
            sweep(m,[(s*.874,y,0),(s*.945,y,0)],.016,11,6)
    m.box((0,1.061,0),(2.032,.075,.114),10,bevel=.012)
    m.cap=.105
    return m


def rug():
    m=Mesh()
    width,depth=1.62,.711
    m.box((0,.013,0),(2*width,.026,2*depth),40,bevel=.005)
    for s in (-1,1):
        for inset,breadth,part in [(.043,.039,20),(.093,.009,10),(.27,.011,20)]:
            m.box((s*(width-inset),.027,0),(breadth,.002,depth*2),part)
        for j in range(7):
            x=s*(width-.182)
            z=(j-3)*.193
            for r,part,y in [(.076,20,.028),(.046,40,.029),(.023,11,.03)]:
                m.quad((x-r,y,z),(x,y,z+r),(x+r,y,z),(x,y,z-r),part)
        for j in range(28):
            z=(j-13.5)*.051
            m.box((s*(width+.031),.012,z),(.072+.015*sin(3.5*j),.017,.029),23,through="z")
    return m


def pieces():
    for key, name, kind, model in [
        ("chaise","Lagoon Chaise","decor",chaise),
        ("side","Teak Side Table","decor",side),
        ("shade","Riviera Parasol","parasol",shade),
        ("sofa","Linen Sofa","decor",sofa),
        ("coffee","Travertine Table","decor",coffee),
        ("palm","Heliconia Pot","planter",heliconia),
        ("board","Surfboard Rack","decor",board),
        ("stool","Cane Bar Stool","decor",stool),
        ("light","Rattan Pendant","decor",light),
        ("tray","Citrus Tray","decor",tray),
        ("lantern","Hurricane Lantern","decor",lantern),
        ("screen","Louver Screen","architecture",screen),
        ("drape","Linen Curtain","decor",drape),
        ("rail","Cable Balustrade","architecture",rail),
        ("rug","Dune Rug","decor",rug),
    ]:
        yield key,name,kind,model()
    import entrances
    yield "door","Villa Double Door","door",entrances.model("villa.door")


def layout(put):
    put("door",-1.63,1.4,2.65)
    for floor, y in enumerate((1.4,4.78)):
        put("screen",-5.62,y,2.48,0,.923 if floor else 1.)
        if floor:
            put("screen",-7.09,y,2.48,0,.923)
        # Leave a straight walk through the ground-floor doors.
        x=-2.46 if floor else -3.78
        put("sofa",x,y,.226 if floor else -.45)
        put("rug",x,y,1.687 if floor else .87)
        put("coffee",x,y+.03,1.74 if floor else .87)
        put("tray" if floor else "lantern",x-.01 if floor else x,y+.456,1.74 if floor else .87,0,.81)
        put("drape",-.762 if floor else -3.21,y+(.056 if floor else .061),2.447 if floor else 2.4,0,.924 if floor else 1.)
        put("palm",-4.709 if floor else -6.10,y,1.49 if floor else 1.62,0,.842)
    for j in range(4):
        put("rail",-6.94+2.04*j,4.78,3.351)
    put("board",-7.89,1.4,2.34,-.19)
    put("shade",-5.799,1.4,4.052)
    for x in (-6.62,-4.99,-3.36):
        put("chaise",x,1.4,4.042)
    put("side",-4.174,1.4,4.159)
    put("palm",-8.107,1.4,4.167)
    for x in (-1.572,2.235,6.981):
        put("lantern",x,1.4,4.822)
    for i in range(4):
        put("stool",3.123+1.056*i,1.4,.368,pi+.12*sin(2*i))
    for x in (3.176,4.675,6.174):
        put("light",x,3.17,-.763)
    put("tray",4.667,2.73,-.71,-.23)
    put("palm",1.082,1.4,3.16)
    put("palm",7.716,1.4,3.532,0,1.16)
    put("drape",7.816,1.425,4.48,0,.965)
