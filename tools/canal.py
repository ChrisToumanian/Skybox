"""Build an editable waterfront with the same .skypacks and transforms used in Play."""
from pathlib import Path
from math import *
import os
import random
import shutil
import tempfile
import subprocess
import sys

sys.dont_write_bytecode = True
root = Path(__file__).resolve().parents[1]
sys.path.insert(0,str(root / "server/runtime"))
import objects

def author(stage, out):
    out.mkdir(exist_ok=True,parents=True)
    data=out/"data"
    data.mkdir(exist_ok=True)
    original=Path.cwd()
    with tempfile.TemporaryDirectory(dir=out) as scratch:
        try:
            os.chdir(scratch)
            # Keep the original 32 waterfront model IDs when newer packs
            # (including the working replacement portal) are installed.
            saved=root/"examples"/"venice"/"data"/"asset-ids.json"
            if saved.exists():
                Path("data").mkdir()
                shutil.copyfile(saved,"data/asset-ids.json")
            objects.base=stage
            objects.scan()
            shutil.copyfile("data/asset-ids.json",data/"asset-ids.json")
        finally:
            os.chdir(original)
    models={obj.key[7:]:(slot,obj) for slot,obj in objects.active.items() if obj.key.startswith('venice.')}
    assert len(models)==32, objects.messages
    plan=[str(len(models))]
    (out/"models.txt").write_text("".join(f"{slot} {key} {item.name}\n" for key,(slot,item) in models.items()))
    for slot,obj in models.values():
        (out/f"{slot}.visual").write_bytes(obj.data)
        plan.append(" ".join(map(str,(slot,obj.kind,*obj.bounds))))
    scene=[]
    def put(name,x,y,z,w=None,h=None,d=None,yaw=0,paint=0):
        slot,asset=models[name]
        factors=[max(.05,s/(2*b)) if s else 1 for s,b in zip((w,h,d),asset.bounds)]
        assert all(.05<=a<=256 for a in factors),(name,factors)
        scene.append(" ".join(map(str,(slot,x,y,z,yaw,*factors,paint))))

    rng=random.Random(1518)
    # Sight the frontage corners from the water, then work entirely in metres.
    def survey(u,v):
        return ((u-600)*8/(v-315),-1200*8/(v-315))
    def house(a,b,H,wall,style,floors,cols,seed):
        lx,lz=a
        dx,dz=b[0]-lx,b[1]-lz
        W=hypot(dx,dz)
        yaw=atan2(-dz,dx)
        depth=rng.uniform(6.9,9.7) if seed!=8 else 5.5
        def piece(name,x,y,z,w=None,h=None,d=None,turn=0,tint=0):
            put(name,lx+cos(yaw)*x+sin(yaw)*z,y,lz-sin(yaw)*x+cos(yaw)*z,
                w,h,d,yaw+turn,tint)
        if seed==3 and lx>0: depth=3.26
        if lx==-12. and lz==-13.62: depth=1.025
        mid=W/2
        step=(W-.68)/cols
        entry=.34+(cols//2+.5)*step
        waterfront=lz< -30 and lx> -35 and seed<=11
        # Hollow shells, real window and door openings, interior floors.
        piece('plinth',mid,.02,-depth*.5,W,1.66,depth)
        piece(wall,mid,H*.5,-depth+.14,W,H,.28)
        if seed==3 and lx>0:
            for y in (2.38,6.46,10.31):
                piece("arch",-.09,y,-1.67,1.58,2.95,.36,-pi/2)
                piece("balcony",-.39,y-.91,-1.67,2.38,.90,.85,-pi/2)
                piece("flowers",-.73,y-.39,-1.67,turn=-pi/2)
        if seed==9:
            for y in (2.58,6.76,10.94):
                for z in (-1.88,-4.11):
                    # Recess the sash into the reveal. A projecting sill
                    # here used to catch walkers beside the next doorway.
                    piece("casement",W-.154,y,z,1.23,2.45,.296,pi/2)
        for s in (.15,W-.15):
            # Return windows need an unobstructed view through the gable
            # too. Fill only the masonry between the rows and columns.
            columns=[]
            if s==.15 and seed==3 and lx>0:
                columns=[(-1.67,1.23,2.43,(2.38,6.46,10.31))]
            if s!=.15 and seed==9:
                columns=[(z,.98,1.96,(2.58,6.76,10.94)) for z in (-4.11,-1.88)]
            edge=-depth+.015
            for z,w,h,centers in columns:
                piece(wall,s,H*.5,(edge+z-w*.5)*.5,.3,H,z-w*.5-edge)
                low=0.
                for y in centers:
                    piece(wall,s,(low+y-h*.5)*.5,z,.3,y-h*.5-low,w)
                    low=y+h*.5
                piece(wall,s,(low+H)*.5,z,.3,H-low,w)
                edge=z+w*.5
            piece(wall,s,H*.5,(edge-.015)*.5,.3,H,-.015-edge)
            piece('stucco',s,H*.5,.04,.22,H,.11)
        if waterfront:
            # Individual stepped setbacks break the continuous cornice line.
            piece('plinth',mid,.23,.036,W,.94,.32)
            if seed in (2,3,7,8,11):
                piece('cornice',mid,3.57,.06,W,.19,.34)
        for j in range(floors):
            level=.68+j*(H-.68)/floors
            rise=(H-.68)/floors
            piece('stucco',mid,level,-depth*.5,W-.55,.19,depth-.44,tint=13)
            window='casement' if j==0 or (j==floors-1 and seed%3) else style
            if waterfront and seed in (3,8,9,11) and j:
                piece('cornice',mid,level-.058,.105,W,.232,.46)
            if j and seed%3!=1:
                piece('stucco',mid,level,.045,W+.07,.105,.25)
            for k in range(cols):
                x=.34+(k+.5)*step
                door=(j==0 and k==cols//2)
                key='portal' if door else window
                wid=min(step*.69,1.86 if door else 1.31 if key!='casement' else 1.12)
                ht=min(rise*(.87 if door else .72),3.12 if door else 2.67)
                if door:
                    # Keep at least 1.90 m clear below the arched fanlight
                    # and space for the two open leaves on narrow frontages.
                    wid=min(step*.95,max(1.15,wid))
                    ht=max(2.72,ht)
                sill=level+(.1 if door else .19*(rise-ht)+.2)
                head=sill+ht
                # Stone frame sits proud of the reveal. Gaps between windows
                # are independent wall pieces so replacing a sash is possible.
                gap=wid*.80
                def fill(cx,cy,bw,bh):
                    if min(bw,bh)>.021: piece(wall,cx,cy,-.157,bw,bh,.31)
                for s in (-1,1):
                    fill(x+s*(step+gap)/4,level+rise*.5,(step-gap)/2,rise)
                fill(x,(level+sill+.07)*.5,gap,sill-level+.07)
                top=head-(.23 if key!='casement' else .25)
                fill(x,(top+level+rise)*.5,gap,level+rise-top)
                piece(key,x,sill+ht*.5,.067,wid,ht)
                if waterfront and not door:
                    # The outer glass now shades the room. Leave the inner
                    # face clear so people can see the canal from inside.
                    if seed in (3,4,7,8,9) and j:
                        piece('cornice',x,sill-.045,.099,wid+.145,.166,.324)
                    if seed in (8,9,11) and j==2:
                        piece('flowers',x,sill+.055,.328,min(.92,wid),.29,.35)
                if window=='casement' and not door and step>1.84 and seed%4:
                    for sign in (-1,1):
                        piece('shutter',x+sign*(wid*.5+.21),sill+.455*ht,.071,.37,ht*.81,.082,sign*.12)
                if not door and j and rng.random()<.29:
                    piece('flowers',x,sill+.04,.30,min(1.2,wid),.39)
            if j and (j==1 or seed%3==0) and seed%4!=2 and not (seed==9 and j==2) and not (waterfront and j==1 and seed in (3,4,9,11)):
                piece('balcony',mid,level+.51,.44,min(W-.5,step*(2 if cols%2==0 else 3)),1.0,.9)
            if seed==9 and j==2:
                piece('cornice',mid,level+.32,.082,W,.18,.29)
            if waterfront and j==1 and seed in (3,4,9,11):
                piece('balcony',mid,level+.42,.58,W-.44,.88,1.17)
            if not j and seed%3==1:
                piece('awning',mid,3.05,.6,min(3.,W-.4))
        for k in range(ceil(W/3)):
            section=W/ceil(W/3)
            piece('cornice',(k+.5)*section,H-.12,.025,section,.45,.45)
        roofH=.76+.135*(seed%5) if waterfront else 1.66
        piece('roof',mid,H+roofH*.49,-depth*.5,W+.56,roofH,depth+.54)
        if seed in (1,4,9,11):
            for edge in (.26,W-.26):
                for j in range(int(H/.65)):
                    piece("plinth",edge,j*.65+.336,.086,.43 if j%2 else .54,.636,.115)
        for x in (W*.18,W*.8) if seed%2 else (W*.29,):
            if seed not in (2,5,7,8,10) and not (seed==7 and x<W*.5):
                piece('chimney',x,H+roofH*.94,-depth*.29,.46,1.58,.46)
        if seed%3!=1:
            for s in (-1,1):
                piece('lantern',entry+s*min(W-entry-.39,1.39),2.79,.39)
        if seed in (4,7,10):
            piece('cafe',mid,3.69,.35)
        # Even bay counts shift the doorway off centre. Anchor both the
        # pier and the architectural details to the operable door instead.
        if seed%4!=1:
            piece('jetty',entry,.155,1.38,min(4.1,W-.5),.976,2.57)
            for s in (-1,1):
                piece('mooring',entry+s*1.45,.87,2.91,.17,3.8,.17)
        elif lz < -30 or lx==-27:
            piece('jetty',entry,.155,.97,2.11,.976,1.82)
        if seed%3==2:
            for s in (-1,1): piece('column',entry+s*1.14,2.12,.42,.39,3.2,.39)
    bank=[(65,442),(143,443),(190,445),(268,445),(386,455),(508,467),
          (598,483),(649,493),(812,517),(967,537),(1072,553),(1250,618)]
    details=[(15,'rose','arch',4,3),(12,'ochre','casement',4,3),
             (12.48,'stucco','arch',4,4),(12.4,'stucco','gothic',4,5),
             (11.65,'sienna','arch',3,4),(10.81,'ochre','casement',3,4),
             (10.6,'rose','gothic',3,3),(11.23,'stucco','arch',3,5),
             (13.28,'ochre','casement',3,4),(10.22,'sienna','arch',3,3),
             (15.1,'rose','arch',5,5)]
    for i,(a,b) in enumerate(zip(bank,bank[1:])):
        start,end=survey(*a),survey(*b)
        inset=(.3,0,.55,-.59,1.08,.45,.03,-.46,-1.21,1.25,0)[i]
        house((start[0],start[1]-inset),(end[0],end[1]-inset),*details[i],i+1)
    # A second line of roofs and the campanile above the canal bend.
    for j in range(9):
        x=j*8.3-33
        h=rng.uniform(12.55,13.58)
        put('sienna',x,h/2,-91,8.2,h,8)
        put('roof',x,h+.9,-91,8.45,1.8,8.3)
        if j%2: put('chimney',x+1.,h+1.65,-90,.53,1.53,.53)
    put('rose',5.7,8.25,-75,2.18,16.5,2.18)
    for y in (14.1,15.76):
        put('cornice',5.7,y,-73.9,2.32,.33,.3)
    for px in (5.02,5.7,6.38):
        put('casement',px,14.98,-73.87,.51,1.13,.19)
    put('cornice',5.7,16.5,-75,2.85,.35,2.85)
    put('belfry',5.7,18.65,-75,2.65,4.,2.65)
    put('spire',5.7,23.18,-75,2.51,5.04,2.51)
    house((-12.,-13.62),(-5.88,-13.97),13.32,'stucco','arch',4,4,8)
    # Carved window surround cropped by the near edge of the view.
    for y in (4.15,7.32,10.55):
        put('stucco',-6.61,y,-13.73,1.46,3.18,.28)
        put('arch',-6.28,y,-13.39,.86,2.51,.26)
        for x in (-6.69,-5.88):
            put('column',x,y,-13.39,.165,2.48,.149)
        put('cornice',-6.59,y-1.31,-13.42,1.69,.23,.425)
        put('plinth',-6.59,y-1.57,-13.42,1.64,.329,.346)
    # Cluster the piled moorings, mix stained timber and gilt markers.
    for i in range(20):
        x=-13.2+i*1.57
        z=-68.7+i*1.14
        if i==3: x,z=x-.85,z-.62  # Clear the nearby landing.
        put('mooring',x,.535,z,.13,2.28+(i%4)*.21,.13,paint=13 if i%3 else 14)
    for x,z in [(-11,-34),(-12,-30),(-13.2,-36),(-10.4,-37),(-9.3,-36),(-11.9,-31.92),(-13.74,-34.2),(-10.76,-32),(-12.62,-33.4)]:
        put('mooring',x,.8,z,.108,3.71,.108)
    for x,z in ((1.49,-51),(2.01,-50.55),(3.27,-49.13),(6.26,-47.98),(9.6,-43.88),(10.23,-43.72),(8.7,-44.16)):
        put('mooring',x,.77,z,.12,3.19,.12,paint=13)
    put('launch',-4.22,.235,-39.9,yaw=-2.89)
    put('launch',-20.4,.17,-54.5,yaw=1.31)
    put('launch',4.4,.16,-44.7,yaw=2.2)
    put('canoe',4.87,.12,-35.2,yaw=1.61)
    put('canoe',-12.67,.12,-37.96,yaw=.43)
    put('canoe',9.72,.12,-34.3,yaw=1.17)
    # Arrive on a separate landing with a launchable boat alongside.
    put('jetty',0,.32,2.3)
    put('canoe',2.2,.12,1.,yaw=pi)
    for x in (-1.25,1.25): put('mooring',x,.81,3.73)
    # Raised fondamente frame both ends of the canal. Turn inland for
    # the cafe, reachable from the landing at the start of the world.
    def rest(key,x,z,y=.80,yaw=0):
        put(key,x,y+models[key][1].bounds[1],z,yaw=yaw)
    put('plinth',9.20,.02,4.61,21.1,1.52,2.28)
    put('plinth',13.9,.02,-3.04,13.,1.52,13.)
    house((7.4,-9.54),(20.4,-9.54),12.6,'rose','arch',3,5,3)
    house((20.4,-9.54),(20.4,5.74),11.24,'stucco','casement',3,6,1)
    house((20.4,5.74),(7.4,5.74),9.6,'ochre','gothic',3,6,2)
    for i in range(6):
        put('balcony',7.44,1.23,-8.45+2.17*i,2.16,.91,.41,-pi*.5)
    for x,z in [(8.65,1.8),(8.7,-7.68),(18.56,3.93),(18.74,-7.98)]:
        rest('tree',x,z)
    for x in (11.35,15.25,18.32):
        rest('lattice',x,-6.72)
        put('awning',x,3.88,-8.76,2.95,.75,1.57)
    for i,(x,z) in enumerate([(11.07,-5.2),(14.28,-5.38),(17.28,-4.88),(17.92,1.1),(10.31,3.83)]):
        if i in (1,3): rest('shade',x+.49,z+(.17 if i==3 else -.58))
        rest('table',x,z)
        for facing in (1,-1):
            rest('chair',x+.87*facing,z+.04,yaw=-facing*1.49)
    rest('fountain',13.61,-.86)
    for i in range(5):
        put('mooring',3.1+i*1.04,1.01,5.66,.125,1.47,.125)
    for x in (1.9,3.7,5.5):
        put('balcony',x,1.25,5.57,1.79,.95,.3)
    # Canal returns beyond the camera, with a shadowed colonnade.
    house((-27,14),(-27,-14),15,'sienna','gothic',4,9,5)
    house((-27,-14),(-27,-36),14.8,'stucco','arch',4,8,6)
    house((-27,-36),(-39,-58),14.5,'rose','arch',4,8,2)
    house((-39,-58),(-35,-76),13.,'ochre','casement',4,7,7)
    house((20.6,-20),(20.6,-9.6),12.4,'sienna','casement',3,4,7)
    house((20.55,-31.65),(20.6,-20),14.4,'stucco','arch',4,4,8)
    views=[(0,8,0,0,8,-55,16.25,.42614),
           (-3,2.4,-28,8,6,-51,16.9,.67),
           (7,5,-32,-5,4,-60,10.1,.84),
           (-.31,2.68,3.95,2.4,.73,.72,15.87,1.08),
           (9.36,2.56,1.52,14.05,1.69,-5.18,15.4,.89),
           (17.26,2.6,3.02,10.54,2.13,-4.3,15.8,.84),
           (11.34,2.17,-2.7,11.16,1.81,-5.36,15.2,1.),
           (-4,1.5,-19,6,4,-52,16.6,.81),
           (13.6,2.3,3.66,14.52,2.35,-8,14.55,.82),
           (10.92,2.31,-6.92,12.5,2.03,-1.23,16.4,.92),
           (11.65,2.25,2.62,8.52,3.32,1.5,13.1,.87),
           (0,8,0,0,8,-55,14.7,.42614),
           (0,8,0,0,8,-55,17.2,.42614),
           # Inside the side arch looking out through the geraniums.
           (9.08,2.29,-10.64,7.45,2.42,-11.25,15.4,.92)]
    rows=plan+[str(len(scene))]+scene+['.85 .79 1.56']+[" ".join(map(str,v)) for v in views]
    if "--catalog" in sys.argv:
        rows.append("catalog "+str(models["plinth"][0]))
    (out/'canal.plan').write_text("\n".join(rows)+"\n")
    print(f"{len(models)} packs, {len(scene)} editable pieces")

def render(stage,out):
    subprocess.run([stage/"Skybox.exe","--gallery",out],env=dict(os.environ,SKYBOX_WIDE_GALLERY="1"),check=True,timeout=90)
    for suffix in ("owb","places"):
        shutil.copyfile(out/("lagoon."+suffix),out/"data"/("3081991-45000-continents."+suffix))
    assert (out/"canal-1.png").stat().st_size>50000

if __name__=="__main__":
    stage=Path(sys.argv[1]).resolve()
    out=root/"build"/"canal"
    author(stage,out)
    render(stage,out)
