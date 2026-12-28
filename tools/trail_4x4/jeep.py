from kit import *
AXR,AXF,WR=-1.244,1.339,.407
def empty(name,p=(0,0,0),parent=None):
    o=bpy.data.objects.new(name,None); bpy.context.scene.collection.objects.link(o); o.location=G(p); o.parent=parent; return o

def wheel(k,name):
    """Wheel about the origin, outward +X. Tyre outer face at x=0."""
    out=[]; A=(1,0,0); add=out.append
    add(k.lathe([(.222,-.232),(.300,-.262),(.350,-.256),(.382,-.236),(.386,-.13),(.382,-.026),(.350,-.006),(.300,0),(.246,-.012),(.222,-.030)],(0,0,0),A,'rubber',26,name+'tyre',cap=False))
    vs=[];fs=[]; W5=((4,5,6,7),(0,1,5,4),(1,2,6,5),(2,3,7,6),(3,0,4,7)); n=16; w=tau/n
    def lug(t0,t1,x0,x1,r0,r1,skew=0):
        b=len(vs)
        for r,ins in ((r0,0),(r1,.004)):
            for x,t,o in ((x0+ins,t0,0),(x1-ins,t0,skew),(x1-ins,t1,skew),(x0+ins,t1,0)):
                q=(1 if t==t0 else -1)*ins/r; vs.append((x,r*cos(t+o+q),r*sin(t+o+q)))
        fs.extend([tuple(b+i for i in f) for f in W5])
    for i in range(n):
        t=tau*i/n
        lug(t,t+w*.66,-.126,-.074,.382,WR,.07); lug(t+w*.5,t+w*1.16,-.188,-.136,.382,WR,-.07)
        for s,o in ((1,.20),(-1,.70)):
            # Shoulder block carried a little way down the sidewall.
            b=len(vs); f=(lambda d:-d) if s>0 else (lambda d:-.262+d)
            for x,r,ins in ((.064,.380,0),(.010,.352,0),(.064,WR-.001,.05),(.016,WR-.006,.05),(.003,.352,.05)):
                for q in (o+ins,o+.64-ins): vs.append((f(x),r*cos(t+w*q),r*sin(t+w*q)))
            fs.extend([tuple(b+i for i in q) for q in ((4,5,7,6),(6,7,9,8),(0,1,5,4),(0,4,6,8,2),(1,3,9,7,5),(2,8,9,3))])
    add(k.mesh(name+'lugs',vs,fs,'rubber',angle=30))
    # Satin alloy wheel: rolled lip, barrel and eight tapered spokes.
    add(k.lathe([(.224,-.030),(.234,-.014),(.232,-.004),(.222,-.004),(.212,-.016),(.200,-.13)],(0,0,0),A,'alloy',26,name+'rim',cap=False))
    add(k.lathe([(.207,-.124),(.02,-.12)],(0,0,0),A,'panel',14,cap=False))
    add(k.lathe([(.155,-.108),(.150,-.098),(.06,-.098)],(0,0,0),A,'iron',18,name+'disc',cap=False))
    for i in range(8):
        t=tau*i/8; c,s=cos(t),sin(t)
        # Chamfered spoke: flat crown, sloped flanks, open back.
        st=[(.070,.021,.012,-.046),(.140,.019,.010,-.034),(.214,.034,.022,-.022)]
        add(k.loft([[(X,r*c-h*s,r*s+h*c) for h,X in ((-w0,x-.036),(-w0,x-.008),(-w1,x),(w1,x),(w0,x-.008),(w0,x-.036))] for r,w0,w1,x in st],'alloy',name=name+'spoke',cap=False,closed=False))
    add(k.lathe([(.084,-.075),(.084,-.034),(.078,-.029),(.036,-.029),(.034,-.014),(.002,-.012)],(0,0,0),A,'alloy',18,name+'hub',cap=False))
    add(k.box((-.115,.128,.02),(.050,.060,.105),'iron',.008))
    for i in range(5):
        t=tau*(i+.5)/5; add(k.lathe([(.0095,-.03),(.0095,-.017),(.004,-.014)],(0,.0575*cos(t),.0575*sin(t)),A,'steel',6,name+'nut'))
    return out
