"""Window and balcony joinery for the lagoon buildings, in metres.

The street is on +Z. Work up from the sill, using the same curved profiles
for the edges of the glass and the masonry reveals. Only the glass layer
is single sided (the renderer draws it from inside and outside).
"""
import math
import random

from venice_mesh import Mesh


def relief(m, x, y, z, w, h, depth, face=1, edge=23, bevel=.016):
    """Low relief with a cut chamfer, mounted on the front of another part."""
    inset = min(bevel, .3*w, .3*h)
    rings = [[(x+sx*(w/2-b), y+sy*(h/2-b), z+dz) for sx, sy in
              ((-1, -1), (1, -1), (1, 1), (-1, 1))]
             for b, dz in ((0, 0), (inset, depth))]
    a, b = rings
    for i in range(4):
        m.quad(a[i-1], a[i], b[i], b[i-1], edge)
    m.quad(*b, face)


def boss(m, x, y, z, radius, depth, finish):
    """Faceted rosette with alternating petals and a gilt centre."""
    outer, inner = [], []
    for i in range(12):
        a = math.tau*i/12
        r = radius*(.81 if i%2 else 1.)
        outer.append((x+r*math.cos(a), y+r*math.sin(a), z))
        inner.append((x+.46*r*math.cos(a), y+.46*r*math.sin(a), z+depth*.71))
    for i in range(12):
        m.quad(outer[i-1], outer[i], inner[i], inner[i-1], finish if i%2 else 23)
        m.tri(inner[i-1], inner[i], (x, y, z+depth), 11)


def sill(m, width, h, back, front):
    # Curved corbels, a shadow course and the ivory lip are cut separately.
    mid = (back+front)*.5
    depth = front-back
    m.box((0, h*.42, mid-.027), (width-.064, h*.68, depth-.054), 25)
    m.box((0, h*.58, mid-.01), (width-.038, h*.228, depth-.02), 23)
    m.box((0, h*.844, mid-.009), (width, h*.312, depth-.018), 1)
    relief(m, 0, h*.835, front-.018, width-.029, .041, .018, 24, 1)
    for sign in (-1, 1):
        x = sign * (width*.5-.157)
        m.box((x, h*.336, mid-.018), (.142, h*.672, depth-.036), 23)
        relief(m, x, h*.314, front-.036, .138, h*.625, .029, 2, 1)
        m.box((x, h*.64, front-.026), (.169, h*.146, .048), 1)


def band(m, outside, inside, back, front, finish):
    """Sweep a moulding along the two contours, from left jamb to right."""
    def at(p, z):
        return (p[0], p[1], z)

    for i in range(len(outside) - 1):
        a, b, c, d = outside[i], inside[i], inside[i + 1], outside[i + 1]
        m.quad(at(a, front), at(b, front), at(c, front), at(d, front), finish)
        m.quad(at(d, back), at(c, back), at(b, back), at(a, back), finish)
        m.quad(at(a, front), at(d, front), at(d, back), at(a, back), finish)
        m.quad(at(b, back), at(c, back), at(c, front), at(b, front), finish)
    for j in (0, -1):
        a, b = outside[j], inside[j]
        if j == -1:
            a, b = b, a
        m.quad(at(a, front), at(b, front), at(b, back), at(a, back), finish)


def pane(m, path, sill, z=-.075):
    for (x, y), (u, v) in zip(path, path[1:]):
        a, b = (x, sill, z), (u, sill, z)
        c, d = (u, v, z), (x, y, z)
        if y <= sill + 1e-6:
            m.tri(a, b, c, 0)
        elif v <= sill + 1e-6:
            m.tri(a, b, d, 0)
        else:
            m.quad(a, b, c, d, 0)


