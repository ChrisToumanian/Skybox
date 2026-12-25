"""Low-poly skyline pieces. Y is up, the primary street faces +Z.

Each mesh spans 6 x 11 x 6 before stretch. Large wall panels carry the
repeating facade materials. Model the relief that breaks the silhouette,
especially at the roof line and at the transition to the street.
"""
from math import cos, sin, tau
from venice_mesh import Mesh


BRASS = 63
PATINA = 36


def course(m, lo, hi, w, d, finish, *, x=0, z=0, taper=None, roof=None, soffit=None):
    """A vertical course or hipped roof. Omit buried horizontal faces."""
    def corners(y, width, depth):
        return [(x+i*width/2, y, z+k*depth/2)
                for i,k in ((1,1),(-1,1),(-1,-1),(1,-1))]
    low = corners(lo, w, d)
    high = corners(hi, *(taper or (w,d)))
    # Exposed concrete towers retain a fixed column count on all four sides.
    uv = ((1,0),(1,1),(0,1),(0,0)) if finish == 46 else None
    for i in range(4):
        m.quad(low[i-1], high[i-1], high[i], low[i], finish, uv=uv)
    if roof is not None:
        m.quad(*reversed(high), roof)
    if soffit is not None:
        m.quad(*low, soffit)


def ledge(m, lo, hi, w, d, finish, **kw):
    course(m, lo, hi, w, d, finish, roof=45, soffit=3, **kw)


def face(side, x, y, z):
    return ((x,y,z),(z,y,-x),(-x,y,-z),(-z,y,x))[side]


def pilasters(m, lo, hi, w, d, offsets, breadth, projection, finish):
    """Three exposed faces per blade, capped by the adjoining courses."""
    for side in range(4):
        along, depth = (w/2,d/2) if side%2 == 0 else (d/2,w/2)
        for t in offsets:
            a, b = along*t-breadth/2, along*t+breadth/2
            outline = ((a,depth),(a,depth+projection),(b,depth+projection),(b,depth))
            for (x,z),(u,v) in zip(outline, outline[1:]):
                m.quad(face(side,x,lo,z),face(side,u,lo,v),
                       face(side,u,hi,v),face(side,x,hi,z),finish)


def lobby(m, height, w, d, stone, awning, glass=47):
    # Freestanding perimeter piers, an inset shopfront and a floating canopy.
    course(m, 0, height, w-.55, d-.56, glass, soffit=7)
    for sign in (-1,1):
        for back in (-1,1):
            course(m, 0, height, .215, .215, stone,
                   x=sign*(w/2-.16), z=back*(d/2-.16), soffit=3)
        course(m, 0, height, .115, .13, stone, x=sign*.65, z=d/2-.23)
    ledge(m, height*.69, height*.78, 1.65, 3.31-d/2, awning, z=1.345+d/4)
    ledge(m, height, height+.048, w, d, stone)


def lantern(m, x, z, rings, steps=8):
    """Faceted rooftop lantern or tank. The last radius may be zero."""
    def ring(y, r):
        return [(x+r*cos((i+.5)*tau/steps),y,z+r*sin((i+.5)*tau/steps)) for i in range(steps)]
    low = ring(*rings[0])
    for y, r, part in rings[1:]:
        high = ring(y,r)
        for i in range(steps):
            if r:
                m.quad(low[i-1],high[i-1],high[i],low[i],part)
            else:
                m.tri(low[i-1],high[i-1],low[i],part)
        low = high


def frame():
    m = Mesh()
    unit = 11/80
    lobby(m, 3*unit-.048, 5.65, 5.65, 1, 7)
    course(m, 3*unit, 74*unit, 5.25, 5.25, 46)
    # Safety decks around the two open mechanical floors. The exposed
    # concrete piers continue around the corners between the red screens.
    for floor in (52,66):
        y = floor*unit
        ledge(m, y-.027, y+.022, 6, 6, 7)
        course(m, y+.022, y+unit, 5.29, 5.29, 38)
        pilasters(m, y+.022, y+unit, 5.29, 5.29, (-.665,-.333,0,.333,.665), .16, .035, 1)
        ledge(m, y+unit, y+unit+.026, 5.39, 5.39, 1)
    # Formwork screen, projecting steel walers and a stepped lift head.
    ledge(m, 74*unit, 74*unit+.044, 5.96, 5.96, 7)
    course(m, 74*unit+.044, 10.87, 5.63, 5.63, 32)
    for i in range(75,79):
        course(m, i*unit, i*unit+.028, 5.66, 5.66, 27)
    pilasters(m, 74*unit+.044, 10.87, 5.63, 5.63, (-.92,-.32,.32,.92), .095, .086, 33)
    ledge(m, 10.87, 10.916, 5.95, 5.95, 7)
    course(m, 10.916, 11, 3.75, 3.9, 38, roof=33)
    # Climbing hoist and a short landing just below the formwork.
    course(m, 67*unit, 73.45*unit, .32, .32, 33, x=2.71, z=-.81, roof=11)
    ledge(m, 70.5*unit, 70.5*unit+.055, .62, 1.12, 37, x=2.69, z=-.81)
    return m