def tub(k):
    B=.016
    arch=lambda c:[(c-.52,.44),(c-.40,.90),(c-.33,.945),(c+.33,.945),(c+.40,.90),(c+.50,.44)]
    for s in (-1,1):
        x0,x1=sorted((s*.795,s*.862))
        a=arch(AXR)
        k.prism(rounded([(-.535,.44,.03),*reversed([(p[0],p[1],.05) for p in a]),(-1.875,.44,.03),(-1.875,1.115,.055),(-.535,1.115,.03)],.03),'x',x0,x1,'paint',.010,name='quarter')
        k.prism(rounded([(.625,.44,.02),(.625,1.125,.03),(.935,1.125,.04),(.935,.98,.02),(.855,.93,.05),(.80,.44,.02)],.02),'x',x0,x1,'paint',.010,name='cowlside')
        # Rounded top rail around the open tub.
        k.tube([(s*.828,1.118,-.55),(s*.828,1.118,-1.80)],.036,'paint',10,name='rail')
        # Sill
        k.box((s*.825,.475,.045),(.075,.10,1.16),'paint',.018)
        # Rock slider with step plates
        k.tube([(s*.80,.37,-.60),(s*.99,.335,-.50),(s*.99,.335,.52),(s*.80,.37,.66)],.034,'dark',10,fillet=.09,name='slider')
        for z in (-.27,.27):
            k.box((s*.94,.366,z),(.115,.016,.27),'trim',.006)
            for q in range(3): k.box((s*.94,.376,z-.07+.07*q),(.09,.008,.020),'rubber',.003)
            k.tube([(s*.42,.44,z),(s*.96,.34,z)],.026,'dark',8)
        # Flares: painted shelf and a heavy rubber lip.
        for c,front in ((AXR,0),(AXF,1)):
            if front: path=[(.855,.47),(.905,.90),(.985,.985),(1.72,.980),(1.845,.930),(1.878,.80)]
            else: path=[(-.735,.47),(-.835,.905),(-.915,.975),(-1.575,.975),(-1.655,.905),(-1.775,.52)]
            pts=rounded(path,.12,3,closed=False)
            if not front: pts=pts[::-1]
            inner=.585 if front else .80
            a,b=sorted((s*inner,s*1.018)); k.ribbon(pts,.040,a,b,'paint' if front else 'trim',.008,'flare')
            a,b=sorted((s*1.006,s*1.052)); 
            low=[(z,y-.014) for z,y in pts]; k.ribbon(low,.050,a,b,'trim',.010,'lip')
        # Inner wheel houses
        k.box((s*.565,.775,AXR),(.025,.37,1.02),'trim',0,name='liner'); k.box((s*.685,.957,AXR),(.26,.022,.86),'trim',0); [k.box((s*.685,.80,AXR+q*.475),(.26,.36,.022),'trim',0,((1,0,0),-q*.25)) for q in (-1,1)]
        k.box((s*.575,.90,1.36),(.025,.20,.96),'trim',0)
        # Hinges on the cowl, side marker, recovery decal bar
        for y in (.60,.98):
            k.box((s*.868,y,.688),(.030,.066,.105),'dark',.010)
            k.lathe([(.017,-.045),(.017,.045)],(s*.882,y,.632),(0,1,0),'steel',10)
        k.box((s*.866,.80,.735),(.016,.040,.10),'amber',.007)
        # Stop, turn and reverse lenses in one housing
        k.box((s*.742,.80,-1.888),(.150,.250,.050),'trim',.014)
        for y,h,mt in ((.862,.092,'red'),(.785,.050,'amber'),(.725,.054,'clear')): k.box((s*.742,y,-1.915),(.122,h,.020),mt,.007)
    # Tail panel, floor, bulkheads
    k.box((0,.80,-1.845),(1.62,.66,.055),'paint',.018)
    k.box((0,.785,-1.878),(1.20,.52,.03),'paint',.014)
    k.box((0,.785,-1.892),(1.02,.36,.02),'paint',.010)
    k.tube([(-.79,1.118,-1.825),(.79,1.118,-1.825)],.036,'paint',10)
    k.box((0,.455,.16),(1.62,.05,1.44),'carpet',.01); k.box((0,.70,-1.20),(1.12,.05,1.28),'dark',.01)
    k.box((0,.58,-.565),(1.60,.28,.04),'paint',.012)
    for i in range(-3,4): k.box((i*.14,.729,-1.20),(.045,.010,1.18),'rubber',.004)
    k.box((0,.78,.90),(1.60,.64,.05),'dark',.01)
    # Cowl top with intake slats
    k.loft([[(-.80,.98,z),(-.80,y-.03,z),(-.765,y,z),(.765,y,z),(.80,y-.03,z),(.80,.98,z)] for z,y in ((.64,1.140),(.90,1.140),(.945,1.128))],'paint',.012,name='cowl')
    for i in range(9): k.box((-.24+.06*i,1.143,.915),(.036,.012,.030),'dark',.004)

def decals(k):
    """Only pressed seams and fasteners, no graphics."""
    for s in (-1,1):
        k.box((s*.863,.78,-.615),(.004,.60,.006),'panel',.0005)
        k.box((s*.80,.985,.955),(.12,.008,.005),'panel',.0005)
        for z in (-1.80,-.66): k.lathe([(.009,0),(.009,.004),(.004,.006)],(s*.862,1.08,z),(s,0,0),'steel',6)
    c=(-.862,.985,-1.02+.0)
    k.lathe([(.062,-.004),(.062,.006),(.054,.010),(.050,.002)],(-.862,1.030,-.80),(-1,0,0),'trim',18,cap=False); k.lathe([(.047,.0),(.047,.016),(.038,.022),(.002,.022)],(-.862,1.030,-.80),(-1,0,0),'trim',16); k.box((-.888,1.030,-.80),(.012,.070,.014),'trim',.004)
    k.lathe([(.020,0),(.016,.012),(.008,.030)],(-.75,1.135,.80),(0,1,0),'trim',10); k.tube([(-.75,1.15,.80),(-.764,1.855,.67)],.0032,'dark',4)
    for s in (-1,1): k.tube([(s*.45,1.105,1.70),(s*.45,1.138,1.70),(s*.39,1.140,1.70),(s*.39,1.108,1.70)],.006,'trim',6)
    k.box((-.50,.668,-1.915),(.10,.018,.030),'trim',.005)
