"""Skybox entertainment collection. Native OWM meshes, no external media."""
from math import sin, cos, tau, pi
from pathlib import Path
import sys, json, zipfile, struct
sys.path.insert(0,str(Path(__file__).resolve().parent))
import pack, objects
from venice_mesh import Mesh

def ring(m, x, y, rings, part, n=48):
    """Turn a lens or bezel about the horizontal axis."""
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


INK,GUN,GOLD,STEEL,LED,TEAL=7,34,11,45,26,20
uv=[(0,0),(1,0),(1,1),(0,1)]
def face(m,x,y,z,w,h,part=LED):
    m.quad((x-w/2,y-h/2,z),(x+w/2,y-h/2,z),(x+w/2,y+h/2,z),(x-w/2,y+h/2,z),part,uv=uv)
def disc(m,x,y,z,r,part=LED):
    if part==LED:
        ring(m,x,y,[(z-.012,r),(z-.001,r*.98),(z+.002,r*.88)],INK,24)
        ring(m,x,y,[(z-.005,r*.89),(z+.001,r*.79),(z+.003,r*.51),(z+.004,0.)],part,24)
    else:
        ring(m,x,y,[(z-.018,r),(z,r*.9),(z+.004,0.)],part,16)

def slats(m,x,y,z,w,count,spacing):
    """A recessed cooling grille, folded lips and blackened returns."""
    face(m,x,y,z,w+.009,count*spacing+.008,INK)
    for j in range(count):
        h=y+spacing*(j-.5*(count-1))
        m.box((x,h,z+.002),(w,spacing*.38,.006),GUN,tilt=.43)

def fasteners(m,x,y,z):
    for s in (-1,1):
        ring(m,s*x,y,[(z-.005,.009),(z+.002,.009),(z+.004,.006),(z+.004,.002)],STEEL,8)
        face(m,s*x,y,z+.0041,.009,.0024,INK)
def driver(m,x,y,z,r,part):
    ring(m,x,y,[(z-.012,r),(z+.034,r),(z+.046,r*.91),(z+.023,.81*r)],STEEL,32)
    ring(m,x,y,[(z+.023,.81*r),(z+.045,r*.72),(z+.04,.65*r),(z-.005,.22*r)],part,32)
    disc(m,x,y,z+.02,r*.24,INK)
    for j in range(6):
        a=tau*j/6
        disc(m,x+r*.905*sin(a),y+r*.905*cos(a),z+.046,.009,INK)
def cabinet(m,w,h,d):
    m.box((0,h/2,0),(w,h,d),INK,bevel=.027)
    for s in (-1,1):
        m.box((s*(w/2-.026),h/2,0),(.04,h-.034,d+.013),GUN,bevel=.009)
        for t in (-1,1):
            m.box((s*(w*.5-.043),h/2+t*(h/2-.051),0),(.09,.09,d+.022),STEEL,bevel=.02)
    for y in (.051,h-.051):
        fasteners(m,w*.5-.043,y,d*.5+.011)
    for s in (-1,1):
        # Black return flanges and hand wells inside the side protectors.
        # Recess in the side between the front and rear edges.
        m.box((s*(w*.5-.003),h*.55,0),(.009,min(.164,h*.37),d*.48),GUN,bevel=.003)
        m.box((s*(w*.5-.002),h*.55,0),(.0076,min(.103,h*.29),d*.39),INK,bevel=.003)
        m.box((s*(w*.5-.005),h*.56,0),(.014,.023,d*.4),STEEL,bevel=.006)
