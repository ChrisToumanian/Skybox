// All frequencies are expressed in metres. At a distance, keep the broad
// painted shapes, letting the narrow lines fade before they can alias.
bool joinery(int part) {
    return part==6 || part==8 || part==9 || part==10 || part==15 || part==27;
}
bool upholstery(int part) {
    return part==20 || part==21 || part==26 || part==28 || part==34 || part==40;
}
bool hardware(int part) {
    return part==5 || part==7 || part==11 || part==45;
}
// Small changes to the clear coat affect the reflection, independently of
// the paint swatch. The default applies to all unmodified surfaces.
float coatVariation=0.;

// Keep the origin small enough for millimetres even on a large planet.
// Each projection advances by whole tiles when the origin wraps at 256 m.
uniform vec3 groundOrigin;

// Height in the packed cliff tile follows the mineral beds. Its channels
// drain into narrow cuts, so a wet seam also sits lower than its shoulders.
float soilHeight(vec4 bed) {
    return bed.b-.508-.23*(bed.a-.21);
}

// The loose layer rides on the actual mesh. At arm's length, project a
// shallow height sample along the eye ray and test the up-sun neighbour.
// Keep colour, normals and cavities together at that displaced location.
// deposit holds relief strength, loose stone and plant cover respectively.
float soilRelief(inout vec3 base,inout vec3 n,vec3 ray,vec3 dx,vec3 dy,float dist,vec3 deposit) {
    float pixel=sqrt(max(dot(dx,dx),dot(dy,dy)));
    float amount=deposit.x*(1.-smoothstep(6.,18.,dist))*(1.-smoothstep(.012,.051,pixel));
    if(amount<.001) return 0.;
    vec3 bed=normalize(norm);
    mat3 axes=mat3(worldX,worldY,worldZ);
    vec3 p=groundOrigin+axes*pos;
    if(reliefWorld!=0) p+=cloudSeed*vec3(83.,35.,71.);
    dx=axes*dx;
    dy=axes*dy;
    // Blend only projections with useful area on this slope. A horizontal
    // chart alone would stretch to streaks near the poles and on cliffs.
    vec3 weight=abs(axes*bed);
    weight*=smoothstep(vec3(.46),vec3(.83),weight);
    weight*=weight;
    weight/=dot(weight,vec3(1.));
    // Independent layers lose variance when mixed. Keep the same grain
    // contrast on a diagonal slope and a cardinal one.
    float contrast=inversesqrt(dot(weight,weight));
    float facing=-dot(ray,bed),key=dot(sun,bed);
    float close=(1.-smoothstep(.003,.014,pixel))*(1.-smoothstep(3.,8.,dist));
    float parallax=close*smoothstep(.15,.46,facing);
    float height=.020*amount;
    vec3 view=axes*(-ray-facing*bed)*(height*parallax/max(.47,facing));
    vec3 lightStep=axes*(sun-key*bed)*.006;
    float probe=close*smoothstep(-.03,.09,key)*(1.-smoothstep(.28,.56,key));
    float grainFit=1.-smoothstep(.0015,.005,pixel);

    // Different strikes and scales keep the fines from tracing the same
    // outlines as the chips. Texture gradients always come from the mesh,
    // before either the view offset or a per-projection branch.
    const mat2 strataUV=mat2(108.,57.,-57.,108.)/256.;
    const mat2 chipUV=mat2(136.,-56.,56.,136.)/256.;
    const mat2 crumbUV=mat2(131.,281.,-281.,131.)/256.;
    const mat2 gritUV=mat2(612.,-289.,289.,612.)/256.;
    vec3 slope=vec3(0.),tint=vec3(0.);
    float shadow=0.;
    for(int i=0;i<3;i++) {
        if(weight.z>.001) {
            vec2 tx=strataUV*dx.xy,ty=strataUV*dy.xy;
            vec2 at=p.xy;
            if(parallax>.001) {
                vec4 crust=textureGrad(rockMap,strataUV*at,tx,ty);
                at+=view.xy*clamp(soilHeight(crust),-.17,.17);
            }
            vec4 shelf=textureGrad(rockMap,strataUV*at,tx,ty);
            vec4 chip=textureGrad(groundMap,chipUV*at,chipUV*dx.xy,chipUV*dy.xy);
            vec4 crumb=textureGrad(mossMap,vec3(crumbUV*at,0.),crumbUV*dx.xy,crumbUV*dy.xy);
            float lift=soilHeight(shelf);
            if(probe>.001) {
                vec4 upSun=textureGrad(rockMap,strataUV*(at+lightStep.xy),tx,ty);
                float rise=height*(soilHeight(upSun)-lift)-.006*key;
                shadow+=weight.z*smoothstep(.00014,.0017,rise);
            }
            // Grit displaces the softer, granular material at its foot.
            // The steep rim darkens the pocket without outlining the top.
            float loose=deposit.y*smoothstep(.16,.61,crumb.b-.43*lift);
            float stone=loose*chip.a;
            float socket=loose*(1.-chip.a)*smoothstep(.09,.38,length(chip.rg-.5));
            float peat=(crumb.b-.493)*(1.-stone);
            vec2 g=2.35*transpose(strataUV)*(shelf.rg-.5);
            g+=1.10*transpose(crumbUV)*(crumb.rg-.5);
            g=g*(1.-.72*stone)+2.12*loose*transpose(chipUV)*(chip.rg-.5);
            float grain=lift*1.04+.57*peat-.26*socket;
            grain+=stone*(.17+1.27*(chip.b-.43))-.51*(shelf.a-.21);
            // Only resolve individual grains while the footprint is a few
            // millimetres wide. Both terms tend to zero at the coarser mips.
            if(grainFit>.001) {
                vec4 grit=textureGrad(groundMap,gritUV*at,gritUV*dx.xy,gritUV*dy.xy);
                grain+=grainFit*(.34*(grit.b-.481)+.235*(grit.a-.095));
                g+=grainFit*.42*transpose(gritUV)*(grit.rg-.5);
            }
            slope.xy+=weight.z*g;
            float litter=deposit.z*(1.-stone)*(1.-smoothstep(.01,.19,lift));
            vec3 flecks=vec3(.49,.12,-.24)*litter*(crumb.a-.039);
            tint+=weight.z*(grain+flecks);
        }
        p=p.yzx; dx=dx.yzx; dy=dy.yzx;
        view=view.yzx; lightStep=lightStep.yzx;
        weight=weight.yzx; slope=slope.yzx;
    }
    vec3 bump=transpose(axes)*slope*contrast;
    bump-=n*dot(n,bump);
    n=normalize(n+amount*bump*min(1.,.57/max(.001,length(bump))));
    base*=1.+amount*clamp(tint*contrast,vec3(-.63),vec3(.68));
    return .58*probe*shadow;
}

