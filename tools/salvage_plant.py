"""Salvaged industrial plant for the junk forts. Metres, Y up, +Z to street."""

from math import cos, pi, sin, tau
from random import Random

from venice_cafe import lathe, sweep
from venice_mesh import Mesh


IRON, ZINC, VERDIGRIS, BRASS = 7, 45, 5, 11
RUST, SCALE, COPPER, RED = 4, 33, 32, 12
IVORY, OCHRE, TEAL, INK = 1, 22, 20, 65


def hub(m, x, y, profile, part, n=16):
    """Revolve a (depth, radius) profile on the Z axis."""
    previous = None
    for z, r in profile:
        ring = [(x + r*cos(i*tau/n), y + r*sin(i*tau/n), z) for i in range(n)]
        if previous:
            for i in range(n):
                a, b, c, d = previous[i-1], previous[i], ring[i], ring[i-1]
                if a == b:
                    m.tri(a, c, d, part)
                elif c == d:
                    m.tri(a, b, c, part)
                else:
                    m.quad(a, b, c, d, part)
        previous = ring


def bolt(m, x, y, z, r=.035, part=ZINC):
    hub(m, x, y, [(z-.012, r), (z+.55*r, r), (z+.55*r, 0)], part, 6)


def sleeve(m, x, z, y, h, r, part, n=12):
    lathe(m, [(y, .86*r), (y, r), (y+h, r), (y+h, .86*r)], part, n, x, z)


def rust_runs(m, r, bottom, top, n, seed, density=.58):
    """Gravity streaks hugging individual facets beneath a welded seam."""
    rng = Random(seed)
    for i in range(n):
        if rng.random() > density:
            continue
        a, b = i*tau/n, (i+1)*tau/n
        u = rng.uniform(.21, .79)
        drop = rng.uniform(.14, .94) * (top-bottom)
        width = rng.uniform(.04, .19)

        def at(x, y):
            t = u + x*width
            return ((r+.005)*((1-t)*cos(a)+t*cos(b)), top-drop*y,
                    (r+.005)*((1-t)*sin(a)+t*sin(b)))

        m.quad(at(-1, 0), at(1, 0), at(.52, .17), at(-.62, .23), SCALE)
        m.tri(at(-.62, .23), at(.52, .17), at(-.19, 1), RUST)
        m.tri(at(1, .08), at(1.39, .16), at(1.14, .59), SCALE)
        m.tri(at(-.55, .81), at(-.45, .90), at(-.51, .99), COPPER)


def ladder(m, x, z, foot, height, w=.48):
    for side in (-1, 1):
        u = x+side*w*.5
        m.box((u, foot+height/2, z), (.047, height, .054), IRON)
        for i in range(4):
            y = foot + (.07+.28*i)*height
            m.box((u, y, z-.18), (.055, .067, .39), SCALE)
            m.box((u, y, z), (.068, .11, .07), BRASS)
    steps = int(height/.32)
    for i in range(steps):
        m.box((x, foot+(i+.5)*height/steps, z), (w, .035, .048), ZINC if i%5 else RUST)