def hood(k):
    rings=[]
    for z,w,t in ((.955,.685,1.142),(1.25,.655,1.136),(1.60,.605,1.120),(1.80,.574,1.104),(1.862,.565,1.092),(1.873,.563,1.080)):
        half=[(w+.012,.992),(w,1.0),(w-.008,t-.075),(w-.022,t-.035),(w-.062,t-.008),(w-.15,t+.006),(w*.38,t+.016)]
        rings.append([(x,y,z) for x,y in half]+[(-x,y,z) for x,y in reversed(half)])
    k.loft(rings,'paint',.007,name='hood')
    k.prism(rounded([(.985,1.12),(1.06,1.166),(1.55,1.150),(1.76,1.11)],.08),'x',-.27,.27,'paint',.018,2,name='bulge')
    for s in (-1,1):
        for i in range(3): k.box((s*.135,1.1635-.0019*i,1.13+.052*i),(.15,.008,.020),'panel',.003)
        # Side louvres
        for i in range(4): k.box((s*(.657-.0125*i),1.045,1.14+.075*i),(.018,.060,.016),'panel',.004)
        # Rubber hood latches
        k.box((s*.612,1.045,1.70),(.030,.105,.052),'rubber',.010); k.box((s*.622,1.075,1.70),(.030,.026,.064),'steel',.007)
        k.box((s*.56,1.137,1.0),(.05,.028,.10),'dark',.010)   # hinges
        k.lathe([(.016,0),(.016,.03),(.010,.036)],(s*.47,1.142,.90),(0,1,0),'rubber',8)
def nose(k):
    # Body-colour panel with one wide horizontal aperture between the lamps.
    zp=lambda a,b,t:(a,b,t)
    out=rounded([(-.60,.575,.05),(.60,.575,.05),(.585,1.0,.10),(.50,1.085,.06),(-.50,1.085,.06),(-.585,1.0,.10)],.06,6)
    o=k.prism(out,'z',1.885,1.975,'paint',0,name='grille')
    def cut(pts):
        c=k.prism(pts,'z',1.80,2.05,None,0,name='cut'); c.hide_render=True; c.display_type='WIRE'
        m=o.modifiers.new('c','BOOLEAN'); m.object=c; m.operation='DIFFERENCE'; m.solver='EXACT'; k.objs.remove(c)
    cut(rrect(.555,.345,.050,0,.838,4))
    for s in (-1,1): cut([(s*.445+.116*cos(i*tau/22),.855+.116*sin(i*tau/22)) for i in range(22)])
    cut(rrect(.62,.055,.025,0,.632,4))
    m=o.modifiers.new('b','BEVEL'); m.width=.011; m.segments=1; m.limit_method='ANGLE'; m.angle_limit=.6
    o.modifiers.new('w','WEIGHTED_NORMAL')
    k.box((0,.80,1.850),(1.10,.46,.02),'radiator',0); k.box((0,1.035,1.879),(1.08,.080,.010),'panel',0)
    k.ring(rrect(.560,.350,.055,0,.838,3),rrect(.522,.312,.04,0,.838,3),zp,1.930,1.968,'trim',.006,1,name='surround')
    for i in range(5): k.box((0,.728+.055*i,1.930),(.53,.018,.040),'trim',.004)
    k.box((0,.838,1.925),(.016,.31,.030),'trim',.003)
    for s in (-1,1):
        c=(s*.445,.855,1.925); Z=(0,0,1)
        k.lathe([(.119,.02),(.121,.052),(.114,.059),(.106,.055),(.103,.040)],c,Z,'trim',22,cap=False)
        k.lathe([(.104,.040),(.104,.054),(.098,.057),(.095,.044)],c,Z,'chrome',22,cap=False)
        k.lathe([(.096,.044),(.076,.012),(.045,-.010),(.002,-.018)],c,Z,'reflector',20,cap=False)
        k.lathe([(.020,-.012),(.022,.022),(.016,.030),(.002,.032)],c,Z,'chrome',12,cap=False)
        k.lathe([(.097,.048),(.078,.062),(.045,.071),(.002,.074)],c,Z,'lens',22,cap=False)
        # Indicators on the fender faces
        k.box((s*.81,.885,1.872),(.170,.066,.05),'trim',.012); k.box((s*.81,.885,1.892),(.146,.044,.03),'amber',.009)
    for s in (-1,1): k.prism(rounded([(s*.50,.56),(s*.74,.56),(s*.86,.80),(s*.86,.93),(s*.50,.93)],.03),'z',1.80,1.835,'dark',.010,name='valance')
    # Front bumper: clipped ends, winch, shackles and lamps.
    pts=rounded([(-.90,1.985),(-.985,1.90),(-.985,1.835),(-.90,1.90),(.90,1.90),(.985,1.835),(.985,1.90),(.90,1.985),(.60,2.10),(-.60,2.10)],.015,2)
    k.prism(pts,'y',.395,.545,'dark',.012,2,name='bumper')
    k.box((0,.47,2.092),(.66,.105,.03),'iron',.010)
    k.lathe([(.043,-.19),(.043,.19)],(0,.575,2.02),(1,0,0),'steel',16)
    for s in (-1,1): k.box((s*.225,.585,2.02),(.075,.115,.13),'dark',.018)
    for i in range(0,9,2): k.lathe([(.047,-.008),(.050,0),(.047,.008)],(-.15+.0375*i,.575,2.02),(1,0,0),'iron',14)
    k.box((0,.47,2.112),(.20,.052,.026),'steel',.010); k.tube([(.022*cos(t),.446+.028*sin(t),2.128) for t in [i*tau/8 for i in range(8)]],.008,'shackle',5,closed=True)
    for s in (-1,1):
        k.box((s*.445,.468,2.128),(.022,.062,.070),'iron',.006); k.tube([(s*.445-.040,.466,2.140),(s*.445+.040,.466,2.140)],.0085,'steel',6)
        k.tube([(s*.445+.033*cos(t),.434+.040*sin(t),2.140) for t in [i*tau/10 for i in range(10)]],.0115,'shackle',6,closed=True)
        q=(s*.72,.598,1.985)
        k.lathe([(.030,-.030),(.058,.0),(.062,.034),(.056,.040),(.050,.030)],q,(0,0,1),'dark',18,cap=False)
        k.lathe([(.052,.030),(.030,.006),(.002,.0)],q,(0,0,1),'reflector',16,cap=False); k.lathe([(.052,.032),(.030,.040),(.002,.042)],q,(0,0,1),'lens',16,cap=False)
        k.box((s*.72,.545,1.975),(.045,.03,.04),'iron',.005)
    k.tube([(-.36,.545,2.05),(-.31,.735,2.06),(.31,.735,2.06),(.36,.545,2.05)],.026,'dark',10,fillet=.09)
    k.prism(rounded([(1.55,.40),(2.02,.44),(2.02,.41),(1.58,.33)],.01),'x',-.36,.36,'iron',.008,name='skid')