def slab():
    m = Mesh()
    lobby(m, .38, 6, 6, 33, 11)
    # Nine dark bays and strong bronze blades. The glazed floor near the
    # crown recesses into the same ribs as the offices beneath.
    course(m, .428, 9.9, 5.69, 5.69, 51)
    course(m, 9.9, 10.23, 5.69, 5.69, 7)
    course(m, 10.23, 10.76, 5.69, 5.69, 51)
    pilasters(m, .428, 10.76, 5.69, 5.69, tuple(i/4.55 for i in range(-4,5)), .093, .135, 25)
    ledge(m, 10.76, 10.87, 6, 6, 11)
    # Recess the roof plant behind the street elevation.
    course(m, 10.87, 11, 3.75, 1.29, 33, x=-.29, z=-1.18, roof=7)
    for x in (-.9,.36):
        course(m, 10.87, 10.96, 1.07, .91, 7, x=x, z=.46, roof=3)
    return m


def hotel():
    m = Mesh()
    lobby(m, .6, 6, 6, 2, 8)
    course(m, .648, 3.25, 5.93, 5.93, 52)
    ledge(m, 3.25, 3.35, 6, 6, 2)
    course(m, 3.35, 8.56, 5.7, 5.62, 48)
    ledge(m, 8.56, 8.65, 5.83, 5.76, 1)
    # Split shoulders with a slightly projecting central bay on each street.
    for sign in (-1,1):
        for axis in (0,1):
            x,z = (sign*2.62,0) if axis else (0,sign*2.62)
            w,d = (.72,2.74) if axis else (2.74,.72)
            course(m, 3.35, 8.87, w, d, 48, x=x, z=z)
            ledge(m, 8.87, 8.94, w+.032, d+.032, 2, x=x, z=z)
    course(m, 8.64, 9.42, 4.92, 4.87, 48)
    ledge(m, 9.42, 9.49, 5.04, 4.99, 2)
    course(m, 9.49, 10.22, 3.44, 3.1, 48)
    pilasters(m, 9.49, 10.22, 3.44, 3.1, (-.77,0,.77), .137, .09, 2)
    ledge(m, 10.22, 10.3, 3.65, 3.32, 1)
    course(m, 10.3, 10.6, 1.07, 1.59, 3, x=.73, z=-.47, roof=45)
    lantern(m, -.51, .27, [(10.3,.62),(10.74,.61,11),(10.8,.61,BRASS),(11,0,20)])
    return m


def terrace():
    m = Mesh()
    floor = 11/23
    lobby(m, 2*floor-.048, 6, 6, 3, 20)
    course(m, 2*floor, 21*floor, 5.29, 5.29, 50)
    # A darker end bay flanks a stack of L-shaped cantilevered balconies.
    course(m, 2*floor, 21.78*floor, 2.1, 5.79, 49, x=1.74, roof=45)
    course(m, 2*floor, 21.19*floor, .42, 4.06, 49, x=-2.53, z=-.73, roof=45)
    for x,z in ((.66,2.975),(-2.975,2.975),(-2.975,1.325),(-1.16,2.975)):
        course(m, 2*floor, 20*floor+.218, .05, .05, 7, x=x, z=z, roof=7)
    for i in range(2,21):
        y = i*floor+.017
        # An L split into two quads with a common diagonal corner join.
        edge = ((.69,2.985),(-2.985,2.985),(-2.985,1.3))
        inner = ((.69,2.645),(-2.645,2.645),(-2.645,1.3))
        for j in range(2):
            a,b = edge[j:j+2]
            c,d = inner[j:j+2]
            def p(pt, h):
                return pt[0], y+h, pt[1]
            m.quad(p(a,0),p(a,.054),p(b,.054),p(b,0),1)
            m.quad(p(b,.054),p(a,.054),p(c,.054),p(d,.054),3)
            m.quad(p(a,0),p(b,0),p(d,0),p(c,0),45)
            m.quad(p(a,.173),p(a,.201),p(b,.201),p(b,.173),7)
    ledge(m, 21*floor, 21*floor+.079, 5.67, 5.64, 1)
    course(m, 21*floor+.079, 10.8, 3.7, 3.39, 50, x=-.16, z=-.28, roof=45)
    course(m, 10.8, 11, 1.84, 1.39, 3, x=.49, z=-.47, roof=7)
    return m