def silo():
    m = Mesh()
    n, r = 24, 1.68
    lathe(m, [(0, 0), (0, 1.82), (.36, 1.82), (.49, 1.72)], SCALE, n)
    sleeve(m, 0, 0, .46, .13, 1.78, IRON, n)
    for i, part in enumerate((VERDIGRIS, ZINC, ZINC, ZINC, VERDIGRIS)):
        y = .53+i*1.43
        lathe(m, [(y, r), (y+1.43, r)], part, n)
        rust_runs(m, r, y, y+1.39, n, i+62)
        sleeve(m, 0, 0, y+1.36, .094, r+.047, SCALE if i%2 else VERDIGRIS, n)
    # Conical roof with radial cap seams and a vent under a rain hood.
    lathe(m, [(7.66, r), (7.67, 1.82), (7.78, 1.82), (8.52, .32)], VERDIGRIS, n)
    for i in range(12):
        x, z = cos(i*tau/12), sin(i*tau/12)
        m.beam((.30*x, 8.535, .30*z), (1.82*x, 7.79, 1.82*z), .034, .041, SCALE)
    lathe(m, [(8.47, .35), (8.62, .35), (8.64, .26), (8.85, .26)], IRON)
    lathe(m, [(8.81, 0), (8.81, .46), (8.89, .46), (9, 0)], COPPER)
    # Bolted, circular grain cleanout and measuring ladder.
    hub(m, 0, 1.12, [(1.54, .51), (1.74, .51), (1.77, .47), (1.77, 0)], IRON)
    hub(m, 0, 1.12, [(1.75, .36), (1.81, .34), (1.83, 0)], SCALE)
    for i in range(10):
        t = i*tau/10
        bolt(m, .423*cos(t), 1.12+.423*sin(t), 1.77)
    m.box((0, 1.12, 1.846), (.57, .083, .069), BRASS)
    ladder(m, .94, 1.745, .36, 7.78, .49)
    # Discharge line hugs the left flank and crooks into the hopper.
    sweep(m, [(-1.21, 0, 1.45), (-1.21, 6.31, 1.45),
              (-1.17, 6.47, 1.41), (-1.08, 6.58, 1.30), (-.88, 6.62, 1.08)], .119, COPPER, 10)
    for y in (.33, 1.82, 3.28, 4.68, 6.01):
        sleeve(m, -1.21, 1.45, y, .13, .157, SCALE, 10)
        m.beam((-1.21, y+.06, 1.45), (-.98, y+.06, 1.12), .087, .11, IRON)
    # Two broad enamel chevrons bend over the centre joint.
    for y in (4.07, 4.55):
        for s in (-1, 1):
            face = [(0, y, r+.013), (s*.37, y-.26, r-.036),
                    (s*.37, y, r-.036), (0, y+.26, r+.013)]
            m.quad(*face[::s], RUST)
    return m


def cistern():
    m = Mesh()
    # Half-lapped crosses are staggered on the two sides of each post.
    for side in (-1, 1):
        for end in (-1, 1):
            x, z = side*1.28, end*1.28
            m.box((x, 1.56, z), (.21, 3.12, .21), 6)
            m.box((x, .10, z), (.31, .20, .31), SCALE, bevel=.023)
            m.box((x, 2.77, z), (.23, .25, .23), IRON)
            m.beam((-1.28*side, .36, z-.12*end*side), (1.28*side, 2.66, z-.12*end*side),
                   .137, .068, 10)
            m.beam((x-.12*end*side, .36, -1.28*end), (x-.12*end*side, 2.66, 1.28*end),
                   .137, .068, 9)
        for y in (.38, 2.61):
            bolt(m, side*1.28, y, 1.443, .041, IRON)
        m.box((0, 2.94, side*1.28), (3.4, .23, .236), 9)
        m.box((side*1.28, 2.94, 0), (.21, .216, 3.4), 6)
    for i in range(12):
        m.box(((i-5.5)*.28, 3.098, 0), (.273, .111, 3.4), (10, 6, 9)[i%3])
    n = 24
    lathe(m, [(3.15, 0), (3.15, 1.19), (3.28, 1.36), (5.52, 1.36), (5.74, 1.21),
              (5.86, .56), (5.86, 0)], TEAL, n)
    for y in (3.29, 3.89, 4.87, 5.48):
        lathe(m, [(y-.063, 1.33), (y-.042, 1.405), (y+.042, 1.405),
                  (y+.063, 1.33)], INK, n)
    sleeve(m, 0, 0, 4.95, .18, 1.371, IVORY, n)
    sleeve(m, 0, 0, 5.18, .055, 1.371, IVORY, n)
    for i, (low, high) in enumerate(((3.32, 3.86), (3.93, 4.84), (5.25, 5.47))):
        rust_runs(m, 1.36, low, high, n, 12+i, .39)
    lathe(m, [(5.84, .48), (5.94, .48), (6., .42), (6., 0)], VERDIGRIS)
    # A stencilled droplet split at the front seam.
    for s in (-1, 1):
        points = [(0, 4.76), (.177, 4.48), (.247, 4.31), (.193, 4.15), (.10, 4.08), (0, 4.06)]
        for (a, y), (b, h) in zip(points, points[1:]):
            face = [(0, 4.34, 1.373), (a*s, y, 1.373-a*.132), (b*s, h, 1.373-b*.132)]
            m.tri(*face[::-s], IVORY)
    # Continuous outlet, including a hanging elbow and an open tap.
    sweep(m, [(0, 3.115, 0), (0, 1.19, 0), (0, 1.05, .05), (0, .95, .20),
              (0, .95, 1.15), (0, .90, 1.29), (0, .76, 1.34), (0, .62, 1.34)], .096, COPPER, 10)
    for y in (1.33, 2.29, 2.95):
        sleeve(m, 0, 0, y, .11, .131, IRON, 10)
    sleeve(m, 0, 1.34, .59, .09, .122, BRASS, 10)
    ladder(m, 1.04, 1.619, .31, 2.91)
    for i in range(3):
        m.box((1.04, .31+(.07+.28*i)*2.91, 1.233), (.58, .083, .079), SCALE)
    return m


