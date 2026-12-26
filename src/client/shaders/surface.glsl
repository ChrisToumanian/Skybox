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