def tail(k,spare):
    pts=rounded([(-.93,-1.90),(.93,-1.90),(.97,-1.94),(.93,-2.02),(-.93,-2.02),(-.97,-1.94)],.015,2)
    k.prism(pts,'y',.395,.53,'dark',.012,2,name='rearbumper')
    k.box((0,.40,-2.02),(.10,.10,.08),'iron',.012)
    for s in (-1,1):
        k.box((s*.52,.468,-2.035),(.022,.062,.055),'iron',.006)
        k.tube([(s*.52+.034*cos(t),.44+.044*sin(t),-2.045) for t in [i*tau/10 for i in range(10)]],.0115,'shackle',6,closed=True)
        k.box((s*.70,.465,-2.024),(.15,.045,.02),'red',.008)
    k.box((.55,.93,-1.90),(.19,.05,.03),'dark',.010); k.box((.55,.66,-1.90),(.19,.05,.03),'dark',.010)
    k.box((0,.975,-1.905),(.34,.34,.05),'dark',.02); k.box((.27,.975,-1.905),(.52,.07,.035),'dark',.008)
    k.box((-.545,.84,-1.905),(.13,.045,.035),'steel',.012)
    k.box((-.50,.605,-1.905),(.30,.12,.02),'dark',.008); k.box((-.50,.605,-1.917),(.27,.09,.012),'white',.005)
    e=empty('spare',(0,1.0,-2.150),k.parent); 
    for o in spare(e): pass
    e.rotation_euler=(0,0,pi/2)
    # Exhaust
    k.tube([(-.30,.36,.40),(-.30,.35,-1.0),(-.52,.40,-1.60),(-.58,.36,-1.98)],.026,'iron',10,fillet=.12)
    k.lathe([(.05,-.24),(.085,-.20),(.085,.20),(.05,.24)],(-.30,.37,-.35),(0,0,1),'iron',16)

def screen(k):
    a,b=Vector((0,1.140,.855)),Vector((0,1.815,.590)); up=(b-a).normalized(); n=Vector((1,0,0)).cross(up); H=(b-a).length
    if n.z<0: n=-n
    pl=lambda x,h,t:tuple(a+Vector((x,0,0))+up*h+n*t)
    out=rounded([(-.79,0,.03),(.79,0,.03),(.715,H,.10),(-.715,H,.10)],.05,6)
    inn=rounded([(-.715,.075,.05),(.715,.075,.05),(.652,H-.072,.07),(-.652,H-.072,.07)],.05,6)
    k.ring(out,inn,pl,-.028,.030,'paint',.012,1,name='screenframe')
    g2=rounded([(-.690,.10,.04),(.690,.10,.04),(.632,H-.095,.06),(-.632,H-.095,.06)],.05,6)
    k.ring(inn,g2,pl,-.010,.012,'rubber',0)
    k.prism(inn,'z',-.003,.003,'glass',0,place=pl,name='glass')
    for s in (-1,1):
        k.box(pl(s*.70,-.005,.03),(.10,.07,.05),'dark',.012)
        k.tube([pl(s*.42,.055,.038),pl(s*.10,.135,.030)],.010,'dark',8); k.tube([pl(s*.36,.115,.026),pl(-s*.02+s*.02,.150,.026)],.010,'rubber',6)
        k.lathe([(.024,0),(.024,.03),(.012,.036)],pl(s*.42,.045,.025),tuple(n),'dark',10)
        # Mirrors on bent arms
        k.tube([(s*.86,1.05,.70),(s*.955,1.12,.71),(s*1.0125,1.24,.70)],.017,'dark',8,fillet=.05)
        k.box((s*1.0125,1.31,.70),(.175,.140,.060),'trim',.022,seg=2); k.box((s*1.0125,1.31,.668),(.148,.112,.008),'mirror',.003)
    k.box(pl(0,H-.115,-.055),(.24,.062,.030),'dark',.013)