def flue():
    m = Mesh()
    n = 16
    lathe(m, [(0, 0), (0, .674), (.25, .674), (.41, .53), (1.19, .53),
              (1.54, .404)], SCALE, n)
    sleeve(m, 0, 0, 1.08, .137, .585, IRON, n)
    lathe(m, [(1.53, .404), (5.88, .404)], RUST, n)
    for i, y in enumerate((1.56, 2.55, 3.58, 4.57, 5.77)):
        sleeve(m, 0, 0, y, .113, .45, VERDIGRIS if i%2 else IRON, n)
        if 0 < i < 4:
            rust_runs(m, .404, y-.87, y+.01, n, i+7)
    for y in (4.71, 5.25):
        lathe(m, [(y, .413), (y+.28, .413)], IVORY, n)
        rust_runs(m, .413, y, y+.28, n, 11, .28)
    lathe(m, [(5.83, .405), (5.90, .47), (5.97, .47), (6, .438), (6, .337)], SCALE, n)
    lathe(m, [(6, .337), (5.3, .337), (5.3, 0)], IRON, n)
    # Service pipe climbs the outside and returns underneath the head.
    sweep(m, [(-.32, .68, .18), (-.48, .71, .22), (-.57, .77, .24),
              (-.605, .89, .25), (-.605, 4., .25), (-.56, 4.12, .22),
              (-.44, 4.19, .18), (-.26, 4.19, .15)], .061, BRASS, 8)
    for y in (1.54, 2.57, 3.59):
        m.beam((-.61, y+.04, .26), (-.27, y+.04, .11), .046, .071, IRON)
        sleeve(m, -.605, .25, y, .09, .083, SCALE, 8)
    m.box((0, .757, .509), (.54, .6, .129), IRON, bevel=.035)
    for i in range(6):
        m.box((0, .536+i*.085, .581), (.418, .057, .081), ZINC, tilt=-.38)
    for s in (-1, 1):
        for y in (.495, 1.01):
            bolt(m, .222*s, y, .574, .025, BRASS)
    return m


def pipe():
    m = Mesh()
    # A supply riser and a smaller return follow parallel doglegs.
    for i, (x, y, z, r) in enumerate(((-1.28, .28, .204, .111), (-.94, .057, .135, .057))):
        path = [(x-.18, y, z), (-.51, y, z), (-.416, y+.017, z),
                (-.345, y+.082, z), (.018, y+.641, z), (.092, y+.714, z),
                (.216, y+.74, z), (1.055, y+.74, z), (1.177, y+.767, z),
                (1.263, y+.846, z), (1.295, y+.98, z), (1.295, 2, z)]
        if i:
            # Terminate the small bypass into the wall below the main bend.
            path[1:7] = [(u+.109, v, d) for u, v, d in path[1:7]]
            path = path[:7] + [(.85, y+.74, z), (.921, y+.74, z-.03), (.957, y+.74, 0)]
        sweep(m, path, r, BRASS if i else COPPER, 12, True)
        for u, v in ((x, y), (-.58, y), (.39, y+.74), (.80, y+.74)):
            sweep(m, [(u-.044, v, z), (u+.044, v, z)], r*1.28, SCALE, 10, True)
        for u in (x, .39):
            v = y if u == x else y+.74
            m.box((u, v, .041), (.097, 3.21*r, .082), IRON)
        if not i:
            for v in (1.34, 1.87):
                sleeve(m, 1.295, z, v, .098, .145, IRON)
                m.box((1.295, v+.04, .068), (.405, .117, .136), SCALE)
                for s in (-1, 1):
                    bolt(m, 1.295+s*.161, v+.04, .138, .027)
    # Compression fitting and exposed valve stem.
    x, y = .566, 1.02
    hub(m, x, y, [(.08, 0), (.08, .16), (.14, .184), (.33, .184), (.36, .162),
                  (.36, .066), (.48, .060)], VERDIGRIS)
    hub(m, x, y, [(.345, .141), (.375, .141), (.375, .070)], BRASS)
    ring = [(x+.275*cos(i*tau/24), y+.275*sin(i*tau/24), .47) for i in range(25)]
    sweep(m, ring, .028, RED, 7)
    for i in range(4):
        m.beam((x, y, .472), ring[i*6], .04, .04, RED)
    hub(m, x, y, [(.438, .074), (.51, .074), (.534, .065), (.534, 0)], RED, 10)
    bolt(m, x, y, .534, .04, ZINC)
    # Mechanical dial with a red danger arc and a needle behind a bronze bezel.
    x, y = -.919, .646
    m.profile(x, .204, [(.345, .058), (.494, .058)], IRON, 8)
    hub(m, x, y, [(.129, 0), (.129, .194), (.315, .194), (.343, .17), (.343, 0)], IRON, 20)
    hub(m, x, y, [(.344, .158), (.360, .158), (.36, 0)], IVORY, 20)
    for i in range(11):
        t = -.74 + i*.462
        a, b = cos(t), sin(t)
        m.beam((x+.105*a, y+.105*b, .362), (x+.144*a, y+.144*b, .362),
               .017, .007, RED if i < 3 else IRON)
    m.beam((x-.031, y-.039, .371), (x+.08, y+.097, .371), .018, .014, RED)
    bolt(m, x, y, .371, .022, BRASS)
    return m


