"""Working exterior doors. Metres, Y up, street toward +Z.

The frame stays fixed. Each leaf, its glazing, hardware and half the
knuckles share a hinge index in the high byte of the OWM surface.
Dimensions and hinge positions are shared with src/doors.hpp.
"""
import json
from math import cos, sin, pi, tau
from pathlib import Path
import sys
import zipfile

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
import pack
from starter_villa import Mesh
from venice_cafe import sweep
from venice_windows import band, boss, curve, pane, relief


# Keep the original IDs for previously placed gates and portals.
models = {
    "entrances.chalet": ("Chalet Door", "chalet", False),
    "cabin.door": ("Chalet Double Door", "chalet", True),
    "entrances.french": ("French Door", "villa", False),
    "villa.door": ("Villa Double Door", "villa", True),
    "entrances.oasis": ("Oasis Door", "oasis", False),
    "desert.gate": ("Caravan Door", "oasis", True),
    "entrances.canal": ("Canal Door", "canal", False),
    "venice.portal": ("Water Door", "canal", True),
}


def fanlight(m, opening):
    """Stone voussoirs, a continuous soffit and a real glazed fanlight."""
    def arc(inset):
        return curve(opening+.18-inset, .79-inset, 2.35)
    band(m, arc(0), arc(.18), -.112, .079, 25)
    band(m, arc(.013), arc(.042), .078, .119, 1, "oi")
    band(m, arc(.134), arc(.159), .078, .104, 1, "oi")
    band(m, arc(.166), arc(.204), -.077, .084, 27)
    outside, inside = arc(.042), arc(.134)
    for i in range(20):
        m.quad((*outside[i],.117), (*inside[i],.091),
               (*inside[i+1],.091), (*outside[i+1],.117), (2,1,23,1,2)[i%5])
    band(m, [(-.107,3.16),(.107,3.16)], [(-.065,2.928),(.065,2.928)], -.124,.134,1)
    boss(m,0,3.064,.134,.059,.019,11)
    edge=arc(.204)
    pane(m,edge,2.35,.003)
    for i in range(2,20,2):
        m.beam((0,2.35,.037),(*edge[i],.037),.016,.028,7)
    band(m,curve(.177,.177,2.35),curve(.162,.162,2.35),.021,.058,11)
    m.box((0,2.321,0),(2*opening,.061,.165),9,bevel=.009)
    m.box((0,2.353,.088),(2*opening,.027,.02),11)


def casing(m, style, r):
    """Fitted jambs, weather stop, threshold, lintel and drip cap."""
    core,trim,inset = {"chalet":(9,10,6), "oasis":(2,1,23),
                       "villa":(1,24,10), "canal":(25,1,23)}[style]
    width=2*r+.36
    m.box((0,.025,0),(width,.05,.32),6 if style=="chalet" else 2,bevel=.011)
    for s in (-1,1):
        x=s*(r+.09)
        m.box((x,1.17,0),(.18,2.24,.211),core,bevel=.007)
        m.box((s*(r+.013),1.17,-.055),(.039,2.24,.028),27)
        for d in (-1,1):
            m.box((x,1.17,d*.117),(.145,2.24,.029),trim,bevel=.008)
            m.box((s*(r+.124),1.17,d*.133),(.024,2.24,.02),inset,bevel=.006)
            if style=="canal":
                m.box((s*(r+.061),1.17,d*.133),(.036,1.962,.016),23,bevel=.007)
            elif style=="oasis":
                for y in (.33,.377,1.977,2.024):
                    m.box((x,y,d*.136),(.139,.02,.024),31,bevel=.003)
        m.box((x,.129,0),(.18,.158,.311),trim,bevel=.01)
        m.box((x,.217,0),(.18,.033,.318),inset,bevel=.006)
        m.box((x,2.232,0),(.18,.115,.301),trim,bevel=.013)
        m.box((x,2.173,0),(.18,.026,.307),inset,bevel=.005)
        if style=="canal":
            m.box((x,2.322,0),(.18,.068,.316),2,bevel=.007)
    if style=="canal":
        fanlight(m,r)
    else:
        m.box((0,2.369,0),(width,.158,.255),core,bevel=.009)
        m.box((0,2.444,0),(width,.072,.31),trim,bevel=.013)
        for d in (-1,1):
            m.box((0,2.39,d*.131),(width-.046,.025,.018),inset,bevel=.006)
            if style=="oasis":
                for i in range(-3,4):
                    m.box((i*.124,2.337,d*.132),(.052,.052,.014),31,roll=pi/4,bevel=.004)


