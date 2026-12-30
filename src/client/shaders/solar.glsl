// Shared by the ground sky and orbit pass. Positions are camera-relative in
// active-body radii, expressed in the frame of this pass's viewing rays.
// Each basis transforms a ray into a body's own terrain sampling frame.
uniform vec3 orbitSun,orbitSizes,activeInfo,activeClimate,solarClimate[6];
uniform sampler2D solarAtlas;
uniform int solarCount,solarPaired,solarRow[6];
uniform vec3 solarCenter[6],solarInfo[6],solarTint[6],solarX[6],solarY[6],solarZ[6];
// Body info: radius, kind (terrestrial / airless / gas), seeded variation.
bool solarRock(vec3 info){return info.y>.5 && info.y<1.5;}
vec3 solarLocal(int i,vec3 v){
    return vec3(dot(v,solarX[i]),dot(v,solarY[i]),dot(v,solarZ[i]));
}
vec2 solarUV(vec3 n){
    float latitude=asin(clamp(n.y,-1.,1.));
    float longitude=dot(n.xz,n.xz)>.0000000001?atan(n.z,n.x):0.;
    return .5+vec2(longitude*.159154943,latitude*.318309886);
}

// Closest approach measured perpendicular to the ray avoids subtracting two
// large squared distances when projecting the small, distant Moon.
struct OrbitDisc {
    float range,coverage,impact,incidence,pixel;
    vec3 normal;
};
OrbitDisc orbitDisc(vec3 center,float size,vec3 ray,float angle){
    vec3 v=center/size;
    float b=dot(v,ray);
    vec3 perpendicular=cross(ray,v);
    float r=length(perpendicular);
    float z=sqrt(max(0.,1.-r*r));
    float pixel=max(1.e-6,b*angle);
    float coverage=b>0.?1.-smoothstep(1.-.68*pixel,1.+.68*pixel,r):0.;
    vec3 n=normalize(cross(ray,perpendicular)-ray*z);
    return OrbitDisc((b-z)*size,coverage,r,z,pixel,n);
}

// Two bilinear taps in the existing repeating 256x256 noise tile form a
// smooth volume. Sample directions in 3D so weather has no longitude seam.
float orbitNoise(vec3 p){
    vec3 cell=floor(p),f=fract(p);
    f=f*f*(3.-2.*f);
    const vec2 stride=vec2(37.,97.);
    vec2 q=fract((cell.xy+stride*cell.z)/256.)+(f.xy+.5)/256.;
    return mix(textureLod(grain,q,0.).r,textureLod(grain,q+stride/256.,0.).r,f.z)*2.-1.;
}
// Hardware bilinear weights can have just eight fractional bits. At low
// altitude, quantising a large-scale displacement before multiplying it
// through the weather field splits the fine wisps along straight lines.
float orbitSlice(ivec2 cell,vec2 w){
    float a=texelFetch(grain,cell&255,0).r;
    float b=texelFetch(grain,(cell+ivec2(1,0))&255,0).r;
    float c=texelFetch(grain,(cell+ivec2(0,1))&255,0).r;
    float d=texelFetch(grain,(cell+ivec2(1,1))&255,0).r;
    return mix(mix(a,b,w.x),mix(c,d,w.x),w.y);
}
float orbitFlow(vec3 p,float footprint){
    if(footprint>.00023) return orbitNoise(p);
    ivec3 cell=ivec3(floor(p));
    vec3 w=fract(p);
    w=w*w*(3.-2.*w);
    const ivec2 stride=ivec2(37,97);
    ivec2 xy=cell.xy+stride*cell.z;
    return mix(orbitSlice(xy,w.xy),orbitSlice(xy+stride,w.xy),w.z)*2.-1.;
}
const mat3 orbitTurn=mat3(.8,.6,0.,-.48,.64,.6,.36,-.48,.8);
float orbitField(vec3 p){
    vec3 q=orbitTurn*p*2.07+5.23;
    return .57*orbitNoise(p)+.29*orbitNoise(q)+.15*orbitNoise(orbitTurn*q*2.07+5.23);
}
float orbitWind(vec3 p,float footprint){
    vec3 q=orbitTurn*p*2.07+5.23;
    return .57*orbitFlow(p,footprint)+.29*orbitFlow(q,footprint)+.15*orbitNoise(orbitTurn*q*2.07+5.23);
}

