"""Realistic finishes. Everything here is bakeable to colour, normal and roughness."""
import bpy, os, tempfile
FAST=False
S=bpy.types.NodeSocket
def srgb(h):
    c=[int(h[i:i+2],16)/255 for i in (0,2,4)]
    return tuple(x/12.92 if x<=.04045 else ((x+.055)/1.055)**2.4 for x in c)+(1,)
def put(nt,s,v):
    if isinstance(v,S): nt.links.new(v,s)
    else: s.default_value=v
def mix(nt,mode,fac,a,b):
    n=nt.nodes.new('ShaderNodeMix'); n.data_type='RGBA'; n.blend_type=mode
    for i,v in ((0,fac),(6,a),(7,b)): put(nt,n.inputs[i],v)
    return n.outputs[2]
def math(nt,op,a,b=0.,c=0.):
    n=nt.nodes.new('ShaderNodeMath'); n.operation=op
    for s,v in zip(n.inputs,(a,b,c)): put(nt,s,v)
    return n.outputs[0]
def ramp(nt,x,lo,hi,a=0.,b=1.):
    n=nt.nodes.new('ShaderNodeMapRange'); n.interpolation_type='SMOOTHSTEP'; put(nt,n.inputs[0],x)
    for i,v in ((1,lo),(2,hi),(3,a),(4,b)): n.inputs[i].default_value=v
    return n.outputs[0]
def noise(nt,vec,scale,detail=2.,rough=.5):
    n=nt.nodes.new('ShaderNodeTexNoise'); n.inputs['Scale'].default_value=scale; n.inputs['Detail'].default_value=detail; n.inputs['Roughness'].default_value=rough
    nt.links.new(vec,n.inputs['Vector']); return n.outputs[0]
