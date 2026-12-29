"""Scrapyard roof, porch and catwalk modules. Y is up, +Z faces the road."""
from math import hypot
from random import Random

from venice_mesh import Mesh, cross, sub, unit


ZINC, OXIDE, RUST, COPPER, IRON, TEAL = 45, 33, 4, 32, 7, 5
TIMBER, HEART, CEDAR, DARK = 6, 9, 10, 15


class _Frame(Mesh):
    """Keep square-cut steel and plank edges sharp on the native client.

    Walk around the perimeter before closing the ends. The legacy box
    importer adds 32 bevel triangles to each six-face prism in its original
    face order, which is expensive on a frame repeated hundreds of times.
    Reserve actual chamfers for the most prominent edges.
    """
    def _prism(self, p, part, bevel=0, through=None):
        if bevel:
            return super()._prism(p, part, bevel, through)
        for axis, ids in (('z', (4,5,7,6)), ('x', (1,3,7,5)),
                          ('z', (0,2,3,1)), ('x', (0,4,6,2)),
                          ('y', (0,1,5,4)), ('y', (2,6,7,3))):
            if axis != through:
                self.quad(*(p[i] for i in ids), part)


def _plate(m, face, x, y, z, w, h, part, slope=0.):
    """Flush plate, painted stripe or nail on an existing solid."""
    m.quad(*(face(x+i*w, y+j*h+i*w*slope, z)
             for i, j in ((-.5, -.5), (.5, -.5), (.5, .5), (-.5, .5))), part)


def _head(m, x, y, z, face, size=.028, part=45):
    """Small flush rivets and larger domed bolts with a shared tip and rim."""
    if size <= .022:
        _plate(m, face, x, y, z+.001, size*1.5, size*1.5, part)
        return
    offsets = ((size,0), (0,size), (-size,0), (0,-size))
    ring = [face(x+a, y+b, z) for a,b in offsets]
    tip = face(x, y, z + size*.47)
    axis = unit(cross(sub(ring[0], ring[2]), sub(ring[1], ring[3])))
    m.normals[tip] = axis
    for i, corner in enumerate(ring):
        radial = unit(sub(corner, ring[i-2]))
        m.normals[corner] = unit(tuple(a+.64*b for a,b in zip(axis, radial)))
        m.tri(ring[i-1], corner, tip, part, uv=(offsets[i-1], offsets[i], (0,0)))


def _end(sign):
    # Rotate by a half turn for the back. Preserve the face winding.
    return lambda x, y, z: (x*sign, y, z*sign)


def _side(sign):
    return lambda x, y, z: (z*sign, y, -x*sign)


