"""Avenue traffic and street furniture. Metres, Y up, vehicle noses at +Z."""
from math import cos, sin, tau
from pathlib import Path
from venice_mesh import Mesh, cross, dot, sub


TYRE, GREEN, AMBER, BLUE = 7, 8, 29, 31
HEAD, TAIL, GLASS, CHROME, YELLOW, WHITE, NAVY = 58, 59, 60, 62, 63, 64, 65
ONYX, SAGE = 69, 70
HIDE, SADDLE = 9, 25


def _face(mesh, material, normal, *vertices):
    """Wind mirrored bodywork and ornaments away from the cabin."""
    a,b,c = vertices[:3]
    if dot(normal,cross(sub(b,a),sub(c,a))) < 0:
        vertices = vertices[::-1]
    (mesh.quad if len(vertices)==4 else mesh.tri)(*vertices,material)


def _section(y, width, rear, front, corner=.16, setback=.16):
    """Eight body stations, in pairs across the four corner radii."""
    x = width - corner
    return ((-x,y,rear),(-width,y,rear+setback),(-width,y,front-setback),(-x,y,front),
            (x,y,front),(width,y,front-setback),(width,y,rear+setback),(x,y,rear))


def _round_section(y,width,rear,front,corner=.159,setback=.237):
    # Three facets per quarter-round put a soft continuous highlight
    # round the car's shoulders without subdividing the door panels.
    stations = _section(y,width,rear,front,corner,setback)
    points = []
    for i in range(0,8,2):
        a,b = stations[i:i+2]
        points.append(a)
        for c,d in ((.5,.134),(.866,.5)):
            u,v = (c,d) if i in (0,4) else (d,c)
            points.append((a[0]+(b[0]-a[0])*u,y,a[2]+(b[2]-a[2])*v))
        points.append(b)
    return points


def _skin(mesh, layers, floor=False, roof=True):
    """Join each sill, belt line and shoulder with one continuous strip."""
    previous = None
    for ring,finish in layers:
        if previous:
            for i in range(len(ring)):
                paint = finish[i] if isinstance(finish,tuple) else finish
                mesh.quad(previous[i-1],previous[i],ring[i],ring[i-1],paint)
        elif floor:
            for j in range(1,len(ring)-1):
                mesh.tri(ring[0],ring[j+1],ring[j],TYRE)
        previous = ring
    if roof:
        for j in range(1,len(ring)-1):
            mesh.tri(ring[0],ring[j],ring[j+1],finish)


def _end(mesh, z, x, y, w, h, paint):
    _face(mesh,paint,(0,0,z),(x-w/2,y-h/2,z),(x+w/2,y-h/2,z),
          (x+w/2,y+h/2,z),(x-w/2,y+h/2,z))


def _side(mesh, x, z, y, w, h, paint):
    _face(mesh,paint,(x,0,0),(x,y-h/2,z-w/2),(x,y+h/2,z-w/2),
          (x,y+h/2,z+w/2),(x,y-h/2,z+w/2))


def _rolling(mesh, start, radius, z):
    """Store the axle in this channel. Tread is projected in wheel space.

    The renderer recognises u < -20 as a rotating part. Radius is also the
    axle height from the roadway. Subtract the same Z midpoint as Mesh.bake
    (which includes the spare on the Trail and both bumpers on the cabs).
    """
    ends = [pt[2] for face,_ in mesh.faces for pt in face]
    tag = (-20.-radius,z-(min(ends)+max(ends))*.5)
    for face,_ in mesh.faces[start:]:
        mesh.uvs[face] = (tag,)*len(face)


def _wheels(mesh, width, radius, axles):
    # Turned commercial tyres with a dished steel hub and vent holes.
    for z in axles:
        start = len(mesh.faces)
        for s in (-1,1):
            def point(u,v,d):
                return s*(width+d),radius+u,z+v
            rim=None
            for scale,d in ((1.,-.19),(1.,-.026),(.922,.011),(.81,.017)):
                edge=[point(scale*radius*cos(i*tau/24),scale*radius*sin(i*tau/24),d)
                      for i in range(24)]
                if rim:
                    for i,a in enumerate(edge):
                        t=(i-.5)*tau/24
                        _face(mesh,TYRE,(s,cos(t),sin(t)),rim[i-1],rim[i],a,edge[i-1])
                rim=edge
            for scale,d,mat in ((.81,.017,TYRE),(.646,.023,CHROME),(.586,.026,TYRE),
                                 (.557,.03,CHROME),(.29,.035,TYRE),(.242,.048,CHROME)):
                _disc(mesh,lambda u,v:point(u,v,d),scale*radius,mat,(s,0,0),24)
            for i in range(8):
                x,y=(.424*radius*f(i*tau/8) for f in (cos,sin))
                _disc(mesh,lambda u,v:point(x+u,y+v,.034),.07*radius,TYRE,(s,0,0),6)
        _rolling(mesh,start,radius,z)


def _roof_sign(m, height):
    # Enamel cap, black lower gasket and a double-sided illuminated insert.
    _skin(m,[
        (_section(height-.069,.39,-.385,-.025,.048,.036),TYRE),
        (_section(height+.014,.39,-.385,-.025,.048,.036),TYRE),
        (_section(height+.028,.387,-.38,-.03,.046,.033),CHROME),
        (_section(height+.173,.348,-.329,-.081,.044,.032),HEAD),
        (_section(height+.193,.342,-.32,-.09,.04,.032),ONYX),
    ])
    for s in (-1,1):
        def sign(x,y):
            return s*x,height+.101+y,-.205+s*(.154-.352*y)
        def ink(x,y,u,v,r=.011):
            dx,dy=u-x,v-y
            scale=r/(dx*dx+dy*dy)**.5
            dx,dy=dx*scale,dy*scale
            _face(m,TYRE,(0,0,s),sign(x-dy,y+dx),sign(x+dy,y-dx),
                  sign(u+dy,v-dx),sign(u-dy,v+dx))
        for stroke in ((-.22,.048,-.125,.048),(-.172,.04,-.172,-.056),
                       (-.108,-.055,-.068,.053),(-.072,.053,-.031,-.055),
                       (-.095,-.021,-.046,-.021),(.012,.054,.09,-.054),
                       (.012,-.054,.09,.054),(.169,-.044,.169,.044),
                       (.135,.046,.203,.046),(.135,-.046,.203,-.046)):
            ink(*stroke)
        for x in (-.274,.274):
            ink(x,-.05,x,.05,.019)


def _tailgate(m,length,belt,canopy,shoulder,suv,cab):
    # Narrow rubber glazing edge and a raised centre brake light follow
    # the rear window rake on both the sloping saloon and upright hatch.
    a,b = canopy[7],shoulder[7]
    def glass(x,t):
        return (x,a[1]+t*(b[1]-a[1]),a[2]+t*(b[2]-a[2])-.009)
    for t,h,w,paint in ((0,.105,a[0],TYRE),(.111,.063,.184,TAIL),
                        (.916,.084,b[0],TYRE)):
        _face(m,paint,(0,1,-1),glass(-w,t),glass(w,t),
              glass(w,t+h),glass(-w,t+h))
    # Chrome hatch pull, shadowed number-plate recess and raised bumper.
    z = -length
    _face(m,TYRE,(0,0,-1),(-.273,belt-.135,z-.005),(.273,belt-.135,z-.005),
          (.226,belt-.29,z-.005),(-.226,belt-.29,z-.005))
    _end(m,z-.014,0,belt-.125,.542,.017,CHROME)
    _plate(m,z-.011,belt-.209,cab)
    _end(m,z-.009,0,.414,1.493,.021,TYRE if suv else CHROME)
    _end(m,z-.018,0,.439,1.474,.026,TYRE)
    _end(m,z-.006,0,.507,1.038,.009,TYRE)
    for s in (-1,1):
        _face(m,TYRE,(0,0,-1),(s*.554,belt-.168,z-.006),(s*.565,belt-.168,z-.006),
              (s*.519,.503,z-.006),(s*.508,.503,z-.006))
        # Recessed reflectors in the raised bumper and a folded diffuser
        # behind the satin tips. Stay within the original park footprint.
        _end(m,z-.009,s*.648,.492,.177,.048,TYRE)
        _end(m,z-.013,s*.648,.492,.153,.026,TAIL)
        _face(m,TYRE,(0,0,-1),(s*.693,.373,z-.007),(s*.666,.31,z+.002),
              (s*.127,.293,z+.007),(s*.069,.363,z-.008))
        # Separate polished finishers below the tailgate.
        for dx,w,h,tint in ((.015,.201,.059,CHROME),(.018,.17,.036,TYRE)):
            _end(m,z-dx,s*.519,.343,w,h,tint)