// Exterior of a window, in its own frame. The broad pool of light moves
// behind a translucent curtain as the viewer passes the facade. Never use
// world coordinates or the current light budget to decide room occupancy.
vec3 roomLight(vec3 reflected,vec3 ray,vec3 n,float grazing) {
    float evening=1.-smoothstep(.016,.45,sun.y);
    if(evening<=.001 || mat.z<.005 || mat.z>1.) return reflected;
    vec3 seed=buildHash(vec2(mat.z*731.,3.17));
    vec2 st=uv.xy;
    float aa=clamp(max(fwidth(st.x),fwidth(st.y)),.002,.5);
    vec2 pan=vec2(dot(ray,cross(vec3(0.,1.,0.),n)),ray.y);
    vec2 room=st+.31*pan;
    float reveal=smoothstep(.0,.105+aa,min(1.-abs(st.x),1.-abs(st.y)));
    float fold=cos(37.*st.x+1.34*st.y+seed.y*6.)*(1.-smoothstep(.03,.145,aa));
    float drape=smoothstep(.57-aa,.64+aa,abs(st.x)+.113*st.y+.085*seed.y);
    vec2 q=room-vec2(seed.x*.94-.47,.15+.27*seed.z);
    float pool=1./(1.+dot(q,q)*2.1);
    float light=(.46+.79*pool)*(.62+.38*reveal);
    light*=mix(1.,.56+.14*fold,drape);
    light*=.83+.17*smoothstep(-.96,-.27,room.y);
    vec3 warmth=mix(vec3(1.,.552,.232),vec3(1.,.827,.543),seed.y);
    float occupancy=.32+.68*smoothstep(.02,.35,seed.z);
    return reflected*(1.-.29*evening)+warmth*light*evening*occupancy*(1.-.84*grazing);
}