// Both cameras look into one sky, even during the surface crossfade.
// Widen undersampled points and conserve their energy as they shrink.
uniform vec3 celestialX,celestialY,celestialZ;
vec3 orbitStars(vec3 p,float limit,float size,float pixel){
    vec3 h=fract(floor(p)*vec3(.1031,.1030,.0973));
    h+=dot(h,h.yxz+33.33);
    h=fract((h.xxy+h.yxx)*h.zyx);
    float seed=fract(dot(h,vec3(17.1,41.6,79.)));
    vec3 delta=fract(p)-(.22+.56*h);
    float area=size*size+.24*pixel*pixel;
    float d=dot(delta,delta)/area;
    vec3 tint=mix(vec3(.63,.81,1.),vec3(1.,.83,.65),h.y);
    return tint*smoothstep(limit,1.,seed)*(size*size/area)*(exp(-d*2.1)+.079*exp(-d*.35));
}
vec3 galaxy(vec3 ray,float pixel){
    vec3 dir=vec3(dot(ray,celestialX),dot(ray,celestialY),dot(ray,celestialZ));
    float b=dot(dir,normalize(vec3(.62,.65,-.38)));
    vec3 space=vec3(0.);
    float band=exp(-abs(b)*7.);
    if(abs(b)<.65){
        float w=orbitField(dir*6.3);
        float dust=orbitField(dir*25.+w*1.8);
        float lane=b+.13*w+.046*dust;
        float grit=orbitNoise(dir*124.+dust*2.)*.5+orbitNoise(dir*310.)*.21;
        float knots=max(.0,.65+w*.57+dust*.54+.29*grit);
        float glow=exp(-abs(lane)*10.)*knots;
        glow*=1.-.78*exp(-abs(lane+.018*grit)*58.);
        space+=mix(vec3(.120,.121,.206),vec3(.30,.214,.201),.48+.47*w)*glow;
        space+=vec3(.049,.031,.080)*band*knots;
    }
    return space+.96*orbitStars(dir*144.,.953,.173,pixel*144.)
                +.50*orbitStars(dir*257.,.939,.201,pixel*257.)
                +(.26+.52*band)*orbitStars(dir*374.,.93-band*.19,.22,pixel*374.);
}

// Shear the cloud deck by latitude, then advect the smaller filaments with
// a slower, lumpy flow. Attenuate the finest detail at the limb and far away.
float orbitClouds(vec3 n,float footprint,vec3 weather){
    // Keep the banks sheared along the jet stream, but sample convection
    // in an independent frame so the edges still break up into billows.
    vec3 p=orbitTurn*n;
    float spin=.143*sin(n.y*12.+1.4*orbitFlow(n*4.,footprint))+.055*sin(phase*.00014*weather.y+weather.z);
    n.xz=mat2(cos(spin),sin(spin),-sin(spin),cos(spin))*n.xz;
    vec3 q=n*vec3(6.5,10.,6.5);
    q+=1.55*vec3(orbitWind(q+5.2,footprint),orbitWind(q-3.7,footprint),orbitWind(q+8.9,footprint));
    float plumes=orbitField(p*35.+q*.64);
    q+=plumes*vec3(.24,-.21,.12);
    float f=orbitField(q);
    float resolve=1.-smoothstep(.001,.018,footprint);
    float rolls=orbitField(p*131.+q*1.7+plumes*4.);
    f+=.21*plumes+resolve*(.106*orbitNoise(q*11.4)+.28*rolls);
    if(footprint<.0012)
        f+=.20*orbitField(orbitTurn*p*618.+q*6.+rolls*4.)*(1.-smoothstep(.00005,.0012,footprint));
    return smoothstep(.018-.07*(1.-resolve),.494+.11*(1.-resolve),f+weather.x);
}

