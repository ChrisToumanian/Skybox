"""Salvaged wall bays. Y up, street toward +Z, dimensions in metres.

Only native Skybox surface IDs are used. Wear, paint loss, metal folds
and the aperture of each wire diamond are part of the portable mesh.
"""
from math import cos, pi, sin, tau
from random import Random

from venice_mesh import Mesh


def stud(m, x, y, z, r=.019, part=7, lift=.007):
    """Raised six-sided carriage bolt, alternating facets catch the sun."""
    rim = [(x+r*cos(i*pi/3), y+r*sin(i*pi/3), z) for i in range(6)]
    for i in range(6):
        m.tri(rim[i-1], rim[i], (x, y, z+lift), part)


def flake(m, at, part, rng):
    """Tapered swath of broken paint in a local unit square."""
    # Irregular sides, with two short returns that follow the wood grain.
    prev = None
    for v, inset in [(0, .19), (.24, .03), (.43, .095), (.54, .02), (.91, .06), (1, .21)]:
        left = at(inset+rng.uniform(0, .12), v)
        right = at(1-inset-rng.uniform(0, .14), v)
        if prev:
            m.quad(*prev, right, left, part)
        prev = left, right


def repaint(m, face, repairs, a, b, lo, hi, rng):
    """Keep broad brush marks continuous over laps and broken at worn edges."""
    for left, right, bottom, top, part in repairs:
        x0, x1 = max(left, a), min(right, b)
        y0, y1 = max(bottom, lo), min(top, hi)
        if x1-x0 < .02 or y1-y0 < .02:
            continue
        # The brush runs down the wall. Round off the ends only on the
        # first and last course that the brush touched.
        prev = None
        for v in (0., .08, .41, .47, .88, 1.):
            y = y0+(y1-y0)*v
            taper = .16*max(0., 1.-min(top-y, y-bottom)*17.)
            l = x0+(x1-x0)*(taper+rng.uniform(.012, .086))
            r = x1-(x1-x0)*(taper+rng.uniform(.015, .113))
            edge = face(l, y, .003), face(r, y, .003)
            if prev:
                m.quad(*prev, edge[1], edge[0], part)
            prev = edge
        h = y1-y0
        x = x0+.066*(x1-x0)
        m.tri(face(x, y0, .004), face(x+.012, y0+h*.84, .004),
              face(x-.005, y0+h*.76, .004), part)


