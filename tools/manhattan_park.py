"""Mature park trees in metres. A solid crown carries sparse broadleaf sprays."""
from math import cos, hypot, sin, tau
from random import Random

from venice_mesh import Mesh, cross, sub, unit


def add(a, b):
    return tuple(x+y for x, y in zip(a, b))


def mul(v, s):
    return tuple(x*s for x in v)


def mix(a, b, t):
    return add(a, mul(sub(b, a), t))


def stem(m, path, radii, count, phase):
    """A flared root, trunk or tapered limb. Both ends terminate inside solid masses."""
    length = 0.
    side = (1, 0, 0)
    for j, (p, radius) in enumerate(zip(path, radii)):
        tangent = unit(sub(path[min(j+1, len(path)-1)], path[max(j-1, 0)]))
        # Transport the radial basis along the sweep to avoid twisting at bends.
        front = unit(cross(side, tangent))
        side = cross(tangent, front)
        ring = []
        for i in range(count):
            angle = phase + i*tau/count
            radial = add(mul(side, cos(angle)), mul(front, sin(angle)))
            flare = 1 + (.29 if not j and count == 6 else .048)*cos(3*angle)
            point = add(p, mul(radial, radius*flare))
            if not j and count == 6:
                point = (point[0], 0., point[2])
            m.normals[point] = unit(add(radial, mul(tangent, .16 if not j else .047)))
            ring.append(point)
        if j:
            end = length + hypot(*sub(p, path[j-1]))
            for i in range(count):
                u = i*tau*radii[1]/count
                v = (i+1)*tau*radii[1]/count
                m.quad(previous[i-1], ring[i-1], ring[i], previous[i], 57,
                       uv=((u, length), (u, end), (v, end), (v, length)))
            length = end
        previous = ring


def crown(m, boughs, rng):
    """Broad asymmetric masses with a broken fringe along the exposed edges."""
    for bough in boughs:
        center, width, finish, primary = bough
        # Give each branch a single continuous envelope. Its crown spreads
        # across the branch, rising near the trunk and dipping at the tip.
        outward = unit((center[0], 0., center[2]))
        phase, lobes = rng.uniform(0, tau), rng.uniform(0, tau)
        seed = rng.uniform(.23, .86)
        radii = (width[0]*rng.uniform(.91, 1.08),
                 width[1]*rng.uniform(.76, .99) if primary else width[1]*rng.uniform(.61, .84),
                 width[2]*rng.uniform(.94, 1.10))
        dip = rng.uniform(.04, .27) if primary else rng.uniform(.14, .39)
        lean = (rng.uniform(-.25, .25), 0., rng.uniform(-.25, .25))
        uv, exposed = {}, []

        def point(angle, height):
            radius = (1.-height*height)**.5
            x, z = radius*cos(angle), radius*sin(angle)
            # Vary the edge at several scales without hardening its normals.
            reach = x*outward[0] + z*outward[2]
            rim = (1. + .078*radius*sin(3*angle+lobes+height) +
                   .052*radius*sin(5*angle-phase-height*1.61) + rng.uniform(-.044, .044))
            y = height - dip*reach + .11*radius*sin(2*angle-lobes)
            off = add((x, y, z), mul(lean, height))
            p = add(center, tuple(v*r*rim for v, r in zip(off, radii)))
            n = unit(tuple(v/r for v, r in zip((x, height, z), radii)))
            outer = unit((p[0], (p[1]-6)*.76, p[2]))
            # Tilt the outer leaf normals towards skylight, including the
            # lower skirt where a closed sphere would turn nearly black.
            m.normals[p] = unit(add(mix(n, outer, .26), (0., .21, 0.)))
            cover = 0.
            for other in boughs:
                if other is bough:
                    continue
                gap = sub(p, other[0])
                d = hypot(*(v/r for v, r in zip(gap, other[1])))
                cover += max(0., 1.23-d)*(.225 if gap[1] < 0 else .108)
            light = .938 + .086*height + .024*(p[1]-6) - cover
            uv[p] = (max(.64, min(1.11, light)), seed)
            # Spend detail on the skyline and underside instead of filling
            # invisible pockets where branches meet.
            score = .16*reach + rng.uniform(0., .36) - cover*1.9
            exposed.append((score, p, n))
            return p

        def tri(a, b, c):
            m.tri(a, b, c, finish, uv=(uv[a], uv[b], uv[c]))

        bottom = point(phase, -1.)
        top = point(phase, 1.)
        sides = 9 if primary else 6
        bands = (-.79, -.32, .26, .775) if primary else (-.687, .0, .709)
        for j, h in enumerate(bands):
            ring = []
            for i in range(sides):
                angle = phase + (i+j*.5+rng.uniform(-.09, .09))*tau/sides
                ring.append(point(angle, h+rng.uniform(-.101, .101)))
            for i in range(sides):
                if j:
                    tri(prev[i-1], ring[i-1], prev[i])
                    tri(prev[i], ring[i-1], ring[i])
                else:
                    tri(bottom, ring[i-1], ring[i])
            prev = ring
        for i in range(sides):
            tri(top, ring[i], ring[i-1])

        # Overlap broad, tilted sprays on the exposed surfaces. Alternate
        # with finer hanging fronds to break up the contour from below.
        # Keep separate random streams so detail doesn't move the skeleton.
        # U in [-2,-1] selects the native broadleaf atlas in city.glsl.
        brush = Random(seed)
        samples = sorted(exposed, reverse=True)[:26 if primary else 13]
        for j, (_, root, normal) in enumerate(samples*2):
            fine = j>=len(samples)
            length = brush.uniform(.76,1.17) if fine else brush.uniform(1.15,1.63)
            side = unit(cross(normal, (cos(phase), brush.uniform(-1., 1.), sin(phase))))
            sweep = cross(normal, side)
            drop = -.46 if fine else .11
            direction = unit(add(add(mul(normal, brush.uniform(.61,1.14)), sweep), (0,drop,0)))
            base = sub(sub(root, mul(direction, length*.29)), mul(normal, .072))
            quad = []
            for s, t in ((-1, 0), (1, 0), (1, 1), (-1, 1)):
                across = mul(side, s*(.31+.164*t))
                bow = add(mul(normal, .105*s*t), (0,-.08*t,0))
                p = add(base, mul(add(add(across, bow), mul(direction, t)), length))
                m.normals[p] = unit(add(m.normals[root], add(mul(across, .58), mul(sweep, .32*t-.14))))
                quad.append(p)
            m.quad(*quad, finish, uv=((-2., 0.), (-1., 0.), (-1., 1.), (-2., 1.)))
            phase += 2.39996
        # Keep the same populations and bounds for old saves. Regenerating
        # a nearby tree must never move the stems or their collision hull.
        for _ in range(11 if primary else 5):
            rng.random(); rng.random(); rng.random()