def _plate(m,z,y,cab=False):
    # The same registration reads left to right from either end. Use
    # raised block strokes so the enamel stays clear without a texture.
    sign=1 if z>0 else -1
    _end(m,z,0,y,.387,.127,AMBER if cab else WHITE)
    _end(m,z+sign*.004,0,y+.05,.365,.018,BLUE)
    ink=z+sign*.007
    # Horizontal bars, then stems. Keep strokes disjoint for clean depth.
    bars={'H':(1,), 'T':(2,), '2':(0,1,2), '3':(0,1,2),
          '4':(1,), '6':(0,1,2), '7':(2,), '9':(0,1,2)}
    stems={'H':(-1,1,-1,1),'T':(0,0),'2':(-1,1),'3':(1,1),
           '4':(1,None,-1,1),'6':(-1,1,-1,None),'7':(),'9':(1,None,-1,1)}
    for x,letter in zip((-.111,-.052,.052,.111),'7T24' if cab else 'H639'):
        for row in bars[letter]:
            _end(m,ink,sign*x,y-.009+(row-1)*.032,.046,.011,TYRE)
        if letter=='7':
            _face(m,TYRE,(0,0,sign),*((sign*(x+u),y+v,ink) for u,v in
                  ((.011,.0175),(.023,.0175),(-.008,-.046),(-.02,-.046))))
        for j,side in enumerate(stems[letter]):
            if side is None:
                continue
            row=j//2 if len(stems[letter])==4 else j
            low=(row-1)*.032+(.0055 if row in bars[letter] else -.0055)
            high=row*.032+(-.0055 if row+1 in bars[letter] or row==0 else .0055)
            _end(m,ink,sign*(x+.0175*side),y-.009+(low+high)/2,.011,high-low,TYRE)
    _end(m,ink,0,y-.009,.023,.011,TYRE)
    for side in (-1,1):
        _end(m,z+sign*.007,.168*side,y,.014,.014,CHROME)


def _nose(m,w,length,belt,cab):
    """Polished surround, dark slatted grille, clear-coated lamp housings."""
    # Main grille and secondary intake have opposing tapers. Both sit
    # behind the plate, with the lower opening recessed into the bumper.
    for y,ht,base,top in ((belt-.142,.21,.275,.359),(.512,.141,.475,.418)):
        for d,rim,material in ((.006,.021,CHROME),(.011,0,TYRE)):
            lo,hi = y-ht/2-rim,y+ht/2+rim
            _face(m,material,(0,0,1),(-base-rim,lo,length+d),(base+rim,lo,length+d),
                  (top+rim,hi,length+d),(-top-rim,hi,length+d))
        for j in range(-1,2):
            _end(m,length+.014,0,y+.26*j*ht,top+base+(top-base)*j*.52,
                 .014,CHROME if y>.6 else ONYX)
    _end(m,length+.017,0,belt-.137,.116,.08,ONYX)
    _end(m,length+.021,0,belt-.137,.083,.021,CHROME)
    _plate(m,length+.019,.516,cab)
    for s in (-1,1):
        # Each lamp has an outer bezel, two projectors and a slim
        # running light confined to the housing, clear of the hood.
        edge = w-.159
        for z,d,tint in ((length+.004,.013,CHROME),(length+.009,0,TYRE)):
            _face(m,tint,(0,0,1),(s*(.401-d),belt-.18-d,z),(s*edge,belt-.225-d,z),
                  (s*edge,belt-.042+d,z),(s*(.367-d),belt-.042+d,z))
        for x,r in ((.642,.055),(.491,.046)):
            for depth,scale,finish in ((.013,1.,CHROME),(.016,.85,GLASS),(.021,.62,HEAD)):
                _disc(m,lambda u,v:(s*(x+u),belt-.124+v,length+depth),r*scale,finish,(0,0,1),16)
        _end(m,length+.021,s*.562,belt-.173,.29,.014,CHROME)
        _end(m,length+.019,s*(edge+.384)/2,belt-.066,edge-.384,.027,HEAD)
        _face(m,HEAD,(0,0,1),(s*.711,belt-.076,length+.018),(s*.74,belt-.076,length+.018),
              (s*.716,belt-.167,length+.018),(s*.702,belt-.157,length+.018))
        # A narrow light pipe rounds the corner into an amber marker.
        for j in range(3):
            def corner(k,y):
                t=k*tau/12
                return s*(edge+.166*sin(t)),belt-y,length-.237+.247*cos(t)
            _face(m,HEAD,(s,0,1),corner(j,.079),corner(j+1,.079),
                  corner(j+1,.053),corner(j,.053))
            _face(m,AMBER,(s,0,1),corner(j,.149),corner(j+1,.149),
                  corner(j+1,.127),corner(j,.127))
        # Lower fog lamp in a swept recess.
        _face(m,TYRE,(0,0,1),(s*.538,.453,length+.008),(s*.703,.453,length+.008),
              (s*.726,.594,length+.008),(s*.489,.568,length+.008))
        for h in (.493,.531,.569):
            _end(m,length+.012,s*.622,h,.139,.017,HEAD if h==.531 else CHROME)


def _stop_light(m,s,length,belt,w):
    """Swept split light guides contained in a dark, radiused reflector."""
    edge=w-.159
    # Depths are measured from the belt crease. Short tapered inboard
    # sections hug the trunk lid while the outboard guide turns upward.
    def strip(paint,d,sections):
        def at(x,y):
            return s*x,belt-y,-length-d
        for (x,u,v),(a,b,c) in zip(sections,sections[1:]):
            _face(m,paint,(0,0,-1),at(x,u),at(a,b),at(a,c),at(x,v))
    strip(TYRE,.006,[(.254,.075,.123),(.321,.072,.169),(.563,.042,.19),(edge,.035,.179)])
    strip(GLASS,.009,[(.273,.081,.118),(.328,.081,.16),(.565,.052,.178),(edge,.044,.169)])
    strip(TAIL,.013,[(.287,.092,.103),(.558,.063,.091),(.58,.061,.089),(edge,.055,.084)])
    strip(TAIL,.014,[(.354,.138,.148),(.552,.137,.16),(.71,.123,.149),(.741,.081,.115)])
    strip(CHROME,.014,[(.339,.114,.125),(.481,.103,.123)])
    for x in (.606,.643,.68):
        strip(TAIL,.015,[(x,.099,.12),(x+.017,.098,.118)])
    strip(TYRE,.017,[(.557,.046,.166),(.567,.044,.164)])
    # Follow the exact same three corner stations as the body. An extra
    # red plane across the top would make bright spikes in the silhouette.
    for mat,d,depths in (
            (GLASS,.009,((.044,.169),(.046,.153),(.052,.135),(.061,.105))),
            (TAIL,.014,((.055,.084),(.057,.086),(.061,.089),(.069,.091)))):
        def corner(k,i):
            t=k*tau/12
            return s*(edge+(.159+d)*sin(t)),belt-depths[k][i],-length+.237-(.237+d)*cos(t)
        for j in range(3):
            _face(m,mat,(s,0,-1),corner(j,0),corner(j+1,0),corner(j+1,1),corner(j,1))
    _side(m,s*(w+.005),-length+.298,belt-.082,.12,.021,TAIL)