def clapboards(red=False, opening=False):
    """Lapped timber with staggered butt joints, nail heads and old paint."""
    m = Mesh()
    rng = Random(411 if red else 27 if opening else 932)
    # Brush repairs cross several boards. Clip their paint at each plank's
    # rebate, preserving the lip that casts a shadow on the next course.
    repairs = [(-1.29, -.68, .43, .86, 4), (.41, .72, .21, .72, 21),
               (.17, 1.26, 1.42, 1.92, 4), (-.82, -.53, 1.52, 2.65, 28),
               (-.41, .20, 2.04, 2.48, 21), (.66, 1.04, 2.44, 2.75, 28)]
    colours = (33, 9, 33, 4, 33, 21, 33, 33, 9, 33, 33, 33, 27, 33) if red else (
        25, 23, 40, 1, 40, 40, 1, 40, 40, 1, 40, 40, 1, 25)
    # Side pieces under the sash rest behind the jambs. Every panel has
    # rear studs, two end caps and a dark tongue behind the narrow seams.
    for x in (-1.419, 1.419):
        m.box((x, 1.5, -.068), (.126, 3, .064), 6)
    for y in (.051, 2.949):
        m.box((0, y, .025), (3, .102, .138), 9 if red else 6)
        m.box((0, y+.037, .096), (2.99, .014, .008), 10)
    heights = [.09, .32, .52, .74, .97, 1.15, 1.35, 1.56, 1.76,
               1.97, 2.18, 2.39, 2.57, 2.75, 2.91]
    for i, colour in enumerate(colours):
        lo, hi = heights[i], heights[i+1]
        z = rng.uniform(.042, .055)
        if opening and .97 <= lo < 2.39:
            sections = [(-1.5, -.80), (.80, 1.5)]
        elif i in (1, 3, 6, 10, 12):
            cut = rng.choice((-1, 1))*rng.uniform(.24, .86)
            sections = [(-1.5, cut-.002), (cut+.002, 1.5)]
            m.box((cut, (lo+hi)/2, -.021), (.033, hi-lo, .029), 15)
        else:
            sections = [(-1.5, 1.5)]
        for a, b in sections:
            # A raked face and a darker underside make each lap readable
            # without outlining the whole panel with a separate strip.
            def face(x, y, offset=0):
                return x, y, z-.08*(y-lo)+offset

            p, q, r, s = face(a, lo), face(b, lo), face(b, hi), face(a, hi)
            rear = [(x, y, -.044) for x, y, _ in (p, q, r, s)]
            m.quad(p, q, r, s, colour)
            m.quad(*reversed(rear), (6, 10, 6, 9)[i % 4],
                   uv=[(x+.77*i, y) for x, y, _ in reversed(rear)])
            front = (p, q, r, s)
            for j, edge in enumerate((9, 15, 6, 6)):
                m.quad(rear[j-1], rear[j], front[j], front[j-1], edge)
            for x in (a+.056, b-.056):
                stud(m, *face(x, lo+.061, .001), .012, 27 if red else 6, .003)
            if red:
                repaint(m, face, repairs, a, b, lo, hi, rng)
            # Split fibres, chalky strokes and small patches of bare grain.
            for t in range(4 if b-a > 1.2 else 2):
                length = min((b-a)*.56, rng.uniform(.07, .67))
                x = rng.uniform(a+.009, b-length-.009)
                h = rng.uniform(.008, .068 if not t else .026)
                y = rng.uniform(lo+.008, hi-h-.006)
                material = rng.choice((27, 9, 6, 33) if red else (25, 23, 10, 1))
                def mark(u, v):
                    return face(x+u*length, y+v*h, .005+.0005*t)
                if not t:
                    flake(m, mark, material, rng)
                else:
                    m.tri(mark(0, .17), mark(1, .42), mark(.22, 1), material)
    if opening:
        sash(m)
    return m


def sash(m):
    """A recessed mill window with two sliding frames and a brass latch."""
    for side in (-1, 1):
        x = side*.793
        m.box((x, 1.68, -.006), (.121, 1.505, .161), 9)
        m.box((x, 1.68, .074), (.103, 1.505, .029), 23)
        m.box((side*.727, 1.68, .045), (.035, 1.364, .04), 6)
        for y in (1.18, 2.16):
            stud(m, x, y, .089, .013, 7)
    for y in (.989, 2.377):
        m.box((0, y, -.006), (1.807, .118, .18), 6)
        m.box((0, y+.022, .081), (1.823, .06, .038), 23)
    for low, high, z in ((1.043, 1.70, -.024), (1.664, 2.32, .021)):
        corners = [(-.72, low, z), (.72, low, z), (.72, high, z), (-.72, high, z)]
        m.quad(*corners, 0, uv=[(x, y) for x, y, _ in corners])
        for x in (-.699, -.35, 0., .35, .699):
            m.box((x, (low+high)/2, z), (.034, high-low, .041), 10)
        for y in (low+.018, (low+high)/2, high-.018):
            m.box((0, y, z), (1.425, .041, .043), 6)
    m.box((0, 1.668, -.052), (.137, .048, .021), 7)
    m.box((.027, 1.70, -.069), (.099, .024, .019), 11, roll=.34)


