"""Build the stock Skybox A-frame using procedural timber joinery.

Run python tools/aframe.py from the repository. Dimensions in metres are
shared with src/aframe.hpp, with the deck facing +Z and Y measured from grade.
No model file or third-party Python dependency is required.
"""
import json
from math import atan2, cos, hypot, sin
from pathlib import Path
import struct
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parent))
from starter_villa import Mesh as TimberMesh
from venice_mesh import palette

ASSET = Path(__file__).resolve().parents[1]/"server"/"assets"/"aframe"
GLASS, BRASS = 0, 11
MAHOGANY, IPE, CEDAR, CHESTNUT, FLOOR, PINE = range(75, 81)
SIDES = (-1, 1)


class Mesh(TimberMesh):
    def _prism(self, p, part, bevel=0, through=None):
        # Reuse the stock joinery UVs on the new timbers, including mitres.
        # Preserve the custom material slot for shading at runtime.
        start = len(self.faces)
        super()._prism(p, 9 if MAHOGANY <= part <= PINE else part, bevel, through)
        for i in range(start, len(self.faces)):
            self.faces[i] = (self.faces[i][0], part)


# Heights at each finished ridge, plus the left skylight opening in
# local metres. The outer trim meets the underside at the gable ends.
EAVE, PEAK, INNER = .6, 8.4, 7.83
SASH = -1.58, -.18
LIGHT = 5.10, 6.30


def span(y, outer=False):
    return (4*(PEAK-y)/(PEAK-EAVE) if outer else 3.72*(INNER-y)/(INNER-EAVE))


def roof(m):
    for side in SIDES:
        for outside in (True, False):
            height, part = (PEAK, IPE) if outside else (INNER, PINE)
            def panel(y0, y1, z0, z1):
                x0, x1 = side*span(y0, outside), side*span(y1, outside)
                q = [(x0,y0,z0), (x0,y0,z1), (x1,y1,z1), (x1,y1,z0)]
                if (side > 0) == outside:
                    q.reverse()
                m.quad(*q, part, uv=[(z, hypot(y-EAVE,span(EAVE,outside)-abs(x))) for x,y,z in q])

            if side > 0:
                panel(EAVE, height, -6, 3.2)
            else:
                low, high = (y if outside else y-.12 for y in LIGHT)
                panel(EAVE, height, -6, SASH[0])
                panel(EAVE, height, SASH[1], 3.2)
                panel(EAVE, low, *SASH)
                panel(high, height, *SASH)

        # Mitred verge boards close the space between outer lap boards
        # and inner pine. A second, recessed trim casts a narrow shadow.
        for z in (-6., 3.2):
            q = [(4*side,EAVE,z), (0,PEAK,z), (0,INNER,z), (3.72*side,EAVE,z)]
            if side*z < 0:
                q.reverse()
            m.quad(*q, CEDAR, uv=[((y-EAVE)*.89-abs(x)*.456,(PEAK-y)*.456-abs(x)*.89)
                                   for x,y,_ in q])
            inset = z-.106 if z>0 else z+.106
            m.beam((3.72*side,EAVE,inset),(0,INNER,inset),.093,.155,MAHOGANY,.006)
        # Collar ties sit clear of the headroom above the loft.
        for z in (-5.5, -3.83, -2.16, .4, 1.73, 3.02):
            m.beam((side*span(3.7),3.7,z),(0,INNER,z),.083,.10,CEDAR)
    for z in (-5.5,-3.83,-2.16,.4,1.73,3.02):
        for y in (6.41,7.12):
            m.box((0,y,z), (2*span(y)+.094,.118,.15), MAHOGANY, bevel=.006)
    for x in (-.34,.34):
        m.box((x,7.185,-1.39),(.098,.125,8.94), CEDAR)
    # Double-sided timber end wall, inset behind the rear eaves.
    for z, material in ((-5.84,CHESTNUT),(-5.68,PINE)):
        q = [(-3.72,EAVE,z),(3.72,EAVE,z),(0,INNER,z)]
        if material == CHESTNUT:
            q.reverse()
        m.tri(*q, material, uv=[(x,y) for x,y,_ in q])


def skylight(m):
    # The mullions and sill are laid out in the pitch of the roof, not
    # vertically. A glass skin sits below the exterior flashing.
    angle = atan2(PEAK-EAVE,4)
    def point(y,z,depth=0.):
        return -span(y,True)-sin(angle)*depth, y+cos(angle)*depth, z
    low, high = LIGHT
    a, b = SASH
    for z in (a,b):
        q = [point(y,z) for y in (low,high)] + [(-span(y-.12),y-.12,z) for y in (high,low)]
        if z == a:
            q.reverse()
        m.quad(*q,CEDAR)
    for y in (low,high):
        q = [point(y,z) for z in (a,b)] + [(-span(y-.12),y-.12,z) for z in (b,a)]
        if y == high:
            q.reverse()
        m.quad(*q,CEDAR)
        m.box(point(y,(a+b)/2,-.02), (.094,.105,b-a+.14), CEDAR, roll=angle, bevel=.006)
    for z in (a,(a+b)/2,b):
        m.box(point((low+high)/2,z,-.022), ((high-low)/sin(angle),.088,.073),
              CEDAR, roll=angle, bevel=.006)
    m.quad(point(low,a,-.045),point(low,b,-.045),point(high,b,-.045),point(high,a,-.045),GLASS)