def gear(m, x, y, teeth, angle, z, part):
    """Open-spoked casting with a continuous toothed rim and machined face."""
    r = .047*teeth
    inside = r-.18
    rear = z-.15

    def point(radius, a, depth):
        return x+cos(a)*radius, y+sin(a)*radius, depth

    outline = []
    for i in range(teeth):
        for f, delta in ((-.315, -.071), (-.155, .064), (.155, .064), (.315, -.071)):
            a = angle+(i+f)*tau/teeth
            outline.append((a, r+delta))
    for i, (a, ra) in enumerate(outline):
        b, rb = outline[i-1]
        m.quad(point(rb, b, rear), point(ra, a, rear), point(ra, a, z),
               point(rb, b, z), SCALE)
        m.quad(point(inside, b, z), point(rb, b, z), point(ra, a, z),
               point(inside, a, z), COPPER if i in (5, 21, 34) else part)
        m.quad(point(inside, a, rear), point(ra, a, rear), point(rb, b, rear),
               point(inside, b, rear), SCALE)
        m.quad(point(inside, b, rear), point(inside, b, z), point(inside, a, z),
               point(inside, a, rear), SCALE)
    for i in range(5):
        a = angle+i*tau/5
        m.beam((x, y, z-.09), point(inside+.043, a, z-.09), .17*r, .105, part)
        bolt(m, *point(inside+.045, a, z), .026, IRON)
    hub(m, x, y, [(.087, r*.36), (z, r*.36), (z+.027, r*.31), (z+.027, 0)], SCALE)
    hub(m, x, y, [(z+.016, r*.245), (z+.073, r*.245), (z+.073, 0)], IRON, 12)
    bolt(m, x, y, z+.073, r*.185, ZINC)


def cog():
    m = Mesh()
    # Interleaved backing plates, punched corner patches and a dark flywheel well.
    m.box((0, 0, .044), (2.73, 3., .088), VERDIGRIS, bevel=.027)
    m.box((0, .024, .057), (3., 2.61, .114), SCALE, bevel=.038)
    m.box((0, 0, .099), (2.74, 2.82, .083), IRON, bevel=.029)
    for s in (-1, 1):
        m.box((s*1.348, 0, .134), (.17, 2.36, .095), VERDIGRIS)
        for j in (-1, 1):
            m.box((s*1.20, j*1.216, .163), (.72, .264, .083), RUST,
                  roll=-s*j*.75, bevel=.023)
            for u in (-.2, .2):
                bolt(m, s*(1.20+u*.73), j*(1.216-u*.68), .206, .049)
        for y in (-.791, -.394, 0, .394, .791):
            bolt(m, 1.354*s, y, .181, .033, BRASS)
    x, y, phase = -.37, .336, .067
    gear(m, x, y, 15, phase, .36, BRASS)
    for a, enamel in ((-.078, ZINC), (-1.21, COPPER)):
        # At the pitch contact a crest on one gear meets a trough on the other.
        opposition = a+pi-(pi-15*(a-phase))/10
        pitch = .047*(15+10)
        gear(m, x+pitch*cos(a), y+pitch*sin(a), 10, opposition, .353, enamel)
    # Painted hazard bars in the corners left exposed by the pinions.
    for j in range(4):
        x = .20+j*.196
        m.quad((x, 1.10, .145), (x+.102, 1.10, .145), (x+.240, 1.324, .145),
               (x+.138, 1.324, .145), OCHRE)
        m.quad((-x-.31, -1.27, .145), (-x-.21, -1.27, .145), (-x-.072, -1.046, .145),
               (-x-.172, -1.046, .145), OCHRE)
    return m