def _mirror(m,s,w,nose,belt,paint):
    # Keep the outer edge at the original yawed mirror's tip so placement,
    # authored size and steering pivots remain identical in saved worlds.
    edge = w+.042+.1065*cos(.238)+.073*sin(.238)
    center = edge-.112
    z = nose-.321
    def shell(dy,width,depth):
        return tuple((s*center+x,y,z+dz-.18*s*x)
                     for x,y,dz in _section(belt+dy,width,-depth,depth,.034,.035))
    m.beam((s*(w-.115),belt+.031,z+.061),(s*(center-.062),belt+.094,z),
           .036,.048,TYRE)
    _skin(m,[(shell(.048,.083,.046),TYRE),(shell(.082,.112,.075),TYRE),
             (shell(.132,.11,.071),paint),(shell(.165,.081,.045),paint)],floor=True)
    for d,v,h,tint in ((-.078,.078,.041,GLASS),(.078,.066,.007,WHITE)):
        _face(m,tint,(0,0,d),*((s*(center+u),belt+.106+r,z+d-.18*u)
              for u,r in ((-v,-h),(v,-h),(v,h),(-v,h))))


def _decks(m,upper,pane,paint):
    """Turn the bonnet and boot skin inward at the glass, leaving a hollow cabin."""
    y=upper[0][1]
    w=upper[-4][0]
    fore,aft=pane[4][2],pane[7][2]
    # Follow the rounded perimeter with a structured grid. The bonnet
    # rises gently behind the grille before flattening into the cowl.
    for edge,base in ((upper[4:12],fore),([*upper[12:],*upper[:4]],aft)):
        if base>0:
            edge=[*edge[:4],(-.433,y,edge[3][2]),(0.,y,edge[3][2]),
                  (.433,y,edge[3][2]),*edge[4:]]
        # Inlay the bonnet and boot gaps directly in the deck topology.
        # A separate overlay breaks into dots on a grazing camera move.
        def inset(p):
            x,h,z=p
            return (x-.011 if x>0. else x+.011,h,z)
        edge=[*edge[:4],inset(edge[3]),*edge[4:-4],inset(edge[-4]),*edge[-4:]]
        def section(p,t):
            x,_,z=p
            rise=max(0.,1.-(x/.754)**4)*.061*sin(.5*tau*(t**.81)) if base>0 else 0.
            return x,y+rise,base+(z-base)*t
        stations=(0.,.22,.48,.75,1.) if base>0 else (0.,1.)
        for a,b in zip(stations,stations[1:]):
            for j,(p,q) in enumerate(zip(edge,edge[1:])):
                part=TYRE if j in (3,len(edge)-5) else paint
                _face(m,part,(0,1,0),section(p,a),section(q,a),section(q,b),section(p,b))
    for sign in (-1,1):
        a,b,c,d = pane[:4] if sign<0 else pane[7:3:-1]
        for p,q in ((a,b),(b,c),(c,d)):
            _face(m,paint,(0,1,0),p,q,(sign*w,y,q[2]),(sign*w,y,p[2]))


def _cabin(m,cab):
    """Two-tone bolsters, adjustable headrests, a binnacle and a rear bench."""
    m.box((0,.271,-.233),(1.539,.067,2.332),TYRE)
    m.box((0,.574,-.785),(1.457,.246,.462),HIDE)
    m.box((0,.776,-1.069),(1.412,.437,.224),TYRE,tilt=-.233)
    m.box((0,.778,.904),(1.535,.26,.439),TYRE)
    m.box((0,.814,.686),(1.44,.069,.055),HIDE)
    m.box((0,.638,.325),(.197,.09,.686),TYRE)
    m.box((0,1.24 if cab else 1.177,.568),(.241,.067,.035),TYRE,bevel=.01)
    m.box((0,1.29 if cab else 1.225,.6),(.033,.094,.032),TYRE)
    m.box((0,.868,.676),(.32,.174,.042),TYRE,bevel=.016)
    _face(m,GLASS,(0,0,-1),(-.14,.799,.654),(.14,.799,.654),
          (.14,.938,.654),(-.14,.938,.654))
    m.box((.393,.922,.813),(.448,.119,.2),TYRE,bevel=.048)
    m.box((0,.866,-1.246),(1.22,.034,.303),TYRE)
    for side in (-1,1):
        x=side*.393
        m.box((x,.428,.217),(.457,.253,.471),TYRE)
        m.box((x,.573,.217),(.484,.084,.484),HIDE,bevel=.029)
        m.box((x,.805,-.082),(.455,.571,.15),TYRE,tilt=-.174,bevel=.061)
        m.box((x,.823,-.009),(.311,.429,.046),HIDE,tilt=-.174,bevel=.019)
        for sign in (-1,1):
            m.box((x+.166*sign,.839,-.014),(.104,.467,.132),HIDE,tilt=-.174,bevel=.044)
            m.box((x+.067*sign,1.095,-.123),(.017,.129,.017),CHROME)
        m.box((x,1.197 if cab else 1.166,-.124),(.254,.157,.14),HIDE,bevel=.051)
        m.box((x,1.007,-1.041),(.226,.133,.134),HIDE,bevel=.042)
    for i in range(16):
        def point(j,r):
            return .393+r*cos(tau*j/16),.928+r*sin(tau*j/16),.572+.27*r*sin(tau*j/16)
        m.quad(point(i,.169),point(i+1,.169),point(i+1,.137),point(i,.137),TYRE)
    m.box((.393,.928,.594),(.316,.043,.057),TYRE)
    m.beam((.393,.858,.73),(.393,.926,.589),.11,.063,TYRE)