def light(style):
    m=Mesh()
    if style=='mirror':
        m.profile(0,0,[(0,.008),(.07,.008),(.09,.074),(.13,.074),(.16,.012)],7)
        for k in range(14):
            for j in range(28):
                def p(u,v):
                    a=tau*(u+.5*(k%2))/28
                    b=pi*(v/14-.5)
                    return (.39*cos(b)*cos(a),.55+.39*sin(b),.39*cos(b)*sin(a))
                m.quad(p(j,k+.025),p(j,k+.974),p(j+.974,k+.974),p(j+.974,k+.025),
                       [45,24,5,LED,34,45,LED][(k*5+j*j)%7])
        m.profile(0,0,[(.935,.063),(.977,.063),(.98,.017),(1.47,.017),(1.49,.096),(1.51,.096)],7)
    elif style=='uplight':
        m.profile(0,0,[(0,.19),(.026,.215),(.093,.212),(.126,.183),(.135,.162),(.135,.001)],INK,28)
        m.profile(0,0,[(.04,.216),(.056,.216)],GOLD,28)
        for i in range(9):
            a=tau*i/8
            x,z=(.112*cos(a),.112*sin(a)) if i<8 else (0,0)
            r=.036 if i<8 else .055
            m.profile(x,z,[(.135,r*1.12),(.147,r*1.09),(.149,r*.91)],STEEL,16)
            m.profile(x,z,[(.145,.93*r),(.154,.69*r),(.157,0.)],LED,16)
        for s in (-1,1):
            m.box((.218*s,.054,0),(.071,.108,.136),GUN,bevel=.013)
    elif style in ('spot','beam'):
        m.profile(0,0,[(0,.24),(.029,.262),(.117,.241),(.136,.21),(.136,.002)],INK,24)
        m.profile(0,0,[(.067,.257),(.09,.254)],LED,24)
        for s in (-1,1):
            m.beam((s*.167,.118,0),(s*.226,.407,0),.077,.105,GUN,.014)
            m.box((s*.213,.393,0),(.112,.117,.118),GOLD,bevel=.02)
        m.box((0,.393,0),(.356,.318,.383),INK,bevel=.067)
        ring(m,0,.394,[(.148,.15),(.209,.172),(.246,.172),(.251,.129)],STEEL)
        if style=='beam':
            for j in range(7):
                a=tau*j/6
                disc(m,0 if j==6 else .08*cos(a),.394+(0 if j==6 else .08*sin(a)),.245,.04)
        else:
            disc(m,0,.394,.252,.134)
            ring(m,0,.394,[(.248,.149),(.259,.155)],GOLD)
        for i in range(5):m.box((0,.554,-.12+.045*i),(.207,.018,.023),GUN,bevel=.004)
        for s in (-1,1):
            for k in range(3):
                m.box((s*.178,.37+k*.034,-.041),(.009,.015,.112),GUN,tilt=.13,bevel=.003)
        fasteners(m,.123,.302,.248)
    else:
        w=.96 if style=='strobe' else .59
        cabinet(m,w,.29,.42)
        if style=='fog':
            for s in (-1,1):
                m.box((.19*s,.323,0),(.03,.176,.054),STEEL)
            m.box((0,.416,0),(.405,.037,.065),INK,bevel=.01)
            ring(m,0,.154,[(.2,.094),(.312,.081),(.316,.061),(.217,.059)],STEEL)
            for s in (-1,1): slats(m,s*.173,.152,.212,.094,7,.016)
            ring(m,0,.154,[(.311,.08),(.315,.082),(.316,.068)],GOLD,32)
            ring(m,0,.154,[(.229,.057),(.229,0.)],INK,24)
            fasteners(m,.113,.058,.211)
            fasteners(m,.113,.242,.211)
        else:
            n=7 if style=='strobe' else 3
            for i in range(n):
                x=w*.86*((i+.5)/n-.5)
                ring(m,x,.145,[(.204,.058),(.236,.062),(.241,.051)],GOLD)
                disc(m,x,.145,.24,.05 if n==7 else .034)
    return m