def tree(seed, trunk, leader, shoulders, spread, rise):
    m = Mesh()
    rng = Random(seed)
    path = [a[:3] for a in trunk] + [leader[0]]
    stem(m, path, [a[3] for a in trunk]+[.068], 6, .17)
    boughs = [(*leader, True)]
    # Five primary scaffolds. Each supports a broad crown and its own
    # secondary spray, with a smaller bough for the exposed underside.
    for i, (x, y, z, breadth, part, turn, height, accent) in enumerate(shoulders):
        tip = (x, y, z)
        start = mix(path[2], path[3], (.03, .48, .24, .87, .71)[i])
        bend = mix(start, tip, spread)
        sweep = (.18, -.12, .1, -.23, .12)[i]
        elbow = add(bend, (z*sweep, rise + (.23, -.52, .16, -.53, -.1)[i], -x*sweep))
        stem(m, [start, elbow, tip], [.174, .106, .044], 4, .69*i)
        boughs.append((tip, mul(breadth, 1.02), part, True))
        radius = (3.04, 3.11, 3.34, 2.82, 3.38)[i]/hypot(x,z)
        spray = (radius*(x*cos(turn)-z*sin(turn)), y+height-.16,
                 radius*(x*sin(turn)+z*cos(turn)))
        stem(m, [elbow, spray], [.082, .028], 3, .61*i)
        boughs.append((spray, mul(breadth, rng.uniform(.65, .82)), accent, False))
    # A second leader breaks up the apex when seen from a tower.
    x, y, z = leader[0]
    boughs.append(((-1.59*x, y-.38, -2.42*z), mul(leader[1], .88), shoulders[1][4], False))
    crown(m, boughs, rng)
    # Split the lower trunk into tapering root buttresses that meet grade.
    for k in range(6):
        a=.91+tau*k/6
        distance=rng.uniform(.69,1.10)*trunk[0][3]*1.82
        root=(cos(a)*distance,.018,sin(a)*distance)
        elbow=(cos(a+.12)*distance*.51,.204,sin(a+.12)*distance*.51)
        stem(m, [path[1],elbow,root], [.166,.128,.012], 5, a)
    # Preserve the original measured extents. Old worlds store the trunk
    # centre independently of the model, so adding a twig above the crown
    # must not lift the tree off the ground in a previous build.
    span={125:(10.5761461,10.699276,9.100441),968:(10.9779,9.1156435,10.240471),
          427:(9.855507,11.6245155,9.032267),734:(10.388941,9.833474,9.797603)}[seed]
    axes=zip(*(p for face,_ in m.faces for p in face))
    scale=tuple(size/(max(a)-min(a)) for size,a in zip(span,axes))
    def fit(p):
        return tuple(s*x for s,x in zip(scale,p))
    m.faces=[(tuple(map(fit,face)),part) for face,part in m.faces]
    m.uvs={tuple(map(fit,face)):uv for face,uv in m.uvs.items()}
    m.normals={fit(p):unit(tuple(x/s for x,s in zip(n,scale))) for p,n in m.normals.items()}
    return m