def _doors(m,cab,paint,nose):
    """Split the shell at four jambs, sharing the exact cuts along each side.

    OWM's vehicle UVs encode a pivot. Six units per seat separate the
    four independent hinges from the rolling hardware and regular UVs.
    """
    hinge,front,sill,belt=.929,.905 if cab else .86,.445,.921
    header,rake=(1.406,.462) if cab else (1.356,.271)
    # Leave the narrow centre post in place even with both doors open.
    # The rear cut kicks forward by the wheel and follows the C-pillar.
    rear,post,foot,waist,top=-.144,-.178,-.937,-1.187,-.815
    def cuts(y):
        u=min(1.,max(0.,(y-sill)/(belt-sill)))
        t=min(1.,max(0.,(y-belt)/(header-belt)))
        return (foot+(waist-foot)*u+(top-waist)*t, post-.044*t,
                rear-.044*t, front+(rake-front)*t)

    faces,m.faces=m.faces,[]
    ends=[pt[2] for poly,_ in faces for pt in poly]
    mid=(min(ends)+max(ends))*.5
    def tag(poly,side,aft):
        seat=(side<0)+2*aft
        pivot=(20.+6*seat+hinge,(post if aft else front)-mid)
        m.uvs[poly]=(pivot,)*len(poly)

    # The only full-length side strips here are the metal, glass,
    # sill and upper window surround. Cut all four at the same lines.
    edges=set()
    for poly,finish in faces:
        xs,ys,zs=zip(*poly)
        if ((min(xs)<.69 and max(xs)>-.69) or min(ys)<sill or max(ys)>header+.0001
                or min(zs)>-.4 or max(zs)<.2):
            m.faces.append((poly,finish))
            continue
        spans={}
        for x,y,z in poly:
            spans.setdefault((x,y),[]).append(z)
        if len(spans)!=2 or any(len(z)!=2 for z in spans.values()):
            m.faces.append((poly,finish))
            continue
        def row(x,y):
            a,b=sorted(spans[x,y])
            return [(x,y,min(b,max(a,z))) for z in (a,*cuts(y),b)]
        p,q=spans
        a,b=row(*p),row(*q)
        if min(xs)>0 and min(ys)<belt and max(ys)<=belt:
            edges.update(spans)
        reverse=spans[p][0]>spans[p][1]
        for j in range(5):
            strip=tuple(dict.fromkeys((a[j],a[j+1],b[j+1],b[j])))
            if len(strip)<3: continue
            if reverse: strip=strip[::-1]
            m.faces.append((strip,finish))
            if j in (1,3): tag(strip,1 if xs[0]>0 else -1,j==1)

    profile=sorted(edges,key=lambda p:p[1])
    inner,back=hinge-.126,hinge-.195
    for s in (-1,1):
        def panel(*points):
            poly=tuple((s*x,y,z) for x,y,z in points)
            m.faces.append((poly if s>0 else poly[::-1],TYRE))
        # Continuous step and fixed jamb returns. A small clearance keeps
        # the moving steel fold off the stationary rubber when shut.
        panel((back,sill,foot),(hinge-.019,sill,foot),
              (hinge-.019,sill,front),(back,sill,front))
        panel((back,sill,foot),(back,.303,foot),(back,.303,front),(back,sill,front))
        m.box((s*.767,.679,(post+rear)*.5),(.068,.481,rear-post),TYRE)
        for aft in (False,True):
            j=0 if aft else 2
            low=cuts(sill)[j:j+2]
            high=cuts(belt)[j:j+2]
            roof=cuts(header)[j:j+2]
            def fold(e,inset,offset):
                # Reuse the metal profile down to the last bevel, so the
                # black jamb can't poke out through the door when closed.
                for (x,y),(u,v) in zip(profile,profile[1:]):
                    a,b=cuts(y)[j+e]+offset,cuts(v)[j+e]+offset
                    quad=((inset,y,a),(x,y,a),(u,v,b),(inset,v,b))
                    positive_z=(e==1) if inset==inner else (e==0)
                    panel(*(quad if positive_z else quad[::-1]))
            for e,side in enumerate((-1,1)):
                d=.004*side
                t,r=high[e]+d,roof[e]+d
                fold(e,back,d)
                panel((back,belt,t),(.823,belt,t),(.718,header,r),(.638,header,r))

            start=len(m.faces)
            # Inside panel, outer folded edge and weather seals. The pull
            # and latch follow the door rather than floating in the opening.
            panel((inner,sill,low[1]),(inner,belt,high[1]),
                  (inner,belt,high[0]),(inner,sill,low[0]))
            panel((inner,belt,high[0]),(inner,belt,high[1]),
                  (.823,belt,high[1]),(.823,belt,high[0]))
            for e,side in enumerate((-1,1)):
                t,r=high[e],roof[e]
                fold(e,inner,0.)
                m.beam((s*.821,belt,t-side*.012),(s*.718,header,r-side*.012),
                       .032,.037,TYRE)
            m.box((s*.718,header-.014,sum(roof)*.5),(.034,.031,roof[1]-roof[0]),TYRE)
            middle=sum(low)*.5
            _side(m,s*(inner-.019),middle,(sill+belt)*.5,low[1]-low[0]-.13,(belt-sill)*.68,ONYX)
            m.box((s*(inner-.049),(sill+belt)*.5,middle),(.087,.047,.43),HIDE)
            _side(m,s*(inner-.025),low[1]-.218,belt-.132,.137,.032,CHROME)
            handle=-.84 if aft else .126
            _side(m,s*.926,handle,.744,.217,.048,TYRE)
            m.box((s*.938,.756,handle),(.028,.032,.194),CHROME,bevel=.01)
            _side(m,s*.953,handle+.061,.756,.009,.016,TYRE)
            if not aft:
                _mirror(m,s,.918,nose-(.112 if cab else 0.),.887,paint)
            if cab:
                for k in range(9 if aft else 6):
                    z=post-.054-.088*k if aft else rear+.054+.088*k
                    _side(m,s*.926,z,.541+.088*((k+aft)%2),.088,.088,TYRE)
                if not aft:
                    for x,r,tint in ((.934,.158,TYRE),(.936,.144,YELLOW),(.939,.132,TYRE)):
                        _disc(m,lambda u,v:(s*x,.641+u,.59+v),r,tint,(s,0,0),16)
                    _side(m,s*.942,.59,.706,.181,.044,YELLOW)
                    _side(m,s*.942,.59,.621,.05,.129,YELLOW)
            for poly,_ in m.faces[start:]:
                tag(poly,s,aft)
        # Recessed gaps stay fixed to the jamb, behind the swinging leaf.
        _face(m,TYRE,(s,0,0),(s*.921,sill,foot-.011),(s*.921,sill,foot),
              (s*.921,.833,cuts(.833)[0]),(s*.921,.833,cuts(.833)[0]-.011))
        _side(m,s*.921,front+.0055,.639,.011,.388,TYRE)
    _cabin(m,cab)
    return m


def _coachwork(m,w,length,belt,paint,suv):
    """Loft the lower valance, pressed lower crease and rolled shoulders."""
    def panel(y,width,finish,offset=0,lead=0):
        return _round_section(y,width,-length+offset,length-lead),finish
    lighting=(paint,paint,paint,paint,paint,TYRE,TYRE,TYRE)*2
    rings=[
        panel(.192,w-.096,TYRE,.138,.127),
        panel(.231,w-.059,TYRE,.066,.062),
        panel(.274,w-.033,TYRE,.026,.022),
        panel(.314,w-.018,TYRE,.012,.015),
        panel(.334,w-.012,CHROME,.01,.008),
        panel(.370,w-.004,paint,.004,.002),
        panel(.407,w-.003,paint),
        panel(.445,w-.007,paint),
        panel(.499,w-.021,paint),
        panel(.594,w-.012,paint),
        panel(belt-.201,w,paint),
        panel(belt-.109,w+.002,lighting),
        panel(belt-.061,w-.001,lighting),
        panel(belt-.034,w-.006,lighting),
        panel(belt-.019,w-.014,paint,.004,.013),
        panel(belt-.005,w-.021,paint,.013,.032),
        panel(belt+.013,w-.037,paint,.04,.066),
        panel(belt+.025,w-.056,paint,.067,.105),
        panel(belt+.034,w-.08,paint,.102,.138),
    ]
    _skin(m,rings,floor=True,roof=suv)
    return rings[-1][0]


def _car_wheels(m,w,length,paint,cab):
    """Turned sidewall, five split spokes and a flared body-colour lip."""
    steps = 32
    radius = .326
    for z in (-length+.931,length-.94):
        for s in (-1,1):
            start=len(m.faces)
            def point(u,v,d):
                return (s*(w+d),radius+u,z+v)
            def circle(i,r,d):
                return point(r*cos(tau*i/steps),r*sin(tau*i/steps),d)
            rings=[(.305,-.181),(.326,-.15),(.326,-.013),(.321,.012),
                   (.309,.025),(.279,.032),(.231,.028),(.22,.034),(.212,.038),(.201,.027)]
            for i in range(steps):
                for j,((r,a),(q,b)) in enumerate(zip(rings,rings[1:])):
                    finish=CHROME if j>=6 else TYRE
                    if s>0:
                        m.quad(circle(i,r,a),circle(i+1,r,a),
                               circle(i+1,q,b),circle(i,q,b),finish)
                    else:
                        m.quad(circle(i,q,b),circle(i+1,q,b),
                               circle(i+1,r,a),circle(i,r,a),finish)
            _disc(m,lambda u,v:point(u,v,.011),.209,TYRE,(s,0,0),steps)
            _disc(m,lambda u,v:point(u,v,.015),.163,NAVY,(s,0,0),24)
            _face(m,21,(s,0,0),point(-.056,-.115,.017),point(.059,-.115,.017),
                  point(.037,-.156,.017),point(-.044,-.155,.017))
            for i in range(5):
                a=tau*i/5
                def spoke(r,h,d):
                    return point(r*cos(a)-h*sin(a),r*sin(a)+h*cos(a),d)
                for side in (-1,1):
                    end=(.02 if cab else .07)*side
                    heel,neck=spoke(.045,0,.045),spoke(.056,.037*side,.039)
                    tip,toe=spoke(.198,end+.011*side,.031),spoke(.197,end-.009*side,.039)
                    _face(m,CHROME,(s,0,0),heel,neck,tip,toe)
                    _face(m,NAVY,(s,0,0),neck,tip,spoke(.198,end+.017*side,.02),
                          spoke(.056,.042*side,.023))
                _disc(m,lambda u,v:spoke(.045+u,v,.053),.009,TYRE,(s,0,0),8)
            _disc(m,lambda u,v:point(u,v,.051),.062,CHROME,(s,0,0))
            _disc(m,lambda u,v:point(u,v,.055),.031,TYRE,(s,0,0))
            _rolling(m,start,radius,z)
            # The outer flare follows the arch down to the side skirt,
            # fading into the door skin without intruding on its travel.
            def lip(i,r,d):
                a=(i/24-.5)*3.29
                return point(r*cos(a),r*sin(a),d)
            for i in range(24):
                for r,d,q,e,tint in ((.312,.007,.351,.045,TYRE),
                                      (.351,.045,.362,.045,TYRE),
                                      (.362,.045,.381,.041,paint),
                                      (.381,.041,.398,.025,paint),
                                      (.398,.025,.43,-.028,paint)):
                    _face(m,tint,(s,0,0),lip(i,r,d),lip(i,q,e),lip(i+1,q,e),lip(i+1,r,d))