def hardware(m, style, latch, side):
    """Backplates, keyholes and forged pulls on both faces."""
    iron=7 if style=="chalet" else 11
    for d in (-1,1):
        if style=="oasis":
            m.box((latch,1.128,d*.068),(.147,.147,.032),7,roll=pi/4,bevel=.011)
            for sign in (-1,1):
                m.box((latch+sign*.067,1.128,d*.085),(.022,.022,.008),11,roll=pi/4,bevel=.003)
            m.box((latch,1.13,d*.1),(.043,.043,.052),11,bevel=.009)
            sweep(m,[(latch+.064*cos(i*tau/18),1.072+.064*sin(i*tau/18),
                      d*(.127-.009*sin(i*tau/18))) for i in range(19)],.011,11,7)
            continue
        m.box((latch,1.071,d*.049),(.068,.29,.024),iron,bevel=.011)
        for y in (.951,1.193):
            sweep(m,[(latch,y,d*z) for z in (.061,.064,.067)],[.009,.009,.006],45,8,True)
            m.box((latch,y,d*.067),(.011,.002,.001),7,roll=side*.31)
        # A turned key bezel, dark keyway and a separate escutcheon at
        # the base of the handle. Both are in the moving leaf's frame.
        sweep(m,[(latch,1.,d*z) for z in (.059,.065,.068)],[.024,.024,.019],11,12,True)
        sweep(m,[(latch,1.006,d*z) for z in (.067,.069)],.009,7,9,True)
        m.box((latch,.993,d*.069),(.009,.017,.002),7)
        sweep(m,[(latch,1.11,d*z) for z in (.059,.071)],.027,iron,12,True)
        if style=="villa":
            sweep(m,[(latch+side*x,y,d*z) for x,y,z in
                     ((0,1.11,.055),(0,1.11,.099),(.016,1.11,.113),
                      (.094,1.11,.113),(.113,1.115,.108),(.123,1.121,.092))],
                  [.021,.018,.016,.014,.013,.012],11,8,True)
        else:
            sweep(m,[(latch,y,d*z) for y,z in
                     ((1.044,.052),(1.044,.105),(1.059,.117),(1.103,.123),
                      (1.154,.116),(1.17,.105),(1.17,.052))],.014,iron,8)


def window(m, x, low, high, width, rows, frame):
    """A divided light with glazing held in slender double-sided muntins."""
    mid=(low+high)*.5
    for s in (-1,1):
        m.box((x+s*width*.5,mid,0),(.036,high-low,.063),frame,bevel=.004)
        m.box((x,mid+s*(high-low)*.5,0),(width,.036,.063),frame,bevel=.004)
    m.box((x,mid,0),(.027,high-low,.054),frame,bevel=.004)
    for row in range(1,rows):
        m.box((x,low+row*(high-low)/rows,0),(width,.027,.051),frame,bevel=.004)
    corners=[(x+.5*s*width,y,0.) for s,y in ((-1,low),(1,low),(1,high),(-1,high))]
    m.quad(*corners,0,uv=[(u,v) for u,v,_ in corners])


def woodwork(m, style, x, w, s):
    """Rails, stiles and inset timber panels below a clear upper light."""
    timber=10 if style=="villa" else 9
    clear=w-.203
    low=.67 if style=="villa" else 1.415
    for end in (-1,1):
        m.box((x+end*(w-.104)/2,1.17,0),(.104,2.228,.09),timber,bevel=.008)
    for y,h in ((.142,.166),(low-.055,.11),(2.212,.142)):
        m.box((x,y,0),(clear,h,.088),timber,bevel=.007)
    window(m,x,low,2.144,clear,4 if style=="villa" else 2,6 if style=="villa" else 10)
    if style=="villa":
        m.box((x,.39,0),(clear,.343,.036),9)
        for d in (-1,1):
            for i in range(6):
                m.box((x,.257+.053*i,d*.033),(clear-.016,.044,.033),10,tilt=d*.34,bevel=.004)
            m.box((x,.112,d*.045),(w-.04,.027,.015),11)
    else:
        for i in range(5):
            m.box((x+(i-2)*clear/5,.762,0),(clear/5-.001,1.09,.065),10,bevel=.007)
        for y in (.276,1.231,2.211):
            # Wrought strap hinges taper into a faceted spearhead.
            root=x+s*(w*.5-.011)
            tip=x-s*.036
            m.box(((root+tip)/2,y,.052),(abs(root-tip),.063,.015),7,bevel=.005)
            m.box((tip,y,.056),(.077,.077,.021),7,roll=pi/4,bevel=.005)
            for u in (.13,.5,1.):
                m.box((root+(tip-root)*u,y,.067),(.026,.026,.014),11,roll=pi/4)
        # Chamfered inlaid alpine chevrons.
        for y in (.555,.825):
            for side in (-1,1):
                m.beam((x+side*(clear*.5-.019),y,.036),(x,y+.162,.036),.061,.027,6,.006)