def mast():
    m = Mesh()
    # A weighted roof sled keeps the feed horn clear of the two guy wires.
    for s in (-1, 1):
        m.box((0, .069, s*.403), (2, .138, .165), SCALE, bevel=.019)
        m.box((s*.681, .149, 0), (.134, .119, .928), IRON)
        m.beam((s*.86, .122, -.377), (.326, 2.579, -.136), .019, .019, ZINC)
    m.box((0, .16, -.144), (1.661, .103, .14), IRON)
    lathe(m, [(.206, .137), (.37, .137), (.417, .06), (2.65, .06),
              (2.694, .037), (3.637, .037), (3.687, .019), (3.972, .019)], ZINC, 10, .326, -.14)
    for y in (.585, 1.62, 2.51):
        sleeve(m, .326, -.14, y, .12, .079, RUST, 10)
    lathe(m, [(3.822, .028), (3.847, .061), (3.96, .061), (4., .038), (4., 0)],
          59, 10, .326, -.14)
    # Rooftop Yagi aerial with a folded loop, reflectors and director rods.
    m.box((.19, 2.85, -.14), (1.593, .048, .044), IRON)
    for i in range(7):
        x = -.534+i*.239
        m.box((x, 2.881, -.14), (.025, .027, .683-.059*i), ZINC)
        m.box((x, 2.851, -.14), (.054, .066, .067), BRASS)
    sweep(m, [(-.291, 2.87, -.431), (-.291, 2.986, -.431),
              (-.291, 2.986, .151), (-.291, 2.87, .151)], .013, COPPER)
    m.box((.355, 3.394, -.14), (1.088, .044, .048), RUST)
    for i in range(5):
        m.box((-.148+i*.24, 3.425, -.14), (.024, .025, .431-.053*i), IRON)
    m.box((.204, 1.41, -.14), (.436, .294, .197), SCALE, bevel=.026)
    m.beam((.326, .634, -.14), (-.258, 1.351, -.133), .095, .093, IRON)
    m.beam((.326, 1.68, -.14), (-.308, 1.399, -.136), .081, .093, IRON)
    sweep(m, [(-.306, 1.35, -.13), (-.139, .873, -.12), (.055, .747, -.13),
              (.197, .818, -.129), (.261, 1.182, -.13), (.24, 2.827, -.14)], .016, IRON)

    # Tilt the reflector upwards while keeping its receiver on the focal axis.
    az, el = -.31, .402

    def dish(r, a, depth):
        u, v = r*cos(a), r*sin(a)
        w = depth*cos(el)-v*sin(el)
        return (-.285+u*cos(az)+w*sin(az), 1.447+v*cos(el)+depth*sin(el),
                -.073-u*sin(az)+w*cos(az))

    n = 24
    for i in range(n):
        a, b = i*tau/n, (i+1)*tau/n
        m.tri(dish(0, a, 0), dish(.195, a, .457*.195**2), dish(.195, b, .457*.195**2), ZINC)
        for r, h, part in ((.195, .379, IVORY), (.379, .564, IVORY), (.564, .662, IVORY),
                           (.662, .716, COPPER)):
            m.quad(dish(r, a, .457*r*r), dish(h, a, .457*h*h),
                   dish(h, b, .457*h*h), dish(r, b, .457*r*r), SCALE if i == 15 else part)
        m.quad(dish(.716, a, .234), dish(.716, a, .181), dish(.716, b, .181),
               dish(.716, b, .234), RUST)
        if i%8 == 2:
            m.beam(dish(.624, a, .18), dish(0, 0, .68), .024, .024, IRON)
        if not i%3:
            m.beam(dish(0, 0, -.05), dish(.703, a, .199), .034, .034, SCALE)
    sweep(m, [dish(0, 0, depth) for depth in (.514, .632, .664, .753)],
          [.096, .057, .069, .064], BRASS, 12, True)
    return m