def _sheets(m, at, width, run, panels, ribs=6, ridge=False):
    """Turn a stack of salvaged sheets into a roof pitch.

    u runs across the ridges, v downhill, h vertically from the roof plane.
    Stagger the horizontal laps and let the high sheet overlap the low one.
    The return at the drip edge follows the folded profile all the way down.
    """
    rng = Random(278 + ribs)
    count = len(panels)
    pitch = width / (count*ribs)
    start, end = -width/2, width/2
    sections = ((0, 0), (.27, 0), (.414, .034), (.586, .034), (.73, 0), (1., 0))
    # Blackened sub-roof. All points live in one surface chart across the
    # folds so a stain on the steel continues over each ridge.
    m.quad(at(start, 0, -.026), at(start, run, -.026),
           at(end, run, -.026), at(end, 0, -.026), DARK)
    for k, paints in enumerate(panels):
        laps = [0] + [run*(j+rng.uniform(-.125, .125))/len(paints)
                      for j in range(1, len(paints))] + [run]
        left = start + k*ribs*pitch
        for j, paint in enumerate(paints):
            top, bottom = laps[j:j+2]
            height = .011*(len(paints)-j-1)
            last = j == len(paints)-1
            if not last:
                bottom += .025
            for r in range(ribs):
                u = left+r*pitch
                for (a, h), (b, g) in zip(sections, sections[1:]):
                    x, w = u+a*pitch, u+b*pitch
                    p, q = height+h, height+g
                    m.quad(at(x, top, p), at(w, top, q), at(w, bottom, q), at(x, bottom, p),
                           paint, uv=((top, x), (top, w), (bottom, w), (bottom, x)))
                    # Oxidation on the sawn edges of the sheeting.
                    # A narrow overlap sits behind the folded end. Only the
                    # eave needs a return all the way to the underside.
                    if last:
                        m.quad(at(x, bottom, p), at(w, bottom, q),
                               at(w, bottom, -.026), at(x, bottom, -.026), OXIDE)
                    else:
                        m.quad(at(x, bottom, p), at(w, bottom, q),
                               at(w, bottom, q-.011), at(x, bottom, p-.011), HEART)
                if r in (0, ribs-1):
                    _head(m, u+.5*pitch, bottom-.081, height+.0345, at, .014, IRON)
                if rng.random() < .55:
                    # Streaks curl away from the seam, down a flat trough.
                    center = u + pitch*.84
                    tip = top + (bottom-top)*rng.uniform(.09, .61)
                    h = height + .003
                    leak = COPPER if paint == OXIDE else OXIDE
                    m.quad(at(center-.018, top, h), at(center+.018, top, h),
                           at(center+.004, tip, h), at(center-.006, tip-.06, h), leak)
                    m.tri(at(center-.017, top, h), at(center-.009, top, h),
                          at(center-.014, tip+.042, h), leak)
            # Standing seams and the folded selvage along the long sides.
            for edge in ([left, end] if k == count-1 else [left]):
                outer = edge in (start, end)
                lip = edge-.022 if edge == end else edge+.022
                m.quad(at(edge, top, height+.017), at(lip, top, height+.003),
                       at(lip, bottom, height+.003), at(edge, bottom, height+.017),
                       OXIDE if k%2 else RUST)
                m.quad(at(edge, top, -.026 if outer else height),
                       at(edge, top, height+.017), at(edge, bottom, height+.017),
                       at(edge, bottom, -.026 if outer else height), HEART)
    if not ridge:
        # Fold over the wall end on single-pitch roofs. On pitched roofs
        # both ends tuck beneath a separate ridge cap instead.
        top = .034 + .011*(len(panels[0])-1)
        m.quad(at(start, 0, -.026), at(end, 0, -.026),
               at(end, 0, top), at(start, 0, top), OXIDE)


def _louvre(m, sign):
    """Recess the blades in a boxed vent beneath a rain hood."""
    face = _end(sign)
    m.box(face(0, .958, 3.015), (1.16, .764, .044), IRON)
    for s in (-1, 1):
        m.box(face(.594*s, .958, 3.086), (.098, .774, .146), CEDAR, bevel=.008)
        m.box(face(.532*s, .958, 3.12), (.026, .753, .05), OXIDE)
        m.box(face(0, .958+.412*s, 3.083), (1.362, .088, .214), TIMBER)
        for k in (-1, 1):
            _head(m, s*.594, .958+k*.287, 3.16, face, .02)
    for i in range(5):
        m.box(face(0, .65+i*.149, 3.092), (1.058, .042, .153),
              TEAL if i != 3 else OXIDE, tilt=.52*sign)
    m.box(face(0, 1.432, 3.134), (1.408, .042, .323), RUST, tilt=.171*sign)