def stage(style):
    m=Mesh()
    if style=='riser':
        m.box((0,.413,0),(3,.096,2),GUN,bevel=.016)
        m.box((0,.335,0),(2.994,.073,1.996),STEEL,bevel=.01)
        for i in range(7):m.box(((i-3)*.424,.467,0),(.421,.019,1.984),INK,bevel=.006)
        for s in (-1,1):
            for x in (-1.398,0,1.398):
                m.box((x,.161,s*.896),(.109,.322,.109),INK)
                m.box((x,.03,s*.896),(.184,.06,.184),STEEL,bevel=.014)
                m.box((x,.34,s*.997),(.143,.085,.014),GOLD)
    if style=='truss':
        for s in (-1,1):
            for k in (-1,1):
                m.profile(s*.173,k*.173,[(0,.031),(2.94,.031)],45,10)
            for i in range(8):
                a=.173*(-1)**i
                y=.03+i*.36
                m.beam((a,y,s*.173),(-a,y+.36,s*.173),.03,.03,45)
                m.beam((s*.173,y,a),(s*.173,y+.36,-a),.03,.03,45)
        for y in (.027,2.913):m.box((0,y,0),(.46,.054,.46),7,bevel=.012)
    if style=='speaker':
        cabinet(m,.765,1.96,.62)
        for y in (.407,1.103):driver(m,0,y,.324,.326,34)
        m.box((0,1.669,.313),(.573,.316,.02),34,bevel=.006)
        for y in (1.59,1.669,1.746):m.box((0,y,.345),(.525,.028,.051),7)
        m.box((0,.056,.33),(.159,.046,.022),11)
        for y in (.079,.761,1.464,1.901):
            fasteners(m,.311,y,.311)
        for s in (-1,1): slats(m,.239*s,.082,.312,.125,4,.018)
    if style=='rail':
        for s in (-1,1):
            m.box((1.08*s,.562,0),(.073,1.12,.087),45,bevel=.018)
            m.box((1.08*s,.046,0),(.135,.092,.525),7,bevel=.024)
        for y in (.238,1.089):m.box((0,y,0),(2.15,.062,.07),45,bevel=.012)
        for i in range(-6,7):m.box((i*.152,.66,0),(.036,.81,.036),45)
        m.box((0,.68,.019),(.588,.265,.036),7,bevel=.015)
        for h in (.589,.771): fasteners(m,.255,h,.037)
        for s in (-1,1):m.box((s*.114,.68,.04),(.058,.209,.01),11,roll=-.37)
    if style in ('booth','console'):
        booth=style=='booth'
        w=2.31 if booth else 1.35
        if booth: cabinet(m,w,.95,.8)
        else:
            m.box((0,.05,0),(1.12,.1,.647),7,bevel=.027)
            for s in (-1,1):m.box((s*.41,.48,0),(.085,.89,.418),34,bevel=.026)
            m.box((0,.646,0),(.88,.33,.31),7,bevel=.02)
            face(m,0,.647,.159,.694,.177)
        m.box((0,.992,0),(w+.04,.128,.847),7,bevel=.03)
        for s in (-1,1):
            m.box((s*w*.5,.992,0),(.05,.141,.849),11,bevel=.016)
            if booth:
                m.profile(s*.685,0,[(1.052,.318),(1.098,.326),(1.115,.295),(1.123,.21),(1.13,.05)],45,32)
                m.profile(s*.685,0,[(1.123,.26),(1.136,.248),(1.136,.087)],7,32)
                m.profile(s*.685,0,[(1.131,.089),(1.135,.082),(1.135,.018)],TEAL,24)
                m.profile(s*.685,0,[(1.131,.018),(1.136,.013),(1.136,0.)],STEEL,12)
                for x in (.369,.945,1.019):
                    m.box((s*x,1.063,.332),(.061,.022,.044),12 if x==.369 else 11,bevel=.005)
                for i in range(8):
                    m.box((s*(.28+i*.103),.44,.412),(.046,.177+.43*abs(cos(i*.577)),.02),26)
            else:
                for i in range(4):
                    for j in range(5):
                        m.box((s*(.354+i*.072),1.074,-.292+.147*j),(.061,.044,.097),[20,26,12,11][i],bevel=.007)
        for i in range(-3,4):
            x=i*.079
            m.box((x,1.057,.134),(.018,.012,.362),45)
            m.box((x,1.077,.107+.126*sin(i*2)),(.067,.041,.057),24,bevel=.009)
            for z in (-.169,-.302):
                m.profile(x,z,[(1.05,.03),(1.119,.03),(1.124,.027),(1.124,.001)],11 if i%2 else 45,10)
        face(m,0,1.,.426,w*.9,.042)
        if not booth:
            # The first shipping controller accidentally used the camera
            # mesh. Keep its footprint and height for existing builds.
            m.box((0,1.2098294258117676,-.354),(.091,.55,.052),45,bevel=.012)
            m.box((0,1.311,-.319),(1.176,.338,.093),7,bevel=.023)
            for side in (-1,1):
                face(m,.284*side,1.314,-.268,.529,.274,LED)
            def fit(p):
                return (p[0]*(.405678898/.7),p[1],p[2]*(.455749035/.42525))
            m.faces=[(tuple(map(fit,f)),part) for f,part in m.faces]
            m.normals={fit(p):n for p,n in m.normals.items()}
            m.uvs={tuple(map(fit,f)):uv for f,uv in m.uvs.items()}
    return m