def braced():
    m = Mesh()
    rng = Random(875)
    for i in range(12):
        x = (i-5.5)*.25
        front = rng.uniform(-.021, -.008)
        m.box((x, 1.5, (front-.1)/2), (.25, 3., front+.1), (9, 6, 9, 27, 6)[i % 5])
        for j in range(3):
            y = rng.uniform(.18, 2.24)
            u = x+rng.uniform(-.085, .076)
            m.tri((u, y, front+.003), (u+.018, y+.096, front+.003),
                  (u+.011, y+rng.uniform(.17, .53), front+.003), 10 if j else 15)
    for side in (-1, 1):
        x = 1.415*side
        m.box((x, 1.5, .033), (.17, 3, .114), 6)
        m.box((0, 1.5+x, .033), (2.665, .17, .114), 10)
        for s in (-1, 1):
            y = 1.5+s*1.415
            m.box((1.332*side, y, .09), (.302, .119, .009), 7)
            for u in (.102, -.102):
                stud(m, 1.332*side+u, y, .0945, .026, 45, .0055)
    m.beam((-1.34, .16, .025), (1.34, 2.84, .025), .167, .089, 10, .009)
    for s in (-1, 1):
        m.beam((s*1.34, 1.5-s*1.34, .025), (s*.061, 1.5-s*.061, .025),
               .168, .088, 6, .008)
    m.box((0, 1.5, .077), (.274, .274, .023), 33, roll=pi/4)
    for x, y in ((0, .118), (.118, 0), (0, -.118), (-.118, 0)):
        stud(m, x, 1.5+y, .089, .022, 7)
    return m


def iron():
    """Three sheets with continuous UVs around the rolled corrugations."""
    m = Mesh()
    rng = Random(29)
    # Rear rails and a folded, rust-stained edge on each cut end.
    for y in (.12, 1.5, 2.88):
        m.box((0, y, -.071), (3, .108, .058), 33)
    for side in (-1, 1):
        m.box((1.482*side, 1.5, .018), (.036, 3., .116), 4)
        m.box((0, 1.5+side*1.48, .017), (2.985, .04, .122), 9)
    for sheet in range(3):
        base = -1.5+sheet
        def fold(i):
            return base+i/36, .01+.027*cos(i*tau/6)
        for k in range(36):
            a, za = fold(k)
            b, zb = fold(k+1)
            def skin(u, y, depth=0):
                return a+u*(b-a), y, za+u*(zb-za)+depth
            coords = [(a, 0), (b, 0), (b, 3), (a, 3)]
            m.quad(skin(0, .02), skin(1, .02), skin(1, 2.98), skin(0, 2.98),
                   45 if sheet != 2 else 5, uv=coords)
            m.quad(skin(0, 2.98, -.026), skin(1, 2.98, -.026),
                   skin(1, .02, -.026), skin(0, .02, -.026), 45, uv=coords[::-1])
            # Rust pools at the bottom of the low channels. Use triangular
            # runoffs along the ridges to break up the silhouette of the hem.
            peak = .35 if k % 6 in (2, 3) else .125
            if rng.random() < .68:
                m.quad(skin(0, .04, .003), skin(1, .04, .003),
                       skin(1, rng.uniform(.065, peak), .003),
                       skin(0, rng.uniform(.065, peak), .003), rng.choice((33, 4, 9)))
            if rng.random() < .27:
                u = rng.uniform(.11, .87)
                y = rng.choice((1.5, 2.88, 2.96))
                m.tri(skin(u, y-rng.uniform(.13, .64), .003),
                      skin(.91, y, .003), skin(.06, y, .003), 4 if k % 3 else 9)
        # Pressed overlap at the edge of each sheet, not a floating divider.
        if sheet:
            m.box((base, 1.5, .042), (.041, 2.946, .024), 33)
        for y in (.12, 1.5, 2.88):
            for j in (1, 4):
                x = base+j/6
                stud(m, x, y, .038, .033, 33)
                stud(m, x, y, .045, .016, 7)
    # Patch bar holds the buckled lower part of the centre sheet in place.
    m.box((-.07, .44, .064), (1.077, .096, .061), 9, roll=.048)
    for x in (-.52, .375):
        stud(m, x, .44+.048*(x+.07), .095, .021, 11, .005)
    return m