def gable():
    m = _Frame()
    # Six metre square shell. Leave .30 m at the sides for the eaves
    # and .35 m beyond each gable for the verge boards and vent hood.
    coats = (((ZINC,), (ZINC, OXIDE), (RUST,), (ZINC, ZINC),
              (OXIDE, ZINC), (COPPER, OXIDE)),
             ((RUST, ZINC), (ZINC,), (OXIDE, RUST), (TEAL, ZINC),
              (ZINC,), (ZINC, RUST)))
    for side, panels in zip((-1, 1), coats):
        def pitch(u, v, h):
            return side*v, 1.81-v*.48+h, side*u

        _sheets(m, pitch, 6.7, 3.3, panels, ribs=5, ridge=True)
        m.box((side*3.158, .138, 0), (.139, .244, 6.58), HEART)
        m.box((side*3.241, .155, 0), (.042, .076, 6.61), CEDAR)
        # Rafter tails tie into the eave and the purlin at the ridge.
        for i in range(7):
            m.beam(pitch(i-3, 0, -.107), pitch(i-3, 3.219, -.107), .15, .099, TIMBER)
        for k in (-1, 1):
            m.beam(pitch(k*3.241, 0, -.108), pitch(k*3.241, 3.243, -.108), .168, .118, CEDAR)
            m.beam(pitch(k*3.309, 0, -.143), pitch(k*3.309, 3.232, -.143), .061, .034, HEART)

        face = _end(side)
        # Each board tapers to meet both sloping edges of the end wall.
        for row, wood in enumerate((TIMBER, CEDAR, TIMBER, TIMBER, CEDAR, TIMBER, HEART, TIMBER, CEDAR)):
            points = []
            for i in range(8):
                y = row*.194 + (.192 if i&2 else 0.)
                x = min(3., (1.78-y)/.48)
                points.append(face(x if i&1 else -x, y, 3.0 if i&4 else 2.922))
            m._prism(points, wood)
        m.box(face(0, .121, 3.064), (6.212, .242, .141), HEART)
        m.box(face(0, .243, 3.089), (6.214, .038, .159), CEDAR)
        for s in (-1, 1):
            m.beam(face(2.713*s, .291, 3.055), face(.77*s, 1.241, 3.055), .114, .124, TIMBER)
            m.box(face(1.475*s, .619, 3.07), (.104, .756, .133), HEART)
            m.box(face(1.475*s, .262, 3.119), (.176, .227, .055), OXIDE)
            for y in (.207, .329):
                _head(m, 1.475*s, y, 3.147, face)
        _louvre(m, side)
    m.box((0, 1.62, 0), (.178, .257, 6.42), HEART)
    # Folded steel ridge cap holds down the two uppermost courses.
    for s in (-1, 1):
        m.beam((0, 1.87955, 0), (s*.221, 1.76555, 0), .046, 6.7, OXIDE)
        m.box((s*.217, 1.729, 0), (.028, .069, 6.7), HEART)
    return m


def shed():
    m = _Frame()

    def pitch(u, v, h):
        return -u, 1.294 - .16*v + h, v-3.35

    _sheets(m, pitch, 6.6, 6.7, ((TEAL, TEAL, ZINC), (ZINC, RUST, RUST),
                                 (ZINC, ZINC, OXIDE), (OXIDE, ZINC, ZINC),
                                 (RUST, OXIDE, OXIDE), (ZINC, ZINC, TEAL)))
    for i in range(7):
        m.box((i-3, .643, 0), (.119, .151, 6.694), HEART if i%2 else TIMBER, tilt=.15865)
    for s in (-1, 1):
        # Wind boards below each outer edge. The lower binding rail
        # continues around all four sides, closing the low front seam.
        face = _side(s)
        for j, wood in enumerate((CEDAR, TIMBER, CEDAR, TIMBER, HEART, TIMBER, CEDAR)):
            points = []
            for i in range(8):
                y = .17*j + (.168 if i&2 else 0.)
                z = min(3., (.737-y)/.16)
                back = bool(i&1) == (s > 0)
                points.append((s*(3.0 if i&4 else 2.914), y, -3. if back else z))
            m._prism(points, wood)
        m.box((3.141*s, .646, 0), (.155, .164, 6.694), CEDAR, tilt=.15865)
        m.box((3.225*s, .611, 0), (.038, .049, 6.661), HEART, tilt=.15865)
        m.box((3.047*s, .092, 0), (.116, .184, 6.212), HEART)
        for z in (-2.935, -1., 1., 2.935):
            h = .681-z*.16
            m.box((3.066*s, h/2, z), (.108, h, .108), TIMBER)
            _head(m, -z*s, .101, 3.121, face)
        h = .628-.16*3.134*s
        m.box((0, h, 3.134*s), (6.288, .186, .116), TIMBER)
        m.box((0, h+.018, 3.214*s), (6.441, .063, .073), OXIDE)
        m.box((0, .086, 3.01*s), (6.18, .172, .156), HEART)
    for i in range(7):
        m.box((0, .084+i*.17, -2.965), (5.916, .168, .081), CEDAR if i%3 else TIMBER)
    for i in range(-2, 3):
        m.box((i*1.422, .61, -3.058), (.12, 1.174, .127), HEART)
        m.box((i*1.422, .202, -3.121), (.163, .234, .031), TEAL)
        _head(m, i*1.422, .246, 3.137, _end(-1))
    return m