def _split_strip(points,axis,value):
    """Split a convex body panel, sharing exact intersections along the cut."""
    lo,hi=[],[]
    a=points[-1]
    for b in points:
        if (a[axis]-value)*(b[axis]-value)<0:
            t=(value-a[axis])/(b[axis]-a[axis])
            hit=tuple(x+(y-x)*t for x,y in zip(a,b))
            lo.append(hit)
            hi.append(hit)
        if b[axis]<=value: lo.append(b)
        if b[axis]>=value: hi.append(b)
        a=b
    return [tuple(part) for part in (lo,hi) if len(part)>2]


def _sculpt(m,length,roof,estate=False):
    """Bow the glazing, crown the roof and tuck both aprons under the body.

    A shared displacement field keeps the lenses, reveals and separate door
    surfaces seated on the metal. Additional stations go only on the long
    panels that cross an inflection. The rolling hardware stays circular.
    """
    def ramp(v):
        v=min(1.,max(0.,v))
        return v*v*(3.-2.*v)
    def shape(point):
        x,y,z=point
        if y>roof:
            return point
        if abs(z)>length-.47:
            q=ramp((abs(z)-length+.47)/.453)
            side=(x/.918)**2
            # Round the quarter panels and push the shoulder back from
            # the leading bumper. Let the boot edge kick up very slightly.
            lip=ramp((.342-y)/.128)
            upper=ramp((y-.545)/.382)
            arm=.111*side+.093*lip+(.062 if z>0 else .054)*upper
            if z<0:
                arm+=.028*ramp((y-.45)/.116)
            z+=(-1 if z>0 else 1)*q*arm
            y+=q*(.033*lip+(-.068 if z>0 else .042)*upper)
        elif y>.9211 and not estate and abs(z+.209)<1.627 and z<length-1.15:
            # The centre of each pane leads its corners. In the upper
            # third the rake rolls continuously into the roof shoulder.
            h=min(1.,(y-.916)/(roof-.916))
            top=ramp((h-.43)/.57)
            end=abs(z+.209)
            corner=ramp((end-.454)/.808)
            outer=ramp((abs(x)-.209)/.562)
            pane=max(0.,1.-(x/.798)**2)
            curve=.036*sin(tau*.5*h)+.063*pane*sin(tau*.43*h)
            z+=(1. if z>-.209 else -1.)*corner*(curve-.063*top)
            y-=top*(.045*outer+.081*corner+.009*corner*outer)
            x*=1.+(.024*sin(tau*.5*h)-.047*top)*outer*(1.-ramp((abs(x)-.794)/.112))
        return (x,y,z)

    result=Mesh()
    for face,mat in m.faces:
        uv=m.uvs.get(face)
        if uv and uv[0][0]<-20:
            result.faces.append((face,mat))
            result.uvs[face]=uv
            continue
        xs,ys,zs=zip(*face)
        parts=[face]
        cuts=[]
        shell=mat in (YELLOW,NAVY,GLASS,0) or min(abs(x) for x in xs)>.683
        if not estate and shell and min(ys)<1.234 and max(ys)>1.28:
            cuts.extend((1,.916+(roof-.916)*t) for t in (.33,.66))
        if max(ys)>.216 and max(abs(z) for z in zs)>length-.46:
            cuts.extend((0,x) for x in (-.433,0.,.433))
        elif not estate and max(ys)>.91 and (shell or max(abs(z) for z in zs)>.845):
            cuts.extend((0,x) for x in (-.546,-.288,0.,.288,.546))
        if max(abs(z) for z in zs)>length-.46 and max(ys)>.32:
            cuts.extend((2,s*(length-.47)) for s in (-1,1))
        if not estate and shell and max(ys)>1.005:
            cuts.extend((2,z) for z in (-.876,-.477,.346))
        for axis,value in cuts:
            if min((xs,ys,zs)[axis])<value<max((xs,ys,zs)[axis]):
                parts=[p for cell in parts for p in _split_strip(cell,axis,value)]
        for part in parts:
            poly=tuple(shape(point) for point in part)
            polygons=[poly] if len(poly)<=4 else [(poly[0],poly[j-1],poly[j]) for j in range(2,len(poly))]
            for polygon in polygons:
                result.faces.append((polygon,mat))
                if uv:
                    result.uvs[polygon]=(uv[0],)*len(polygon)
    return result


def _car(key):
    m = Mesh()
    cab, suv = key=='taxi', key=='wagon'
    paint = YELLOW if cab else CHROME if suv else NAVY
    length = 2.43 if suv else 2.51 if cab else 2.32
    w = .954 if suv else .918
    belt = 1.026 if suv else .887
    roof = 1.722 if suv else 1.485 if cab else 1.435
    # A rolled rocker, a near vertical door and an angled shoulder. The
    # light clusters are inlaid into the corners as well as the end panels.
    upper=_coachwork(m,w,length,belt,paint,suv)
    # The windshield, side windows and painted pillars meet on shared
    # edges. The taller wagon has a straight rear hatch and a long roof.
    rear = -length + (.171 if suv else .83 if cab else .625)
    nose = length - (1.17 if suv else 1.288)
    c = w-.095
    canopy = _section(belt+.034,c,rear,nose,.123,.12)
    if not suv:
        _decks(m,upper,canopy,paint)
    shoulder = _section(roof-.079,c-.105,rear+(.176 if suv else .695),nose-.633,.109,.104)
    # An empty decorative wagon uses smoke glass. The drivable cars have
    # proper interiors behind transmissive panes, including the door glass.
    pane=GLASS if suv else 0
    _skin(m,[
        (canopy,paint),
        (shoulder,(pane,paint)*4),
        (_section(roof-.055,c-.114,rear+(.193 if suv else .712),nose-.651,.111,.106),paint),
        (_section(roof-.031,c-.137,rear+(.218 if suv else .743),nose-.68,.11,.101),paint),
        (_section(roof-.014,c-.17,rear+(.251 if suv else .779),nose-.71,.098,.085),paint),
        (_section(roof-.004,c-.22,rear+(.313 if suv else .83),nose-.752,.091,.079),paint),
        (_section(roof,c-.311,rear+(.39 if suv else .894),nose-.818,.081,.073),paint),
    ])
    if suv:
        _skin(m,[(_section(belt+.033,.614,nose-.029,length-.161,.143,.133),paint),
                 (_section(belt+.063,.529,nose+.01,length-.341,.123,.136),paint),
                 (_section(belt+.075,.378,nose+.033,length-.512,.113,.141),paint)])
    # Sun strip and the two wiper blades lie on the actual pane plane.
    def wind(x,t):
        return (x,canopy[4][1]*(1-t)+shoulder[4][1]*t,nose-.633*t+.008)
    for t,h,wide in ((0,.048,.695),(.926,.074,.599)):
        _face(m,TYRE,(0,1,1),wind(-wide,t),wind(wide,t),wind(wide,t+h),wind(-wide,t+h))
    for s in (-1,1):
        _face(m,TYRE,(0,1,1),wind(s*.052,.041),wind(s*.604,.105),
              wind(s*.604,.131),wind(s*.052,.065))
        a,b = canopy[1],shoulder[1]
        for z in ((-.95,.144) if suv else (-.151,)):
            def divider(dx,t):
                return (s*(-a[0]*(1-t)-b[0]*t+.012),a[1]*(1-t)+b[1]*t,z+dx-.044*t)
            _face(m,TYRE,(s,0,0),divider(-.05,0),divider(.05,0),
                  divider(.05,1),divider(-.05,1))
        # Bright sill returns and a rubber header track the glass rake.
        _side(m,s*(c+.004),(rear+nose)/2,belt+.052,nose-rear-.229,.033,CHROME)
        _side(m,s*(c-.094),(b[2]+shoulder[2][2])/2,roof-.103,
              shoulder[2][2]-b[2],.041,TYRE)
        _side(m,s*(w+.006),-.144,(belt+.46)/2,.015,belt-.46,TYRE)
        _side(m,s*(w+.009),-.034,.414,2.124,.054,TYRE if suv else CHROME)
        _side(m,s*(w+.009),length-.316,belt-.068,.168,.042,AMBER)
        if suv:
            for z in (-.84,.126):
                _side(m,s*(w+.008),z,belt-.143,.217,.048,TYRE)
                _side(m,s*(w+.013),z,belt-.129,.194,.027,CHROME)
            for bottom,top in ((-.984,-1.196),(.86,.86)):
                _face(m,TYRE,(s,0,0),(s*(w+.003),.44,bottom),(s*(w+.003),.44,bottom+.011),
                      (s*(w+.003),belt-.054,top+.011),(s*(w+.003),belt-.054,top))
            _mirror(m,s,w,nose,belt,paint)
            for z in (-1.615,.245):
                m.box((s*.566,roof+.005,z),(.092,.113,.242),TYRE,bevel=.021)
            m.box((s*.566,roof+.071,-.68),(.068,.051,2.134),CHROME,bevel=.016)
            for j in range(4):
                _side(m,s*(w+.006),1.249+j*.046,.863,.026,.091,TYRE)
        _stop_light(m,s,length,belt,w)
    _tailgate(m,length,belt,canopy,shoulder,suv,cab)
    _nose(m,w,length,belt,cab)
    if suv:
        _wagon_axles(m,w,w+.03,.365,(-length+.931,length-.94))
    else:
        _doors(m,cab,paint,nose)
        _car_wheels(m,w,length,paint,cab)
    if cab:
        _roof_sign(m,roof)
    return _sculpt(m,length,roof,estate=suv)