def visual(style, cue=0):
    m=Mesh()
    if style in ('pad','floor','bear'):
        w={'bear':1.51,'pad':1.28,'floor':1.98}[style]
        m.box((0,.038,0),(w,.076,w),INK,bevel=.015)
        r=w*.478
        m.quad((-r,.079,r),(r,.079,r),(r,.079,-r),(-r,.079,-r),LED,uv)
        if style=='pad':
            for k in (-1,1):
                x=k*.136
                m.box((x,.087,.02),(.145,.013,.202),7,bevel=.005)
                m.box((x,.087,-.158),(.111,.013,.096),7,bevel=.005)
            m.box((0,.087,.51),(.71,.015,.053),(11,20,12)[cue],bevel=.005)
    elif style=='neon':
        m.box((0,.061,0),(2.4,.122,.088),7,bevel=.013)
        m.box((0,.069,.039),(2.31,.076,.049),26,bevel=.014)
        for s in (-1,1):
            m.box((1.17*s,.06,.011),(.046,.115,.099),45,bevel=.009)
    elif style in ('panel','screen','sign'):
        w,h={'panel':(2.42,1.43),'screen':(4.28,2.51),'sign':(2.5,.57)}[style]
        m.box((0,h*.5,0),(w,h,.149),7,bevel=.033)
        face(m,0,h*.5,.077,w-.136,h-.132)
        for s in (-1,1):
            m.box(((w/2-.039)*s,h/2,0),(.036,h-.084,.161),45,bevel=.007)
            m.box((0,h*.5+s*(h*.5-.039),0),(w-.114,.021,.158),11)
        for y in (.074,h-.074): fasteners(m,w*.5-.038,y,.0764)
    else:
        for j in range(3):
            x,z=cos(tau*j/3+.5),sin(tau*j/3+.5)
            m.beam((x*.439,0,z*.439),(x*.08,1.035,z*.08),.051,.05,7)
            m.beam((x*.439,0,z*.439),(x*.24,.572,z*.24),.037,.036,45)
            m.beam((x*.319,.319,z*.319),(0,.406,0),.024,.024,34)
        m.profile(0,0,[(1.012,.132),(1.116,.128),(1.154,.087)],45)
        m.box((0,1.264,0),(.384,.276,.474),7,bevel=.048)
        ring(m,0,1.26,[(.232,.099),(.291,.131),(.364,.131),(.394,.156),(.445,.145),(.449,.122)],34)
        ring(m,0,1.26,[(.341,.133),(.365,.133)],(11,20,12)[cue])
        ring(m,0,1.26,[(.449,.122),(.444,.104),(.413,.102)],INK,32)
        ring(m,0,1.26,[(.417,.101),(.417,.087)],STEEL,32)
        for z in (.28,.295,.31,.325):
            ring(m,0,1.26,[(z,.132),(z+.007,.133)],INK,24)
        for x in (-.143,.143):
            slats(m,x,1.258,.239,.044,6,.017)
        for s in (-1,1):
            m.box((s*.191,1.28,-.017),(.012,.127,.25),GUN,bevel=.005)
            m.box((s*.196,1.274,-.016),(.006,.096,.217),INK)
            for i in range(cue+1):
                m.box((s*.199,1.275,-.096+.038*i),(.005,.072,.018),(11,20,12)[cue])
        m.box((0,1.46,0),(.11,.027,.244),(11,20,12)[cue],bevel=.007)
        ring(m,0,1.26,[(.416,.092),(.431,.066),(.437,.042)],5,32)
        ring(m,0,1.26,[(.437,.042),(.44,0.)],INK,32)
        m.box((.167,1.355,.232),(.028,.027,.018),12)
        m.box((0,1.426,0),(.097,.077,.256),45,bevel=.016)
    return m