def surf(name,hexc,rough=.5,metal=0,coat=0,spec=.5,tone=.06,rvar=.08,bump=None,grime=.5,dust=0.00,wear=0,wearcol='a9a8a4',top='978a78'):
    m=bpy.data.materials.new(name); m.use_nodes=True; nt=m.node_tree; nt.nodes.clear(); N=nt.nodes.new; L=nt.links.new
    base=srgb(hexc); tc=N('ShaderNodeTexCoord').outputs['Object']; geo=N('ShaderNodeNewGeometry')
    n1=noise(nt,tc,3.1,3)
    col=mix(nt,'MIX',ramp(nt,n1,.32,.68),tuple(c*(1-tone) for c in base[:3])+(1,),tuple(c*(1+tone) for c in base[:3])+(1,))
    n2=noise(nt,tc,23.,3)
    r=math(nt,'ADD',rough,math(nt,'MULTIPLY',math(nt,'SUBTRACT',n2,.5),rvar*2)); mt=metal; ct=coat
    ao=1.
    if not FAST:
        a=N('ShaderNodeAmbientOcclusion'); a.samples=5; a.inputs['Distance'].default_value=.07
        ao=ramp(nt,a.outputs['AO'],.15,.85); col=mix(nt,'MULTIPLY',grime,col,mix(nt,'MIX',ao,(.22,.18,.15,1),(1,1,1,1)))
    if wear and not FAST:
        bv=N('ShaderNodeBevel'); bv.samples=4; bv.inputs[0].default_value=.008
        d=N('ShaderNodeVectorMath'); d.operation='DOT_PRODUCT'; L(bv.outputs[0],d.inputs[0]); L(geo.outputs['True Normal'],d.inputs[1])
        e=ramp(nt,math(nt,'SUBTRACT',1.,d.outputs['Value']),.05,.14)
        k=math(nt,'MULTIPLY',math(nt,'MULTIPLY',e,ramp(nt,noise(nt,tc,9.,2,.5),.40,.56)),wear)
        col=mix(nt,'MIX',k,col,srgb(wearcol)); mt=math(nt,'ADD',metal,math(nt,'MULTIPLY',k,.7 if metal or name in('dark','olive','alloy','shackle') else 0.)); ct=math(nt,'MULTIPLY',coat,math(nt,'SUBTRACT',1.,k)) if coat else 0
    if dust:
        sp=N('ShaderNodeSeparateXYZ'); L(geo.outputs['Position'],sp.inputs[0]); nn=N('ShaderNodeSeparateXYZ'); L(geo.outputs['Normal'],nn.inputs[0])
        q=noise(nt,geo.outputs['Position'],4.,2,.5)
        low=ramp(nt,math(nt,'ADD',sp.outputs[2],math(nt,'MULTIPLY',math(nt,'SUBTRACT',q,.5),.9)),.62,-.02)
        up=math(nt,'MULTIPLY',ramp(nt,nn.outputs[2],.55,1.),ramp(nt,q,.35,.75,0,.35))
        k=math(nt,'MULTIPLY',math(nt,'MAXIMUM',low,up),dust); k=math(nt,'MINIMUM',k,.92)
        col=mix(nt,'MIX',k,col,srgb(top)); r=math(nt,'ADD',r,math(nt,'MULTIPLY',k,.45))
        if coat: ct=math(nt,'MULTIPLY',ct,math(nt,'SUBTRACT',1.,math(nt,'MINIMUM',math(nt,'MULTIPLY',k,1.6),1.)))
    b=N('ShaderNodeBsdfPrincipled'); L(col,b.inputs['Base Color'])
    put(nt,b.inputs['Roughness'],math(nt,'MINIMUM',math(nt,'MAXIMUM',r,.04),1.)); put(nt,b.inputs['Metallic'],mt)
    b.inputs['Specular IOR Level'].default_value=spec; put(nt,b.inputs['Coat Weight'],ct); b.inputs['Coat Roughness'].default_value=.075
    if bump:
        kind,sc,st,dist=bump
        if kind=='noise': h=noise(nt,tc,sc,3,.6)
        elif kind=='leather':
            v=N('ShaderNodeTexVoronoi'); v.feature='DISTANCE_TO_EDGE'; v.inputs['Scale'].default_value=sc; L(tc,v.inputs['Vector'])
            h=math(nt,'ADD',ramp(nt,v.outputs[0],0.,.16),math(nt,'MULTIPLY',noise(nt,tc,9.,3),1.2))
        elif kind[:5]=='flute':
            v=N('ShaderNodeTexVoronoi'); v.feature='DISTANCE_TO_EDGE'; v.inputs['Scale'].default_value=sc; L(tc,v.inputs['Vector'])
            w=N('ShaderNodeTexWave'); w.bands_direction=kind[5]; w.wave_profile='SIN'; w.inputs['Scale'].default_value=5.2; L(tc,w.inputs['Vector'])
            h=math(nt,'ADD',0.,math(nt,'MULTIPLY',math(nt,'POWER',w.outputs[1],.35),9.))
        elif kind=='weave':
            h=0.
            for ax in 'XYZ':
                w=N('ShaderNodeTexWave'); w.bands_direction=ax; w.inputs['Scale'].default_value=sc; L(tc,w.inputs['Vector']); h=math(nt,'ADD',h,w.outputs[1])
            h=math(nt,'ADD',h,math(nt,'MULTIPLY',noise(nt,tc,14.,4),3.))
        bp=N('ShaderNodeBump'); bp.inputs['Strength'].default_value=st; bp.inputs['Distance'].default_value=dist; L(h,bp.inputs['Height']); L(bp.outputs[0],b.inputs['Normal'])
    o=N('ShaderNodeOutputMaterial'); L(b.outputs[0],o.inputs[0]); return m