def cage(k):
    hoop=[(-.735,1.09,-.60),(-.735,1.40,-.60),(-.665,1.765,-.60),(.665,1.765,-.60),(.735,1.40,-.60),(.735,1.09,-.60)]
    k.tube(hoop,.030,'dark',10,fillet=.15,name='hoop')
    k.tube([(-.56,1.765,-.60),(.56,1.765,-.60)],.044,'pad',10)
    for s in (-1,1):
        k.tube([(s*.66,1.752,-.60),(s*.665,1.795,-.20),(s*.665,1.795,.57)],.030,'dark',10,fillet=.16)
        k.tube([(s*.665,1.794,-.16),(s*.665,1.795,.44)],.044,'pad',10)
        k.tube([(s*.68,1.715,-.60),(s*.70,1.60,-1.02),(s*.72,1.11,-1.62)],.030,'dark',10,fillet=.20)
        for p in ((s*.735,1.128,-.60),(s*.72,1.128,-1.605)):
            k.box(p,(.10,.018,.12),'dark',.005)
            for q in (-1,1): k.lathe([(.009,0),(.009,.007)],(p[0]+q*.036,p[1]+.008,p[2]+q*.045),(0,1,0),'steel',6)
        k.box((s*.665,1.795,.565),(.095,.085,.022),'dark',.006)
        k.tube([(s*.665,1.755,.30),(s*.655,1.67,.27),(s*.655,1.67,.15),(s*.665,1.755,.12)],.011,'belt',6,fillet=.03)
    k.tube([(-.69,1.66,-.86),(.69,1.66,-.86)],.026,'dark',10)
def panelled(k,rings,name,split,insert='insertZ'):
    """Sculpted upholstery: rings of front samples then back samples; split(i,j) picks leather."""
    n=len(rings[0]); vs=[p for r in rings for p in r]; f=[];mi=[]
    for a in range(len(rings)-1):
        for i in range(n):
            q=(i+1)%n; f.append((a*n+i,a*n+q,(a+1)*n+q,(a+1)*n+i)); mi.append(split(i,a))
    f+=[tuple(range(n)),tuple(range(len(vs)-1,len(vs)-n-1,-1))]; mi+=[1,1]
    me=bpy.data.meshes.new(name); me.from_pydata([G(v) for v in vs],[],f)
    for m in ('hide','hide2',insert): me.materials.append(k.mats[m])
    me.polygons.foreach_set('material_index',mi); bm=bmesh.new(); bm.from_mesh(me); bmesh.ops.recalc_face_normals(bm,faces=bm.faces); bm.to_mesh(me); bm.free()
    me.set_sharp_from_angle(angle=1.6)
    o=k.finish(me,name,None); me.set_sharp_from_angle(angle=1.6); return o
def seats(k):
    U=[-1,-.985,-.93,-.84,-.72,-.625,-.585,-.545,-.28,0,.28,.545,.585,.625,.72,.84,.93,.985,1]
    def bolster(u):
        a=abs(u)
        if a>.60: return max(0.,1-((a-.79)/.215)**2)
        return -.12 if a>.56 else -.02+.05*(a/.545)**2
    edge=lambda u:(1-abs(u)**9)**.55 if abs(u)<1 else 0.
    def back(x,u,h,w,t,b): return (x+u*w,.745+h*.985,-.220-h*.165-.040+t*(.12+.88*edge(u))+.048*b*bolster(u)*edge(u))
    def base(x,u,z,w,t,b): return (x+u*w,.668+t*(.15+.85*edge(u))+.036*b*bolster(u)*edge(u),z)
    split=lambda n:lambda i,a:2 if 7<=i<=10 and 1<=a<n else 0 if i<18 else 1
    for s in (-1,1):
        x=s*.40
        B=[(0,.185,.045,0),(.02,.214,.082,.3),(.07,.228,.100,.8),(.19,.236,.110,1),(.33,.235,.110,1),(.45,.226,.106,.95),(.52,.210,.098,.75),(.565,.190,.086,.45),(.595,.162,.066,.2),(.612,.125,.040,0),(.618,.090,.020,0)]
        rings=[[back(x,u,*r) for u in U]+[(x+u*r[1]*.97,.745+r[0]*.985,-.220-r[0]*.165-.052-(.018 if abs(u)<.7 and .02<r[0]<.6 else 0)) for u in (.95,.6,0,-.6,-.95)] for r in B]
        panelled(k,rings,'seatback',split(6),'insertZ')
        S=[(-.250,.200,.060,0),(-.225,.226,.096,.4),(-.15,.240,.108,.9),(.00,.249,.116,1),(.13,.250,.124,.95),(.20,.244,.126,.7),(.238,.232,.114,.35),(.258,.215,.088,.1),(.266,.198,.050,0)]
        rings=[[base(x,u,*r) for u in U]+[(x+u*r[1]*.96,.650,r[0]) for u in (.93,.45,0,-.45,-.93)] for r in S]
        panelled(k,rings,'seatbase',split(5),'insertY')
        # Piping laid in the groove, measured from the same surface.
        for q in (-1,1):
            k.tube([Vector(back(x,q*.585,*r))+Vector((0,0,.0035)) for r in B[1:9]],.0042,'hide2',5,cap=False)
            k.tube([Vector(base(x,q*.585,*r))+Vector((0,.0035,0)) for r in S[1:8]],.0042,'hide2',5,cap=False)
        # Headrest
        rings=[]
        for h,w,t in ((0,.085,.022),(.018,.115,.042),(.07,.128,.050),(.12,.122,.046),(.145,.10,.032),(.155,.07,.012)):
            rings.append([(x+w*math.copysign(abs(cos(a))**.55,cos(a)),1.385+h,-.335+t*math.copysign(abs(sin(a))**.6,sin(a))-h*.10) for a in [i*tau/28 for i in range(28)]])
        panelled(k,rings,'headrest',lambda i,a:0 if 0<=i<=13 else 1)
        for q in (-.05,.05): k.tube([(x+q,1.33,-.330),(x+q,1.40,-.334)],.0065,'chrome',6,cap=False)
        # Frame, runners, recliner and belt
        k.box((x,.625,.0),(.40,.05,.40),'dark',.012)
        for q in (-.17,.17): k.box((x+q,.520,.0),(.030,.045,.52),'iron',.005); k.box((x+q,.575,.0),(.026,.07,.34),'dark',.006)
        [k.lathe([(.040,0),(.040,.014),(.030,.020)],(x+q*.226,.722,-.232),(q,0,0),'trim',12) for q in (-1,1)]; k.box((x+s*.250,.740,-.130),(.012,.022,.14),'trim',.005)
        k.prism([(-.62,1.50),(-.615,1.50),(-.535,.52),(-.540,.52)],'x',*sorted((s*.752,s*.706)),'belt',0,name='belt')
        k.box((s*.729,1.505,-.612),(.07,.055,.028),'trim',.010); k.box((s*.729,.90,-.560),(.058,.075,.012),'chrome',.004); k.box((s*.729,.555,-.535),(.07,.10,.06),'trim',.010)
        k.tube([(s*.135,.62,-.17),(s*.135,.80,-.16)],.009,'belt',6); k.box((s*.135,.83,-.158),(.022,.075,.045),'trim',.007); k.box((s*.135,.866,-.158),(.012,.008,.030),'shackle',.002)
    # Console, boots, levers and a real handbrake
    k.prism(rounded([(-.36,.48),(-.36,.80),(-.02,.80),(.06,.70),(.52,.70),(.60,.48)],.05,4),'x',-.105,.105,'fascia',.012,2,name='console')
    k.box((0,.812,-.21),(.185,.035,.28),'hide2',.014,seg=2)
    k.lathe([(.034,0),(.036,-.012),(.030,-.05)],(0,.702,.135),(0,1,0),'panel',16); k.lathe([(.040,-.002),(.040,.005),(.033,.005)],(0,.702,.135),(0,1,0),'trim',16,cap=False)
    k.box((0,.704,.335),(.150,.012,.20),'trim',.004)
    for q,z,h,r in ((.022,.36,.21,.021),(-.040,.30,.13,.017)):
        k.lathe([(.040,0),(.031,.022),(.020,.045),(.011,.060)],(q,.708,z),(0,1,-.12),'hide2',10,cap=False)
        k.tube([(q,.73,z),(q,.708+h,z-.030)],.0065,'chrome',6); k.lathe([(.010,-.020),(r,-.002),(r*1.05,.014),(r*.7,.028),(.002,.032)],(q,.708+h,z-.030),(0,1,-.15),'trim',12)
    k.tube([(.070,.76,.02),(.070,.835,.20)],.012,'trim',8)
