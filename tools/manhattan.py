"""Author the four city collections and the editable Manhattan study.

Run with a fresh 0.11.0 build that includes the city shader. Output goes to
build/manhattan. Only use --install on an unused preview installation.
"""
from pathlib import Path
from math import atan2, cos, sin, pi, hypot, tau
import argparse
import json
import os
import random
import shutil
import subprocess
import sys
import tempfile
import zipfile

sys.dont_write_bytecode = True
sys.path.insert(0,str(Path(__file__).resolve().parent))
import pack
import objects
from venice_mesh import Mesh
import manhattan_street
import manhattan_towers
import manhattan_park

ROOT = Path(__file__).resolve().parents[1]
SAVE = "3081991-45000-continents"


def crane():
    m = Mesh()
    # Tapered lattice mast, saddle jib, ballast and two stays.
    for x in (-.175,.175):
        for z in (-.175,.175):
            m.box((x,1.65,z),(.057,3.3,.057),14)
    for k in range(8):
        y = k*.38
        for s in (-.175,.175):
            t = .175 if k%2 else -.175
            m.beam((s,y,t),(s,y+.38,-t),.033,.033,63)
            m.beam((t,y,s),(-t,y+.38,s),.033,.033,63)
    m.box((0,3.27,0),(.63,.42,.57),14)
    m.box((.29,3.42,.28),(.4,.35,.34),60)
    m.box((-1.53,3.36,0),(1.1,.59,.69),45)
    for z in (-.182,.182):
        m.box((3.47,3.62,z),(11.16,.068,.068),64)
        for i in range(26):
            x = i*.429-2.104
            m.beam((x,3.62,z),(x+.214,3.92,0),.035,.035,14)
            m.beam((x+.214,3.92,0),(x+.429,3.62,z),.035,.035,14)
    m.box((3.47,3.92,0),(11.16,.044,.044),14)
    for x in (-.48,.48):
        m.beam((x,3.66,0),(0,5.19,0),.085,.09,14)
    for x in (-2.,3.7,8.5):
        m.beam((0,5.19,0),(x,3.93,0),.027,.026,7)
    m.box((6.96,2.52,0),(.02,2.2,.02),7)
    m.box((6.96,1.4,0),(.15,.2,.13),63)
    m.box((.0,5.22,0),(.095,.093,.093),59)
    return m


CARS = ("taxi", "jeep", "sedan", "rover")


def collections():
    road = Mesh()
    road.box((0,0,0),(10.5,.23,10.5),61)
    yield "Skyline", [*manhattan_towers.pieces(), ("crane","Tower Crane",crane())]
    yield "City-Park", list(manhattan_park.pieces())
    street = list(manhattan_street.pieces())
    yield "Avenue", [*(p for p in street if p[0] not in CARS), ("road","Avenue Asphalt",road)]
    yield "Motor-Pool", [p for p in street if p[0] in CARS]


def make_packs(out):
    assets = out/"assets"
    assets.mkdir(exist_ok=True)
    for group, pieces in collections():
        with zipfile.ZipFile(out/(group+".zip"),"w") as bundle:
            for key, name, m in pieces:
                folder=out/"source"/key
                folder.mkdir(parents=True, exist_ok=True)
                kind = "planter" if key in ("elm","oak","maple","linden") else (
                    "car" if key in CARS else "decor" if key in ("wagon","bus","signal","lamp") else "architecture")
                (folder/"model.owm").write_bytes(m.bake(weld=kind!="architecture"))
                (folder/"icon.png").write_bytes(pack.preview("city."+key, m))
                manifest=dict(format=1,id="city."+key,name=name,kind=kind,
                              model="model.owm",color={"jeep":"79AA74","rover":"20232B","taxi":"FFB01C",
                              "sedan":"203653"}.get(key,"C8B09A"),icon="icon.png")
                (folder/"asset.json").write_text(json.dumps(manifest,indent=2))
                file=assets/(name.replace(" ","-")+".skypack")
                pack.pack(folder,file)
                bundle.writestr(zipfile.ZipInfo(file.name),file.read_bytes())


