// Architectural pack finishes 12..31. Convert the original cell coordinates
// back into metres, so larger walls have more courses, not larger bricks.
vec3 buildHash(vec2 p){
    vec3 h=fract(p.xyx*vec3(.1031,.1030,.0973));
    h+=dot(h,h.yxz+33.33);
    return fract((h.xxy+h.yxx)*h.zyx);
}

// Return distance to a joint, a stone's own tint and offset from its center.
// The same jittered cells give cut stone, small hammer marks and marble chips.
vec4 buildCells(vec2 p){
    vec2 base=floor(p),f=fract(p);
    float first=8.,second=8.;
    vec3 pick=vec3(0.);
    for(int y=-1;y<=1;++y)for(int x=-1;x<=1;++x){
        vec2 stepTo=vec2(x,y);
        vec3 seed=buildHash(base+stepTo);
        vec2 v=f-stepTo-(.16+.68*seed.xy);
        float d=dot(v,v);
        if(d<first){
            second=first;
            first=d;
            pick=vec3(seed.z,v);
        }else second=min(second,d);
    }
    return vec4(sqrt(second)-sqrt(first),pick);
}
float buildEdge(vec2 p){
    vec2 e=abs(fract(p+.5)-.5);
    return min(e.x,e.y);
}
vec3 architecture(vec3 faceUV,float finish,out float height){
    height=0.;
    int id=int(floor(finish*.5+.25))-6;
    bool alt=fract(finish*.5+.25)>.5;
    vec2 p=(faceUV.xy+1.)*(.5*mat.z);
    if(faceUV.z<.5)p=p.yx;
    vec2 footprint=fwidth(p);
    float aa=clamp(max(footprint.x,footprint.y),.00035,.075);
    float detail=1.-smoothstep(.006,.038,aa);
    float grainy=(noise(p*95.)-.5)*(1.-smoothstep(.003,.014,aa));
    float cloud=layer(p*5.7);
    // Large pigment variations remain legible at distance. Fade the tiny
    // bevels before they undersample and shimmer while the camera moves.
    float fine=1.-smoothstep(.004,.024,aa);
    if(id==0){ // Running bond with recessed lime mortar and varied firing.
        vec2 b=p*vec2(2.65,8.);
        b.x+=mod(floor(b.y),2.)*.5;
        vec3 tint=buildHash(floor(b));
        vec2 edge=abs(fract(b+.5)-.5)*vec2(3.,1.);
        // The recessed lime bed stays continuous around slightly chipped
        // corners. Round-overs vary with firing and are independent of hue.
        vec2 radius=max(.138-edge,0.);
        float gap=max(.138,min(edge.x,edge.y))-length(radius)+.037*grainy+.023*(cloud-.5);
        vec3 brick=mix(vec3(.54,.196,.118),vec3(.901,.445,.282),tint.x);
        if(alt)brick=mix(vec3(.179,.149,.159),vec3(.453,.29,.254),tint.y);
        brick+=.142*(cloud-.5)+.113*grainy;
        float bevel=smoothstep(.042,.113+.051*tint.z,gap);
        height=fine*(.0056*bevel+.00071*grainy+.0018*bevel*tint.y);
        float lip=smoothstep(.049,.077,gap)*(1.-bevel);
        brick*=.87+.13*bevel+.166*lip;
        brick+=vec3(.036,.018,.007)*lip*tint.y;
        brick+=vec3(.094,.054,.027)*smoothstep(.55,.86,cloud+.19*tint.z);
        vec3 mortar=(alt?vec3(.427,.388,.363):vec3(.754,.69,.603))+.093*grainy;
        mortar*=1.-.195*fine*smoothstep(.007,.061,gap);
        float fill=smoothstep(.057-3.*aa,.068+3.*aa,gap);
        return mix(mortar,brick,mix(fill,.85,smoothstep(.029,.074,aa)));
    }
    if(id==1){ // Irregular courses, pale worn crowns, mineral speckling.
        vec4 stone=buildCells(p*vec2(3.46,5.05)+vec2(cloud,.45-cloud)*.163+.052*grainy);
        vec3 rock=mix(vec3(.371,.401,.419),vec3(.834,.721,.589),stone.y);
        if(alt)rock*=vec3(.62,.72,.79);
        rock+=.16*(cloud-.5)+.099*grainy;
        float edge=stone.x+.019*grainy+.029*(cloud-.5);
        float strata=noise(p*vec2(4.3,38.)+cloud*2.4);
        height=fine*(.008*smoothstep(.021,.139,edge)+.0027*cloud+.0014*grainy+.0017*strata);
        rock*=.86+.14*smoothstep(.028,.137,edge)+.23*stone.w-.12*stone.z+.104*(strata-.5);
        vec3 mortar=mix(vec3(.416,.39,.354),rock,.16)+.115*grainy;
        return mix(mortar,rock,mix(smoothstep(.009-3.*aa,.067+3.*aa,edge),.94,smoothstep(.03,.075,aa)));
    }
    if(id==2){ // Bedded sandstone with fine diagonal cross-lamination.
        float bed=p.y+.029*cloud+.014*sin(p.x*8.-p.y*4.)+.003*grainy;
        float bands=noise(vec2(2.*p.x,24.*bed));
        float lamina=noise(vec2(p.x*2.,72.*bed+p.x*2.));
        float stripe=.53*bands+.47*cloud+.21*(lamina-.5)*detail;
        vec3 sand=mix(vec3(.693,.377,.221),vec3(1.,.846,.594),stripe);
        if(alt)sand*=vec3(.978,.766,.811);
        float strata=smoothstep(.65,.84,lamina)*smoothstep(.31,.64,cloud)*detail;
        height=fine*(.0035*stripe-.0016*strata);
        return sand+.072*grainy-.073*strata;
    }
    if(id==3){ // Polished marble. Branching, feathered seams in a cloudy matrix.
        float bend=layer(p*2.28+cloud*.38);
        float seam=abs(fract(dot(p,vec2(1.07,.71))+1.16*bend+.17*cloud+.004*grainy)-.5);
        float branch=abs(seam+.32*cloud-.206);
        float vein=.25*exp(-seam*7.)+detail*(.41*exp(-seam*42.)+.32*exp(-branch*79.));
        vec3 base=alt?vec3(.125,.143,.158):vec3(.955,.941,.912);
        vec3 streak=alt?vec3(.934,.803,.603):vec3(.254,.319,.379);
        height=.00046*fine*(cloud-vein);
        return mix(base,streak,vein)+.086*(cloud-.5)+.032*grainy;
    }
    if(id==4){ // Overlapping fish-scale slate with a chamfered lower lip.
        vec2 q=p*vec2(3.,4.);
        float row=floor(q.y+.75);
        float x=q.x+.5*row;
        float curve=2.*fract(x)-1.;
        float lip=q.y-row+.21-.47*curve*curve;
        if(lip<0.){
            row-=1.;
            x-=.5;
            curve=2.*fract(x)-1.;
            lip=q.y-row+.21-.47*curve*curve;
        }
        float cut=min(lip,abs(fract(x+.5)-.5));
        vec3 slate=mix(vec3(.166,.236,.343),vec3(.39,.503,.584),buildHash(vec2(floor(x),row)).y);
        if(alt)slate*=vec3(.946,1.106,.79);
        slate+=.09*(cloud-.5)+.054*grainy;
        float shadow=smoothstep(.012-3.*aa,.04+3.*aa,cut);
        height=.005*fine*shadow*(1.-.69*lip+.091*grainy);
        return slate*(.71+.44*shadow-.22*lip)+.128*detail*exp(-abs(lip-.059)*61.);
    }
    if(id==5){ // Basketweave parquet. Rotate grain and joints together.
        vec2 block=p*2.;
        if(mod(floor(block.x)+floor(block.y),2.)>.5)block=block.yx;
        vec2 plank=block*vec2(4.,1.);
        vec3 fibreOffset=buildHash(floor(plank));
        float tone=fibreOffset.z;
        vec2 grainUV=plank+fibreOffset.xy*7.;
        float grainLine=layer(grainUV*vec2(6.,1.)+.4*cloud);
        float join=min(abs(fract(plank.x+.5)-.5),4.*abs(fract(plank.y+.5)-.5));
        vec3 oak=mix(vec3(.559,.281,.123),vec3(.935,.713,.412),.62*tone+.38*grainLine);
        if(alt)oak*=vec3(.65,.544,.489);
        float seam=1.-smoothstep(.008-4.*aa,.024+4.*aa,join);
        float shoulder=smoothstep(.007,.053,join);
        height=fine*(.0019*shoulder+.00048*grainLine);
        vec2 fiber=grainUV*vec2(17.,2.);
        float figure=noise(fiber+vec2(1.14*grainLine,.58*cloud))-.5;
        return oak*(1.+fine*.086*(1.-shoulder)-.42*seam*detail)+.043*grainy+.092*fine*figure;
    }
    if(id==6){ // Hand-hammered copper or brass.
        vec4 pit=buildCells(p*17.+cloud*.45);
        float dish=smoothstep(.0,.56,pit.x);
        float dimple=(.24*pit.y-.12-.54*pit.z+.46*pit.w)*detail*(.3+.7*dish);
        float glow=.573+.138*cos(dot(p,vec2(4.,-3.))+.63*cloud)+.239*(cloud-.5)+dimple;
        vec3 copper=mix(vec3(.466,.192,.129),vec3(.991,.655,.371),clamp(glow,0.,1.));
        if(alt)copper*=vec3(.989,1.24,.899);
        height=fine*(.0017*(1.-dish)+.00052*pit.y);
        return copper+.037*grainy+.084*detail*exp(-12.*pit.x);
    }
    if(id==7){ // Riveted cast bronze with an irregular verdigris bloom.
        vec2 edge=abs(fract(p*2.+.5)-.5);
        float joint=min(edge.x,edge.y);
        float stud=length(edge-.10);
        float oxide=smoothstep(.433,.635,cloud+.086*grainy+.123*exp(-joint*18.));
        height=fine*(.0032*smoothstep(.01,.058,joint)+.006*(1.-smoothstep(.023,.062,stud))+.00053*oxide);
        vec3 metal=mix(vec3(.617,.391,.196),vec3(.203,.584,.532),oxide*(alt?.08:1.));
        metal+=.106*grainy+.187*(cloud-.5);
        metal*=.68+.32*smoothstep(.014-2.*aa,.042+2.*aa,joint);
        float button=(1.-smoothstep(.039-2.*aa,.063+2.*aa,stud))*detail;
        float collar=exp(-81.*abs(stud-.067))*fine;
        metal*=1.-.19*collar;
        return mix(metal,vec3(.862,.634,.354)*(.86+4.*(edge.y-edge.x)),button);
    }
    if(id==8){ // Broken colored aggregate set in a terrazzo matrix.
        vec4 chip=buildCells(p*16.+.09*grainy);
        float size=fract(9.17*chip.y);
        vec3 tint=chip.y<.22?vec3(.731,.29,.203):chip.y<.42?vec3(.192,.36,.354):
                  chip.y<.64?vec3(.167,.193,.23):chip.y<.83?vec3(.931,.652,.241):vec3(.461,.557,.579);
        vec3 binder=alt?vec3(.188,.212,.246):vec3(.934,.886,.807);
        float edge=min(chip.x-.49+.33*size,.38+size*.16-length(chip.zw*vec2(1.37,.84)));
        tint=mix(tint,binder,.25);
        height=.00041*fine*edge;
        float flecks=noise(p*vec2(47.,61.));
        float grit=smoothstep(.713,.954,flecks)*detail;
        binder=mix(binder,alt?vec3(.72,.608,.462):vec3(.361,.315,.276),grit);
        return mix(binder,tint,smoothstep(-.015-6.*aa,.015+6.*aa,edge))+.049*grainy;
    }
    // Shoji. Narrow dividing bars between heavy outer rails, fibrous paper.
    vec2 lattice=abs(fract(p*vec2(3.,4.)+.5)-.5)/vec2(3.,4.);
    float clearance=min(buildEdge(p)-.034,min(lattice.x,lattice.y)-.016);
    vec3 cedar=alt?vec3(.116,.101,.103):vec3(.434,.233,.114);
    vec2 along=lattice.x<lattice.y?p:p.yx;
    cedar*=1.+.157*(noise(along*vec2(64.,5.))-.5)*detail;
    vec3 paper=vec3(.998,.931,.813)*(.964+.074*cloud+.063*grainy-.144*exp(-54.*max(0.,clearance)));
    height=fine*(.008*(1.-smoothstep(-.007,.002,clearance))+.00041*grainy);
    cedar+=.104*exp(-abs(clearance+.006)*231.)*fine;
    return mix(cedar,paper,smoothstep(-aa,aa,clearance));
}