def curve(radius, rise, base, pointed=False, cusps=False):
    if not pointed:
        return [(-radius * math.cos(i * math.pi / 20), base + rise * math.sin(i * math.pi / 20))
                for i in range(21)]

    # Two smaller shoulders return to cusps either side of the central lance.
    points = [(-1., 0.)]

    def arc(p, q, end):
        a = points[-1]
        for i in range(1, 8):
            t = i / 7
            s = 1 - t
            points.append(tuple(a[k]*s**3 + 3*p[k]*s*s*t + 3*q[k]*s*t*t + end[k]*t**3
                                for k in (0, 1)))

    if cusps:
        arc((-1., .31), (-.8, .5), (-.42, .53))
        # Keep x monotonic. A hooked return would double-cover the pane.
        arc((-.42, .72), (-.17, .77), (0., 1.))
    else:
        arc((-1., .34), (-.66, .61), (-.39, .70))
        arc((-.22, .76), (-.07, .88), (0., 1.))
    return [(x * radius, base + y * rise) for x, y in points + [(-x, y) for x, y in points[-2::-1]]]


def arch(gothic=False, door=False):
    m = Mesh()
    width, rise, spring = ((1.90, .88, 2.25) if door else
                           (1.24, .83, 1.87) if gothic else (1.36, .64, 1.95))
    m.cap = rise if gothic else rise + .06
    r = width * .5 - .06
    opening = r - (.20 if door else .123)
    bottom = .045 if door else .148

    def edge(depth, cusps=False):
        return curve(r-depth, rise-depth, spring, gothic, cusps)

    trim = r - opening
    band(m, edge(0), edge(trim, gothic), -.128, .064, 25)
    band(m, edge(0), edge(.036), .061, .098, 1)
    band(m, edge(trim-.025, gothic), edge(trim, gothic), .062, .092, 23)
    band(m, edge(trim, gothic), edge(trim+.032, gothic), -.12, -.038, 27)
    pane(m, edge(trim+.032, gothic), spring if door else bottom)
    # The carved stone projects at two radii. Vary the warmth and the
    # depth of neighbouring voussoirs slightly to catch the raking sun.
    rim, shoulder = edge(.004), edge(.032)
    inset = edge(trim-.043, gothic)
    for i in range(len(rim)-1):
        tint = (2, 1, 1, 2, 23, 1, 2)[i%7]
        m.quad((*rim[i], .098), (*shoulder[i], .12),
               (*shoulder[i+1], .12), (*rim[i+1], .098), 24)
        m.quad((*shoulder[i], .12), (*inset[i], .066),
               (*inset[i+1], .066), (*shoulder[i+1], .12), tint)

    if not gothic:
        top = 3.16 if door else 2.65
        band(m, [(-.119, top-.036), (.119, top-.036)],
             [(-.062, top - .269), (.062, top - .269)], -.084, .133, 23)
        band(m, [(-.095, top-.042), (.095, top-.042)],
             [(-.042, top - .231), (.042, top - .231)], .123, .151, 1)
        m.box((0,top-.025,.05),(.262,.05,.224),24)
        boss(m, 0, top-.125, .151, .062, .03, 2)
        for i in (3, 6, 14, 17):
            m.beam((*shoulder[i], .119), (*inset[i], .068), .011, .008, 25)
    else:
        for sign in (-1,1):
            m.box((.274*sign, spring+.388, .079), (.104,.104,.062), 23, roll=.785)
            boss(m, .274*sign, spring+.388, .11, .061, .04, 1)

    if door:
        m.box((0, bottom*.5, .018), (width, bottom, .34), 25)
    else:
        sill(m, width, bottom, -.157, .207)
    leg = spring - bottom
    for sign in (-1, 1):
        x = sign*(r-trim*.5)
        m.box((x, bottom+leg/2, -.03), (trim, leg, .196), 25)
        m.box((sign*(opening-.016), bottom+leg/2, -.077), (.032, leg, .079), 27)
        m.box((x, spring-.042, .008), (trim+.092, .085, .29), 1)
        m.box((x, spring-.103, .007), (trim+.044, .036, .249), 23)
        m.box((x, bottom+.064, .008), (trim+.032, .128, .24), 2)
        relief(m, x, spring-.041, .152, trim+.088, .078, .026, 24, 1)
        m.box((x, bottom+.14, .005), (trim+.046, .036, .274), 1)
        if gothic:
            m.profile(x, .061, [(bottom+.11, .027), (bottom+.155, .061),
                                 (bottom+.195, .046), (spring-.215, .039),
                                 (spring-.165, .057), (spring-.157, .045),
                                 (spring-.12, .06)], 1, steps=10)
        else:
            relief(m, x, bottom+leg/2, .067, trim, leg-.001, .032, 1, 23)
            relief(m, x, bottom+leg/2, .099, .42*trim, leg-.373, .015, 2, 25)
            m.box((sign*(r-.011), bottom+leg/2, .086), (.022, leg, .038), 24)

    m.box((0, spring-.026, -.069), (opening*2, .052, .077), 27)
    m.box((0, spring-.047, -.026), (opening*2, .019, .022), 6)
    if door:
        # Brass escutcheons and paired recessed panels below a radial fanlight.
        for sign in (-1, 1):
            x = sign*opening*.5
            m.box((x, bottom+leg/2, -.072), (opening-.003, leg, .076), 9)
            for y, h in ((.51, .68), (1.55, 1.12)):
                relief(m, x, y, -.035, opening-.132, h, .023, 11, 27)
                relief(m, x, y, -.012, opening-.163, h-.035, .027, 27, 6)
                relief(m, x, y, .015, opening-.239, h-.109, .026, 9, 10, .026)
                boss(m, x, y, .041, .09, .036, 6)
            m.box((sign*.079, 1.12, .009), (.068, .23, .031), 6)
            m.box((sign*.079, 1.12, .043), (.036, .134, .038), 11)
            m.box((x, bottom+.056, -.018), (opening-.045, .084, .041), 6)
            relief(m, x, 2.103, -.034, opening-.12, .128, .021, 27, 10)
    else:
        m.box((0, bottom+leg/2, -.068), (.045, leg, .06), 27)
        m.box((0, bottom+leg/2, -.035), (.017, leg, .012), 6)
        for f in (.35, .70):
            m.box((0, bottom+leg*f, -.073), (2*opening, .021, .037), 9)
        m.box((0, bottom+.025, -.065), (2*opening, .05, .066), 9)

    if not gothic:
        for i in (4, 7, 10, 13, 16):
            p = edge(trim+.032)[i]
            m.beam((0, spring, -.052), (*p, -.052), .015, .025, 7)
    else:
        m.beam((0, spring, -.06), (0, spring+rise-trim, -.06), .02, .027, 6)
    return m