def tyre(name,hexc='1a1a1a',dust='7d7162'):
    """Worn lug faces with dust packed in the grooves and sidewall, constant around the wheel."""
    m=surf(name,hexc,.86,spec=.3,tone=.15,grime=.4); nt=m.node_tree; L=nt.links.new
    b=next(n for n in nt.nodes if n.type=='BSDF_PRINCIPLED'); col=b.inputs['Base Color'].links[0].from_socket
    tc=nt.nodes.new('ShaderNodeTexCoord'); s=nt.nodes.new('ShaderNodeSeparateXYZ'); L(tc.outputs['Object'],s.inputs[0])
    r=math(nt,'SQRT',math(nt,'ADD',math(nt,'MULTIPLY',s.outputs[1],s.outputs[1]),math(nt,'MULTIPLY',s.outputs[2],s.outputs[2])))
    q=noise(nt,tc.outputs['Object'],7.,2,.5); groove=ramp(nt,r,.404,.384); side=ramp(nt,r,.27,.37,.10,.48)
    k=math(nt,'MULTIPLY',math(nt,'MULTIPLY',groove,side),ramp(nt,q,.25,.70,.35,1.)); L(mix(nt,'MIX',k,col,srgb(dust)),b.inputs['Base Color']); return m
def simple(name,hexc,rough=.4,metal=0,emit=0,alpha=1,coat=0):
    m=bpy.data.materials.new(name); m.use_nodes=True
    b=next(n for n in m.node_tree.nodes if n.type=='BSDF_PRINCIPLED'); c=srgb(hexc)
    b.inputs['Base Color'].default_value=c; b.inputs['Roughness'].default_value=rough; b.inputs['Metallic'].default_value=metal; b.inputs['Coat Weight'].default_value=coat
    if emit: b.inputs['Emission Color'].default_value=c; b.inputs['Emission Strength'].default_value=emit
    b.inputs['Alpha'].default_value=alpha
    return m
def glass(name,tint,gloss=.10,rough=.02,ribs=0):
    """Thin glazing: clear, with a Fresnel reflection and no refraction."""
    m=bpy.data.materials.new(name); m.use_nodes=True; nt=m.node_tree; nt.nodes.clear(); N=nt.nodes.new; L=nt.links.new
    t=N('ShaderNodeBsdfTransparent'); t.inputs[0].default_value=srgb(tint); g=N('ShaderNodeBsdfAnisotropic'); g.inputs['Roughness'].default_value=rough
    f=N('ShaderNodeLayerWeight'); f.inputs[0].default_value=.35; x=N('ShaderNodeMixShader'); L(math(nt,'ADD',math(nt,'MULTIPLY',f.outputs[0],.75),gloss),x.inputs[0])
    if ribs:
        w=N('ShaderNodeTexWave'); w.bands_direction='X'; w.inputs['Scale'].default_value=ribs; L(N('ShaderNodeTexCoord').outputs['Object'],w.inputs['Vector'])
        bp=N('ShaderNodeBump'); bp.inputs['Distance'].default_value=.004; L(w.outputs[1],bp.inputs['Height']); L(bp.outputs[0],g.inputs['Normal'])
    L(t.outputs[0],x.inputs[1]); L(g.outputs[0],x.inputs[2]); o=N('ShaderNodeOutputMaterial'); L(x.outputs[0],o.inputs[0]); return m
