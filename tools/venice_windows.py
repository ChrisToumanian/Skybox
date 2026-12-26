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


def catch(m,y):
    """A small oval keeper, latch and lever, accessible from the room."""
    m.box((0,y,-.111),(.038,.142,.014),6)
    for h in (y-.05,y+.05):
        m.box((0,h,-.119),(.013,.013,.005),11,roll=.785)
    m.box((0,y,-.125),(.028,.036,.021),11)
    m.beam((-.005,y,-.129),(.064,y+.024,-.138),.016,.014,11)
    m.box((.063,y+.024,-.138),(.022,.022,.022),6,roll=.785)


def sill(m, width, h, back, front):
    # Curved corbels, a shadow course and the ivory lip are cut separately.
    mid = (back+front)*.5
    depth = front-back
    m.box((0, h*.42, mid-.027), (width-.064, h*.68, depth-.054), 25)
    m.box((0, h*.58, mid-.01), (width-.038, h*.228, depth-.02), 23)
    m.box((0, h*.844, mid-.009), (width, h*.312, depth-.018), 1, bevel=.008)
    relief(m, 0, h*.835, front-.018, width-.029, .041, .018, 24, 1)
    for sign in (-1, 1):
        x = sign * (width*.5-.157)
        m.box((x, h*.336, mid-.018), (.142, h*.672, depth-.036), 23)
        relief(m, x, h*.314, front-.036, .138, h*.625, .029, 2, 1)
        m.box((x, h*.64, front-.026), (.169, h*.146, .048), 1)
        m.box((x,h*.325,front-.007),(.039,.039,.012),23,roll=math.pi/4)


def band(m, outside, inside, back, front, finish, exposed="boi"):
    """Sweep a moulding along the two contours, from left jamb to right."""
    def at(p, z):
        return (p[0], p[1], z)

    for i in range(len(outside) - 1):
        a, b, c, d = outside[i], inside[i], inside[i + 1], outside[i + 1]
        m.quad(at(a, front), at(b, front), at(c, front), at(d, front), finish)
        # Do not overlap coplanar geometry on inset mouldings.
        if 'b' in exposed: m.quad(at(d, back), at(c, back), at(b, back), at(a, back), finish)
        if 'o' in exposed: m.quad(at(a, front), at(d, front), at(d, back), at(a, back), finish)
        if 'i' in exposed: m.quad(at(b, back), at(c, back), at(c, front), at(b, front), finish)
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
            m.tri(a, b, c, 0, uv=(a[:2], b[:2], c[:2]))
        elif v <= sill + 1e-6:
            m.tri(a, b, d, 0, uv=(a[:2], b[:2], d[:2]))
        else:
            m.quad(a, b, c, d, 0, uv=(a[:2], b[:2], c[:2], d[:2]))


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