def casement():
    m = Mesh()
    m.cap = .34
    pane(m, [(-.407, 1.96), (.407, 1.96)], .136)
    for s in (-1, 1):
        m.box((s*.485, 1.039, -.021), (.103, 1.87, .21), 25)
        m.box((s*.525, 1.039, .093), (.025, 1.87, .036), 1)
        m.box((s*.42, 1.039, -.074), (.039, 1.87, .08), 27)
        relief(m, .472*s, 1.038, .084, .076, 1.85, .025, 2, 23)
        m.box((s*.485, .233, 0), (.144, .197, .25), 23)
        m.box((s*.485, .337, 0), (.154, .052, .27), 1)
        relief(m, s*.485, .22, .124, .107, .13, .022, 2, 25)
        m.box((s*.484, 1.90, .004), (.155, .123, .232), 1)
        relief(m, s*.484, 1.90, .119, .125, .09, .025, 2, 23)
        m.box((s*.484, 1.959, .006), (.176, .036, .29), 24)
    sill(m, 1.16, .136, -.158, .163)
    for y in (.135, 1.937):
        m.box((0, y, -.071), (.88, .044, .072), 27)
    m.box((0, 1.04, -.059), (.046, 1.83, .071), 27)
    m.box((0, 1.04, -.022), (.022, 1.83, .012), 6)
    for y in (.69, 1.26, 1.65):
        m.box((0, y, -.061), (.823, .028, .032), 27)
    m.box((0, 2.002, -.022), (1.107, .095, .24), 25)
    for i in range(-5, 6):
        relief(m, i*.096, 2.012, .098, .063, .067, .046, 2, 23)
    m.box((0, 2.067, .002), (1.16, .035, .32), 1)
    # Carved triangular pediment, with a shadow line below the raking cornice.
    for z in (.054, -.103):
        a, b = (-.5, 2.08, z), (.5, 2.08, z)
        m.tri(a if z > 0 else b, b if z > 0 else a, (0, 2.29, z), 23)
    band(m, [(-.58, 2.11), (0, 2.34), (.58, 2.11)],
         [(-.555, 2.063), (0, 2.272), (.555, 2.063)], -.124, .151, 1)
    band(m, [(-.49, 2.096), (0, 2.275), (.49, 2.096)],
         [(-.44, 2.092), (0, 2.252), (.44, 2.092)], .051, .097, 25)
    # A shallow shell under the lintel, cut like a folding fan.
    for i in range(9):
        a, b = math.pi*i/9, math.pi*(i+1)/9
        m.tri((.25*math.cos(a), 2.088+.107*math.sin(a), .074),
              (.25*math.cos(b), 2.088+.107*math.sin(b), .074),
              (0., 2.084, .142), 1 if i%2 else 2)
    boss(m, 0, 2.125, .128, .055, .028, 11)
    return m


