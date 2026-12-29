"""Crushed sedan. Retain the CC0 shell and refit it with scrapyard running gear."""
from collections import defaultdict
from math import cos, hypot, sin, tau
from random import Random

from salvage_plant import hub
from venice_mesh import Mesh, cross, sub, unit

PAINT, SEAL, BRASS, OXIDE, RUST, STEEL, TYRE = 5, 7, 11, 33, 4, 45, 69


def shell():
    from salvage_yard import geometry
    # The file contains two nested sets of four wheels. Walk just the connected
    # body, welding across the material splits before deciding which faces touch.
    faces = list(geometry('wreck'))
    points = [p for _, tri in faces for p in tri]
    low = min(y for x, y, z in points)
    scale = 4.35/(max(p[2] for p in points) - min(p[2] for p in points))
    links = defaultdict(list)
    for i, (_, tri) in enumerate(faces):
        for p in tri:
            links[p].append(i)
    queue = [max(range(len(faces)), key=lambda i: max(p[1] for p in faces[i][1]))]
    body = set(queue)
    for i in queue:
        for p in faces[i][1]:
            for j in links[p]:
                if j not in body:
                    body.add(j)
                    queue.append(j)
    for i in sorted(body):
        yield tuple((x*scale, (y-low)*scale, z*scale) for x, y, z in faces[i][1])


def crush(x, y, z):
    # The A-pillar folds toward the dash. The raised bonnet buckles against it.
    intrusion = max(0, min(1, .36-.98*x))*max(0, 1-abs(z-.48)*.97)
    roof = intrusion*max(0, (y-.934)*2.28)
    bonnet = max(0, min(1, (y-.758)*13))*max(0, min(1, (z-1.25)*1.9))
    nose = max(0, .94-abs(x+.21))*bonnet
    return x+.064*roof, y-.245*roof+(.209+.041*cos(19*z))*nose, z-.116*roof-.052*nose


def corrosion(p):
    # Salt collects below the doors, along the wheel arches and at the
    # folded edge of the bonnet. Keep the boundary continuous across seams.
    x,y,z = p
    arch = max(0,1-min(abs(z+1.05),abs(z-1.55))/.61)
    lip = max(0,1-abs(z-2.29)/.25)*max(0,1-abs(x+.26))
    uneven = .042*sin(14*z+3*x)+.028*cos(33*z-7*x)+.021*sin(56*x+31*y)
    return y-.441-.34*arch-.6*lip+uneven


def panel(m,pts,uv,paint):
    # Split the original sheet into bands. No coplanar overlay or flickering
    # at a distance, and the exported GLB keeps the same worn edges.
    poly = [(p,t,corrosion(p)) for p,t in zip(pts,uv)]
    for limit,part in ((-.044,OXIDE),(0.,RUST),(100.,paint)):
        band,rest = [],[]
        for i,(p,t,h) in enumerate(poly):
            q,u,k = poly[i-1]
            if (h<limit)!=(k<limit):
                a = (limit-h)/(k-h)
                def lerp(v,w):
                    return tuple(x+a*(y-x) for x,y in zip(v,w))
                cut = (lerp(p,q),lerp(t,u),limit)
                band.append(cut)
                rest.append(cut)
            (band if h<limit else rest).append((p,t,h))
        for i in range(2,len(band)):
            a,b,c = band[0],band[i-1],band[i]
            if hypot(*cross(sub(b[0],a[0]),sub(c[0],a[0])))>1e-8:
                m.tri(a[0],b[0],c[0],part,uv=[a[1],b[1],c[1]])
        if not rest:
            break
        poly=rest