def catalogue(stage,out):
    # Resolve the same asset slots the real server will persist. This scratch
    # scan does not open, modify or depend on a player's existing world.
    base=Path.cwd()
    with tempfile.TemporaryDirectory(dir=out) as folder:
        try:
            os.chdir(folder)
            objects.base=Path(folder)
            for src in (stage/"assets",out/"assets"):
                shutil.copytree(src,Path(folder)/"assets",dirs_exist_ok=True)
            objects.scan()
            (out/"data").mkdir(exist_ok=True)
            shutil.copyfile("data/asset-ids.json",out/"data/asset-ids.json")
        finally:
            os.chdir(base)
    models={o.key[5:]:(i,o) for i,o in objects.active.items() if o.key.startswith("city.")}
    assert len(models)==26,(list(models),objects.messages)
    rows=[str(len(models))]
    for slot,o in models.values():
        (out/f"{slot}.visual").write_bytes(o.data)
        rows.append(" ".join(map(str,(slot,o.kind,*o.bounds,o.name))))
    return models, rows


def face_open_approaches(rows, plots):
    """Keep each footprint fixed. Only turn an entrance if its approach is blocked."""
    for i, (x,z,w,d,facing) in plots.items():
        # Street-facing normal in the city plan's XZ frame. Leave room to
        # clear the moving leaves and stand on both sides of the threshold.
        def clear(turn):
            nx,nz = ((0,1),(1,0),(0,-1),(-1,0))[turn]
            a,b = x+nx*w,z+nz*d
            return not any(
                j!=i and abs(a-cx)<cw+(1.45 if nx else 1.1)
                and abs(b-cz)<cd+(1.45 if nz else 1.1)
                for j,(cx,cz,cw,cd,_) in plots.items())
        if clear(facing):
            continue
        new = next((q for q in (0,3,2,1) if clear(q)),None)
        if new is None:
            raise ValueError(f"Enclosed tower at {x}, {z}")
        fields = rows[i].split()
        fields[4] = str((0,pi*.5,pi,-pi*.5)[new])
        # Every tower pack has a square base before stretch.
        if (new-facing)%2:
            fields[5],fields[7] = fields[7],fields[5]
        rows[i] = " ".join(fields)