def shutter():
    m = Mesh()
    m.cap = .125
    for x in (-.232, .232):
        m.box((x, 1.05, 0), (.056, 2.1, .074), 31)
        relief(m, x, 1.05, .037, .053, 2.094, .008, 8, 20, .009)
    for y in (.047, 1.05, 2.053):
        m.box((0, y, 0), (.41, .094, .074), 31)
        relief(m, 0, y, .037, .402, .094, .008, 8, 20)
    for y in (.096, 1.099):
        for i in range(14):
            tint = (8, 8, 31, 8, 8, 8, 31)[i%7]
            m.box((0, y+.032+.0649*i, 0), (.409, .079, .019),
                  tint, tilt=-.644+.042*math.sin(i*1.47))
    for y in (.152, 1.05, 1.948):
        m.box((-.154, y, .04), (.196, .036, .012), 7)
        m.box((-.232, y, .049), (.024, .024, .011), 11)
        m.box((-.061, y, .047), (.043, .043, .01), 6, roll=.785)
    return m


def balcony():
    m = Mesh()
    m.cap = .16
    for y, w, h, d, part in ((.039, 3.76, .078, .727, 25), (.09, 3.855, .046, .78, 23),
                             (.127, 3.9, .034, .82, 1)):
        m.box((0, y, 0), (w, h, d), part)
    for y, h, depth in ((.185, .086, .142), (.933, .114, .132), (1.015, .05, .178)):
        m.box((0, y, .305), (3.61+depth, h, depth), 2 if y<1 else 24)
        for x in (-1.805, 1.805):
            m.box((x, y, -.035), (depth, h, .66), 1)
    for x, z in ((-1.805, .305), (0, .305), (1.805, .305), (-1.805, -.309), (1.805, -.309)):
        m.box((x, .557, z), (.144, .789, .14), 23)
        for y in (.267, .839):
            m.box((x, y, z), (.175, .083, .174), 1)
        if z > 0:
            relief(m, x, .551, z+.07, .141, .47, .021, 1, 2)
            boss(m, x, .551, z+.09, .069, .014, 5)
            relief(m, x, .107, .373, .24, .19, .036, 2, 23)
    spindles = [(x+i*1.805/9, .305) for x in (-1.805, 0) for i in range(1, 9)]
    spindles += [(x, z) for x in (-1.805, 1.805) for z in (-.103, .103)]
    for x, z in spindles:
        m.profile(x, z, [(.226, .064), (.291, .064), (.339, .046), (.441, .072),
                         (.526, .058), (.739, .032), (.827, .055), (.881, .062)], 1, steps=6)
        if z > .2:
            m.box((x, .238, z), (.151, .056, .151), 23)
            m.box((x, .871, z), (.139, .059, .139), 2)
    m.box((0, .957, .364), (3.695, .035, .031), 23)
    return m


