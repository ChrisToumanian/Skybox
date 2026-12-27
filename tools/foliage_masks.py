"""Author the 32 x 32 distant cutouts. Preview as text or pass a target assets folder."""
from math import ceil, cos, hypot, sin, tau
from pathlib import Path
from random import Random
import sys


class Mask:
    """Top row first, high bit at the left. The stem starts at the bottom."""

    def __init__(self, species):
        self.rows = [0] * 32
        self.rng = Random(species)

    def spot(self, x, y, radius):
        for j in range(max(0, ceil(y-radius)), min(32, int(y+radius)+1)):
            for i in range(max(0, ceil(x-radius)), min(32, int(x+radius)+1)):
                if (i-x)**2 + (j-y)**2 <= radius**2:
                    self.rows[j] |= 1 << (31-i)

    def stem(self, start, end, width=.66, tip=.56, bend=(0, 0)):
        x, y = start
        dx, dy = end[0]-x, end[1]-y
        steps = 1 + int(3*hypot(dx, dy))
        for i in range(steps+1):
            t = i / steps
            arc = 4*t*(1-t)
            self.spot(x+t*dx+arc*bend[0], y+t*dy+arc*bend[1], width+t*(tip-width))

    def leaves(self, x, y, w, h):
        # Deliberately broken edges retain sky between neighbouring clusters.
        self.spot(x, y, min(w, h)*.48)
        for i in range(11):
            angle = i*2.4
            r = self.rng.uniform(.34, .86)
            self.spot(x+w*r*cos(angle), y+h*r*sin(angle), min(w,h)*self.rng.uniform(.26,.48))

    def text(self):
        return "".join(f"{row:08X}\n" for row in self.rows)


# treeCards already supplies a trunk and five overlapping planes. Each plane
# contains a branching group of leaves from the shoulder to the treetop.
crowns = {
    "aspen": [(15,5,6,6), (8,11,5,6), (22,12,6,6), (7,20,6,5), (23,21,6,5), (14,23,5,4)],
    "coastal-tree": [(9,5,8,5), (21,7,8,6), (5,14,5,5), (16,15,8,5), (26,18,5,6), (11,22,7,4)],
    "oak": [(15,6,8,6), (7,11,7,6), (25,12,6,7), (15,15,6,6), (6,19,6,5), (23,21,7,5)],
    "mesquite": [(6,16,6,4), (11,8,6,4), (20,5,6,4), (26,12,5,4), (23,20,6,5), (11,22,4,4)],
    "umbrella-thorn": [(5,10,6,5), (10,6,6,5), (18,5,7,5), (26,8,6,5), (21,12,7,4), (11,13,6,4)],
    "birch": [(12,5,6,5), (21,9,5,6), (7,12,5,4), (15,15,5,4), (25,18,5,4), (10,22,6,4)],
    "cottonwood": [(10,7,6,7), (21,7,6,6), (26,15,5,7), (6,16,6,6), (20,19,6,6), (11,23,5,4)],
    "red-maple": [(16,5,7,6), (7,11,6,5), (25,12,6,5), (15,15,7,6), (6,20,6,6), (24,21,6,6), (16,24,7,5)],
}


def broadleaf(m, name):
    m.stem((15.5,31), (15,19), 1.16)
    for x, y, w, h in crowns[name]:
        m.stem((15.5,max(y+4,26)), (x,y), .85, .55, ((x-16)*.23, 1.1))
        m.leaves(x,y,w,h)
        if name == "birch":
            for i in (-3, 0, 3):
                m.stem((x+i,y), (x+i-1,y+m.rng.uniform(5,9)), .83)


def conifer(m, name):
    m.stem((15,31), (16,0), 1.3, .57)
    if name == "scots-pine":
        # A visible leader between broad pads at the top of the bare trunk.
        for x,y,w in [(16,6,7), (9,10,6), (23,12,6), (12,16,5), (23,21,8), (8,24,7)]:
            m.stem((15,y+6),(x,y),.93,.64,((x-15)*.21,1))
            for j in range(-w,w+1,2):
                ytip=y+m.rng.uniform(-5.2,-1.4)+1.9*abs(j)/w
                m.stem((x,y),(x+j,ytip),1.33,.76,(0,.68))
                m.stem((x+j*.75,y-1.),(x+j+1,ytip+1),.91,.5)
        return
    cedar, larch = name == "weeping-cedar", name == "larch"
    if not larch:
        # Stagger the fans. Leave strips of sky between the outer boughs
        # even when several cards overlap at a grazing angle.
        for tier in range(9):
            for side in (-1,1):
                y = 1.7 + tier*3.04 + m.rng.uniform(-.92,.98)
                span = (2+tier*1.59)*m.rng.uniform(.72,1.12)
                droop = (3.4 if cedar else 2.3)*tier/8 + m.rng.uniform(-.86,.86)
                bow = -.55 if cedar else .48
                m.stem((15.5,y), (15.5+side*span,y+droop), .96,.47,(0,bow))
                for j in range(1,int(span),2):
                    t = j/span
                    x = 15.5+side*j
                    a = y+droop*t+4*bow*t*(1-t)
                    dy = m.rng.uniform(1.4,3.7) if cedar else m.rng.uniform(-2.,1.3)
                    m.stem((x,a),(x+side*m.rng.uniform(.3,2.),a+dy),.82,.51)
        return
    for side in (-1,1):
        for tier in range(7):
            y = 3.5 + tier*3.7 + m.rng.uniform(-.9,.9)
            span = (3+tier*2)*m.rng.uniform(.83,1.02)
            droop = -2.2
            m.stem((15.5,y), (15.5+side*span,y+droop), 1.2, .62, (0,1.25))
            for j in range(1,1+int(span/2)):
                t = 2*j/span
                x = 15.5+side*2*j
                a = y+droop*t+5*t*(1-t)
                dy = m.rng.uniform(-3.5,-1.)
                m.stem((x,a), (x+side*1.2,a+dy), .78)