def _disc(m, point, radius, finish, normal, count=12):
    """A circular inset in a lamp, hub or instrument surface."""
    rim = [point(radius*cos(i*tau/count),radius*sin(i*tau/count)) for i in range(count)]
    for i in range(2,count):
        _face(m,finish,normal,rim[0],rim[i-1],rim[i])


def _wagon_alloy(m, point, normal, radius):
    count = 24
    def radial(i,f,d):
        return point(radius*f*cos(i*tau/count),radius*f*sin(i*tau/count),d)
    profile = ((.972,-.23,1,-.205),(1,-.205,1,-.044),(1,-.044,.957,-.012),
               (.957,-.012,.913,0),(.913,0,.713,.005),(.713,.005,.669,-.008))
    for i in range(count):
        c,s = cos((i+.5)*tau/count),sin((i+.5)*tau/count)
        outward = sub(point(c,s,0),point(0,0,0))
        for f,d,g,e in profile:
            _face(m,TYRE,outward,radial(i,f,d),radial(i+1,f,d),
                  radial(i+1,g,e),radial(i,g,e))
    # Nested profiles cast two crisp metal rings around dark spoke pockets.
    r = radius*.672
    for finish,size,d,n in ((TYRE,.689*radius,-.016,count),(CHROME,r,.004,count),
                            (TYRE,.918*r,.009,count),(CHROME,.309*r,.02,12),
                            (ONYX,.206*r,.022,12)):
        _disc(m,lambda u,v:point(u,v,d),size,finish,normal,n)
    for i in range(5):
        a = i*tau/5
        def blade(q,w,d=.013):
            return point(r*(q*cos(a)-w*sin(a)),r*(q*sin(a)+w*cos(a)),d)
        for sign in (-1,1):
            k=.112*sign
            _face(m,CHROME,normal,blade(.252,k),blade(.252,0,.021),
                  blade(.949,.38*k,.018),blade(.927,k))
        _disc(m,lambda u,v:blade(.25+u,v,.022),.035,TYRE,normal,6)


def _wagon_axles(m, width, reach, radius, axles):
    for z in axles:
        for s in (-1,1):
            start = len(m.faces)
            _wagon_alloy(m,lambda u,v,d:(s*(reach+d),radius+u,z+v),(s,0,0),radius)
            _rolling(m,start,radius,z)
            # Flared lips turn inward over the tread, following the arch
            # into a near-vertical cut at both ends of the wheel opening.
            def arch(t,x,r):
                return s*x,radius+r*cos(t),z+r*sin(t)
            steps = 16
            for j in range(steps):
                t,q = ((i/steps-.5)*3.34 for i in (j,j+1))
                p = radius+.027
                b = p+.019
                out = reach+.016
                _face(m,TYRE,(s,0,0),arch(t,out,p),arch(t,out,b),
                      arch(q,out,b),arch(q,out,p))
                _face(m,ONYX,(0,cos(t),sin(t)),
                      arch(t,out,b),arch(q,out,b),arch(q,width-.004,b+.021),
                      arch(t,width-.004,b+.021))
                # Black wheel-well liner behind the gap. Prevents a bright
                # ribbon of body colour peeking out as the tyres rotate.
                liner=width+.006
                _face(m,TYRE,(s,0,0),arch(t,liner,radius-.025),arch(t,liner,b),
                      arch(q,liner,b),arch(q,liner,radius-.025))


def _bucket(m,x):
    """Saddle leather bucket with dark piping, inclined bolster and headrest."""
    def edge(y,w,rear,front):
        return tuple((x+dx,y,z) for dx,y,z in _section(y,w,rear,front,.056,.052))
    _skin(m,[(edge(.335,.207,-.227,.28),TYRE),
             (edge(.632,.244,-.231,.307),TYRE),
             (edge(.679,.286,-.272,.36),HIDE),
             (edge(.768,.275,-.257,.36),HIDE),
             (edge(.79,.244,-.178,.332),SADDLE)])
    _skin(m,[(edge(.69,.263,-.296,-.147),HIDE),
             (edge(1.16,.258,-.371,-.186),HIDE),
             (edge(1.298,.19,-.37,-.215),SADDLE)])
    _face(m,SADDLE,(0,0,1),(x-.154,.792,-.147),(x+.154,.792,-.147),
          (x+.168,1.202,-.183),(x-.168,1.202,-.183))
    for y in (.89,1.018,1.146):
        z = -.142-.087*(y-.792)
        _face(m,HIDE,(0,0,1),(x-.16,y,z),(x+.16,y,z),(x+.16,y+.009,z),(x-.16,y+.009,z))
    m.box((x,1.328,-.304),(.132,.105,.076),CHROME,through='y')
    _skin(m,[(edge(1.344,.134,-.371,-.231),HIDE),
             (edge(1.479,.13,-.393,-.235),HIDE),
             (edge(1.511,.091,-.367,-.252),SADDLE)],floor=True)


def _cockpit(m):
    # Driver (+X) and passenger. Bench animation rests on the cushion at
    # (±.40, .79, -.05) in road coordinates, or (±.40, -.14, -.05) local.
    for x in (-.4,.4):
        _bucket(m,x)
    m.box((0,.968,.735),(1.594,.294,.343),TYRE)
    m.box((0,1.113,.719),(1.616,.071,.368),HIDE)
    m.box((0,.965,.55),(.308,.234,.085),CHROME)
    _face(m,GLASS,(0,0,-1),(-.139,.901,.502),(.139,.901,.502),
          (.139,1.064,.502),(-.139,1.064,.502))
    for x in (.314,.486):
        _disc(m,lambda u,v:(x+u,1.036+v,.557),.074,CHROME,(0,0,-1),10)
        _disc(m,lambda u,v:(x+u,1.036+v,.552),.064,GLASS,(0,0,-1),10)
    # The wheel is inclined to match elbow reach. Its spokes attach to
    # a short steering column that runs back into the dashboard.
    def wheel(x,y):
        return .4+x,1.14+.958*y,.42+.287*y
    # Swept leather rim. Samples at 30 and 150 degrees line up exactly
    # with the two gloved contacts in steeringGrip.
    def rim(t,p):
        a,b=t*tau/24,p*tau/6
        r = .175+.019*cos(b)
        x,y,z = wheel(r*cos(a),r*sin(a))
        point = (x,y-.019*.287*sin(b),z+.019*.958*sin(b))
        m.normals[point]=(cos(b)*cos(a),.958*cos(b)*sin(a)-.287*sin(b),
                         .287*cos(b)*sin(a)+.958*sin(b))
        return point
    for i in range(24):
        for j in range(6):
            m.quad(rim(i,j),rim(i+1,j),rim(i+1,j+1),rim(i,j+1),TYRE)
    m.beam((.4,1.047,.592),(.4,1.14,.412),.064,.064,TYRE)
    for a in (0,tau/2,.75*tau):
        _face(m,CHROME,(0,0,-1),
              *(wheel(r*cos(a)-h*sin(a),r*sin(a)+h*cos(a))
                for r,h in ((.03,-.029),(.03,.029),(.16,.016),(.16,-.016))))
    _disc(m,lambda u,v:(.4+u,1.14+v,.386),.061,TYRE,(0,0,-1),10)
    m.box((0,.629,-.023),(.189,.568,.724),TYRE)
    m.box((0,.919,-.177),(.194,.046,.387),HIDE)
    m.beam((0,.879,.229),(0,1.013,.19),.034,.036,CHROME)
    m.box((0,1.026,.188),(.072,.056,.072),TYRE)