def windmill():
    m = Mesh()
    # Four battered tower legs, flat bar bracing, anchor shoes and a pump rod.
    def frame(y, u, v):
        half = 1.175-.126*y
        return u*half, y, v*half

    levels = (.41, 2.577, 4.335, 5.67, 6.77, 7.647)
    for s in (-1, 1):
        for end in (-1, 1):
            m.box(frame(.126, s, end), (.279, .252, .279), SCALE, bevel=.026)
            m.beam(frame(.212, s, end), frame(7.721, s, end), .102, .097, VERDIGRIS)
        for i, y in enumerate(levels):
            m.beam(frame(y, s, -1), frame(y, s, 1), .065, .078, IRON)
            m.beam(frame(y, -1, s), frame(y, 1, s), .064, .082, SCALE)
            if not i:
                continue
            for k in (-1, 1):
                m.beam(frame(levels[i-1], s, k), frame(y, s, -k), .041, .052, ZINC)
                m.beam(frame(levels[i-1], k, s), frame(y, -k, s), .046, .04, VERDIGRIS)
    lathe(m, [(0, .291), (.38, .291), (.51, .165), (1.13, .165), (1.20, .049),
              (7.90, .049)], SCALE, 10)
    sleeve(m, 0, 0, .861, .088, .193, BRASS)
    m.box((0, 6.829, 0), (1.49, .119, 1.011), 6)
    for s in (-1, 1):
        m.beam((s*.443, 6.12, 0), (s*.718, 6.814, 0), .078, .074, IRON)
        m.box((s*.67, 7.195, -.432), (.052, .734, .052), SCALE)
    m.box((0, 7.542, -.432), (1.373, .066, .066), IRON)
    m.box((0, 7.805, 0), (.602, .39, .56), VERDIGRIS, bevel=.069)

    # Pivot, oil box and a riveted tail vane angled away from the wheel.
    hub(m, 0, 8, [(-.368, 0), (-.368, .202), (.664, .202)], IRON)
    for s in (-1, 1):
        m.beam((0, 8+s*.053, -.10), (1.908, 8+s*.287, -1.069), .082, .067, SCALE)
    for u, v, part in ((.94, 1.415, IVORY), (1.415, 1.812, RUST), (1.812, 1.946, IVORY)):
        def tail(t, sign):
            return t, 8+sign*(.324*t-.176), -.10-.508*t
        m.quad(tail(u, -1), tail(v, -1), tail(v, 1), tail(u, 1), part)

    # Thin radial wire hoops are set behind the rolled sheet blades.
    for radius in (.716, 1.649):
        hub(m, 0, 8, [(.523, radius-.022), (.523, radius+.022), (.567, radius+.022),
                      (.567, radius-.022), (.523, radius-.022)], IRON, 36)
    for i in range(18):
        angle = (i+.29)*tau/18
        alloy = (IVORY, ZINC, ZINC, RUST, ZINC, ZINC)[i%6]

        def blade(r, side):
            # Pitch increases toward the hub. An axial crease catches the sunlight.
            a = angle+side*(.101+.025*r)
            z = .666+.081*side+.033*(1-abs(side))
            return r*cos(a), 8+r*sin(a), z

        if not i%3:
            m.beam((0, 8, .543), blade(1.658, -1), .047, .061, SCALE)
        tip = 1.907 if i == 13 else 1.979
        for r, h, part in ((.619, 1.64, alloy), (1.64, 1.775, RUST), (1.775, tip, alloy)):
            for a, b in ((-1, 0), (0, 1)):
                m.quad(blade(r, a), blade(h, a), blade(h, b), blade(r, b), part)
        m.beam(blade(.678, -1), blade(tip, -1), .022, .021, SCALE)
        m.beam(blade(.71, -1), blade(.71, 0), .036, .037, IRON)
    hub(m, 0, 8, [(.541, .329), (.682, .329), (.701, .279), (.701, 0)], RUST, 18)
    hub(m, 0, 8, [(.69, .183), (.788, .152), (.83, 0)], BRASS)
    for i in range(6):
        t = i*tau/6
        bolt(m, .244*cos(t), 8+.244*sin(t), .70)
    return m


def pieces():
    for key, label, make in (
        ("silo", "Riveted Grain Silo", silo),
        ("cistern", "Trestle Water Tank", cistern),
        ("flue", "Kiln Smokestack", flue),
        ("pipe", "Boiler Bypass", pipe),
        ("cog", "Gate Gearbox", cog),
        ("mast", "Dish and Antenna", mast),
        ("windmill", "Prairie Windpump", windmill),
    ):
        yield key, label, "architecture", make()