def flowers():
    m = Mesh()
    rng = random.Random(55201)
    m.box((0, .016, 0), (1.16, .032, .36), 2)
    m.box((0, .089, 0), (1.04, .114, .248), 32)
    m.box((0, .138, 0), (1.1, .044, .284), 23)
    m.box((0, .16, 0), (1.044, .018, .235), 9)
    for x in (-.329, .329):
        m.box((x, .101, .139), (.036, .143, .023), 7)
        m.box((x, .09, .154), (.028, .028, .013), 11, roll=.785)
    # Runners spill over the terracotta rim in folded pairs, breaking up
    # the front edge without swallowing the straps and studs.
    for i in range(8):
        x = -.446+.127*i+rng.uniform(-.031,.029)
        for j in range(rng.randrange(1,4)):
            y = .198-.037*j
            x += rng.uniform(-.023,.023)
            for s in (-1,1):
                w = rng.uniform(.026,.049)
                top, end = (x,y,.148), (x+s*w,y-w*1.38,.166)
                m.quad(top,(x+s*w*.87,y+w*.13,.157),(x+s*w*1.47,y-w*.47,.163),end,13)
                m.quad(end,(x+s*w*.22,y-w*1.31,.177),(x-s*w*.19,y-w*.75,.173),top,31 if j else 30)
    for j in range(11):
        x = -.447 + j*.089
        z = rng.uniform(-.043, .044)
        y = rng.uniform(.262, .343)
        if j == 6:
            y = .352
        base = (x, .162, z)
        m.beam(base, (x, y, z), .009, .009, 31)
        for k in range(9):
            a = k * 2.4
            dx, dz = math.cos(a), math.sin(a)
            radius = rng.uniform(.093, .126)
            top = rng.uniform(.213, y-.015)
            hub = (x+dx*.078, top, z+dz*.078)
            end = (x+radius*dx, top-.023, z+radius*dz)
            for side in (-1,1):
                rim = (hub[0]-side*dz*.044,top-.017,hub[2]+side*dx*.044)
                tip = (end[0]-side*dz*.026,top-.031,end[2]+side*dx*.026)
                color = rng.choice([13,13,30,31])
                m.quad(base, rim, tip, hub, color)
                m.tri(hub, tip, end, color)
        # An umbel of individual five-petalled florets, each cupping a
        # warm yellow centre. Pitch the outer flowers towards the street.
        for k in range(8):
            a = k*math.tau/7+j*.731
            dx, dz = math.cos(a), math.sin(a)
            tilt = rng.uniform(.99,1.52) if k else .13
            up, out = math.cos(tilt), math.sin(tilt)
            r = rng.uniform(.036,.046) if k else .055
            s = rng.uniform(.029,.038) if k else .041
            p = (x+r*dx*out, y+r*up, z+r*dz*out)
            m.tri((x, y-.018, z), (x-.005*dz, y, z+.005*dx), p, 13)
            def petal(t,w,d):
                u,v = s*w*math.cos(t), s*w*math.sin(t)
                h = u*up+s*d*out
                return p[0]+dx*h-v*dz,p[1]+s*d*up-u*out,p[2]+dz*h+v*dx
            for i in range(5):
                b = i*math.tau/5+k
                m.quad(p, petal(b+.62,.82,.25), petal(b,1,.18), petal(b-.63,.78,.21),
                       28 if rng.random()<.59 else 12)
            m.tri(petal(0,.267,.16),petal(4.189,.262,.21),petal(2.094,.238,.18),29)
    return m


def clear_pane():
    m = Mesh()
    m.cap = .023
    pane(m, [(-.481, 1.98), (.481, 1.98)], .02, 0)
    for x in (-.49, .49):
        m.box((x, 1, -.003), (.02, 2, .034), 7)
        relief(m, x, 1, .014, .018, 1.97, .006, 6, 27)
    for y in (.01, 1.99):
        m.box((0, y, -.003), (.96, .02, .034), 7)
        relief(m, 0, y, .014, .96, .019, .006, 6, 27)
    return m


def pieces():
    yield "arch", "Arched Window", arch()
    yield "gothic", "Trefoil Window", arch(gothic=True)
    yield "casement", "Pediment Window", casement()
    yield "shutter", "Lagoon Shutter", shutter()
    yield "balcony", "Istrian Balcony", balcony()
    yield "flowers", "Canal Geraniums", flowers()
    yield "portal", "Water Door", arch(door=True)
    yield "pane", "Clear Glass Pane", clear_pane()