def _bus():
    m = Mesh()
    w,z = 1.243,5.827
    # White lower panels, a navy and gold belt and a smoked window band.
    # The upper windshield inclines as the front rolls into the roof.
    _skin(m,[
        (_round_section(.218,w-.11,-z+.099,z-.099),TYRE),
        (_round_section(.299,w-.028,-z+.023,z-.023),NAVY),
        (_round_section(.45,w,-z,z),NAVY),
        (_round_section(.489,w-.003,-z+.005,z-.005),TYRE),
        (_round_section(1.035,w,-z,z),WHITE),
        (_round_section(1.275,w,-z,z),BLUE),
        (_round_section(2.565,w,-z,z),GLASS),
        (_round_section(2.918,w-.024,-z,z-.064),NAVY),
        (_round_section(3.032,w-.072,-z+.038,z-.123),WHITE),
        (_round_section(3.094,w-.159,-z+.122,z-.244),WHITE),
    ],floor=True)
    for s in (-1,1):
        _side(m,s*(w+.012),0,1.07,11.33,.061,YELLOW)
        _side(m,s*(w+.012),0,.649,11.33,.224,BLUE)
        _side(m,s*(w+.012),0,2.897,11.32,.089,CHROME)
        # Continuous rubber gaskets, opening upper lights and their
        # individual latches. The door frames cover the window strip.
        for h in (1.302,2.535):
            _side(m,s*(w+.012),0,h,11.29,.062,TYRE)
        _side(m,s*(w+.012),0,2.232,11.29,.052,TYRE)
        _side(m,s*(w+.013),0,2.253,11.29,.009,CHROME)
        for j in range(8):
            post=-4.126+1.216*j
            _side(m,s*(w+.014),post,1.92,.097,1.29,TYRE)
            _side(m,s*(w+.017),post-.037,1.92,.012,1.22,CHROME)
            _side(m,s*(w+.018),post-.146,2.251,.135,.057,NAVY)
        for edge in (-5.44,5.41):
            _side(m,s*(w+.015),edge,1.92,.104,1.29,TYRE)
        # Rolled wheel-arch trim, with a narrow silver edge on top.
        for axle in (-3.513,3.438):
            for i in range(10):
                def arch(j,rise):
                    t=tau*j/20
                    return s*(w+.017),.483+rise*sin(t),axle+rise*cos(t)
                for lo,hi,part in ((.486,.549,TYRE),(.549,.567,CHROME)):
                    _face(m,part,(s,0,0),arch(i,lo),arch(i+1,lo),arch(i+1,hi),arch(i,hi))
        _side(m,s*(w+.015),-4.873,.777,1.047,.491,NAVY)
        for j in range(6):
            _side(m,s*(w+.018),-4.873,.607+j*.068,.984,.013,CHROME)
        # Three round modules sit in each corner tower, with separate
        # amber indicators, ruby tail lights and clear reversing lenses.
        _end(m,-z-.005,.905*s,.824,.253,.701,TYRE)
        for h,part in ((1.041,AMBER),(.824,TAIL),(.607,WHITE)):
            for r,d,mat in ((.099,.008,CHROME),(.088,.012,part),(.057,.016,TYRE),(.046,.019,part)):
                _disc(m,lambda u,v:(s*.905+u,h+v,-z-d),r,mat,(0,0,-1),12)
        _end(m,-z-.017,.896*s,2.74,.287,.099,TYRE)
        _end(m,-z-.021,.896*s,2.74,.245,.053,TAIL)
        _end(m,z+.021,.948*s,2.782,.141,.073,AMBER)
        _side(m,s*(w+.009),-z+.299,.848,.093,.316,TYRE)
        _side(m,s*(w+.015),-z+.299,.848,.061,.264,TAIL)
        _side(m,s*(w+.015),z-.321,.798,.139,.073,AMBER)
        m.box((s*(w+.074),2.067,z-.395),(.219,.379,.139),NAVY,bevel=.031)
        _end(m,z-.468,s*(w+.074),2.066,.171,.315,GLASS)
        m.beam((s*1.19,2.463,z-.403),(s*(w+.074),2.217,z-.403),.042,.048,TYRE)
        m.beam((s*.884,1.299,z+.014),(s*.519,1.481,z+.014),.034,.014,TYRE)
        m.beam((s*.926,1.515,z+.014),(s*.115,1.413,z+.014),.037,.014,TYRE)
        for end,paint in ((1,HEAD),(-1,TAIL)):
            _face(m,paint,(0,1,0),(s*.635,3.106,end*(z-.25)),(s*.921,3.106,end*(z-.25)),
                  (s*.921,3.106,end*(z-.358)),(s*.635,3.106,end*(z-.358)))
    # Double folding doors with narrow reflective stiles.
    for at in (4.799,-1.59):
        _side(m,w+.026,at,1.434,1.244,2.248,NAVY)
        for s in (-1,1):
            _side(m,w+.041,at+s*.288,1.591,.478,1.729,GLASS)
            _side(m,w+.043,at+s*.288,.53,.493,.235,CHROME)
        _side(m,w+.048,at,1.47,.048,2.152,CHROME)
    _end(m,z+.021,0,1.921,.054,1.292,NAVY)
    _end(m,z+.021,0,1.231,2.16,.081,NAVY)
    _end(m,z+.021,0,.718,.435,.164,AMBER)
    for s in (-1,1):
        _end(m,z+.009,s*.817,.764,.502,.205,TYRE)
        for u in (.697,.923):
            for r,d,mat in ((.081,.013,CHROME),(.068,.017,GLASS),(.054,.022,HEAD)):
                _disc(m,lambda a,b:(s*u+a,.764+b,z+d),r,mat,(0,0,1),12)
        _end(m,z+.021,s*.817,.878,.486,.019,HEAD)
    _end(m,z+.017,0,.511,1.976,.097,NAVY)
    _end(m,z+.018,0,.539,1.847,.012,CHROME)
    _end(m,-z-.019,0,1.91,2.17,1.32,NAVY)
    _end(m,-z-.023,0,2.349,1.642,.33,GLASS)
    _end(m,-z-.019,0,2.745,1.013,.039,TAIL)
    _plate(m,-z-.013,.775,True)
    for j in range(5):
        _end(m,-z-.023,0,1.342+.157*j,1.804,.062,CHROME)
    # Amber matrix route numeral and double rule on the destination board.
    for u,v,dx,dy in ((-.615,2.826,.176,.035),(-.685,2.78,.035,.093),
                      (-.615,2.737,.176,.032),(-.545,2.69,.035,.093),
                      (-.615,2.645,.176,.035),(.115,2.785,1.039,.038),
                      (-.024,2.69,.766,.029)):
        _end(m,z+.014,u,v,dx,dy,AMBER)
    # Rooftop equipment is visible for much longer than the door detail
    # when flying along an avenue. Stagger the two condenser grilles.
    _skin(m,[
        (_section(3.093,.975,-4.892,1.216),CHROME),
        (_section(3.337,.952,-4.888,1.206),CHROME),
        (_section(3.436,.82,-4.759,1.074),WHITE),
    ])
    for cx,cz in ((-.387,-3.672),(.387,-3.672),(0,-1.224)):
        r = .31 if cx else .55
        for f,y,mat in ((1.,3.44,CHROME),(.916,3.443,TYRE),(.157,3.446,NAVY)):
            _disc(m,lambda a,b:(cx+a,y,cz+b),r*f,mat,(0,1,0),20)
        for i in range(-5,6):
            v=r*i*.154
            dx=((r*.928)**2-v**2)**.5
            _face(m,CHROME,(0,1,0),(cx-dx,3.45,cz+v-.012),(cx+dx,3.45,cz+v-.012),
                  (cx+dx,3.45,cz+v+.012),(cx-dx,3.45,cz+v+.012))
    _wheels(m,w,.483,(-3.513,3.438))
    return m