def scene(models):
    rows=[]
    plots={}
    rng=random.Random(1898)

    # (x, distance south, pavement elevation) specifies the base, not centre.
    def put(name,x,d,y,w=None,h=None,l=None,angle=0,size=1,paint=0):
        slot,o=models[name]
        scale=[a/(b*2) if a else size for a,b in zip((w,h,l),o.bounds)]
        assert all(.05<=a<=256 for a in scale),(name,scale)
        if o.kind==19 and o.bounds[1]>=5:
            facing=round(2*angle/pi)%4
            half=(l*.5,w*.5) if facing%2 else (w*.5,l*.5)
            plots[len(rows)]=(x,-d,*half,facing)
        rows.append(" ".join(map(str,(slot,x,y+scale[1]*o.bounds[1],-d,angle,*scale,paint))))

    # Ground, park, cross streets and a rooftop lookout at the north edge.
    # Keep the pavement joints below step height, including at intersections.
    # Keep the joint at 1 km. Carry the foundation past the final shops.
    put("walk",-130,463,-8,1030,7.96,1074)
    put("walk",-130,1532.5,-8,1030,7.96,1065)
    put("green",-185,338,-.035,385,.18,692)
    put("walk",9.32,349,-.035,3.64,.19,688)
    put("walk",34.65,342,-.035,5.03,.19,702)
    put("walk",-95,699,-.035,550,.19,30)
    put("path",-1.75,344,.138,4,.05,679)
    for d in (104,303,512,655):
        put("path",-150,d,.137,322,.05,3.6)
    put("court",0,-7,.15,22,65.6,24)
    put("walk",0,-7,65.75,22.45,.57,24.45)
    put("walk",0,5.1,66.32,22.4,.49,.39)

    # Four playable cars with their noses toward the two open through lanes.
    put("road",21.65,-20,-.04,21,.079,56)
    for i,key in enumerate(CARS):
        put(key,14.6+4.7*i,-11.5,.039,angle=pi,paint=3 if key=="sedan" else 0)
    # A second rank by the turnaround faces the park and the skyline.
    for i,key in enumerate(("taxi","rover","jeep","sedan")):
        put(key,15.5+i*4.07,-32.+(i-1.5)**2*.71,.039,angle=.4-.32*i,paint=7 if key=="sedan" else 0)
    # Clear the sidewalk and the west approach to the first avenue shop.
    put("loft",50,-9.1,-.04,25,24,33.8)
    put("walk",0,-10,-.04,22.1,.19,30)
    put("lamp",10.1,-20.35,.15)
    put("walk",33.4,-24,-.039,1.9,.19,30)
    put("lamp",33.4,-19,.151,angle=pi)
    # A row of shops and a planted turnaround frame the motor court.
    put("walk",20.5,-56.8,-.039,138.4,.194,17.6)
    for i, style in enumerate(["loft","court","terrace","loft","court","hotel","court"]):
        put(style,20.5+(i-3)*19.8,-60,.155,18.95,(35,38,25,32,39,53,31)[i],11.,angle=pi)
    for i in range(10):
        put("linden" if i%3 else "elm",-14.8+i*7.95,-49.9,.14,size=1.57+.22*(i%3))
    for x in (10.3,32.9):
        put("signal",x,-46,.12,angle=pi if x<20 else 0)
    for x in (-6,46):
        put("loft",x,-36,-.04,23,21,14)
    put("walk",16.2,-47.55,-.036,9.91,.24,.36)
    put("walk",27.1,-47.55,-.036,9.91,.24,.36)
    # Survey facade positions from the station point using the skyline's
    # vanishing point. The buildings remain freestanding and editable.
    focal=1710.
    horizon=571.
    vanishing=527.
    eye=68.
    def tower(key,u,top,width,d,depth=None):
        w=width*d/focal
        h=eye+(horizon-top)*d/focal
        x=(u-vanishing)*d/focal
        put(key,x,d,.155,w,h,depth or w*.95)
        return x,w,h

    # Setbacks behind the park. The construction tower's six-bay shaft,
    # green spire and glinting mansard are the skyline's three high accents.
    anchors=[
        ("frame",877,151,44,1080), ("slab",654,408,56,942),
        ("copper",378,495,39,902), ("spire",550,476,40,816),
        ("glass",618,419,35,1120), ("glass",768,409,33,1005),
        ("glass",855,375,76,865), ("hotel",804,386,99,766),
        ("loft",510,521,25,1068), ("court",349,565,25,896),
        ("glass",452,560,67,1130), ("copper",118,525,36,1140),
        ("hotel",194,543,47,1050), ("loft",28,550,43,1080),
        ("court",264,580,66,905), ("court",687,494,63,815),
        ("court",746,443,38,961), ("loft",928,443,58,955)]
    for key,u,top,pixels,d in anchors:
        x,w,h=tower(key,u,top,pixels,d)
        if key=="frame":
            put("crane",x+13,d,h+.11,38,21,3.4,angle=.12)
    for row in range(8):
        d=811+row*128
        x=-.36*d
        while x<.30*d:
            w=rng.uniform(18,46)
            depth=rng.uniform(19,51)
            mid=x+w*.5
            x+=w+rng.uniform(2,10)
            if abs(mid-21)<w*.5+14 and d<1310: continue
            if any(abs(d-b)<depth*.5+a*b/(2*focal)+4 and
                   abs(mid-(u-vanishing)*b/focal)<w*.5+a*b/(2*focal)+3
                   for _,u,_,a,b in anchors): continue
            h=rng.uniform(31,69 if row<3 else 74)
            kind=rng.choice(("court","glass","glass","hotel","slab","court","loft"))
            # The original plot straddled two of the avenue towers at
            # 1,181 m and 1,216 m. Use their next open courtyard instead.
            move = d==1195 and 35<mid<55
            put(kind,mid+30 if move else mid,d+50 if move else d,.155,w,h,depth,
                angle=rng.choice((0,0,0,pi*.5)))
    # The row across the end of the park is much shorter, so the towers
    # behind it appear between rooflines rather than on a single flat plane.
    x=-288.
    while x<154:
        if 5<x<40: x=41.
        w=rng.uniform(14,26)
        if x<5: w=min(w,8-x)
        h=rng.uniform(18,39)
        if -115<x<-89: h=64.
        # Leave the double lot on the avenue free for the corner towers.
        center = x+w*.5+(135 if x==41 else 0)
        put(rng.choice(("court","terrace","terrace","hotel")),center,733,.155,w,h,34)
        x+=w+rng.uniform(1.,6.)

    # A continuous vanishing point between cross streets at the far end.
    put("road",21.65,1119,-.04,21,.079,466)
    for k in range(12):
        d=901+k*35
        for j in (-1,1):
            put(("glass","slab","court","hotel")[k%4],21.65+j*25,d,.15,22,
                41+(k*37+18*j)%43,31)
    for k in range(8):
        put("glass",20+46*(k%3-1),1355+55*k,.15,41,80+(k*17)%31,41)
    # Long shadowed wall along the avenue, broken into separate blocks.
    intersections=[128,197,289,386,480,575,685,783,881]
    for i,(start,end) in enumerate(zip([0]+intersections,intersections)):
        left=start+8
        right=end-8
        put("road",21.65,(left+right)*.5,-.04,21,.079,right-left)
        put("road",117,end,-.04,15.99,.077,211.75,angle=pi*.5)
        for y in (-1,1):
            if i!=1:
                for k in range(17):
                    put("walk",12.1+k*1.19,end+y*9.94,.036,.57,.019,2.87)
        for j in range(2):
            depth=(right-left)*.5-1.85
            d=left+depth*.5+j*(depth+1.85)
            w=rng.uniform(26,42)
            style,height=[
                ("loft",39),("court",46),("terrace",40),("court",43),
                ("terrace",49),("loft",47),("court",57),("terrace",44),
                ("hotel",61),("loft",56),("court",60),("hotel",71),
                ("terrace",72),("hotel",78),("loft",69),("court",70),
                ("court",61),("slab",115)][2*i+j]
            put(style,37.4+w*.5,d,.14,w,height,depth)
            if i<7:
                put(rng.choice(("court","terrace","loft","hotel")),94,d,.15,33,
                    rng.uniform(43,79),depth)
        for offset in (-1,1):
            put("signal",10.3+1.6485,end+offset*9,.154)
            put("signal",33.3-1.6485,end+offset*9,.154,angle=pi)
        for side in (-1,1):
            for d in range(left+6,right,24):
                put("lamp",21.65+side*9.71,d,.154,angle=pi if side>0 else 0)
        for lane in range(6):
            d=left+rng.uniform(2.8,11.)
            while d<right-3:
                kind=rng.choices(("taxi","sedan","wagon","bus"),(12,56,31,1))[0]
                if kind=="bus" and (d<left+6 or d>right-6): kind="taxi"
                x=12.9+lane*3.5+rng.uniform(-.22,.22)
                heading=(pi if lane>2 else 0)+rng.uniform(-.018,.018)
                if lane not in (2,3) and d>32:
                    paint=(0,1,2,0,3,2,7,0)[int(d)%8] if kind=="sedan" else 0
                    put(kind,x,d,.04,angle=heading,paint=paint)
                d+=(12.8 if kind=="bus" else 6.3)+rng.uniform(.15,7 if lane in (0,5) else 13)
        for d in range(left+6,right-2,27):
            put("linden",35.58,d,.13,angle=rng.uniform(0,tau),size=rng.uniform(.67,.97))

    # Overlapping crowns occupy the park wedge, leaving walking routes.
    rng.seed(1703)
    for row in range(61):
        d=10+row*11.05
        left=-min(342.,.39*d+48)
        x=5.
        while x>left:
            p=x+rng.uniform(-3.6,3.6)
            z=d+rng.uniform(-4.6,4.6)
            x-=rng.uniform(9.4,13.8)
            if abs(p+1.75)<3.5 or any(abs(z-q)<3.4 for q in (104,303,512,655)): continue
            # Vary species in groves, with scattered warm crowns.
            grove=sin(p*.057)+cos(z*.071)+.44*sin(p*.21-z*.14)
            kind=rng.choices(("elm","oak","maple","linden"),
                   (45+grove*9,31-grove*8,4,25+grove*4))[0]
            size=rng.uniform(1.18,2.06)+.145*grove
            if p>2:size*=1.05
            put(kind,p,z,.135,size=size,angle=rng.uniform(0,tau))

    # A denser second row by the footpath, with enough headroom to walk.
    for south in range(18,676,10):
        if any(abs(south-q)<6 for q in (104,303,512,655)): continue
        put(rng.choice(("oak","elm","linden")),rng.uniform(-8,-5.7),south,.14,
            angle=rng.uniform(0,tau),size=rng.uniform(1.77,2.36))

    face_open_approaches(rows, plots)

    def view(hour):
        return (0,eye,-6,(480-vanishing)/focal,eye+(horizon-640)/focal,-7,
                hour,640/(.616*focal))
    views=[view(17.42),view(16.52),view(18.28),
           (28.27,1.71,-379,16,7,-444,16.3,.86),
           (-75,24,-491,73,63,-754,17.14,.77),
           (27.8,3.35,-2.75,21.4,.90,11.5,13.4,.659),
           (16.1,1.73,6.9,19.3,.91,11.5,12.8,.51),
           (33.6,1.49,5.8,28.7,.88,11.5,10.8,.427),
           (18.6,1.26,6.95,14.62,.78,11.5,13.2,.53),
           (20.6,1.56,6.56,24.,.75,11.5,13.25,.45),
           (16.2,1.56,16.95,19.28,.83,11.52,15.89,.432),
           (32.,1.32,17.1,28.73,.81,11.54,13.1,.455),
           (24.1,2.35,-1.,21.46,1.13,11.5,12.7,.73),
           (26.85,1.52,17.05,24.,.87,11.45,13.8,.447),
           (23.9,1.42,20.04,19.,.87,11.45,12.9,.612),
           (27.1,1.49,-1.2,21.3,1.34,11.5,12.08,.723),
           (21.56,1.45,44.3,21.6,1.59,30.8,13.1,.555),
           (22.14,1.34,43.19,21.8,1.43,31.3,16.27,.689),
           (19.04,1.16,38.7,15.66,.94,30.4,13.15,.34),
           (21.22,1.6,39.8,19.6,.95,32.,14.51,.344),
           (20.75,1.41,39.4,23.69,.88,32.,12.41,.34),
           (23.42,1.31,37.13,27.65,.77,30.33,11.67,.38)]
    return rows,views


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("stage",type=Path)
    p.add_argument("--out",type=Path,default=ROOT/"build/manhattan")
    p.add_argument("--reuse",action="store_true",help="Reuse the last baked packs")
    p.add_argument("--packs-only",action="store_true",help="Build packs into the stage without opening OpenGL")
    p.add_argument("--views",type=int,default=5,choices=range(1,23))
    p.add_argument("--catalog",action="store_true",help="Capture each model on white and in the city")
    p.add_argument("--install",action="store_true",help="Install into a fresh preview folder")
    a=p.parse_args()
    out=a.out.resolve()
    stage=a.stage.resolve()
    out.mkdir(exist_ok=True,parents=True)
    if a.packs_only:
        make_packs(out)
        for group in ("Skyline", "City-Park", "Avenue", "Motor-Pool"):
            with zipfile.ZipFile(out/(group+".zip")) as packset:
                for entry in packset.namelist():
                    shutil.copy2(out/"assets"/entry,stage/"assets"/entry)
        return
    save=stage/"worlds"/"Manhattan"/"data"
    if a.install and save.exists():
        raise SystemExit("Refusing to replace a Manhattan save. Choose a fresh stage.")
    if not a.reuse: make_packs(out)
    models,rows=catalogue(stage,out)
    blocks,views=scene(models)
    rows+=[str(len(blocks)),*blocks,"0 66.33 0"]
    rows+=[" ".join(map(str,v)) for v in views[:a.views]]
    if a.catalog:
        rows+=["catalog"]+[f"{slot} {key}" for key,(slot,o) in models.items()]
    (out/"city.plan").write_text("\n".join(rows)+"\n")
    print(f"{len(models)} models, {len(blocks)} editable objects",flush=True)
    subprocess.run([stage/"Skybox.exe","--gallery",out],check=True,timeout=300 if a.catalog else 150)
    for suffix in ("owb","places"):
        shutil.copyfile(out/("lagoon."+suffix),out/"data"/(SAVE+"."+suffix))
    if a.install:
        shutil.copytree(out/"data",save)
        shutil.copytree(out/"assets",stage/"assets",dirs_exist_ok=True)
        hour=(out/"lagoon.hour").read_text()
        config=stage/"world.yaml"
        text=config.read_text().replace('world_name: ""','world_name: "Manhattan"')
        text=text.replace('day_minutes: 45','day_minutes: 0').replace('start_hour: 6.75','start_hour: '+hour)
        text=text.replace('weather: 0','weather: 1').replace('allow_flight: false','allow_flight: true')
        text=text.replace('allow_teleport: false','allow_teleport: true').replace('bind: 0.0.0.0','bind: 127.0.0.1')
        config.write_text(text)


if __name__=="__main__":
    main()