def panels(m, style, x, w):
    m.box((x,1.17,0),(w,2.228,.079),8 if style=="oasis" else 9,bevel=.009)
    if style=="oasis":
        for i in range(5):
            m.box((x+(i-2)*(w-.105)/5,1.17,.044),((w-.105)/5-.002,2.1,.023),
                  31 if i%3 else 5,bevel=.005)
        for y in (.166,.858,1.356,2.174):
            m.box((x,y,.057),(w-.012,.087,.044),8,bevel=.008)
            for i in range(-2,3):
                m.box((x+(w-.121)*i*.25,y,.082),(.03,.03,.017),11,roll=pi/4)
        for y in (.51,1.766):
            m.box((x,y,.066),(.341,.341,.022),31,roll=pi/4,bevel=.008)
            for i in range(16):
                def tip(k):
                    r=.185 if not k%2 else .09
                    return x+r*cos(k*pi/8),y+r*sin(k*pi/8),.078
                m.tri(tip(i),tip(i+1),(x,y,.116),11 if i%2 else 23)
            m.box((x,y,.117),(.047,.047,.01),31,roll=pi/4,bevel=.005)
    else:
        for y,h in ((.534,.696),(1.57,1.166)):
            relief(m,x,y,.039,w-.155,h,.018,11,6)
            relief(m,x,y,.057,w-.186,h-.032,.014,27,11)
            relief(m,x,y,.071,w-.24,h-.094,.022,9,10,.021)
            boss(m,x,y,.093,.086,.034,6)
        m.box((x,.113,.046),(w-.037,.067,.016),11)
    # Matching panel work on the interior is visible with the leaves open.
    for y,h in ((.564,.718),(1.612,1.051)):
        m.box((x,y,-.046),(w-.177,h,.029),8 if style=="oasis" else 6,bevel=.011)
        m.box((x,y,-.062),(w-.245,h-.065,.021),5 if style=="oasis" else 9,bevel=.009)


def model(key):
    _,style,double=models[key]
    r=.72 if double else .45
    m=Mesh()
    casing(m,style,r)
    for s in ((-1,1) if double else (-1,)):
        start=len(m.faces)
        x=s*r/2 if double else 0.
        width=(r if double else 2*r)-.009
        if style in ("chalet","villa"):
            woodwork(m,style,x,width,s)
        else:
            panels(m,style,x,width)
        # A narrow overlap stops daylight between paired leaves without
        # changing the clear opening or leaving a central post when open.
        if double and s<0:
            m.box((-.004,1.17,-.055),(.039,2.216,.029),9 if style!="oasis" else 8,bevel=.005)
            m.box((-.008,1.17,-.071),(.009,2.177,.006),11)
        hardware(m,style,x-s*(width/2-(.122 if style=="oasis" else .063)),s)
        for y in (.28,1.17,2.07):
            m.profile(s*r,.04,[(y-.078,0),(y-.078,.021),(y+.078,.021),(y+.078,0)],7,8)
            m.profile(s*r,.04,[(y+.076,0),(y+.081,.023),(y+.093,.017),(y+.096,0)],11,8)
        for face,_ in m.faces[start:]:
            m.hinges[face]=251 if s<0 else 252
    return m


def build(out,stage=None):
    """Create a single store collection and ordinary portable server assets."""
    with zipfile.ZipFile(out/"Entrances.zip","w") as bundle:
        for key,(name,_,_) in models.items():
            mesh=model(key)
            source=out/"source"/key
            source.mkdir(parents=True,exist_ok=True)
            (source/"model.owm").write_bytes(mesh.bake(weld=True))
            (source/"icon.png").write_bytes(pack.preview(key,mesh))
            manifest=dict(format=1,id=key,name=name,kind="door",model="model.owm",
                          color="C8B09A",icon="icon.png")
            (source/"asset.json").write_text(json.dumps(manifest,indent=2))
            file=out/"assets"/(name.replace(" ","-")+".skypack")
            pack.pack(source,file)
            blob=file.read_bytes()
            if stage:
                (stage/"assets"/file.name).write_bytes(blob)
            bundle.writestr(zipfile.ZipInfo(file.name),blob)