def facade(m):
    # Straight cuts from each jamb to the inner rake seal the daylight
    # gaps beside both pairs of doors. Normals point out toward the deck.
    for sill, head, top, z in ((.60,2.89,3.50,2.94), (3.68,5.92,INNER,1.9)):
        for side in SIDES:
            q = [(.92*side,sill,z),(span(sill)*side,sill,z),
                 (span(head)*side,head,z),(.92*side,head,z)]
            if side < 0:
                q.reverse()
            m.quad(*q,GLASS)
        x = span(head)
        if top == INNER:
            m.tri((-x,head,z),(x,head,z),(0,top,z),GLASS)
        else:
            w = span(top)
            m.quad((-x,head,z),(x,head,z),(w,top,z),(-w,top,z),GLASS)


def porch(m):
    m.box((0,.243,-.5),(7.95,.486,10.95),CHESTNUT)
    m.box((0,.542,-.5),(8,.116,11),CEDAR)
    # Replace the upper face with boards aligned along the length of the house.
    deck,_ = m.faces[-1]
    m.faces[-1] = (deck,FLOOR)
    m.uvs[deck] = [(z,x) for x,y,z in deck]

    def railing(start,end,count,continue_run=False):
        x,y,z = start
        u,v,w = end
        m.beam((x,y+.883,z),(u,v+.883,w), .074,.075, MAHOGANY, .006)
        for i in range(int(continue_run),count+1):
            t = i/count
            p = (x+t*(u-x), y+.435+t*(v-y), z+t*(w-z))
            width = .072 if i in (0,count) else .044
            m.box(p,(width,.87,width),MAHOGANY)
    for side in SIDES:
        corner = (3.94*side,EAVE,4.96)
        step = (1.10*side,EAVE,4.96)
        railing((3.94*side,EAVE,3.07), corner, 5)
        railing(corner, step, 8, True)
        railing(step,(1.10*side,.15,5.96), 3, True)
    railing((-1.96,3.68,2.96),(1.96,3.68,2.96), 10)


def french_doors(m, sill, z, left):
    # Only leaves and hardware rotate. Keep the inclined stops, jambs
    # and transoms on the static cabin even while both pairs are open.
    for s in SIDES:
        first = len(m.faces)
        x = .45*s
        for offset in (-.407, .407):
            m.box((x+offset, sill+1.12, z), (.078,2.224,.069), CEDAR, bevel=.006)
        for y, h in ((.08,.14), (2.19,.082)):
            m.box((x,sill+y,z), (.74,h,.069), CEDAR, bevel=.005)
        m.quad((x-.37,sill+.145,z),(x+.37,sill+.145,z),
               (x+.37,sill+2.16,z),(x-.37,sill+2.16,z), GLASS)
        for d in SIDES:
            m.box((.052*s,sill+1.025,z+d*.045), (.056,.23,.021), BRASS, bevel=.005)
            m.box((.052*s,sill+1.08,z+d*.078), (.025,.025,.055), BRASS)
            m.box((.104*s,sill+1.08,z+d*.112), (.145,.027,.026), BRASS, bevel=.006)
        for dy in (.21,1.12,1.995):
            y = sill+dy
            m.profile(s*.9, z+.034, [(y-.06,0),(y-.06,.017),(y+.06,.017),(y+.06,0)], BRASS, 8)
        for face, _ in m.faces[first:]:
            m.hinges[face] = left if s < 0 else left+1


def entrance(m):
    m.box((0,.625,2.935), (1.96,.05,.24), BRASS, bevel=.008)
    m.box((0,2.937,2.94), (5.06,.094,.114), MAHOGANY, bevel=.005)
    m.box((0,3.46,2.94), (4.52,.085,.126), MAHOGANY)
    m.box((0,5.959,1.90), (2.01,.078,.115), MAHOGANY)
    m.box((0,6.882,1.9), (.047,1.78,.088), MAHOGANY)
    m.box((0,3.681,1.9), (1.86,.008,.15), BRASS, bevel=.002)
    for s in SIDES:
        for x, h in ((.945, 2.90), (2.108, 2.32)):
            m.box((s*x, .6+h/2, 2.94), (.08, h, .11), MAHOGANY)
        m.box((s*1.466, 3.2, 2.94), (.068,.535,.102), MAHOGANY)
        m.box((s*2.27, .647, 2.94), (2.62,.094,.11), MAHOGANY)
        m.box((s*.957, 4.82, 1.9), (.097,2.28,.126), MAHOGANY)
        m.box((s*1.508, 3.73, 1.9), (1.126,.092,.126), MAHOGANY)
        m.box((s*1.48, 4.24, 1.9), (.058,1.12,.11), MAHOGANY)
        m.beam((s*2.115,3.68,1.90),(0,7.79,1.90),.076,.12,MAHOGANY,bevel=.004)
    french_doors(m,.65,2.94,251)
    french_doors(m,3.68,1.90,253)