def pieces():
    # An elm's high, ascending forks fan out into a vase with pendant tips.
    yield "elm", "American Elm", tree(125,
        [(0, 0, 0, .51), (.07, .61, -.015, .306), (.12, 2.96, -.08, .228), (-.09, 4.42, .06, .201)],
        ((.51, 8.23, -.38), (2.35, 2.28, 2.11), 54),
        [(2.13, 6.89, .33, (2.12, 2.29, 1.86), 53, .47, -.92, 55),
         (.28, 7.46, 2.14, (2.15, 2.11, 1.84), 54, .59, -.82, 53),
         (-2.37, 6.75, 1.15, (1.89, 2.14, 1.91), 55, .52, -.79, 53),
         (-1.43, 7.85, -1.51, (2.26, 2.02, 2.12), 54, .59, -.96, 54),
         (1.12, 7.21, -2.13, (2.07, 2.36, 1.77), 53, .49, -.81, 54)], .47, -.18)

    # A lower, spreading oak with heavy, crooked elbows and a broad crown.
    yield "oak", "Bur Oak", tree(968,
        [(0, 0, 0, .63), (-.07, .72, .03, .395), (.14, 2.09, -.14, .31), (.32, 3.64, .07, .237)],
        ((-.73, 7.03, .48), (2.49, 2.11, 2.31), 53),
        [(2.26, 4.77, -.74, (2.25, 1.69, 1.98), 55, .57, .56, 53),
         (1.52, 6.23, 1.85, (2.18, 2.13, 2.32), 53, .62, -.95, 54),
         (-1.32, 5.21, 2.03, (2.43, 1.87, 2.06), 53, .41, -.93, 55),
         (-2.57, 5.81, -.83, (2.08, 1.97, 2.38), 54, .56, -.63, 53),
         (.15, 6.41, -2.17, (2.42, 2.16, 2.11), 55, .53, .55, 53)], .67, -.52)

    # Stagger the first flush of autumn colour along the outer maple sprays.
    yield "maple", "Sugar Maple", tree(427,
        [(0, 0, 0, .442), (.04, .5, -.025, .279), (-.04, 2.49, .04, .212), (.04, 4.32, .06, .19)],
        ((.42, 8.36, .49), (2., 2.45, 2.09), 54),
        [(1.86, 5.24, .68, (1.86, 2.31, 1.87), 54, .43, 1.39, 56),
         (-.19, 6.52, 2.02, (2.11, 2.36, 1.65), 54, .55, -.64, 54),
         (-1.94, 5.48, .64, (2.02, 2.32, 1.97), 53, .52, .17, 54),
         (-1.14, 6.89, -1.52, (1.88, 2.29, 2.05), 54, .51, .62, 56),
         (1.28, 5.75, -1.81, (2.28, 2.14, 2.01), 53, .63, -.45, 54)], .54, -.24)

    # Heart-shaped linden canopy, broadest at its low, cool outer skirt.
    yield "linden", "Littleleaf Linden", tree(734,
        [(0, 0, 0, .479), (-.08, .55, .04, .316), (.02, 2.04, .01, .249), (-.11, 3.65, -.04, .199)],
        ((-.38, 7.46, -.39), (2.34, 2.66, 2.29), 55),
        [(2.13, 5.46, -.04, (1.96, 2.41, 2.12), 55, .49, -.83, 53),
         (.53, 5.73, 1.82, (2.33, 2.71, 1.95), 55, .49, 1.16, 54),
         (-1.97, 5.11, .98, (1.91, 2.09, 2.25), 53, .58, -.62, 55),
         (-1.36, 5.44, -1.69, (2.29, 2.53, 2.14), 55, .64, -.81, 53),
         (.96, 5.03, -1.78, (2.13, 2.41, 2.23), 53, .55, .33, 55)], .63, -.23)

    # Common edge and underside let different surfaces meet without a lip.
    for key, name, finish in (("walk", "Plaza Paving", 66),
                              ("green", "Park Lawn", 67),
                              ("path", "Aggregate Path", 68)):
        slab = Mesh()
        slab.box((0, .08, 0), (7., .16, 7.), finish)
        yield key, name, slab