def awning():
    m = _Frame()

    def pitch(u, v, h):
        return -u, .966 - .256*v + h, v-.8

    _sheets(m, pitch, 3, 1.6, ((RUST,), (ZINC,), (OXIDE,), (RUST,)), ribs=5)
    for z, y in ((-.715, .868), (.666, .51)):
        m.box((0, y, z), (2.91, .104, .128), HEART)
    for s in (-1, 1):
        x = s*1.161
        m.box((x, .451, -.746), (.147, .902, .108), TIMBER, bevel=.009)
        m.box((x, .674, -.01), (.1, .105, 1.5), CEDAR, tilt=.251)
        m.box((s*1.414, .696, -.01), (.082, .086, 1.584), OXIDE, tilt=.251)
        m.box((x, .312, -.042), (.078, .074, 1.436), HEART, tilt=-.309)
        m.box((x, .158, -.678), (.184, .231, .073), TEAL)
        m.box((x, .488, .72), (.16, .151, .053), TEAL)
        for y, z in ((.088, -.641), (.495, .747)):
            _head(m, x, y, z, _end(1), .022)
    return m


def deck():
    m = _Frame()
    rng = Random(1302)
    for x in (-1.33, 0, 1.33):
        m.box((x, .079, 0), (.155, .158, 2.851), HEART, through='z')
    for s in (-1, 1):
        m.box((0, .079, s*1.418), (3, .158, .156), TIMBER)
        for x in (-1.33, 0, 1.33):
            _plate(m, _end(s), x, .08, 1.499, .194, .131, OXIDE)
            _head(m, x, .079, 1.499, _end(s), .02)
    # A continuous, dark substrate replaces the hidden edges in the 6 mm
    # joints. Individual grain, split ends and nail heads remain visible.
    m.box((0, .197, 0), (2.996, .074, 2.994), DARK)
    surface = lambda x, z, y: (x, y, -z)
    for i in range(13):
        z = (i-6)*3/13
        # Leave split joints over the middle joist, never in free air.
        spans = [(-1.5, -.004), (.004, 1.5)] if i in (2, 6, 9) else [(-1.5, 1.5)]
        for a, b in spans:
            m.box(((a+b)*.5, .198, z), (b-a, .082, 3/13-.006),
                  rng.choice((CEDAR, CEDAR, TIMBER, 25)), through='z')
            x = a + .095
            m.tri((a, .24, z-.029), (a, .24, z-.018),
                  (x+rng.uniform(0, .3), .24, z-.022), HEART)
        for x in (-1.33, 1.33):
            _head(m, x, z, .239, surface, .008, IRON)
    return m