def armor():
    """Assembled plate with clipped corners, riveted gussets and oxide."""
    m = Mesh()
    rng = Random(644)
    m.box((0, 1.5, -.034), (3, 3, .088), 7)
    for x in (-1.434, -.47, .503, 1.434):
        m.box((x, 1.5, -.085), (.102, 3., .03), 33)
    seams = ((0., .77, 1.96, 3.), (0., 1.09, 2.39, 3.), (0., .85, 1.76, 3.))
    for i, (left, right) in enumerate(((-1.5, -.52), (-.52, .57), (.57, 1.5))):
        x0, x1 = left+.007, right-.007
        for j in range(3):
            y0, y1 = seams[i][j]+.007, seams[i][j+1]-.007
            z = rng.uniform(.041, .062)
            finish = ((5, 31, 5), (33, 5, 45), (5, 4, 5))[i][j]
            cut = rng.uniform(.032, .118)
            rim = [(x0, y0+cut), (x0+cut, y0), (x1, y0),
                   (x1, y1-cut), (x1-cut, y1), (x0, y1)]
            for t, pt in enumerate(rim):
                a, b = rim[t-1], pt
                m.quad((*a, .004), (*b, .004), (*b, z), (*a, z), 9)
                if t >= 2:
                    xy = (rim[0], a, b)
                    m.tri(*[(*q, z) for q in xy], finish, uv=xy)
            for x in (x0+.103, x1-.103):
                for y in (y0+.104, y1-.104):
                    stud(m, x, y, z, .034, 7, .013)
                y = y1-.104
                h = rng.uniform(.09, y1-y0-.33)
                w = rng.uniform(.034, .096)
                prev = None
                for v, extent in ((1., .02), (.43, .22), (.34, .13), (.19, .37), (0., .49)):
                    width = w*extent
                    dx = rng.uniform(-.012, .012)
                    edge = (x+dx-width, y-h*v, z+.004), (x+dx+width, y-h*v, z+.004)
                    if prev:
                        m.quad(*prev, edge[1], edge[0], 9)
                    prev = edge
                m.tri((x+.016, y-h*.58, z+.005), (x+.026, y-.019, z+.005),
                      (x+.01, y-.025, z+.005), 4)
            x = rng.uniform(x0+.19, x1-.48)
            w = rng.uniform(.102, .315)
            h = rng.uniform(.062, .229)
            flake(m, lambda u, v: (x+u*w, y0+h*v, z+.003), rng.choice((4, 33, 9)), rng)
    for x, y, angle in ((-.52, .48, -.098), (.57, 2.32, .035), (-.52, 1.86, .16)):
        m.box((x, y, .065), (.411, .178, .046), 33, roll=angle)
        for s in (-1, 1):
            stud(m, x+s*.144, y+s*.144*sin(angle), .088, .029, 11, .012)
    return m