def dash(k):
    Z=(0,0,-1)
    # Padded top roll over a moulded fascia, set back into a knee panel.
    k.prism(rounded([(.592,1.085,.012),(.578,1.112,.022),(.610,1.146,.028),(.70,1.152,.03),(.90,1.142,.01),(.90,1.06,.01),(.62,1.06,.01)],.02,4),'x',-.787,.787,'dash',.006,1,name='pad')
    k.prism(rounded([(.606,1.075,.01),(.600,.875,.03),(.655,.800,.03),(.74,.780,.02),(.90,.78,.01),(.90,1.075,.01)],.02,4),'x',-.785,.785,'soft',.005,1,name='fascia')
    k.tube([(-.78,1.0845,.584),(.78,1.0845,.584)],.0028,'stitch',4,cap=False)
    # Instrument hood: a thin arch round a recessed cluster.
    arch=lambda w,h,y0:[(.4+w*cos(a),y0+h*sin(a)) for a in [pi*i/12 for i in range(13)]]
    o=arch(.196,.140,1.112)+[(.4-.196,1.082),(.4+.196,1.082)]; i=arch(.180,.124,1.112)+[(.4-.180,1.096),(.4+.180,1.096)]
    k.ring(o,i,lambda a,b,t:(a,b,t+(b-1.1)*-.12),.570,.76,'dash',.005,1,name='binnacle')
    k.prism(i,'z',.662,.72,'panel',0,name='cluster')
    def gauge(x,y,z,r,mat):
        k.lathe([(r*1.13,.0),(r*1.13,-.012),(r*1.03,-.016),(r,-.006)],(x,y,z),(0,0,1),'chrome',22,cap=False)
        me=bpy.data.meshes.new('dial'); n=20; ps=[(r*cos(tau*q/n),r*sin(tau*q/n)) for q in range(n)]
        me.from_pydata([G((x+a,y+b,z-.004)) for a,b in ps],[],[tuple(range(n))]); uv=me.uv_layers.new()
        for l in me.loops: a,b=ps[l.vertex_index]; uv.data[l.index].uv=(.5-a/r*.5,.5+b/r*.5)
        if me.polygons[0].normal.y<0: me.flip_normals()
        k.finish(me,'dial',mat)
    gauge(.473,1.168,.655,.056,'dialA'); gauge(.327,1.168,.655,.056,'dialB')
    for y in (1.128,1.205): gauge(.4,y,.655,.016,'dialB')
    # Ball vents
    for x in (.690,.196,-.196,-.690):
        k.lathe([(.050,.008),(.050,-.010),(.044,-.014),(.038,-.004),(.036,.012)],(x,1.020,.603),(0,0,1),'trim',20,cap=False)
        k.lathe([(.037,.006),(.002,.008)],(x,1.020,.603),(0,0,1),'panel',14,cap=False)
        for q in (-.020,-.007,.007,.020): k.box((x,1.020+q,.602),(2*(.036**2-q*q)**.5,.0035,.014),'fascia',.0008,((1,0,0),.35))
    # Centre stack
    k.prism(rounded([(.530,1.058,.012),(.518,.900,.012),(.552,.800,.02),(.70,.74,.01),(.70,1.058,.01)],.01,3),'x',-.146,.146,'fascia',.009,2,name='stack')
    k.box((0,.980,.522),(.262,.142,.012),'trim',.005,((1,0,0),-.075)); k.box((0,.980,.5155),(.236,.118,.004),'screen',.0015,((1,0,0),-.075))
    for x in (-.085,0,.085):
        k.lathe([(.027,.004),(.027,-.004),(.0215,-.006),(.020,-.024),(.017,-.027),(.002,-.027)],(x,.862,.532),(0,.35,1),'trim',16,cap=False); k.box((x,.8755,.5105),(.0035,.014,.003),'white',.0006,((1,0,0),-.33))
    for x in (-.10,-.05,0,.05,.10): k.box((x,.822,.546),(.036,.018,.014),'trim',.003,((1,0,0),-.5))
    # Glovebox with a real gap, latch and passenger grab bar
    k.box((-.470,.930,.601),(.390,.122,.006),'panel',.004); k.box((-.470,.930,.598),(.380,.112,.014),'soft',.007,seg=2); k.box((-.470,.968,.588),(.060,.018,.010),'trim',.004)
    k.tube([(-.30,1.052,.598),(-.315,1.052,.560),(-.565,1.052,.560),(-.58,1.052,.598)],.0125,'trim',8,fillet=.025)
    for x in (-.30,-.58): k.lathe([(.020,0),(.020,-.006),(.014,-.009)],(x,1.052,.600),(0,0,1),'trim',10)
    k.lathe([(.022,.0),(.022,-.012),(.015,-.016)],(.655,.920,.601),(0,0,1),'trim',12); k.box((.60,.920,.597),(.030,.040,.010),'trim',.003)
    for s in (-1,1): k.box((s*.782,.64,.76),(.022,.36,.28),'fascia',.006)
    k.box((0,.62,.782),(1.56,.36,.02),'carpet',0)
    # Pedals
    for x,h in ((.30,.075),(.40,.075),(.505,.115)): k.box((x,.60,.70),(.058,h,.012),'rubber',.004,((1,0,0),-.45)); k.tube([(x,.61,.71),(x,.80,.80)],.008,'iron',5)
    # Steering wheel at the game's column: hub (.4,1.14,.42), radius .175
    e=empty('steering',(.4,1.14,.42),k.parent); par=k.parent; k.parent=e
    U=Vector((0,.958,.287)); X=Vector((1,0,0)); N=X.cross(U)
    P=lambda a,b,d=0:tuple(X*a+U*b+N*d)
    sg=1 if N.z<0 else -1
    k.tube([P(.175*cos(i*tau/32),.175*sin(i*tau/32)) for i in range(36)],.0140,'hide2',8,closed=True)
    for a in (-.10,pi+.10,1.5*pi):
        c,s=cos(a),sin(a); k.prism([(.045,-.026),(.100,-.015),(.166,-.013),(.166,.013),(.100,.015),(.045,.026)],'z',-.004,.007,'alloy',.003,1,place=lambda r,h,t:P(r*c-h*s,r*s+h*c,t*sg-(.012 if r<.09 else 0)*-sg*-1))
    pts=rounded([(-.066,.042),(.066,.042),(.052,-.052),(-.052,-.052)],.026,4)
    k.loft([[P(a*q,b*q,sg*d) for a,b in pts] for q,d in ((1,-.022),(1,.012),(.93,.021),(.70,.026))],'dash',name='boss')
    k.parent=par
    k.lathe([(.046,-.005),(.042,.10),(.040,.26)],(.4,1.123,.447),(0,-.287,.958),'fascia',14)
    for q in (-1,1): k.tube([(.4+q*.035,1.125,.475),(.4+q*.135,1.140,.462)],.0065,'trim',6)
    return e