def arch(gothic=False):
    m = Mesh()
    width, rise, spring = (1.24, .83, 1.87) if gothic else (1.36, .64, 1.95)
    m.cap = rise if gothic else rise + .06
    r = width * .5 - .06
    opening = r - .123
    bottom = .148

    def edge(depth, cusps=False):
        return curve(r-depth, rise-depth, spring, gothic, cusps)

    trim = r - opening
    band(m, edge(0), edge(trim, gothic), -.128, .064, 25)
    band(m, edge(0), edge(.036), .064, .098, 1, "o")
    band(m, edge(trim-.025, gothic), edge(trim, gothic), .064, .092, 23, "oi")
    band(m, edge(trim, gothic), edge(trim+.032, gothic), -.12, -.038, 27, "bi")
    pane(m, edge(trim+.032, gothic), bottom)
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
        top = 2.65
        band(m, [(-.119, top-.036), (.119, top-.036)],
             [(-.062, top - .269), (.062, top - .269)], -.084, .133, 23)
        band(m, [(-.095, top-.042), (.095, top-.042)],
             [(-.042, top - .231), (.042, top - .231)], .123, .151, 1)
        m.box((0,top-.025,.05),(.262,.05,.224),24,bevel=.011)
        boss(m, 0, top-.125, .151, .062, .03, 2)
        for i in (3, 6, 14, 17):
            m.beam((*shoulder[i], .119), (*inset[i], .068), .011, .008, 25)
    else:
        for sign in (-1,1):
            m.box((.274*sign, spring+.388, .079), (.104,.104,.062), 23, roll=.785)
            boss(m, .274*sign, spring+.388, .11, .061, .04, 1)

    sill(m, width, bottom, -.157, .207)
    leg = spring - bottom
    for sign in (-1, 1):
        x = sign*(r-trim*.5)
        m.box((x, bottom+leg/2, -.03), (trim, leg, .196), 25,through='y')
        m.box((sign*(opening-.016), bottom+leg/2, -.077), (.032, leg, .079), 27,through='y')
        m.box((x, spring-.042, .008), (trim+.092, .085, .29), 1,bevel=.009)
        m.box((x, spring-.103, .007), (trim+.044, .036, .249), 23)
        m.box((x, bottom+.064, .008), (trim+.032, .128, .24), 2)
        relief(m, x, spring-.041, .152, trim+.088, .078, .026, 24, 1)
        m.box((x, bottom+.14, .005), (trim+.046, .036, .274), 1)
        if gothic:
            m.profile(x, .061, [(bottom+.11, .027), (bottom+.155, .061),
                                 (bottom+.195, .046), (spring-.215, .039),
                                 (spring-.165, .057), (spring-.157, .045),
                                 (spring-.12, .06)], 1, steps=8,turned=True)
        else:
            relief(m, x, bottom+leg/2, .067, trim, leg-.001, .032, 1, 23)
            relief(m, x, bottom+leg/2, .099, .42*trim, leg-.373, .015, 23, 25)
            m.box((sign*(r-.011), bottom+leg/2, .086), (.022, leg, .038), 24)

    m.box((0, spring-.026, -.069), (opening*2, .052, .077), 27)
    m.box((0, spring-.047, -.026), (opening*2, .019, .022), 6)
    m.box((0, bottom+leg/2, -.068), (.045, leg, .06), 27,through='y')
    m.box((0, bottom+leg/2, -.035), (.017, leg, .012), 6,through='y')
    for f in (.35, .70):
        m.box((0, bottom+leg*f, -.073), (2*opening, .021, .037), 9,through='x')
    m.box((0, bottom+.025, -.065), (2*opening, .05, .066), 9)
    catch(m,bottom+leg*.47)

    if not gothic:
        for i in (4, 7, 10, 13, 16):
            p = edge(trim+.032)[i]
            m.beam((0, spring, -.052), (*p, -.052), .015, .025, 7)
        boss(m, 0, spring, -.025, .066, .019, 6)
    else:
        m.beam((0, spring, -.06), (0, spring+rise-trim, -.06), .02, .027, 6)
    return m


def casement():
    m = Mesh()
    m.cap = .34
    pane(m, [(-.407, 1.96), (.407, 1.96)], .136)
    for s in (-1, 1):
        m.box((s*.485, 1.039, -.021), (.103, 1.87, .21), 25,through='y')
        m.box((s*.525, 1.039, .093), (.025, 1.87, .036), 1,through='y')
        m.box((s*.42, 1.039, -.074), (.039, 1.87, .08), 27,through='y')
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
    m.box((0, 1.04, -.059), (.046, 1.83, .071), 27,through='y')
    m.box((0, 1.04, -.022), (.022, 1.83, .012), 6,through='y')
    for y in (.69, 1.26, 1.65):
        m.box((0, y, -.061), (.823, .028, .032), 27,through='x')
    catch(m,.951)
    m.box((0, 2.002, -.022), (1.107, .095, .24), 25)
    for i in range(-5, 6):
        relief(m, i*.096, 2.012, .098, .063, .067, .046, 2, 23)
    m.box((0, 2.067, .002), (1.16, .035, .32), 1,bevel=.009)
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
        m.box((x, 1.05, 0), (.056, 2.1, .074), 31, bevel=.006)
        relief(m, x, 1.05, .037, .053, 2.094, .008, 8, 20, .009)
    for y in (.047, 1.05, 2.053):
        m.box((0, y, 0), (.41, .094, .074), 31, through='x')
        relief(m, 0, y, .037, .402, .094, .008, 8, 20)
    for y in (.096, 1.099):
        for i in range(14):
            tint = (8, 8, 31, 8, 8, 8, 31)[i%7]
            m.box((0, y+.032+.0649*i, 0), (.423, .079, .019),
                  tint, tilt=-.644+.042*math.sin(i*1.47), through='x')
    for y in (.152, 1.05, 1.948):
        m.box((-.154, y, .04), (.196, .036, .012), 7)
        m.box((-.232, y, .049), (.024, .024, .011), 11)
        m.box((-.061, y, .047), (.043, .043, .01), 6, roll=.785)
        m.profile(-.245, .039, [(y-.043,.015),(y+.043,.015)], 7,steps=8)
        for x in (-.172,-.116):
            m.box((x,y,.047),(.014,.014,.006),11,roll=math.pi/4)
    # The lifting latch sits on the middle rail, so stretching the
    # lower or upper banks of louvres doesn't pull it off the frame.
    relief(m,.163,1.05,.045,.052,.082,.005,7,6)
    m.box((.131,1.05,.051),(.095,.016,.006),11)
    return m