def _shaft(m, height, finish):
    # Rolled foot, stepped socket and a continuous, tapered upper post.
    m.profile(0,0,[(0,.269),(.118,.269),(.167,.221),(.588,.198),
                   (.684,.148),(.785,.109),(height,.081),(height+.052,0)],
              finish,10,turned=True)
    m.profile(0,0,[(.602,.196),(.638,.185),(.66,.164)],CHROME,10)
    # Cast service plate, top and bottom fasteners, and a reflective band.
    m.box((0,.352,.211),(.138,.294,.039),NAVY,bevel=.015)
    for y in (.242,.462):
        _disc(m,lambda u,v:(u,y+v,.232),.014,CHROME,(0,0,1),8)
    m.profile(0,0,[(.831,.112),(.884,.112)],WHITE,10)
    m.profile(0,0,[(.889,.112),(.921,.112)],YELLOW,10)


def _signal():
    m = Mesh()
    _shaft(m,5.49,CHROME)
    m.beam((0,5.012,0),(3.566,5.012,0),.116,.112,CHROME)
    m.beam((0,5.414,0),(3.108,5.021,0),.067,.064,CHROME)
    m.beam((3.304,5.051,0),(3.304,4.757,0),.107,.107,NAVY)
    # A large readable signal head with deep overlapping light visors.
    m.box((3.304,4.149,0),(.521,1.358,.327),YELLOW,bevel=.055)
    _end(m,.177,3.304,4.149,.446,1.268,TYRE)
    for i,paint in enumerate((TAIL,11,GREEN)):
        y = 4.555-i*.408
        def rim(t,r,d):
            return (3.304+r*cos(t),y+r*sin(t),d)
        for j in range(12):
            t,q = tau*j/12,tau*(j+1)/12
            m.tri((3.304,y,.195),rim(t,.148,.195),rim(q,.148,.195),paint)
        for j in range(8):
            t,q = tau*(j-1)/12,tau*j/12
            m.quad(rim(t,.186,.166),rim(q,.186,.166),
                   rim(q,.186,.324+.084*sin(q)),rim(t,.186,.324+.084*sin(t)),YELLOW)
    # A smaller pedestrian signal and a double-sided enamel sign.
    m.box((.283,2.944,0),(.543,.549,.301),YELLOW,bevel=.035)
    _end(m,.165,.283,2.944,.462,.462,NAVY)
    # A raised hand in the pedestrian signal, visible from the curb.
    _end(m,.178,.283,2.905,.178,.148,TAIL)
    for j,h in enumerate((.109,.147,.159,.132)):
        _end(m,.178,.212+.047*j,2.977+.5*h,.034,h,TAIL)
    m.beam((.218,2.879,.178),(.142,2.979,.178),.044,.013,TAIL)
    m.box((.283,3.177,.229),(.483,.036,.174),NAVY,bevel=.008)
    m.box((1.323,4.714,0),(1.927,.421,.072),GREEN)
    for s in (-1,1):
        for y in (4.523,4.905):
            _end(m,s*.044,1.323,y,1.89,.021,WHITE)
        # Hand-lettered 5 AV, readable from either approach.
        def label(u,v):
            return (1.323+s*u,4.714+v,s*.05)
        for a,b in (((-.414,.112),(-.207,.112)),((-.414,.112),(-.414,0)),
                    ((-.414,0),(-.207,0)),((-.207,0),(-.207,-.112)),
                    ((-.207,-.112),(-.414,-.112)),((-.071,-.123),(.013,.12)),
                    ((.013,.12),(.106,-.123)),((-.043,-.03),(.082,-.03)),
                    ((.189,.12),(.286,-.12)),((.286,-.12),(.382,.12))):
            dx,dy = b[0]-a[0],b[1]-a[1]
            weight = .019/(dx*dx+dy*dy)**.5
            dx,dy = dx*weight,dy*weight
            _face(m,WHITE,(0,0,s),label(a[0]-dy,a[1]+dx),label(a[0]+dy,a[1]-dx),
                  label(b[0]+dy,b[1]-dx),label(b[0]-dy,b[1]+dx))
    return m


def _lamp():
    m = Mesh()
    _shaft(m,6.503,NAVY)
    # A curved outreach with a diagonal brace and a cast collar.
    m.profile(0,0,[(5.334,.104),(5.398,.139),(5.502,.136),(5.568,.093)],
              CHROME,8,turned=True)
    m.beam((.02,5.429,0),(1.34,6.863,0),.076,.075,NAVY)
    prev = None
    for i in range(9):
        t = i*tau/32
        cx,cy = 1.992*(1-cos(t)),6.14+.824*sin(t)
        dx,dy = 1.992*sin(t),.824*cos(t)
        scale = (.103-.035*i/8)/(dx*dx+dy*dy)**.5
        arc = [(cx+dy*scale*cos(j*tau/8),cy-dx*scale*cos(j*tau/8),
                (.103-.035*i/8)*sin(j*tau/8)) for j in range(8)]
        if prev:
            for j in range(8):
                m.quad(prev[j-1],arc[j-1],arc[j],prev[j],NAVY)
        prev = arc
    # Narrow rear neck, flared leading edge and a glowing diffuser below.
    def head(y,wide,start,end,finish):
        ring = _section(y,wide,start,end,.061,.069)
        return tuple((z,h,-x) for x,h,z in ring),finish
    _skin(m,[
        head(6.719,.129,2.273,2.911,HEAD),
        head(6.765,.246,2.179,3.027,HEAD),
        head(6.858,.268,2.089,3.074,HEAD),
        head(6.919,.279,1.849,3.136,NAVY),
        head(7.008,.241,1.847,3.064,CHROME),
        head(7.062,.162,1.946,2.871,CHROME),
    ])
    rim,_ = head(6.719,.129,2.273,2.911,HEAD)
    for j in range(1,7):
        m.tri(rim[0],rim[j+1],rim[j],HEAD)
    # Recessed lens guards and a cast bezel around the diffuser.
    for x in (2.382,2.526,2.67,2.814):
        m.box((x,6.726,0),(.018,.029,.245),NAVY)
    for sign in (-1,1):
        m.beam((2.277,6.734,sign*.143),(2.894,6.734,sign*.143),.023,.018,CHROME)
    m.box((1.942,6.899,0),(.27,.135,.32),NAVY,bevel=.027)
    return m


def _vehicle(mesh):
    """Weld coincident coachwork vertices without losing any hinge tags.

    The vehicle shader projects the finish in bind-pose space, so those
    surfaces don't need a unique texture origin on every polygon.
    """
    for face,part in mesh.faces:
        if part in (0,TYRE,HEAD,TAIL,GLASS,CHROME,YELLOW,WHITE,NAVY,ONYX,SAGE):
            mesh.uvs.setdefault(face,((0.,0.),)*len(face))
    return mesh


class Prebuilt:
    """A model exported from its own authoring scripts, see tools/<folder>/export.py.

    The packs are built without Blender, so the exported mesh is checked in.
    """
    def __init__(self, folder):
        self.data = (Path(__file__).resolve().parent/folder/'model.owm').read_bytes()

    def bake(self, weld=True):
        return self.data

    def icon(self):
        raise ValueError('Add a thumbnail for this model to server/previews')


def pieces():
    from manhattan_suv import rover
    yield 'taxi','Yellow Cab',_vehicle(_car('taxi'))
    yield 'sedan','Midnight Sedan',_vehicle(_car('sedan'))
    yield 'wagon','Silver SUV',_vehicle(_car('wagon'))
    yield 'bus','Crosstown Bus',_vehicle(_bus())
    yield 'signal','Traffic Signal',_signal()
    yield 'lamp','Avenue Lamp',_lamp()
    yield 'jeep','Trail 4x4',Prebuilt('trail_4x4')
    yield 'rover','Midnight SUV',_vehicle(rover())