def spire():
    m = Mesh()
    lobby(m, .59, 6, 6, 3, 5)
    for lo,hi,w,d in ((.638,3.68,5.86,5.86),(3.78,4.95,4.93,4.93),
                      (5.05,8.18,3.7,3.7),(8.28,9.04,3.91,3.91)):
        course(m, lo, hi, w, d, 52)
        ledge(m, hi, hi+.1, w+.14, d+.14, 3)
    # Copper-clad corner turrets flank the lantern. The steep roof breaks
    # back twice before the long needle and gilt finial.
    pilasters(m, 5.05, 8.18, 3.7, 3.7, (-.83,.83), .22, .125, 3)
    for x in (-1.62,1.62):
        for z in (-1.62,1.62):
            course(m, 9.14, 9.64, .72, .72, 20, x=x, z=z)
            course(m, 9.64, 9.88, .77, .77, PATINA, x=x, z=z, taper=(.15,.15), roof=11)
    course(m, 9.14, 9.64, 3.81, 3.81, PATINA, taper=(2.13,2.13))
    # Frontons stand proud of the copper roof between the four turrets.
    for side in range(4):
        def p(u, y, z):
            return face(side, u, y, z)
        a,b,c = p(-1.09,9.14,1.95),p(1.09,9.14,1.95),p(0,9.66,1.95)
        m.tri(a,b,c,20)
        m.quad(a,c,p(0,9.66,.87),p(-1.09,9.14,.87),PATINA)
        m.quad(c,b,p(1.09,9.14,.87),p(0,9.66,.87),PATINA)
        m.tri(p(-.72,9.17,1.97),p(.72,9.17,1.97),p(0,9.52,1.97),3)
    course(m, 9.64, 10.28, 2.13, 2.13, PATINA, taper=(.8,.8))
    ledge(m, 10.28, 10.35, 1.09, 1.09, BRASS)
    course(m, 10.35, 10.93, .71, .71, 20, taper=(.15,.15))
    course(m, 10.93, 11, .15, .15, BRASS, roof=BRASS)
    return m


def copper():
    m = Mesh()
    lobby(m, .68, 6, 6, 3, 11)
    course(m, .728, 3.94, 5.91, 5.9, 49)
    ledge(m, 3.94, 4.05, 6, 6, 3)
    course(m, 4.05, 5.08, 5.24, 5.24, 49)
    ledge(m, 5.08, 5.15, 5.4, 5.4, 3)
    course(m, 5.15, 9.29, 4.72, 4.72, 48)
    pilasters(m, 5.15, 9.29, 4.72, 4.72, (-.88,.88), .22, .101, 3)
    ledge(m, 9.29, 9.41, 5.03, 5.03, 3)
    # A deep bronze peristyle catches the low sun below the mansard.
    course(m, 9.41, 9.92, 4.61, 4.61, 11)
    pilasters(m, 9.41, 9.92, 4.61, 4.61, (-.88,-.44,0,.44,.88), .47, .16, BRASS)
    ledge(m, 9.92, 10.02, 4.99, 4.99, BRASS)
    course(m, 10.02, 10.78, 4.77, 4.77, 11, taper=(2.11,2.11))
    course(m, 10.78, 10.85, 2.11, 2.11, BRASS, taper=(1.69,1.69))
    course(m, 10.85, 11, 1.69, 1.69, 33, taper=(.83,.83), roof=BRASS)
    return m