def balcony():
    m = Mesh()
    m.cap = .16
    for y, w, h, d, part in ((.039, 3.76, .078, .727, 25), (.09, 3.855, .046, .78, 23),
                             (.127, 3.9, .034, .82, 1)):
        m.box((0, y, 0), (w, h, d), part,bevel=.008 if part==1 else 0)
    for y, h, depth in ((.185, .086, .142), (.933, .114, .132), (1.015, .05, .178)):
        bevel=.013 if y>1 else 0
        m.box((0, y, .305), (3.61+depth, h, depth), 2 if y<1 else 24, bevel=bevel)
        for x in (-1.805, 1.805):
            end=.305-depth*.5
            m.box((x, y, (end-.365)*.5), (depth, h, end+.365), 1,bevel=bevel)
    for x, z in ((-1.805, .305), (0, .305), (1.805, .305), (-1.805, -.309), (1.805, -.309)):
        m.box((x, .557, z), (.144, .789, .14), 23,through='y')
        for y in (.267, .839):
            m.box((x, y, z), (.175, .083, .174), 1)
        if z > 0:
            relief(m, x, .551, z+.07, .141, .47, .021, 1, 2)
            boss(m, x, .551, z+.09, .069, .014, 5)
            relief(m, x, .107, .373, .24, .19, .036, 2, 23)
    spindles = [(x+i*1.805/9, .305) for x in (-1.805, 0) for i in range(1, 9)]
    spindles += [(x, z) for x in (-1.805, 1.805) for z in (-.103, .103)]
    for x, z in spindles:
        m.profile(x, z, [(.226,.064),(.325,.045),(.41,.072),(.512,.061),
                         (.698,.034),(.774,.036),(.881,.062)], 1, steps=7,turned=True)
        if z > .2:
            m.box((x, .238, z), (.151, .056, .151), 23)
            m.box((x, .871, z), (.139, .059, .139), 2)
    m.box((0, .957, .364), (3.695, .035, .031), 23)
    for side in (-1,1):
        # The hand rail returns in a mitred strip of contrasting stone.
        m.box((side*1.805,.958,-.041),(.153,.031,.642),23)
        for h in (.341,.763):
            relief(m,side*1.805,h,.397,.085,.027,.007,23,1)
    return m