def library(body='455c3e',**_):
    return dict(
        paint=surf('paint',body,.45,coat=.9,tone=.05,rvar=.08,grime=.65,dust=0.46,wear=.55,wearcol='8fa184'),
        dark=surf('dark','1b1c1e',.50,tone=.10,grime=.5,dust=0.41,wear=.45,wearcol='77756f'),
        trim=surf('trim','222325',.68,spec=.35,tone=.10,grime=.5,dust=0.41),
        rubber=tyre('rubber'),
        steel=surf('steel','8e8f8e',.34,metal=1.,tone=.08,rvar=.12,grime=.6,dust=0.26),
        alloy=surf('alloy','6d6f71',.36,metal=.9,tone=.06,rvar=.08,grime=.75,dust=0.24,wear=.3),
        iron=surf('iron','3a3734',.62,metal=.55,tone=.25,rvar=.15,bump=('noise',90.,.35,.003),grime=.6,dust=0.45),
        hide=surf('hide','824a2a',.60,tone=.16,rvar=.12,wear=.22,wearcol='a06f48',grime=.85),
        hide2=surf('hide2','55331f',.50,tone=.12,rvar=.12,wear=.22,wearcol='a06f48',grime=.7),
        insertZ=surf('insertZ','78431f',.62,tone=.16,rvar=.12,bump=('fluteZ',330.,.6,.0012),grime=.85),insertY=surf('insertY','78431f',.62,tone=.16,rvar=.12,bump=('fluteY',330.,.6,.0012),grime=.85),radiator=surf('radiator','101112',.6,metal=.5,bump=('weave',60.,.8,.004)),
        stitch=surf('stitch','c0a67c',.8,grime=.3), belt=surf('belt','1a1a1b',.72,bump=('weave',110.,.35,.001)),
        canvas=surf('canvas','6b6348',.95,spec=.2,tone=.18,bump=('weave',38.,.45,.006),grime=.9,dust=0.19),
        olive=surf('olive','414a38',.55,tone=.10,grime=.7,dust=0.26,wear=.8,wearcol='8a8983'),
        pad=surf('pad','1d1d1e',.88,spec=.25,tone=.12,bump=('weave',40.,.15,.0016),grime=.6,dust=0.22),
        dash=surf('dash','242526',.66,spec=.4,tone=.06,grime=.75),
        soft=surf('soft','9a8a70',.66,spec=.35,tone=.05,grime=.8),fascia=surf('fascia','2a2b2d',.52,spec=.45,tone=.05,grime=.7),
        carpet=surf('carpet','1f1e1d',1.,spec=.1,tone=.2,grime=.6,dust=0.26),
        reflector=simple('reflector','e8eaec',.10,metal=1), lens=glass('lens','f4f7f8',.12,.05,ribs=9),
        amber=simple('amber','c8650f',.12,coat=1), red=simple('red','7d0d0a',.12,coat=1), clear=simple('clear','c9ccca',.12,coat=1),
        white=simple('white','cfccc2',.45), glass=glass('glass','ffffff',.015), chrome=simple('chrome','d6d8d6',.07,metal=1), mirror=simple('mirror','e4e8ea',.02,metal=1),
        screen=display(), panel=simple('panel','0a0a0a',.9),
        shackle=surf('shackle','6e1f16',.45,coat=.3,grime=.7,dust=0.26,wear=.7), **dials())
def display():
    m=simple('screen','071014',.12,coat=1); return m
def dials():
    from PIL import Image,ImageDraw,ImageFont; import glob,math as M
    F=[p for p in glob.glob('/usr/share/fonts/**/*.ttf',recursive=True) if 'Bold' in p and 'Sans' in p]
    f=lambda s:ImageFont.truetype(sorted(F)[0],s)
    d={}
    for key,labels,val in (('dialA',['0','20','40','60','80','100','120'],0.),('dialB',['0','1','2','3','4','5','6'],.14)):
        im=Image.new('RGB',(512,512),(9,10,11)); g=ImageDraw.Draw(im); c=256
        for i in range(31):
            t=M.radians(135+270*i/30); big=i%5==0; r0=(196 if big else 212)
            g.line([(c+r0*M.cos(t),c+r0*M.sin(t)),(c+236*M.cos(t),c+236*M.sin(t))],fill=(226,224,214) if i<27 or key=='dialA' else (200,50,30),width=9 if big else 4)
            if big: g.text((c+158*M.cos(t),c+158*M.sin(t)),labels[i//5],font=f(44),fill=(226,224,214),anchor='mm')
        t=M.radians(135+270*val); g.line([(c-40*M.cos(t),c-40*M.sin(t)),(c+205*M.cos(t),c+205*M.sin(t))],fill=(216,74,30),width=10); g.ellipse([c-30,c-30,c+30,c+30],fill=(24,24,25))
        p=os.path.join(tempfile.gettempdir(),key+'.png'); im.save(p); m=simple(key,'101010',.35,coat=.0); nt=m.node_tree; b=next(n for n in nt.nodes if n.type=='BSDF_PRINCIPLED')
        n=nt.nodes.new('ShaderNodeTexImage'); n.image=bpy.data.images.load(p); nt.links.new(n.outputs[0],b.inputs['Base Color']); nt.links.new(n.outputs[0],b.inputs['Emission Color']); b.inputs['Emission Strength'].default_value=.25
        d[key]=m
    return d