def loft():
    m = Mesh()
    lobby(m, 1.15, 6, 6, 33, 8)
    course(m, 1.198, 7.66, 5.84, 5.6, 49, z=-.12)
    ledge(m, 7.66, 7.79, 6, 6, 3)
    course(m, 7.79, 9.11, 5.64, 5.64, 49)
    ledge(m, 9.11, 9.29, 5.96, 5.96, 7)
    # A narrow fire escape across the window bays above the canopy.
    for j in range(1,7):
        y = .96+j*1.06
        a,b = -.58,1.15
        m.quad((a,y,2.68),(a,y,3),(b,y,3),(b,y,2.68),7)
        for lo,hi in ((0,.065),(.29,.322)):
            m.quad((a,y+lo,3),(b,y+lo,3),(b,y+hi,3),(a,y+hi,3),7)
        for x in (a,.26,b-.043):
            m.quad((x,y+.065,3),(x+.043,y+.065,3),(x+.043,y+.29,3),(x,y+.29,3),7)
        if j>1:
            u,v = (a,b) if j%2 else (b,a)
            m.quad((u,y-1.06,2.972),(v,y,2.972),(v,y-.08,2.972),(u,y-1.14,2.972),7)
    course(m, 9.29, 10.09, 2.56, 1.55, 49, x=1.1, z=-1.38, roof=45)
    for x in (1.85,2.29):
        course(m, 9.29, 10.23, .33, .51, 33, x=x, z=1.87)
        ledge(m, 10.23, 10.36, .41, .59, 7, x=x, z=1.87)
    # Riveted rooftop tank on four steel trestles.
    for i in (-1,1):
        for j in (-1,1):
            course(m, 9.29, 9.75, .1, .1, 7, x=-1.28+i*.43, z=.38+j*.43)
    ledge(m, 9.75, 9.84, 1.47, 1.47, 7, x=-1.28, z=.38)
    lantern(m, -1.28, .38, [(9.84,.71),(10.49,.71,25),(10.56,.71,7),
                             (10.72,.71,25),(10.74,.8,7),(11,0,7)], 10)
    return m


def glass():
    m = Mesh()
    lobby(m, .5, 6, 6, 45, 7)
    # Overlapping panes step back from the street in three planes.
    for w,d,x,z,y in ((5.03,4.98,-.33,-.38,10.26),
                      (3.47,4.68,1.19,.28,8.78),(3.21,1.74,-.73,2.08,7.09)):
        for lo,hi,part in ((.548,y-.423,47),(y-.423,y-.318,7),(y-.318,y,47)):
            course(m, lo, hi, w, d, part, x=x, z=z)
        ledge(m, y, y+.081, w+.078, d+.078, 45, x=x, z=z)
        for sign in (-1,1):
            course(m, .548, y, .055, .055, 45, x=x+sign*(w/2-.04), z=z+d/2)
    course(m, 10.341, 10.61, 3.61, 2.71, 51, x=-.49, z=-.68, roof=45)
    course(m, 10.61, 10.98, .069, .069, 7, x=-1.56, z=-1.56)
    course(m, 10.98, 11, .086, .086, 35, x=-1.56, z=-1.56, roof=35)
    return m


def court():
    m = Mesh()
    # Two stone wings enclose a recessed entry court, with a green canopy
    # running all the way back to the glazed lobby between the wings.
    course(m, 0, 1.18, 2.28, 4.57, 47, z=-.57, soffit=7)
    ledge(m, .88, 1.02, 1.24, 1.32, 8, z=2.34)
    for sign in (-1,1):
        course(m, 0, .88, .077, .077, 7, x=sign*.54, z=2.84, soffit=3)
    course(m, 1.18, 8.94, 2.64, 4.57, 48, z=-.57)
    ledge(m, 8.94, 9.06, 2.72, 4.68, 3, z=-.57)
    for sign in (-1,1):
        x = sign*2.04
        course(m, 0, 1.84, 1.8, 5.88, 48, x=x, soffit=3)
        ledge(m, 1.84, 1.99, 1.92, 6, 2, x=x)
        course(m, 1.99, 8.13, 1.75, 5.79, 52, x=x)
        ledge(m, 8.13, 8.19, 1.85, 5.91, 1, x=x)
        course(m, 8.19, 9.36, 1.75, 5.79, 52, x=x)
        ledge(m, 9.36, 9.56, 1.92, 6, 2, x=x)
        course(m, 9.56, 10.1, .56, .83, 3, x=x, z=-1.35, roof=7)
    course(m, 9.06, 10.56, 2.07, 1.61, 48, z=-.14)
    course(m, 10.56, 11, 2.17, 1.71, 5, z=-.14, taper=(.65,.39), roof=7, soffit=3)
    return m


def pieces():
    for build, title in (
        (frame, 'Construction Tower'), (slab, 'Bronze Office Tower'),
        (hotel, 'Grand Avenue Hotel'), (terrace, 'Terrace Apartments'),
        (spire, 'Verdigris Spire'), (copper, 'Gilded Mansard Tower'),
        (loft, 'Brick Loft House'), (glass, 'Glass Plaza Tower'),
        (court, 'Courtyard Apartments'),
    ):
        yield build.__name__, title, build()