def coachwork(m, paint):
    rng = Random(57)
    for tri in shell():
        x, y, z = (sum(a)/3 for a in zip(*tri))
        a, b, c = [crush(*p) for p in tri]
        normal = cross(sub(b, a), sub(c, a))
        size = hypot(*normal)
        nx, ny, nz = unit(normal)
        # Keep each sheet one colour. Shade the exposed inner skins of the
        # empty doors, glass channels, wheel wells and torn bonnet separately.
        part = PAINT
        if y < .335 or (ny < -.72 and y < 1.09):
            part = OXIDE
        elif y > 1.318:
            part = STEEL if ny > .52 else OXIDE
        elif (abs(x) < .78 and y < .783 and -1.65 < z < 1.968) or (x*nx < -.28 and y < 1.06 and abs(z) < 1.87):
            part = SEAL
        elif z > 2.222 and y < .75:
            part = SEAL
        elif y > .98 and abs(x) > .68 and -.03 < z < .228:
            part = OXIDE
        elif z < -1.88 and y < .59:
            part = OXIDE
        uv = [(v[2] if abs(nx) > .5 else v[0], v[2] if abs(ny) > .5 else v[1])
              for v in (a, b, c)]
        if part == PAINT:
            panel(m,(a,b,c),uv,paint)
        else:
            m.tri(a, b, c, part, uv=uv)
        # Small islands of flaked enamel sit on the actual dented sheet.
        if size < .031 or part not in (STEEL, PAINT) or rng.random() < .32:
            continue
        u, v = rng.uniform(.18, .47), rng.uniform(.16, .38)
        radius = min(.176, .077/size**.5)
        def chip(du, dv):
            s, t = u+radius*du, v+radius*dv
            return tuple((1-s-t)*i+s*j+t*k+.004*n
                         for i, j, k, n in zip(a, b, c, (nx, ny, nz)))
        m.quad(chip(-1.1, .07), chip(.83, -.62), chip(.42, .31), chip(-.66, .48), OXIDE)
        m.tri(chip(.54, .30), chip(.89, -.4), chip(1.27, -.43), RUST)
        m.tri(chip(-.7, .68), chip(.03, .54), chip(-.32, .87), OXIDE)


def wheel(m, side, front):
    """Turn a dished rim about X, cant the axle, then squash the contact patch."""
    width, height, z = (.832, .269, 1.524) if front else (.825, .304, -1.061)
    yaw = -.265 if front and side > 0 else -.063
    tilt = .19 if front and side < 0 else -.085
    n = 14
    def pos(d, r, angle):
        u, v = r*cos(angle), r*sin(angle)
        x = d*cos(tilt)-u*sin(tilt)
        h = height + u*cos(tilt)+d*sin(tilt)
        return side*(width+x*cos(yaw)+v*sin(yaw)), max(0, h), z-x*sin(yaw)+v*cos(yaw)

    profile = [(-.133, 0), (-.133, .252), (-.094, .303), (.075, .309),
               (.121, .278), (.133, .208), (.128, .181), (.097, .161),
               (.081, .152), (.081, .063), (.129, .054), (.13, 0)]
    for j, part in enumerate((TYRE, TYRE, TYRE, TYRE, SEAL, TYRE, STEEL, OXIDE, SEAL, STEEL, OXIDE)):
        for i in range(n):
            a, b = tau*i/n, tau*(i+1)/n
            ring = [pos(*profile[k], t) for k, t in ((j,a), (j,b), (j+1,b), (j+1,a))]
            face = list(dict.fromkeys(ring[::side]))
            if len(face) < 3:
                continue
            surface = [((p[0]+p[2])*.7, p[1]) for p in face]
            (m.tri if len(face)==3 else m.quad)(*face, part, uv=surface)
    for i in range(5):
        a = tau*i/5
        spoke = [pos(d, r, a+s) for d, r, s in
                 ((.124,.049,-.28),(.097,.164,-.16),(.097,.164,.16),(.124,.049,.28))]
        m.quad(*spoke[::side], OXIDE if i == 2 else STEEL)