def door(k,s):
    e=empty('door%+d'%s,(s*.876,.63,.63),k.parent); par=k.parent; k.parent=e
    off=Vector((s*.876,.63,.63))
    def sh(o):
        o.data.transform(Matrix.Translation(-G(off))); return o
    x0,x1=sorted((s*.80,s*.868))
    sh(k.prism(rounded([(-.518,.535,.06),(.608,.535,.05),(.608,1.10,.04),(.40,1.10,.12),(.20,1.02,.14),(-.26,1.02,.14),(-.40,1.10,.10),(-.518,1.10,.05)],.05,6),'x',x0,x1,'paint',.011,1,name='door'))
    x0,x1=sorted((s*.864,s*.878))
    sh(k.prism(rounded([(-.42,.60,.05),(.50,.60,.05),(.50,.93,.05),(-.42,.93,.05)],.05,5),'x',x0,x1,'paint',.008,name='doorpress'))
    sh(k.box((s*.874,.975,-.40),(.03,.075,.15),'dark',.014)); sh(k.box((s*.897,.978,-.40),(.022,.026,.115),'trim',.009))
    sh(k.prism(rounded([(-.47,.575,.04),(.565,.575,.04),(.565,1.05,.03),(.40,1.055,.10),(.20,.985,.12),(-.26,.985,.12),(-.40,1.055,.08),(-.47,1.05,.03)],.04,4),'x',*sorted((s*.782,s*.804)),'soft',.006,1,name='card'))
    sh(k.prism(rounded([(-.40,.80),(.42,.80),(.42,.94),(-.40,.94)],.03,3),'x',*sorted((s*.772,s*.784)),'hide2',.006,1))
    sh(k.box((s*.758,.800,.02),(.050,.034,.36),'hide2',.012,seg=2)); sh(k.box((s*.768,.665,.10),(.034,.11,.42),'fascia',.010)); sh(k.box((s*.768,.722,.10),(.018,.004,.38),'panel',.001))
    sh(k.box((s*.774,.900,.33),(.012,.026,.085),'chrome',.004))
    for y in (.60,.98): sh(k.box((s*.880,y,.545),(.028,.058,.15),'dark',.010)); 
    k.parent=par
    return e