def flowers():
    from venice_cafe import sweep
    m = Mesh()
    rng = random.Random(55201)
    m.box((0, .016, 0), (1.16, .032, .36), 1, bevel=.009)
    m.box((0, .089, 0), (1.04, .114, .248), 32, through='y')
    m.box((0, .138, 0), (1.1, .044, .284), 23, bevel=.008)
    m.box((0, .15, 0), (1.044, .023, .235), 9)
    m.box((0,.053,.124),(1.033,.012,.01),4)
    m.box((0,.123,.144),(1.065,.009,.007),11)
    for j in range(-3,4):
        x=.132*j
        m.quad((x-.023,.086,.125),(x,.064,.125),(x+.023,.086,.125),(x,.108,.125),23)
    for x in (-.329, .329):
        m.box((x, .101, .139), (.036, .143, .023), 7)
        m.box((x, .09, .154), (.028, .028, .013), 11, roll=.785)
    # Asymmetric pairs of ivy leaves turn over the terracotta lip. Break
    # the silhouette with a few long runners, leaving some bare rim.
    for j,x in enumerate((-.462,-.38,-.209,-.151,.046,.219,.394,.465)):
        count=(2,1,3,2,1,3,1,2)[j]
        path=[(x,.154,.047),(x+.01,.191,.113),(x,.18,.144)]
        for k in range(count):
            x+=.019*math.sin(j+2*k)
            y=.174-.044*k
            path.append((x,y,.151))
            for s in (-1,1):
                w=rng.uniform(.031,.054)
                def ivy(u,v,d):
                    return x+s*w*u,y-w*v,.151+.022*d
                root,tip=ivy(0,0,0),ivy(1.22,1,.4)
                a=(root,ivy(.47,-.23,.4),ivy(1.18,-.12,.7),tip)
                b=(tip,ivy(.31,1,.87),ivy(.14,.69,.81),root)
                m.quad(*(a[::-1] if s>0 else a),13)
                m.quad(*(b[::-1] if s>0 else b),31 if k else 13)
                m.normals[root]=(0,.6,.8)
                m.normals[tip]=(0,-.28,.96)
        sweep(m,path,.004,31,4)

    # Broad scalloped leaves and cupped florets on branching stems.
    for j,y in enumerate((.286,.323,.29,.34,.36,.304,.334,.281,.309)):
        x=-.431+j*.108+rng.uniform(-.013,.013)
        z=.041*math.sin(2.47*j)
        base=(x+.02,.161,z)
        sweep(m,[base,(x-.018,.238,z+.01),(x,y,z)], [.006,.004,.003],13,4)
        for k in range(8):
            a=k*2.4+j*.84
            dx,dz=math.cos(a),math.sin(a)
            reach=rng.uniform(.076,.125)
            height=rng.uniform(.06,.131)
            tint=rng.choice((13,13,31,30))
            def blade(u,w,v):
                return (x+reach*(dx*u-dz*w),.166+height*v,z+reach*(dz*u+dx*w))
            p=blade(0,0,0)
            mid,tip=blade(.615,0,1),blade(1,0,.62)
            for sign in (-1,1):
                a,b,c=blade(.36,.29*sign,.74),blade(.73,.413*sign,.85),blade(.91,.271*sign,.76)
                for face in ((p,a,b,mid),(mid,b,c,tip)):
                    if sign<0: face=face[::-1]
                    m.quad(*face,tint,uv=[(u,w) for u,v,w in face])
                m.normals[p]=(0,1,0)
                m.normals[mid]=(0,1,0)
                m.normals[tip]=(.6*dx,.8,.6*dz)
        for k in range(7):
            a=(k-1)*math.tau/6+j*.723
            dx,dz=math.cos(a),math.sin(a)
            tilt=rng.uniform(.89,1.32) if k else 0
            up,out=math.cos(tilt),math.sin(tilt)
            p=(x+.053*dx*out,y+.053*up-(.009 if k else 0),z+.053*dz*out)
            radius=rng.uniform(.034,.041) if k else .043
            m.tri((x-.004,y-.012,z),(x+.004,y-.012,z+.005),p,31)
            def petal(t,w,d):
                u,v=radius*w*math.cos(t),radius*w*math.sin(t)
                h=u*up+d*out
                return p[0]+dx*h+v*dz,p[1]+d*up-u*out,p[2]+dz*h-v*dx
            for i in range(5):
                b=i*math.tau/5+k
                # A broad lobed tip folds back from the golden throat.
                color=28 if (i+k+j)%4 else 12
                r,s=petal(b-.61,.69,.005),petal(b-.26,1,.007)
                t,q=petal(b+.26,.98,.006),petal(b+.6,.63,.004)
                m.quad(p,r,s,t,color,uv=[(u,w) for u,v,w in (p,r,s,t)])
                m.tri(p,t,q,color,uv=[(u,w) for u,v,w in (p,t,q)])
            for i in range(3):
                m.tri(petal(i*math.tau/3,.263,.005),petal((i+1)*math.tau/3,.263,.005),
                      petal(0,0,.00805756),29)
    return m


def clear_pane():
    m = Mesh()
    m.cap = .023
    pane(m, [(-.481, 1.98), (.481, 1.98)], .02, 0)
    for x in (-.49, .49):
        m.box((x, 1, -.001), (.02, 2, .03), 7)
        relief(m, x, 1, .014, .018, 1.97, .006, 6, 27)
    for y in (.01, 1.99):
        m.box((0, y, -.003), (.96, .02, .034), 7)
        relief(m, 0, y, .014, .96, .019, .006, 6, 27)
    # Low iron return bead. Keep the entire clear aperture free.
    for x in (-.49,.49):
        m.box((x,1,-.018),(.014,1.988,.004),6)
    return m


def pieces():
    yield "arch", "Arched Window", arch()
    yield "gothic", "Trefoil Window", arch(gothic=True)
    yield "casement", "Pediment Window", casement()
    yield "shutter", "Lagoon Shutter", shutter()
    yield "balcony", "Istrian Balcony", balcony()
    yield "flowers", "Canal Geraniums", flowers()
    from entrances import model
    yield "portal", "Water Door", model("venice.portal")
    yield "pane", "Clear Glass Pane", clear_pane()