def front(m):
    # The surround is still attached at the passenger end. The opposite
    # corner hangs below the radiator and exposes a dark inner wing.
    m.box((0, .628, 2.309), (1.594, .258, .063), SEAL, bevel=.018)
    for i in range(5):
        y = .563+i*.035
        m.beam((-.414, y-.01, 2.353), (.055, y, 2.355), .016, .022, STEEL)
        if i != 2:
            m.beam((.055, y, 2.355), (.4, y-.04*(i==1), 2.351), .016, .021, OXIDE)
    for s in (-1, 1):
        m.box((s*.423, .633, 2.353), (.026, .223, .033), OXIDE)
        x = s*.626
        hub(m, x, .642, [(2.305, .136), (2.365, .136), (2.38, .119), (2.38, .1)], STEEL, 12)
        if s == -1:
            hub(m, x, .642, [(2.37, .109), (2.401, .086), (2.411, 0)], 40, 12)
            m.beam((x-.038,.719,2.4), (x+.015,.637,2.416), .01, .012, OXIDE)
            m.beam((x+.015,.637,2.416), (x+.087,.611,2.402), .01, .012, OXIDE)
        else:
            hub(m, x, .642, [(2.38, .10), (2.344, .097), (2.344, 0)], TYRE, 12)
            m.beam((x-.047,.68,2.352), (x+.053,.628,2.361), .016, .018, BRASS)
        m.box((s*.796, .588, 2.313), (.083, .078, .062), BRASS, bevel=.012)
    m.beam((-.908,.459,2.341), (.271,.422,2.376), .101,.109, STEEL, bevel=.018)
    m.beam((.253,.421,2.376), (.892,.274,2.322), .101,.109, OXIDE, bevel=.015)
    m.box((-.103,.393,2.438), (.392,.137,.023), 25, roll=-.087)
    for s in (-1,1):
        m.box((s*.482,.391-.05*s,2.401), (.065,.212,.071), SEAL, roll=-.108)


def wreck(paint=PAINT):
    m = Mesh()
    coachwork(m,paint)
    front(m)
    m.box((0,.417,-1.988), (1.642,.108,.117), OXIDE, roll=.023, bevel=.019)
    m.box((0,.688,-1.959), (1.387,.148,.102), SEAL, bevel=.023)
    m.box((0,.653,-2.021), (.391,.137,.021), 25, roll=.111)
    m.box((0,.701,.931), (1.681,.25,.303), SEAL, bevel=.033)
    for s in (-1,1):
        wheel(m, s, False)
        wheel(m, s, True)
        m.box((s*.701,.421,-1.877), (.109,.102,.205), SEAL)
        m.box((s*.547,.453,-2.026), (.084,.192,.075), STEEL, roll=.081)
        for i in range(2):
            m.box((s*(.477+i*.124),.688,-2.012), (.101,.081,.039), 21 if s>0 else OXIDE)
        # Faded door rub strips and offset release pulls interrupt the large flanks.
        m.beam((s*.985,.59,-.384), (s*.989,.562,.977), .027,.026, OXIDE)
        m.box((s*.974,.337,.139), (.044,.049,1.558), OXIDE, tilt=.002)
        for z in (-.275,.432):
            m.box((s*.994,.725,z), (.035,.039,.174), SEAL, bevel=.006)
            m.box((s*1.012,.737,z), (.023,.023,.133), STEEL)
        m.beam((s*.993,.805,.224), (s*.992,.355,.343), .016,.015, SEAL)
        # Unupholstered seat backs in the open cabin.
        m.box((s*.419,.721,.018), (.584,.552,.135), 27, tilt=-.194, bevel=.052)
        m.box((s*.419,1.03,-.053), (.347,.158,.14), SEAL, tilt=-.194, bevel=.039)
        m.beam((s*.695,.939,1.134), (s*.107,.954,1.151), .014,.024, SEAL)
    # Keep the same envelope used by the yard's car stacks and collision boxes.
    axes = list(zip(*(p for face, _ in m.faces for p in face)))
    scale = [span/(max(a)-min(a)) for a,span in zip(axes,(2.09,1.39,4.35))]
    mesh = Mesh()
    for face, part in m.faces:
        pts = [tuple(v*k for v,k in zip(p,scale)) for p in face]
        (mesh.quad if len(face)==4 else mesh.tri)(*pts, part, uv=m.uvs.get(face))
        for p,q in zip(face,pts):
            if p in m.normals:
                mesh.normals[q] = unit(tuple(v/k for v,k in zip(m.normals[p],scale)))
    return mesh