// st.x runs down the length of the cut. Knots have independent offsets and
// taper to zero before crossing a cell edge. The growth lines flow around
// each knot, then tighten into a darker ring and a single resin eye.
void cabinetWood(vec2 st,int part,float wash,float detail,inout vec3 base,out float relief) {
    vec2 p=st+vec2(.411,.133)*float(part);
    vec2 grid=p*vec2(1.19,3.62);
    vec3 seed=buildHash(floor(grid));
    vec2 q=(fract(grid)-.32-.36*seed.xy)*vec2(5.9,7.2);
    q.x+=.26*q.y;
    float radial=dot(q,q);
    float burl=(1.-smoothstep(.014,1.48,radial))*smoothstep(.16,.72,seed.z);
    float eyelet=1.-smoothstep(.012,.123,radial);
    float sweep=noise(p*vec2(1.53,5.8));
    float bend=p.y+.018*sweep+.022*q.y*burl+.009*wash;
    float body=noise(vec2(p.x*1.82,bend*21.));
    // Vary ring spacing with the depth of the cut through the heartwood.
    float annual=length(vec2(.032*(sweep+.74*wash),bend+.022*body-.017))
                 *274.+1.96*body+.84*burl;
    float ringFit=1.-smoothstep(.62,3.08,fwidth(annual));
    float ring=.5+.5*cos(annual);
    float narrow=smoothstep(.63,.993,ring)*ringFit;
    float fine=(noise(vec2(p.x*8.,bend*211.))-.5)
               *(1.-smoothstep(.0017,.007,fwidth(st.y)));
    // Short angled knife marks ride along the changing grain. Pair a
    // warm lip with a dark cut instead of outlining every board edge.
    vec2 stroke=vec2(p.x*3.82+.29*body, bend*37.+.71*body);
    float facet=abs(fract(stroke.x+.31*floor(stroke.y))-.5);
    float ridge=abs(fract(stroke.y+facet*.47)-.46)+facet*.38;
    float cut=(1.-smoothstep(.075,.18,ridge))-.66*(1.-smoothstep(.18,.29,ridge));
    float knife=detail*cut*smoothstep(.23,.66,body);
    float paint=part==8 ? .51 : 1.;
    float grain=.31*(body-.5)+.158*(sweep-.5)+.184*fine
                +.043*ringFit-.129*narrow-.254*burl*(eyelet+.21)+.327*knife;
    base*=1.+vec3(.77,1.,1.16)*paint*grain;
    base+=vec3(.059,.036,.016)*paint*smoothstep(.55,.85,body+.24*(sweep-.5));
    relief=detail*paint*(.00032*fine-.00029*narrow-.00073*burl*eyelet+.00056*knife);
    coatVariation=.104*(body-.46)-.064*narrow-.086*burl;
}
// The A-frame has six untextured timber slots. The reference uses separate
// mahogany, ipe, cedar, chestnut, heartwood and pale interior finishes.
// Keep the supplied linear tints in the game's display-space palette.
vec3 cabinWood(vec2 st,int slot,float wash,float detail,out float relief) {
    const vec3 timber[6]=vec3[6](vec3(.093,.063,.038),vec3(.105,.061,.034),
        vec3(.184,.098,.067),vec3(.165,.102,.058),vec3(.315,.169,.082),vec3(.651,.418,.231));
    vec3 stain=sqrt(timber[slot]);
    vec3 base=stain;
    bool lap=slot==1;
    bool boards=lap || slot>=3;
    float pitch=lap ? .235 : slot==3 ? .21 : slot==4 ? .146 : .169;
    float across=st.y/pitch;
    float row=floor(across);
    vec3 cut=buildHash(vec2(row,float(slot)*13.1));
    float pixel=max(.0001,fwidth(st.y));
    float fit=boards ? 1.-smoothstep(.13,.85,pixel/pitch) : 0.;
    // Shift grain between planks. Keep each plank continuous across the
    // two roof triangles, including when the player resizes the cabin.
    vec2 grain=st+(boards ? (cut.xy-.5)*vec2(7.,1.4) : vec2(0.));
    cabinetWood(grain,9,wash,detail,base,relief);
    // Brushed oil evens out sawn boards, most strongly on exterior ipe.
    base=mix(stain,base,lap ? .35 : .65);
    relief*=lap ? .43 : .78;
    float course=fract(across);
    float seam=min(course,1.-course)*pitch;
    float width=lap ? .0048 : .0026;
    float aa=.46*pixel;
    float gap=(1.-smoothstep(width-aa,width+.0017+aa,seam))*width/(width+.55*aa);
    float edge=(1.-smoothstep(.003-aa,.014+aa,seam))*(1.-gap);
    float roll=lap ? .075*(course-.5) : 0.;
    float lip=lap ? exp(-15.*course) : 0.;
    base*=1.+fit*(.085*(cut.z-.5)+roll-.48*gap+.073*edge-.22*lip);
    relief+=fit*((lap ? .005*course : 0.)-.0023*gap-.0012*lip);
    coatVariation=fit*(.065*(cut.y-.5)-.14*gap);
    return base;
}

