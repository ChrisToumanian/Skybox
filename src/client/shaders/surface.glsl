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
void cabinetWood(vec2 st,int part,float wash,float detail,inout vec3 base,out float relief) {
    // Offset the grain around a knot. Long strokes of pale sapwood alternate
    // with thin strands of dark latewood rather than a regular stripe.
    vec2 p=st+vec2(.411,.133)*float(part);
    vec2 bulb=fract(p*vec2(.93,2.67))-.5;
    float ellipse=length(bulb*vec2(6.,9.));
    float knot=1.-smoothstep(.05,1.4,ellipse);
    float sweep=noise(p*vec2(2.4,5.8));
    float bend=p.y+.019*sweep+.04*bulb.y*knot+.012*wash;
    float body=noise(vec2(p.x*2.4,bend*23.));
    float annual=bend*142.+body*4.9+1.45*knot;
    float lines=.5+.5*cos(annual);
    float fine=noise(vec2(p.x*7.,bend*164.))-.5;
    float carved=smoothstep(.81,.985,lines+.094*fine)*detail;
    float paint=part==8 ? .46 : 1.;
    float value=.29*(body-.5)+.18*(sweep-.5)+.135*fine*detail-.109*carved-.205*knot;
    base*=1.+vec3(.79,1.,1.19)*paint*value;
    base+=vec3(.072,.042,.019)*paint*smoothstep(.56,.84,body+.18*(sweep-.5));
    relief=detail*(.00032*fine-.00038*carved-.0011*knot);
}
void clothFinish(vec2 st,float detail,inout vec3 base,out float relief) {
    vec2 weave=vec2(st.x+.16*st.y,st.y-.16*st.x);
    vec2 grain=vec2(noise(weave*vec2(14.,163.)),noise(weave*vec2(135.,21.)))-.5;
    vec2 yarn=weave*vec2(572.,661.);
    float thread=dot(1.-smoothstep(vec2(.42),vec2(2.7),fwidth(yarn)),sin(yarn+sin(yarn.yx*.6)));
    float nap=.12*(grain.x+grain.y)+.044*thread;
    base*=1.+nap*detail;
    relief=.00066*nap*detail;
}
// A broad sky strip, ground return and narrow highlight. The response
// depends on the material and occlusion, never the world position.
vec3 finishLight(vec3 base,vec3 n,vec3 ray,float light,float cover,float bevel,
                 float cavity,float polish,float soft,float metal) {
    vec3 ref=reflect(ray,n);
    float hemi=smoothstep(-.36,.45,ref.y);
    float fresnel=pow(1.-min(1.,abs(dot(n,ray))),3.);
    float top=smoothstep(.03,.2,ref.y)*(1.-smoothstep(.22,.56,ref.y));
    float spec=pow(max(0.,dot(ref,sun)),mix(12.,65.,polish));
    float bounce=.58+.42*n.y;
    vec3 sky=mix(vec3(.151,.089,.062),vec3(.27,.415,.574),hemi);
    vec3 key=mix(vec3(1.,.706,.398),vec3(1.,.95,.838),climate.y);
    vec3 edgeTint=mix(vec3(1.,.86,.61),vec3(.82,.955,1.),hemi);
    vec3 coat=mix(vec3(1.),mix(vec3(.34),base, .83),metal);
    vec3 reflected=sky*(.043+.32*metal+.126*polish+fresnel*(.064+.19*polish));
    reflected+=edgeTint*(.026+.132*metal)*polish*top;
    reflected*=1.-.81*cover;
    reflected+=key*(.034+.44*polish)*light*spec;
    vec3 velvet=sqrt(max(base,vec3(0.)))*(.138*fresnel+.049*bounce)*soft;
    vec3 edge=edgeTint*bevel*(.043+.067*polish)*(.55+.45*bounce);
    return climate.x*(1.-cavity)*(coat*reflected+velvet+edge);
}