def barn_door():
    """Two outward swinging half-width leaves sharing the stock door pivots."""
    m = Mesh()
    m.box((0, .025, 0), (1.8, .05, .32), 7)
    m.box((0, 2.385, 0), (1.8, .19, .284), 9, bevel=.009)
    m.box((0, 2.423, .14), (1.8, .114, .04), 4)
    m.box((0, 2.463, .154), (1.8, .018, .012), 11)
    for s in (-1, 1):
        m.box((s*.81, 1.17, 0), (.18, 2.24, .26), 6, bevel=.012)
        m.box((s*.866, 1.17, .131), (.052, 2.24, .042), 33)
        m.box((s*.726, 1.17, -.072), (.046, 2.24, .042), 27)
        for y in (.245, 1.655, 2.368):
            stud(m, .791*s, y, .13 if y < 2.29 else .144, .031, 7)
        # The entire assembly below shares a hinge tag, including both
        # handles, the brace, steel straps and the contacting lock plate.
        start = len(m.faces)
        x = s*.36
        m.box((x, 1.17, -.017), (.711, 2.228, .042), 9)
        for i in range(5):
            u = x+(i-2)*.142
            m.box((u, 1.17, .022), (.139, 2.222, .043), (33, 4, 33, 9, 33)[i])
            for y in (.118, 2.214):
                stud(m, u, y, .044, .012, 7)
        m.beam((s*.649, .317, .061), (s*.082, 1.972, .061), .118, .044, 6, .006)
        m.beam((s*.649, .29, -.056), (s*.082, 2.008, -.056), .113, .041, 6)
        for y in (.226, 2.07):
            m.box((x, y, .057), (.71, .16, .067), 10)
            m.box((s*.46, y, .095), (.51, .079, .021), 7)
            m.box((s*.204, y, .096), (.09, .09, .022), 7, roll=pi/4)
            for u in (.201, .415, .647):
                stud(m, s*u, y, .107, .019, 11)
            m.profile(s*.72, .04, [(y-.089, 0), (y-.089, .035),
                                   (y+.089, .035), (y+.089, 0)], 7, 8)
            m.box((s*.694, y, .074), (.047, .066, .062), 7)
        for d in (-1, 1):
            u = s*.084
            m.box((u, 1.139, d*.058), (.132, .39, .047), 7, bevel=.011)
            for y in (1.03, 1.25):
                m.box((u, y, d*.104), (.032, .039, .051), 11)
            m.box((u, 1.14, d*.132), (.035, .263, .04), 11, bevel=.006)
        if s < 0:
            m.box((-.008, 1.17, -.051), (.042, 2.216, .026), 6)
        for face, _ in m.faces[start:]:
            m.hinges[face] = 251 if s < 0 else 252
    return m


def chain_link():
    """Diagonal wire strands, compression sleeves and an angled barbed crown."""
    m = Mesh()
    # The lattice uses fully extruded wires. Two depths allow each weave
    # to touch its opposite without coincident faces where the wires cross.
    for side in (-1, 1):
        x = side*1.452
        m.profile(x, 0, [(0, .043), (2.284, .043), (2.305, .035), (2.32, 0)], 45, 10)
        m.beam((x, 2.253, 0), (x, 2.577, .206), .057, .057, 45)
        for y in (.082, 1.187, 2.232):
            m.profile(x, 0, [(y-.036, .042), (y-.036, .048),
                             (y+.036, .048), (y+.036, .042)], 33, 8)
            stud(m, x, y, .046, .013, 7)
        m.box((1.392*side, 1.156, 0), (.023, 2.186, .036), 7)
    for y in (.082, 2.232):
        m.box((0, y, 0), (2.907, .052, .052), 45)
    pitch = .174
    for direction in (-1, 1):
        z = .0055*direction
        for i in range(-12, 19):
            x0 = i*pitch-1.392
            lo, hi = max(x0, -1.392), min(1.392, x0+2.15)
            if hi > lo:
                m.beam((lo*direction, .082+lo-x0, z), (hi*direction, .082+hi-x0, z),
                       .013, .011, 7 if direction < 0 else 33)
    for row in range(3):
        y, z = 2.35+.113*row, .062+.072*row
        m.box((0, y, z), (2.932, .012, .012), 7)
        for j in range(8):
            x = -.018+row*.041-1.29+j*.36
            for s in (-1, 1):
                m.tri((x-.026, y, z+.006), (x+.026, y, z+.006),
                      (x+.042*s, y+.024*s, z+.009*s), 33)
    return m


def pieces():
    yield 'red', 'Oxide Clapboard', 'architecture', clapboards(red=True)
    yield 'pine', 'Limewashed Pine', 'architecture', clapboards()
    yield 'braced', 'Cross Braced Timber', 'architecture', braced()
    yield 'iron', 'Corrugated Iron', 'architecture', iron()
    yield 'armor', 'Riveted Patchwork', 'architecture', armor()
    yield 'window', 'Mill Sash Wall', 'architecture', clapboards(opening=True)
    yield 'door', 'Salvage Barn Doors', 'door', barn_door()
    yield 'fence', 'Barbed Chain Link', 'architecture', chain_link()
