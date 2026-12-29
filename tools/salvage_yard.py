"""Salvage-yard props, and conversion of three CC0 meshes."""
import json
from math import cos, sin, pi, hypot
from pathlib import Path
from random import Random
import struct

from venice_mesh import Mesh

HERE = Path(__file__).with_name("salvage_source")


def geometry(name):
    """Read indexed triangles from the three checked-in, single-mesh glTFs.

    Both GLBs have uniform scale and a -90 degree rotation about X. The
    barrel is in metres, Y up. Materials are replaced with in-game finishes.
    """
    if name == 'barrel':
        model = json.loads((HERE / 'barrel_03_1k.gltf').read_bytes())
        data = (HERE / 'barrel_03.bin').read_bytes()
    else:
        raw = (HERE / (name + '.glb')).read_bytes()
        magic, version, size, length, tag = struct.unpack_from('<4sIII4s', raw)
        assert (magic, version, size, tag) == (b'glTF', 2, len(raw), b'JSON')
        model = json.loads(raw[20:20+length])
        data = raw[28+length:]

    def read(index):
        spec = model['accessors'][index]
        view = model['bufferViews'][spec['bufferView']]
        start = view.get('byteOffset', 0) + spec.get('byteOffset', 0)
        item = struct.Struct({5126: '<3f', 5123: '<H', 5125: '<I'}[spec['componentType']])
        return list(item.iter_unpack(data[start:start+item.size*spec['count']]))

    for group in model['meshes'][0]['primitives']:
        points = read(group['attributes']['POSITION'])
        indices = read(group['indices'])
        if name != 'barrel':
            points = [(x, z, -y) for x, y, z in points]
        for t in range(0, len(indices), 3):
            yield group['material'], tuple(points[i] for i, in indices[t:t+3])


def salvage(name, extent):
    m = Mesh()
    faces = list(geometry(name))
    axes = list(zip(*(p for _, tri in faces for p in tri)))
    scale = extent / max(max(axis)-min(axis) for axis in axes)
    y0 = min(axes[1])
    for material, tri in faces:
        pts = [(scale*x, scale*(y-y0), scale*z) for x, y, z in tri]
        x, y, z = (sum(axis)/3 for axis in zip(*pts))
        if name == 'barrel':
            # Worn seam bands and zinc bung. Paint the smooth side courses
            # together to avoid triangular flecks on the curved wall.
            r = hypot(x,z)
            part = 5
            if r > .309 or y < .036 or y > .901:
                part = 33 if y < .49 else 45
            elif .302 < r and .05 < y < .87:
                part = 4
            elif .825 < y < .86 or .083 < y < .11:
                part = 11
        else:
            part = (6, 10)[material]
        m.tri(*pts, part)
    if name == 'barrel':
        # Paired safety stripes follow the barrel, interrupted by the weld.
        for y, width in ((.426, .058), (.497, .016)):
            for j in range(32):
                if j == 24:
                    continue
                def stripe(i, h):
                    a = pi*i/16
                    return .307*cos(a), h, .307*sin(a)
                m.quad(stripe(j,y), stripe(j,y+width), stripe(j+1,y+width),
                       stripe(j+1,y), 40 if j not in (3,18) else 11)
    return m


def festoon():
    """Sagging utility leads and enamel drop lamps, attachment points at ±5 m."""
    m = Mesh()
    for cable in (0, 1):
        prev = None
        for j in range(25):
            x = 10*(j/24-.5)
            y = (1.22 if cable else .79)*(x*x/25-1)
            p = (x,y,cable*.145)
            if prev:
                m.beam(prev,p,.029,.032,7)
            prev = p
            if cable and j%4==2:
                m.profile(x,.145,[(y-.218, .001),(y-.197,.055),(y-.156,.074),
                                  (y-.075,.059),(y-.048,.018)],35,10)
                m.profile(x,.145,[(y-.095,.179),(y-.067,.16),(y-.017,.067),
                                  (y+.046,.054),(y+.046,.001)],5,12)
    for s in (-1,1):
        m.box((s*4.96,0,.07),(.08,.14,.29),33)
    return m



def mill_badge():
    """Salvaged enamel mill plate, raised stencil figures and chevron wings."""
    from salvage_plant import bolt, hub
    m = Mesh()
    for s in (-1,1):
        for j in range(3):
            m.box((s*1.14,.3-j*.27,-.046),(1.05-j*.16,.192,.075),11,roll=s*.09)
    hub(m,0,0,[(-.084,0),(-.084,1.19),(.05,1.19),(.077,1.16),(.077,0)],7,48)
    hub(m,0,0,[(.071,1.136),(.111,1.112),(.111,0)],40,48)
    hub(m,0,0,[(.112,1.048),(.12,1.043),(.12,0)],21,48)
    hub(m,0,0,[(.121,.971),(.121,.936)],23,48)
    for s in (-1,1):
        for i in range(5):
            x = (i-2)*.174
            m.box((x,s*(.805-.11*abs(i-2)*.36),.133),(.069,.069,.017),40,roll=pi/4)
            bolt(m,s*.86,i*.143-.286,.126,.042,11)
    for path in (((-.53,.51),(-.21,.51),(-.115,.4),(-.115,-.405),(-.203,-.51),
                  (-.53,-.51),(-.615,-.406),(-.615,.408),(-.53,.51)),
                 ((.101,.338),(.101,.52),(.614,.52),(.614,.422),(.227,-.57))):
        for a,b in zip(path,path[1:]):
            dx,dy = b[0]-a[0],b[1]-a[1]
            u,v = .05*dx/hypot(dx,dy),.05*dy/hypot(dx,dy)
            m.beam((a[0]-u,a[1]-v,.144),(b[0]+u,b[1]+v,.144),.178,.042,40)
    rng = Random(712)
    for i in range(41):
        x,y = rng.uniform(-.81,.81),rng.uniform(-.9,.9)
        if x*x+y*y < .925:
            m.tri((x,y,.169),(x+rng.uniform(.01,.097),y-.01,.169),
                  (x+.03,y+.018,.169),rng.choice([4,33,9]))
    return m


def pieces():
    from salvage_wreck import wreck
    yield 'wreck','Scrap Sedan','decor',wreck()
    yield 'crate','Freight Crate','decor',salvage('crate',.9)
    yield 'drum','Fuel Drum','decor',salvage('barrel',.93)
    yield 'wire','Catenary Lights','architecture',festoon()
    yield 'badge','Seven Mill Roundel','architecture',mill_badge()