def frond(m, name):
    # Seven cards radiate from the crown, so draw only one frond per card.
    m.stem((15.5,31), (15,0), 1.1)
    for side in (-1,1):
        if name == "coconut-palm":
            for i in range(9):
                y = 5+i*3+m.rng.uniform(-.5,.5)
                span = 14*sin(y*.099)**.65
                m.stem((15.5,y), (15.5+side*span,y-5), 1.06, .54, (0,-1.3))
        elif name == "fan-palm":
            for i in range(1,9):
                a = i*.16
                m.stem((15.5,25), (15.5+side*15*sin(a),25-24*cos(a)), 1.95, .72)
        elif name == "pandanus":
            for i in range(1,6):
                m.stem((15.5,31), (15.5+side*3*i,i*3), 1.65, .51, (side*.23*i,-4))
        else:  # Joshua rosette of stiff, pointed leaves.
            for i in range(8):
                a = i*.24
                m.stem((15.5,20), (15.5+side*14*sin(a),20-18*cos(a)), 1.6, .53)


def tuft(m, name):
    # Leave gaps between long blades so the distant clump stays light.
    desert, sedge = name == "desert-grass", name == "sedge"
    meadow, oats = name == "meadow-grass", name == "wild-oats"
    blades = 13 if meadow or sedge or desert else 9
    for i in range(blades):
        t = (i+.5)/blades*2-1
        x = 15.5+15*t
        y = m.rng.uniform(1,15) if meadow or sedge else m.rng.uniform(6,18) if desert else m.rng.uniform(13,23)
        root = 15.5 + t*(11 if sedge else 8)
        m.stem((root,31), (x,y+5*abs(t)), .98, .5, (-2*t,-1))
    if sedge or meadow:
        return
    if desert or oats:
        for x, y in ([(8,8), (19,2)] if desert else [(4,9), (12,3), (19,6), (27,1)]):
            m.stem((15.5,31), (x,y), .69)
            for j in range(5):
                m.stem((x,y+j*1.7), (x+(-1)**j*(1 if desert else 2),y+j*1.7+1.8), .85)
        return
    for x, y in [(5,11), (13,4), (20,13), (26,6)]:
        y += m.rng.uniform(-.65, 2.5)
        m.stem((15.5+(x-16)*.5,31), (x,y), .75, .59, (m.rng.uniform(-2,2),0))
        if name == "poppies":
            m.stem((x,y+2), (x-3,y-1), 1.95, 1.1)
            m.stem((x,y+2), (x+3,y-1), 1.95, 1.1)
        elif name == "violet-meadow":
            for i in range(4):
                m.spot(x+(-1)**i, y+2*i-2, 1.55)
        else:
            petals = 8 if name == "white-daisies" else 5
            for i in range(petals):
                angle = i*tau/petals
                r = 3.3 if petals==8 else 2.1
                m.stem((x,y), (x+r*cos(angle),y+r*sin(angle)), 1, .65 if petals==8 else 1.1)


def generate():
    for draw, names in [(broadleaf, crowns), (conifer, ["spruce", "weeping-cedar", "scots-pine", "larch"]),
                        (frond, ["joshua-tree", "coconut-palm", "pandanus", "fan-palm"]),
                        (tuft, ["desert-grass", "meadow-grass", "sedge", "wild-oats",
                                "buttercups", "white-daisies", "poppies", "violet-meadow"])]:
        for name in names:
            mask = Mask(name)
            draw(mask, name)
            yield name, mask


if __name__ == "__main__":
    if len(sys.argv) > 2:
        raise SystemExit("Usage: foliage_masks.py [assets-folder]")
    for species, mask in generate():
        if len(sys.argv) == 1:
            print(species)
            for row in mask.rows:
                print(f"{row:032b}".replace("1","#").replace("0"," "))
        else:
            output = Path(sys.argv[1])/species/"distant.mask"
            output.parent.mkdir(parents=True, exist_ok=True)
            output.write_text(mask.text(), encoding="ascii", newline="\n")