def rail():
    m = _Frame()
    m.cap = .18
    for x in (-1.425, 0., 1.425):
        m.box((x, .47, 0), (.112, .94, .112), HEART)
        for y in (.083, .823):
            m.box((x, y, 0), (.134, .134, .119), TEAL)
            for s in (-1, 1):
                _head(m, x, y, .0595, _end(s), .021)
    m.box((0, .949, 0), (3., .102, .14), CEDAR)
    m.box((0, .216, 0), (2.884, .096, .091), TIMBER, through='x')
    for s in (-1, 1):
        m.beam((s*.059, .265, .018), (s*1.362, .877, .018), .093, .067, TIMBER)
        m.beam((s*.059, .877, -.024), (s*1.362, .265, -.024), .085, .066, CEDAR)
        for face in (-1, 1):
            m.box((s*.708, .57, face*.054), (.118, .119, .014), OXIDE, roll=.31)
            _head(m, s*.708, .57, .061, _end(face), .018)
    return m


def truss():
    m = _Frame()
    m.cap = .14
    for y in (.064, .736):
        # Paired flanges and a recessed web leave a dark line under the lip.
        for s in (-1, 1):
            m.box((0, y+s*.049, 0), (6., .03, .3), OXIDE)
        m.box((0, y, 0), (5.984, .082, .159), HEART, through='y')
    for i in range(8):
        a = -2.886+.7215*i
        y, h = ((.114, .686) if i%2 == 0 else (.686, .114))
        m.beam((a, y, 0), (a+.7215, h, 0), .095, .143, RUST)
        # Painted stripe on the outside face of each diagonal.
        dx, dy = .7215, h-y
        scale = .021/hypot(dx, dy)
        m.quad(*((a+dx*t-dy*scale*s, y+dy*t+dx*scale*s, .073)
                 for t,s in ((0,-1),(1,-1),(1,1),(0,1))), OXIDE)
    for i in range(5):
        x = -2.886+i*1.443
        m.box((x, .4, 0), (.137, .607, .195), OXIDE, through='y')
        for side in (-1, 1):
            face = _end(side)
            for y in (.184, .616):
                _plate(m, face, x, y, .101, .223, .209, TEAL)
                for dx in (-.061, .061):
                    _head(m, x+dx, y, .101, face, .026)
            if i in (0, 4):
                _plate(m, face, x, .4, .102, .125, .213, IRON)
                for y in (.347, .447):
                    _plate(m, face, x, y, .104, .125, .047, 11, slope=.388)
    return m


def post():
    m = _Frame()
    m.cap = .47
    # The two end collars cap the post. Cut only the four long corners.
    perimeter = [face(x, 0, .113) for face in (_end(1), _side(1), _end(-1), _side(-1))
                 for x in (-.096, .096)]
    for i, (x, _, z) in enumerate(perimeter):
        a, _, b = perimeter[i-1]
        m.quad((a,.219,b), (x,.219,z), (x,2.782,z), (a,2.782,b), TIMBER)
    for y, h in ((.113, .226), (.402, .099), (2.59, .102), (2.888, .224)):
        m.box((0, y, 0), (.254, h, .254), OXIDE if h < .2 else TEAL)
        for face in (_end(1), _side(1), _end(-1), _side(-1)):
            _head(m, 0, y, .127, face, .013/.47)
    for s in (-1, 1):
        for face in (_end(s), _side(s)):
            for x, y, length in ((.05, .454, .69), (-.042, 2.535, -.571), (.027, 2.535, -.249)):
                m.tri(face(x-.008, y, .114), face(x+.008, y, .114),
                      face(x-.013, y+length, .114), DARK)
    return m


def pieces():
    for build, name in ((gable, "Riveted Gable"), (shed, "Leanto Roof"),
                        (awning, "Tin Canopy"), (deck, "Mill Deck"), (rail, "Crossbuck Rail"),
                        (truss, "Salvage Girder"), (post, "Banded Post")):
        yield build.__name__, name, "architecture", build()