void clothFinish(vec2 st,float detail,inout vec3 base,out float relief) {
    vec2 weave=vec2(st.x+.16*st.y,st.y-.16*st.x);
    vec2 grain=vec2(noise(weave*vec2(14.,163.)),noise(weave*vec2(135.,21.)))-.5;
    // Two staggered sets of yarn share one diagonal twill. Filter each
    // direction separately when looking along a seat or table runner.
    vec2 yarn=weave*vec2(1720.,1875.);
    vec2 fade=1.-smoothstep(vec2(.5),vec2(2.87),fwidth(yarn));
    vec2 threads=sin(yarn+grain*.39)*fade;
    float weaveTop=.5+.47*sin((yarn.x-yarn.y)*.333);
    float nap=.13*dot(grain,1.-smoothstep(vec2(.002),vec2(.009),fwidth(weave)))
              +.079*mix(threads.x,threads.y,weaveTop);
    base*=1.+nap*detail;
    relief=.00048*nap*detail;
}

void burnishedMetal(vec2 st,int part,float wash,float detail,float wear,inout vec3 base,out float relief) {
    float brush=(noise(st*vec2(13.,251.))-.5)*(1.-smoothstep(.001,.005,fwidth(st.y)));
    float bloom=noise(st*vec2(11.,17.)+.72*wash);
    float stain=smoothstep(.53,.81,.73*wash+.27*bloom)*(1.-.94*wear);
    vec3 oxide=part==11 ? vec3(.41,.237,.11) : part==5 ? vec3(.172,.328,.267) : base*.66;
    base=mix(base,oxide,.58*stain);
    base*=1.+.16*brush+.124*(bloom-.5)*detail;
    base+=mix(vec3(.058,.066,.078),vec3(.096,.073,.027),part==11?1.:0.)*wear;
    coatVariation=.12*wear-.35*stain+.087*brush;
    relief=.000174*brush-.00027*detail*stain;
}
// A broad sky strip, ground return and narrow highlight. The response
// depends on the material and occlusion, never the world position.
vec3 finishLight(vec3 base,vec3 n,vec3 ray,float light,float cover,float bevel,
                 float cavity,float polish,float soft,float metal) {
    vec3 ref=reflect(ray,n);
    float hemi=smoothstep(-.36,.45,ref.y);
    float fresnel=pow(1.-min(1.,abs(dot(n,ray))),3.);
    // Structural blocks share a draw with stone, but their finishes vary
    // from unsealed mortar to polished marble, copper and cast bronze.
    if(mat.x>2.5 && mat.x<3.5) {
        if(mat.y>23.5 && mat.y<27.5) {
            metal=1.;
            polish=mat.y<25.5?.63:.43;
        } else if(mat.y>17.5 && mat.y<19.5) polish=.47;
        else if(mat.y>27.5 && mat.y<29.5) polish=.38;
        else if(mat.y>21.5 && mat.y<23.5) polish=.27;
    }
    polish=clamp(polish+coatVariation+.073*bevel,.018,.975);
    float top=smoothstep(.03,.2,ref.y)*(1.-smoothstep(.22,.56,ref.y));
    float lit=light*smoothstep(-.03,.23,dot(n,sun));
    float spec=pow(max(0.,dot(ref,sun)),mix(8.,114.,polish*polish));
    float bounce=.58+.42*n.y;
    vec3 sky=mix(vec3(.151,.089,.062),vec3(.27,.415,.574),hemi);
    vec3 key=mix(vec3(1.,.706,.398),vec3(1.,.95,.838),climate.y);
    vec3 edgeTint=mix(vec3(1.,.86,.61),vec3(.82,.955,1.),hemi);
    vec3 coat=mix(vec3(1.),mix(vec3(.34),base, .83),metal);
    vec3 reflected=sky*(.043+.32*metal+.126*polish+fresnel*(.064+.19*polish));
    reflected+=edgeTint*(.026+.132*metal)*polish*top;
    reflected*=1.-.81*cover;
    reflected+=key*(.024+.37*polish)*lit*spec;
    vec3 velvet=sqrt(max(base,vec3(0.)))*(.146*fresnel+.049*bounce)*soft*(1.-.58*cover);
    vec3 edge=edgeTint*bevel*(.043+.067*polish)*(.55+.45*bounce);
    return climate.x*(1.-cavity)*(coat*reflected+velvet+edge);
}