// A companion keeps the same surface, atmosphere, relief and weather in
// the player sky and on either side of a camera move into its orbit.
vec3 solarLight(vec3 n,vec3 terrainNormal,vec3 ray,vec3 light,vec3 albedo,float land,
                float footprint,float incidence,float eyeHeight,float blend,float deck,vec3 info,vec3 weather){
    float sunElevation=dot(n,light);
    float diffuse=sqrt(max(0.,dot(terrainNormal,light)));
    if(solarRock(info)){
        float lit=smoothstep(-.036,.085,sunElevation);
        float opposition=pow(max(dot(-ray,light),0.),8.);
        return albedo*(.058+lit*(.18+.84*diffuse+.17*opposition));
    }
    float day=smoothstep(-.072,.154,sunElevation);
    vec3 c=albedo*(.032+day*(.215+.96*diffuse));
    float spec=max(dot(reflect(ray,n),light),0.);
    c+=vec3(1.,.902,.76)*(.42*pow(spec,40.)+.46*pow(spec,340.))*day*(1.-land);

    // Intersect the raised deck separately. A cloud directly above a shore
    // shifts relative to it toward the horizon. Its shadow travels sunward
    // on the sampling sphere while the camera moves independently.
    float span=sqrt(incidence*incidence+deck*(2.+deck))-incidence;
    vec3 cloud=normalize(n-ray*span);
    float spin=6.2831853*info.z;
    mat2 wind=mat2(cos(spin),sin(spin),-sin(spin),cos(spin));
    float e=dot(cloud,light);
    cloud.xz=wind*cloud.xz;
    float cover=blend>0.?orbitClouds(cloud,footprint,weather):0.;
    if(blend>0. && day>.005 && cover<.99 && footprint<.022) {
        vec3 shadowDir=normalize(n+light*(deck/max(.29,sunElevation)));
        shadowDir.xz=wind*shadowDir.xz;
        float shade=orbitClouds(shadowDir,footprint,weather);
        c*=1.-.40*shade*blend*day*(1.-smoothstep(.009,.022,footprint));
    }

    vec3 white=mix(vec3(1.,.49,.275),vec3(.987,.992,1.),smoothstep(-.055,.25,e));
    white*=.028+smoothstep(-.13,.12,e)*(.255+.83*sqrt(max(e,0.)));
    c=mix(c,white,cover*blend);

    float low=1.-smoothstep(.018,.16,eyeHeight);
    float limb=pow(1.-clamp(incidence,0.,1.),1.+1.28*low);
    float sky=smoothstep(-.24,.38,sunElevation);
    vec3 air=mix(vec3(.08,.22,.55),vec3(.37,.78,1.),sky);
    c=mix(c,vec3(.17,.462,.97),(.084+.47*limb*limb)*sky);
    c+=air*(.092+.76*sky)*pow(limb,4.)*blend;
    return c;
}

// Clamp latitude at the *coarser* of the two sampled mip levels. This
// keeps both bilinear footprints inside their own row even at the poles.
vec4 solarTexel(int i,vec2 st,float lod,float pad){
    st.y=(float(solarRow[i])+clamp(st.y,pad,1.-pad))/7.;
    return textureLod(solarAtlas,st,lod);
}
vec3 solarSurface(int i,OrbitDisc hit,vec3 ray,float pixel){
    vec3 n=solarLocal(i,hit.normal);
    vec3 light=solarLocal(i,normalize(orbitSun-solarCenter[i]));
    vec3 view=solarLocal(i,ray);
    float footprint=max(1.e-7,hit.pixel-pixel*hit.incidence)/max(.12,hit.incidence);
    vec3 normal=n;
    vec4 region=vec4(solarTint[i],.5);
    int width=textureSize(solarAtlas,0).x;
    if(width>=16) {
        vec2 st=solarUV(n);
        float lod=clamp(log2(footprint*.159155*float(width)/max(.27,length(n.xz))),0.,
                        min(7.,log2(float(width))-2.));
        float pad=exp2(ceil(lod))/float(width);
        float stepUV=exp2(lod)/float(width);
        region=solarTexel(i,st,lod,pad);
        float east=solarTexel(i,st+vec2(stepUV,0.),lod,pad).a;
        float north=solarTexel(i,st+vec2(0.,2.*stepUV),lod,pad).a;
        vec3 tangent=vec3(-n.z,0.,n.x)/max(length(n.xz),.001);
        vec3 slope=tangent*(east-region.a)+cross(tangent,n)*(north-region.a);
        normal=normalize(n-slope*(solarRock(solarInfo[i])?2.7:1.8));
    }
    float land=smoothstep(.02,.112,region.a);
    float detail=orbitField(n*125.)*(1.-smoothstep(.001,.01,footprint));
    region.rgb*=1.+detail*mix(.018,.064,land);
    float height=length(solarCenter[i])/solarInfo[i].x-1.;
    return solarLight(n,normal,view,light,region.rgb,land,footprint,hit.incidence,height,1.,
                      min(.0043,.30*max(0.,height)),solarInfo[i],solarClimate[i]);
}

// Keep even the farthest worlds bright enough to find at low resolution,
// tinting both their points and haloes with their own reflected colours.
vec3 solarBeacon(int i,vec3 ray,float pixel){
    vec3 center=solarCenter[i];
    float distanceToCenter=max(1.e-7,length(center));
    vec3 offset=ray-center/distanceToCenter;
    float apparent=solarInfo[i].x/distanceToCenter;
    float width=max(1.4*pixel,clamp(.002+.16*apparent,.0021,.0041));
    float d=dot(offset,offset)/(width*width);
    if(d>375.)return vec3(0.);
    vec3 tint=solarTint[i];
    tint/=max(.001,max(tint.r,max(tint.g,tint.b)));
    // A distant gas giant is a coloured point. Avoid saturating it to
    // white, particularly while it resolves into a matte cloud disc.
    if(solarInfo[i].y>1.5)
        return tint*(.665*exp(-1.15*d)+.129*exp(-.21*d)+.022*exp(-.025*d));
    return tint*(1.59*exp(-d)+.36*exp(-.146*d)+.065*exp(-.012*d));
}