def gallery_plan(out,stage):
    """A two-storey colonnade for the canal gallery's in-world pack shots."""
    root=out/"gallery"
    root.mkdir(exist_ok=True)
    items={}
    for assets in (stage/"assets",out/"assets"):
        for path in sorted(assets.glob("*.skypack")):
            if path.name=="Blocks.skypack":
                continue
            obj=pack.objects.read(path)
            if obj.kind>=19:
                items[obj.key]=obj
    slots={}
    parts=[]
    views=[]
    def row(*fields):
        return " ".join(map(str,fields))
    def put(key,x,y,z,scale=1.,yaw=0.,dims=None):
        slot=slots.setdefault(key,8+len(slots))
        half=items[key].bounds
        factors=[n/(2*h) for n,h in zip(dims,half)] if dims else (scale,)*3
        assert all(.05<=n<=256 for n in factors), (key,factors)
        parts.append(row(slot,x,y+half[1]*factors[1],z,yaw,*factors,0))
    put("venice.stucco",0,.52,0,dims=(23,.48,13))
    put("venice.rose",0,.97,-4,dims=(23,8,.34))
    put("venice.roof",0,8.6,-2.2,dims=(23,1.39,5.35))
    for k,wall in enumerate(("sienna","stucco","ochre","rose")):
        x=(k-1.5)*4.8
        for floor in (0,1):
            key=list(models)[k*2+1-floor]
            r,h,_=items[key].bounds
            y=1+floor*3.85
            put(key,x,y,0.)
            for side in (-1,1):
                # Build a real hole behind each leaf, with separate wall returns.
                run=2.4-r
                put("venice."+wall,x+side*(r+run/2),y,-.176,dims=(run,3.85,.32))
                put("venice.lantern",x+side*(r+.42),y+1.36,.208,.62)
            put("venice."+wall,x,y+h*2,-.176,dims=(r*2,3.85-2*h,.32))
            put("venice.cornice",x,y+3.53,-.034,dims=(4.8,.32,.63))
            if floor:
                put("venice.stucco",x,y-.18,-.72,dims=(4.8,.18,4.55))
            if k==0:
                put("cabin.skis",x-1.71,y,.36,.91,.18)
                put("cabin.logs",x+1.64,y,.39,.97,-.14)
                put("cabin.runner",x,y+.004,.91,.89)
                put("cabin.festoon",x,y+2.73,.127)
            elif k==1:
                put("villa.palm",x+1.69,y,.47,1.05,-.42)
                put("villa.stool",x-1.42,y,.38,.98,.25)
                put("villa.lantern",x-1.99,y,.56,.76)
                put("villa.screen",x,y,-2.94,.95)
            elif k==2:
                put("desert.carpet",x,y+.007,.86,.82)
                put("desert.agave",x-1.68,y,.57,.91)
                put("desert.urn",x+1.56,y,.48,1.1,-.3)
                put("desert.urn",x+1.97,y,.32,.74)
                put("desert.valance",x,y+2.73,.46)
            else:
                put("venice.lattice",x+1.66,y,.33,.59,.05)
                put("venice.chair",x-1.52,y,.48,1.03,.27)
                put("venice.flowers",x-1.51,y,.37,.49)
            offset=.96 if (floor+k)%2 else -1.12
            views.append(row(x+offset,y+1.71,6.12,x,y+h,-.03,15.4,.483 if k==3 else .396))
    for i in range(5):
        for floor in (0,1):
            put("venice.column",(i-2)*4.8,1+floor*3.85,.19,dims=(.43,3.53,.43))
    lines=[str(len(slots))]
    for key,slot in slots.items():
        obj=items[key]
        (root/f"{slot}.visual").write_bytes(obj.data)
        lines.append(row(slot,obj.kind,*obj.bounds,obj.name))
    lines += [str(len(parts)),*parts,"0 1 2","3.4 4.5 22 0 4.7 0 15.4 .43",*views]
    (root/"canal.plan").write_text("\n".join(lines)+"\n")


if __name__=="__main__":
    output=Path(sys.argv[1])
    output.mkdir(exist_ok=True,parents=True)
    build(output)
    if len(sys.argv)>2:
        gallery_plan(output,Path(sys.argv[2]))