collections={
 'stage-lighting':[('spot','Moving Spot'),('beam','Beam Array'),('laser','Laser Projector'),('uplight','Floor Uplight'),('strobe','Strobe Bar')],
 'concert-stage':[('riser','Stage Riser'),('truss','Box Truss'),('speaker','Speaker Tower'),('rail','Crowd Barrier'),('booth','DJ Booth')],
 'nightclub':[('floor','Dance Floor'),('neon','Neon Strip'),('mirror','Mirror Ball'),('fog','Fog Machine')],
 'video-walls':[('panel','Equalizer Wall'),('screen','Prism Screen'),('sign','Chase Sign')],
 'dance-emotes':[('pad','Dance Pad'),('pad','Cheer Pad'),('pad','Bounce Pad')],
 'dancing-bears':[('bear','Dancing Bear')],
 'event-controller':[('console','Show Console')],
 'cinematic-cameras':[('camera','Cut Camera'),('camera','Glide Camera'),('camera','Pan Camera')]}

def create(out):
    for group,items in collections.items():
        with zipfile.ZipFile(out/(group+'.zip'),'w') as archive:
            for i,(role,name) in enumerate(items):
                key='show.'+name.lower().replace(' ','-')
                directory=out/'show-source'/key
                directory.mkdir(parents=True,exist_ok=True)
                if group=='concert-stage' or role=='console':
                    m=stage(role)
                elif group=='stage-lighting' or role in ('mirror','fog'):
                    m=light(role)
                else:
                    m=visual(role,i if role in ('camera','pad') else 0)
                binary=m.bake(weld=True)
                if role=='bear':
                    # Reserve room for the dynamically posed character above the base.
                    data=bytearray(binary)
                    for j in range(struct.unpack_from('<I',data,4)[0]):
                        addr=16+j*36
                        struct.pack_into('<f',data,addr,struct.unpack_from('<f',data,addr)[0]-1.118)
                    binary=bytes(data)
                (directory/'model.owm').write_bytes(binary)
                icon=pack.preview(key,m)
                (directory/'icon.png').write_bytes(icon)
                spec=dict(id=key,format=1,name=name,kind='show',icon='icon.png',model='model.owm')
                if group=='concert-stage':
                    spec['kind']='architecture' if role in ('riser','truss','rail') else 'decor'
                else:
                    spec.update(role=role,bpm=120,channel=0,cue=i if role in ('camera','pad') else 0)
                (directory/'asset.json').write_text(json.dumps(spec,indent=2)+'\n')
                target=out/'assets'/(name.replace(' ','-')+'.skypack')
                pack.pack(directory,target)
                archive.writestr(zipfile.ZipInfo(target.name),target.read_bytes())
if __name__=='__main__':
    create(Path(sys.argv[1]))