def stairs(m):
    for i in range(3):
        m.box((0,.125+i*.15,6-(i+.5)/3), (2.2,.05,1/3), MAHOGANY, bevel=.007)
    for s in SIDES:
        m.beam((s*.965,.059,5.957),(s*.965,.48,4.977),.069,.122,CEDAR)
    # A four-piece deck leaves a full stairwell without an invisible lid.
    for x0, x1, z0, z1 in ((-2.16,2.16,-5.68,-4.2), (-2.16,2.16,.3,3.),
                           (-2.16,-1.22,-4.2,.3), (-.12,2.16,-4.2,.3)):
        start = len(m.faces)
        m.box(((x0+x1)/2,3.59,(z0+z1)/2), (x1-x0,.18,z1-z0), FLOOR)
        for face, _ in m.faces[start:]:
            if max(y for _,y,_ in face)-min(y for _,y,_ in face) < .01:
                m.uvs[face] = [(z,x) for x,y,z in face]
    m.box((0,3.598,3.01), (4.31,.195,.082), PINE, bevel=.006)
    rise = (3.68-.6)/16
    for j in range(15):
        m.box((-.67, .57+(j+1)*rise, .15-.30*j), (1.10,.06,.30), CEDAR, bevel=.006)
    for x in (-1.22, -.12):
        m.beam((x,.6,.26), (x,3.56,-4.24), .075,.1, MAHOGANY)
        m.box((x,4.115,-1.95), (.046,.046,4.5), CEDAR)
        m.box((x,4.573,-1.95), (.059,.054,4.5), MAHOGANY)
        for i in range(10):
            m.box((x,4.126,.3-.5*i), (.04,.9,.04), MAHOGANY)
    for y in (4.115,4.573):
        m.box((-.67,y,.3), (1.1,.054,.046), MAHOGANY)
    m.beam((-.12,1.69,.15),(-.12,4.39,-4.05),.052,.061,MAHOGANY)
    for i in range(0,15,2):
        m.box((-.12,1.05+(i+1)*rise,.15-i*.30), (.037,.90,.037), MAHOGANY)


def thumbnail(m):
    # View from the skylight side. The small software icon renderer has
    # no material shader, so project narrow courses onto the roof here.
    icon = Mesh()
    icon.center = m.center
    icon.faces = [(tuple((-x,y,z) for x,y,z in reversed(face)),part)
                  for face,part in m.faces]
    palette.extend(["000000"]*(75-len(palette)))
    palette[75:83] = "634733 855d41 b37952 916046 c79b73 e0b98c 91694c 785239".split()
    for j in range(17):
        y0, y1 = .6+j*.45, .985+j*.45
        spans = [(-6, 3.2)] if y1 < 5.01 or y0 > 6.27 else [(-6,-1.405), (.025,3.2)]
        for z0, z1 in spans:
            x0, x1 = ((8.4-y)/1.95+.002 for y in (y0,y1))
            icon.quad((x0,y0,z1),(x0,y0,z0),(x1,y1,z0),(x1,y1,z1),81 if j%3 else 82)
    return icon.icon()


def bake(m):
    body = m.bake(weld=True)
    print("dimensions", m.size, "vertices, indices", struct.unpack_from("<II",body,4))
    if any(abs(a-b) > .001 for a,b in zip(m.size, (8,8.4,12))):
        raise ValueError("Cabin extents do not match doors.hpp")
    return body


def build():
    m = Mesh()
    porch(m)
    roof(m)
    skylight(m)
    facade(m)
    entrance(m)
    stairs(m)
    body = bake(m)
    ASSET.mkdir(parents=True, exist_ok=True)
    (ASSET/"model.owm").write_bytes(body)
    (ASSET/"icon.png").write_bytes(thumbnail(m))
    manifest = dict(format=1, id="skybox.aframe", name="A-Frame Cabin", kind="door",
                    model="model.owm", icon="icon.png", color="85583B",
                    credit="Skybox procedural timber cabin")
    (ASSET/"asset.json").write_text(json.dumps(manifest,indent=2)+"\n", encoding="utf-8")


if __name__ == "__main__":
    if len(sys.argv) != 1:
        raise SystemExit("Usage: aframe.py")
    build()