def cargo(k):
    import random; rnd=random.Random(4)
    # Canvas bedroll, steel ammunition-style box and a pressed jerry can.
    rings=[]
    for i in range(9):
        x=-.50+i*.125; q=.118*(.93 if abs(x) in (.25,) else 1)*(.90 if i in (0,8) else 1)
        rings.append([(x,.985+(q+rnd.uniform(-.004,.004))*sin(a),-.86+(q+rnd.uniform(-.004,.004))*cos(a)) for a in [j*tau/14 for j in range(14)]])
    k.loft(rings,'canvas',.006,1,name='roll')
    for x in (-.25,.25): k.lathe([(.119,-.018),(.119,.018)],(x,.985,-.86),(1,0,0),'hide',14); k.box((x,1.105,-.86),(.050,.010,.036),'steel',.003)
    k.box((.20,.875,-1.36),(.62,.29,.40),'olive',.012,seg=2); k.box((.20,1.030,-1.36),(.64,.045,.42),'olive',.010,seg=2)
    for x in (.02,.38): k.box((x,1.0,-1.147),(.045,.085,.014),'steel',.004)
    k.tube([(.12,1.052,-1.36),(.12,1.082,-1.36),(.28,1.082,-1.36),(.28,1.052,-1.36)],.008,'steel',6,fillet=.015)
    k.box((-.34,.930,-1.36),(.165,.40,.33),'olive',.030,seg=2)
    for q in (-1,1): k.box((-.34+q*.083,.92,-1.36),(.008,.27,.20),'olive',.004)
    for q in (0,): k.tube([(-.34+q,1.12,-1.45),(-.34+q,1.165,-1.44),(-.34+q,1.165,-1.35),(-.34+q,1.12,-1.34)],.008,'olive',6,fillet=.02,steps=3)
    k.lathe([(.028,0),(.028,.030),(.022,.034)],(-.34,1.120,-1.245),(0,1,.25),'steel',10)
def chassis(k):
    for s in (-1,1):
        k.tube([(s*.40,.50,-1.90),(s*.40,.56,-1.25),(s*.40,.47,-.70),(s*.40,.47,.70),(s*.40,.56,1.3),(s*.40,.50,1.95)],.052,'dark',4)
        for z in (AXR,AXF): k.lathe([(.075,.78),(.085,.75),(.06,.735)],(s*.52,0,z),(0,1,0),'dark',14); k.box((s*.46,.74,z),(.16,.06,.14),'dark',.012)
    for s in (-1,1):
        for z,q in ((AXR,1),(AXF,-1)):
            k.tube([(s*.47,.355,z+q*.03),(s*.42,.425,z+q*.52)],.024,'iron',6); k.box((s*.42,.43,z+q*.53),(.07,.10,.07),'dark',.008)
    for z in (-1.7,-.62,.35,1.75): k.box((0,.48,z),(.80,.06,.08),'dark',.010)
    k.box((0,.40,-.05),(.44,.10,.52),'iron',.03); k.lathe([(.12,-.28),(.10,.10),(.07,.30)],(0,.50,.30),(0,0,-1),'iron',14)

def axle(k,e,front):
    """Solid axle about its centre: tube, off-set differential, arms and perches."""
    par=k.parent; k.parent=e; d=.17 if front else 0
    k.lathe([(.040,-.72),(.040,.72)],(0,0,0),(1,0,0),'iron',12)
    q=1 if front else -1
    k.lathe([(.075,-.14),(.125,-.09),(.135,0),(.115,.08),(.06,.105)],(d,0,0),(0,0,q),'iron',16); k.lathe([(.112,.078),(.108,.092),(.03,.115)],(d,0,0),(0,0,q),'iron',16)
    for s in (-1,1):
        k.lathe([(.078,.03),(.078,.052),(.05,.058)],(s*.52,0,0),(0,1,0),'iron',14)
        k.lathe([(.10,0),(.10,.05)],(s*.70,0,0),(s,0,0),'iron',16)
        k.box((s*.34,-.02,-q*.02),(.07,.09,.12),'iron',.012)
    if front: k.tube([(-.68,-.03,.15),(.68,-.03,.15)],.018,'steel',8)
    k.parent=par
def spring(k,parent):
    """Unit spring of length 1 with the axle seat at the origin."""
    par=k.parent; k.parent=parent; n=5.; N=int(n*7)
    pts=[(.062*cos(i*tau/7),i/N,.062*sin(i*tau/7)) for i in range(N+1)]; k.parent=parent
    o=k.tube(pts,.0125,'alloy',4,name='coil'); k.parent=par; return o
