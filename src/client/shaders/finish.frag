#version 330 core
#include "camera_depth.glsl"
#include "cloud_light.glsl"
in vec2 uv;
uniform sampler2D sceneTex,depthTex;
uniform sampler2D glow,skyAir;
uniform vec3 impact;
uniform vec3 brushCenter,brushUp,brushTint;
uniform float brushRadius,brushScale;
uniform vec3 gridCenter,gridNormal,gridX,gridZ;
uniform float gridStep,gridFade;
uniform int gridSurface; // 0 ground, 1 block face, 2 water
uniform float scale;
uniform vec3 principal;
uniform int aa,supersample;
uniform int airless;
uniform float basinAir;
out vec4 color;
uniform sampler2D grain;
uniform float phase,radius,altitude,aspect,aerialView;
uniform vec3 rightDir,upDir,front,sun,eye,radial,climate,weather;

float luma(vec3 c){return dot(c,vec3(.27,.62,.11));}
// Preserve sunlit snow nearby. As ridges recede, roll bright slopes
// off against diffuse sky luminance along the same ray. Scaling RGB
// together retains the rock and snow hues through dusk and cloud cover.
vec3 distantRelief(vec3 c,float distanceM){
    vec3 sky=textureLod(skyAir,uv,0.).rgb;
    if (radius<=500000.) {
        // A nearby ridge can still be in sunlight in front of a storm.
        // Ease both bright snow and dark silhouettes into the cloud bank
        // as their light crosses more air. Keep the foreground untouched.
        float storm=max(weather.x,weather.y);
        float path=max(0.,distanceM-270.);
        float falloff=1.-exp(-path*(.00028+.00044*storm));
        float excess=max(0.,luma(c)-luma(sky));
        float sunlit=smoothstep(.035,.36,excess);
        return mix(c,.96*sky,falloff*(.74+.25*sunlit));
    }
    float level=max(luma(sky),.001);
    float value=luma(c);
    float excess=max(0.,value-.76*level);
    float compressed=excess*excess/(excess+.22*level);
    c*=1.-smoothstep(2500.,9500.,distanceM)*compressed/max(value,.001);
    // The final coarse ring converges from below the sky's brightness.
    return mix(c,.96*sky,smoothstep(47000.,83000.,distanceM));
}
float depth(vec2 coord){
    float d=textureLod(depthTex,coord,0.).r;
    return cameraDistance(d);
}
vec3 position(vec2 coord,vec2 slope){
    return vec3((coord*2.-1.+principal.xy)*slope,-1.)*depth(coord);
}
vec3 lesser(vec3 a,vec3 b){return abs(a.z)<abs(b.z)?a:b;}

// Reconstruct the local tangent plane from the nearer side of each edge.
// Inner samples ground small props. A second, wider ring gathers obscurance
// and a little diffuse colour from nearby visible surfaces as they move.
bool terrain(float tag){return abs(tag-.90)<.025;}
vec3 contacts(vec2 dx,vec2 dy,vec3 base,bool ground,bool concrete){
    vec2 slope=scale*vec2(aspect,1.);
    vec3 p=position(uv,slope);
    if(p.z< -88.)return base;
    vec3 xp=position(uv+dx,slope)-p,xm=position(uv-dx,slope)-p;
    vec3 yp=position(uv+dy,slope)-p,ym=position(uv-dy,slope)-p;
    vec3 x=lesser(xp,-xm),y=lesser(yp,-ym);
    vec3 n=normalize(cross(x,y));
    vec2 pixel=vec2(dx.x,dy.y);
    vec2 proj=1./(-2.*p.z*slope);
    float pixelSize=pixel.y/proj.y;
    // Catch the light on convex lips only. Neighbours on the same plane
    // have zero separation along its normal, even across object batches.
    if(concrete && p.z> -18.){
        vec4 fall=-vec4(dot(n,xp),dot(n,xm),dot(n,yp),dot(n,ym));
        float lip=max(max(fall.x,fall.y),max(fall.z,fall.w));
        float rim=smoothstep(.24,1.13,lip/pixelSize)*(1.-smoothstep(6.,18.,-p.z));
        vec3 key=vec3(dot(sun,rightDir),dot(sun,upDir),-dot(sun,front));
        base+=rim*base*(.035+.13*climate.x*max(0.,dot(n,key)));
    }
    // Beyond the fine terrain mesh the depth derivative describes a
    // single triangle, while the material follows a smooth slope. Fade
    // only terrain self-contact. Rocks and actors keep their shadows.
    float resolve=ground ? smoothstep(2.,9.,-p.z) : 0.;
    float nearRange=clamp(-p.z*.054,.19,1.2);
    float farRange=clamp(-p.z*.23,1.14,4.5);
    vec2 dir=vec2(.8,.6);
    float occ=0.;
    vec3 bounce=vec3(0.);
    for(int i=0;i<20;i++){
        dir=mat2(-.73737,.67549,-.67549,-.73737)*dir;
        bool wide=i>=10;
        float t=(float(i%10)+.75)*.1;
        float range=wide ? farRange : nearRange;
        vec2 offset=dir*proj*max(1.5*pixelSize,range*(.048+.876*t*t));
        vec2 q=(floor((uv+offset)/pixel)+.5)*pixel;
        vec3 v=position(q,slope)-p;
        float dist=max(.001,length(v));
        float facing=max(0.,(dot(n,v)-pixelSize*.27)/dist-.055);
        float weight=facing*(1.-smoothstep(0.,range,dist));
        vec2 border=min(q,1.-q);
        weight*=smoothstep(0.,.013,min(border.x,border.y));
        if(weight>0.){
            vec4 tap=textureLod(sceneTex,clamp(q,.001,.999),0.);
            if(terrain(tap.a)) weight*=1.-resolve;
            occ+=weight*(wide?.83:1.17);
            if(wide) bounce+=tap.rgb*tap.rgb*weight;
        }
    }
    float fade=1.-smoothstep(36.,87.,-p.z);
    float obscurance=1.-exp(-occ*mix(.148,.234,ground?0.:1.-smoothstep(3.,17.,-p.z)));
    vec3 indirect=min(.095*bounce,vec3(.143))*sqrt(max(base,vec3(0.)));
    return base+fade*(indirect-base*obscurance*vec3(.89,.905,.91));
}

float noise(vec2 p){
    vec2 f=fract(p); f=f*f*(3.-2.*f);
    return textureLod(grain,(floor(p)+f+.5)/256.,0.).r;
}
#include "swell.glsl"
float smallWave(vec2 p){
    return .044*noise(p*vec2(1.41,2.85)+phase*.83)+.018*noise(p*vec2(4.,6.5)-phase*1.26);
}
// At grazing angles the water depth varies appreciably within one pixel.
// Test each depth sample along its own ray on the curved planet. Comparing
// the nearest depth to a different ray makes even a smooth bank sparkle.
float shoreCoverage(float level,float t,float dy,float d){
    vec2 size=vec2(textureSize(depthTex,0));
    vec2 texel=uv*size-.5;
    vec2 f=fract(texel);
    vec2 p=(floor(texel)+.5)/size;
    vec2 dx=vec2(1./size.x,0.),dyUV=vec2(0.,1./size.y);
    vec4 z=vec4(depth(p),depth(p+dx),depth(p+dyUV),depth(p+dx+dyUV));
    vec2 slope=(2.*p-1.+principal.xy)*scale*vec2(aspect,1.);
    vec2 inc=2.*scale*vec2(aspect,1.)/size;
    vec4 x=slope.x+vec4(0.,inc.x,0.,inc.x);
    vec4 y=slope.y+vec4(0.,0.,inc.y,inc.y);
    vec4 radialSlope=dot(radial,front)+x*dot(radial,rightDir)+y*dot(radial,upDir);
    vec4 range2=z*z*(1.+x*x+y*y);
    // Do not interpolate across an occluder, or through the far horizon.
    if(any(greaterThan(abs(sqrt(range2)-t),vec4(.15*t))) || dy+t/radius>-.003)
        return d>t ? 1. : 0.;
    vec4 height=level*(1.+.5*level/radius)+z*radialSlope*(1.+level/radius)+.5*range2/radius;
    vec2 rows=mix(height.xz,height.yw,f.x);
    float h=mix(rows.x,rows.y,f.y);
    vec2 grad=vec2(mix(height.y-height.x,height.w-height.z,f.y),rows.y-rows.x);
    float width=max(.0001,length(grad)*(supersample!=0 ? 1.5 : 1.));
    return clamp(.5-h/width,0.,1.);
}
// Stable positive ray hit against a spherical shell at the given elevation.
// Above the sea use the near root. From below use the exit root.
float seaShell(float height,float dy){
    float c=(altitude-height)*(2.+(altitude+height)/radius);
    float b=dy*(1.+altitude/radius);
    float disc=b*b-c/radius;
    if (disc<0. || (c>=0. && b>=0.)) return 1.e10;
    float q=sqrt(disc);
    if(c>=0.) return c/max(.0000001,q-b);
    return b>0. ? -c/(q+b) : radius*(q-b);
}
// Positive outside water. Compression into a tangent chart is undone in
// swell() so a floating-origin change cannot restart a train of crests.
float gapToSea(vec3 ray,float dy,float t){
    float q=altitude*(2.+altitude/radius)+t*(2.*dy*(1.+altitude/radius)+t/radius);
    float elevation=q/(1.+sqrt(max(0.,1.+q/radius)));
    return elevation-swell(eye.xz+ray.xz*t)*(1.-smoothstep(68.,122.,t));
}
vec3 ocean(vec3 base, vec3 ray, float d, float surfaceTag, inout float waterDepth){
    float dy=dot(radial,ray);
    float level=altitude-swell(eye.xz);
    bool under=level<0.;
    // Keep the far limb fixed. Search only the bounded wave envelope,
    // including upward-looking rays from a trough. Bracket the first
    // crossing before refining it, to avoid switching roots at grazing angles.
    float limit=mix(.048,3.048,seaEnergy);
    float lo=abs(altitude)>limit ? seaShell(sign(altitude)*limit,dy) : 0.;
    if(!under && lo>=d)return base;
    float t=seaShell(0.,dy);
    float end=under ? 122. : min(122.,d);
    if(lo<end){
        float side=under ? -1. : 1.;
        float h=lo==0. ? abs(level) : side*gapToSea(ray,dy,lo);
        t=t>=122. ? t : 1.e10;
        for (int i=0;i<16;++i){
            float hi=min(end,lo+8.);
            float k=side*gapToSea(ray,dy,hi);
            if(k<=0.){
                for(int j=0;j<4;++j){
                    t=mix(lo,hi,clamp(h/max(1.e-7,h-k),.0,1.));
                    float f=side*gapToSea(ray,dy,t);
                    if(abs(f)<.0007)break;
                    if(f>0.) {lo=t;h=f;} else {hi=t;k=f;}
                }
                break;
            }
            if(hi>=end)break;
            if(!under && dy>=0. && altitude+dy*hi>limit)break;
            lo=hi; h=k;
        }
    }
    if(!under && t>1.e9)return base;
    if(under)t=min(t,radius*2.+8.);
    t=max(.001,t);
    float coverage=1.;
    vec3 dry=base;
    if(!under){
        coverage=d>t ? 1. : 0.;
        if(aa==2 && t>130. && terrain(surfaceTag) && abs(d-t)<.1*t)
            coverage=shoreCoverage(altitude,t,dy,d);
        if(coverage<=0.)return base;
    }
    if(t<d)waterDepth=t;
    vec2 p=eye.xz+ray.xz*t;
    // Look up the channel at the water surface, regardless of what is
    // visible beneath it. Underwater the camera can be far from the exit.
    vec2 site=under ? eye.xz : p;
    vec2 field=(site-riverRegion.xy)*riverRegion.z;
    float pool=smoothstep(.03,.73,textureLod(riverMap,.5+field,0.).r)
              *(1.-smoothstep(45.,100.,distance(site,eye.xz)))
              *(1.-smoothstep(.45,.495,max(abs(field.x),abs(field.y))));
    // Metres covered by a pixel along the water plane. At grazing
    // angles the same wave occupies far fewer pixels than at our feet.
    // A small planet curves appreciably between the camera and the
    // water hit. Filter and reflect about the normal at the hit point.
    vec3 waterUp=normalize(radial*(1.+altitude/radius)+ray*(t/radius));
    float footprint=2.*scale*t/(float(textureSize(sceneTex,0).y)*max(.018,abs(dot(waterUp,ray))));
    float rippleFit=1.-smoothstep(.034,.23,footprint);
    float e=.045+min(.51,t*.0018);
    vec2 a=vec2(e,0),b=a.yx;
    vec2 slope=vec2(swell(p+a)-swell(p-a),swell(p+b)-swell(p-b));
    // Break up the even bands of the long swell with crossed wind ripples
    // as the camera pulls back. Leave the physical water level unchanged.
    float chop=smoothstep(9.,52.,t);
    slope*=1.-.23*chop;
    slope+=vec2(smallWave(p+a)-smallWave(p-a),smallWave(p+b)-smallWave(p-b))*(.65*rippleFit);
    slope*=(1.-smoothstep(68.,122.,t))*(1.-.43*pool);
    vec2 gust=vec2(noise(p*.132+phase*.15),noise(p*.18-phase*.12))-.5;
    vec2 windUV=vec2(dot(p,vec2(.73,.68)),dot(p,vec2(-.68,.73)));
    vec2 windChop=vec2(noise(windUV*vec2(.31,1.23)+phase*.42),
                       noise(windUV*vec2(1.09,.47)-phase*.36))-.5;
    slope+=mix(.48,1.,seaEnergy)*e*(1.-smoothstep(100.,365.,t))*
        (.14*gust+.185*chop*windChop*(1.-smoothstep(.18,1.1,footprint)));
    vec3 n=normalize(waterUp+vec3(-slope.x,0.,-slope.y)/(2.*e));
    vec3 refl=reflect(ray,n);
    float day=climate.x, sunlit=max(0.,dot(sun,refl));
    float fresnel=.035+.92*pow(clamp(1.-abs(dot(ray,n)),0.,1.),4.);
    vec2 shift=vec2(dot(n-waterUp,rightDir),dot(n-waterUp,upDir))*vec2(.021,.033);
    vec2 distorted=clamp(uv+shift,.001,.999);
    vec3 through=textureLod(sceneTex,distorted,0.).rgb;
    // Sheltered green water over a visible bed. Use the same absorption
    // colours on both sides of the surface and fade into open water.
    vec3 deep=mix(vec3(.009,.052,.096),vec3(.029,.245,.346),day);
    deep=mix(deep,vec3(.023,.163,.144)*(.28+.72*day),pool);
    if(under){
        float distanceInWater=min(d,t);
        vec3 surface=mix(vec3(.075,.329,.363),vec3(.375,.793,.834),smoothstep(.36,.95,dy+n.x*.13));
        surface*=mix(vec3(1.),vec3(.89,.91,.69),pool);
        surface+=vec3(.74,.82,.72)*pow(max(dot(ray,sun),0.),38.);
        surface*=.21+.79*day;
        if(t<d)base=surface;
        // Project shallow caustics onto real surfaces, including moving
        // clothes. Fade before the ripples fall below a pixel.
        float below=max(0.,-level-d*dy);
        float glow=day*smoothstep(.04,.56,sun.y)*(1.-smoothstep(2.,14.,below));
        if(d<t && d<24. && glow>0.){
            vec2 q=eye.xz+ray.xz*d+sun.xz*below*.61;
            vec2 pulse=sin(q.yx*4.2+phase*.71)+sin(q*3.1-phase*.46);
            float curve=sin(q.x*6.2+pulse.y)+cos(q.y*5.7+.64*pulse.x);
            float net=exp(-18.*curve*curve);
            base+=glow*(1.-smoothstep(5.,24.,d))*(.19+.46*net)*sqrt(max(base,vec3(0.)))*vec3(.75,.95,1.);
        }
        vec3 extinction=exp(-distanceInWater*mix(vec3(.184,.081,.067),vec3(.22,.11,.169),pool));
        vec3 c=mix(deep,base*vec3(.86,1.04,1.09),extinction);
        float shafts=noise(ray.xz*vec2(11.,2.)+eye.xz*.09+phase*.16);
        c+=vec3(.06,.19,.167)*shafts*shafts*smoothstep(-.62,.78,dy)*day;
        return c*max(.27,exp(level*.047));
    }
    float thickness=max(0.,d-t);
    float vertical=thickness*max(.046,-dy);
    vec3 shallow=mix(vec3(.116,.527,.521),vec3(.174,.365,.198),pool)*(.23+.77*day);
    vec3 body=mix(shallow,deep,1.-exp(-thickness*(.123+.119*pool)));
    if(depth(distorted)>t*dot(ray,front))base=mix(base,through,.64*smoothstep(.1,1.,thickness));
    vec3 absorption=mix(vec3(.69,.28,.25),vec3(.47,.207,.33),pool);
    vec3 sea=mix(body,base,exp(-thickness*absorption));
    vec3 sky=mix(vec3(.96,.677,.566),vec3(.594,.786,.94),climate.y);
    sky=mix(sky,vec3(.263,.424,.649),smoothstep(.0,.86,refl.y));
    sky=mix(vec3(.054,.087,.169),sky,day);
    // Sample only the unobstructed sky at long range. A projection of
    // the colour buffer here also mirrors foreground trees, the player
    // and the seabed. Near reflections still need a ray hit below.
    vec3 reflected=reflect(ray,waterUp);
    vec2 q=vec2(dot(reflected,rightDir)/aspect,dot(reflected,upDir));
    q=.5-.5*principal.xy+.5*q/(scale*max(.1,dot(reflected,front)));
    float ripple=(noise(vec2(dot(p,windA.xy)*.22,dot(p,windB.xy)*1.19+phase*.46))-.5)
                 *(1.-smoothstep(.16,.85,footprint));
    q+=vec2(dot(n-waterUp,rightDir)*.066,dot(n-waterUp,upDir)*.17+ripple*.078);
    float inside=smoothstep(0.,.07,min(min(q.x,1.-q.x),min(q.y,1.-q.y)));
    float horizon=1.-smoothstep(.008,.23,abs(dot(waterUp,ray)));
    vec3 skyReflection=textureLod(skyAir,clamp(q,.002,.998),0.).rgb;
    sky=mix(sky,skyReflection,mix(.38,.97,horizon)*mix(inside,1.,horizon));
    vec3 c=mix(sea,sky,clamp(fresnel+.05*ripple,0.,1.));
    float rough=smoothstep(8.,108.,t);
    float gloss=(1.-rough*.69)*pow(sunlit,mix(548.,138.,rough));
    float spec=gloss*.73+.24*pow(sunlit,74.);
    // Trace a short reflected ray against the scene depth. A reflected
    // direction alone places nearby facades much too high in the water.
    float reflectedBank=0.;
    if(t<135. && dy>-.72 && footprint<.48) {
        vec3 start=ray*t;
        vec3 dir=reflect(ray,normalize(mix(waterUp,n,.48)));
        dir.y+=.042*(noise(p*vec2(2.7,8.)+phase*.68)-.5)*rippleFit;
        float last=0.;
        for(int i=1;i<=11;++i){
            float s=float(i)*(.8+.66*float(i));
            vec3 at=start+dir*s;
            float z=dot(at,front);
            vec2 v=.5-.5*principal.xy+.5*vec2(dot(at,rightDir)/aspect,dot(at,upDir))/(scale*max(.05,z));
            if(z<.01||min(v.x,v.y)<0.||max(v.x,v.y)>1.)break;
            float hit=depth(v);
            if(hit<z && hit>dot(start,front)-.25 && z-hit<s-last+1.25) {
                float w=clamp((hit-dot(start,front))/max(.01,dot(dir,front)),last,s);
                at=start+dir*w;
                v=.5-.5*principal.xy+.5*vec2(dot(at,rightDir)/aspect,dot(at,upDir))/(scale*max(.05,dot(at,front)));
                vec3 wall=textureLod(sceneTex,clamp(v,.001,.999),0.).rgb;
                float edgeDist=min(min(v.x,v.y),min(1.-v.x,1.-v.y));
                reflectedBank=(1.-smoothstep(90.,135.,t))*smoothstep(.05,1.,s)*smoothstep(.003,.048,edgeDist);
                wall=.5*wall+.25*(textureLod(sceneTex,clamp(v+vec2(.002,.006),.001,.999),0.).rgb+
                                     textureLod(sceneTex,clamp(v-vec2(.002,.006),.001,.999),0.).rgb);
                reflectedBank*=1.-smoothstep(.09,.48,footprint);
                float intensity=(.30+.37*fresnel+.14*ripple+.12*pool)*reflectedBank;
                c=mix(c,wall*vec3(.95,.936,.87),intensity);
                break;
            }
            last=s;
        }
    }
    c+=day*vec3(1.,.79,.50)*spec*(1.-.91*reflectedBank)*(1.-weather.x*.88);
    c+=day*vec3(.024,.028,.027)*(1.-rough)*(1.-smoothstep(.012,.056,footprint))*smoothstep(.62,.86,noise(p*vec2(4.,26.)+.48*phase));
    float crest=noise(p*1.29+phase*.29)*.58+noise(p*4.6-phase*.38)*.42;
    float edge=vertical+.133*sin(phase*1.48+noise(p*.47)*5.)-.165*crest;
    float wash=1.-smoothstep(.026,.26,edge);
    float foam=wash*smoothstep(.41,.72,crest);
    foam+=.29*(1.-smoothstep(.011,.096,abs(edge-.245)))*crest;
    // Advect lace-like suds along the breaking front. A second, trailing
    // line disperses in the shallows as the swell drains off the beach.
    float breaker=smoothstep(.26,.91,seaEnergy);
    float runup=swell(p)/mix(.048,3.048,seaEnergy);
    float leading=smoothstep(-.012,.065,runup);
    float arc=vertical-.17-.34*leading+.32*(crest-.5);
    float suds=(1.-smoothstep(.04,.24,abs(arc)))*smoothstep(.23,.68,crest);
    suds+=.48*(1.-smoothstep(.05,.31,abs(arc+.28)))*smoothstep(.38,.7,crest);
    foam=clamp(foam+breaker*suds*(.32+1.36*leading),0.,1.);
    // Narrow pilings and boats interrupt the water without a surf line.
    float bank=terrain(surfaceTag) ? 1. : 0.;
    foam*=bank*(1.-smoothstep(26.,82.,t))*smoothstep(0.,.065,vertical)*(1.-.82*pool);
    c=mix(c,vec3(.858,.926,.882)*(.19+.69*day),foam*(.38+.22*weather.x+.33*breaker));
    // Let grazing rays pick up the horizon continuously, even on a tiny world.
    float veil=max(.68*smoothstep(135.,2100.,t),.55*horizon*horizon);
    return mix(dry,mix(c,sky,veil),coverage);
}

uniform int peakCount;
uniform vec3 peakSite[8],peakWind[8],peakAir[8];
uniform sampler2D peakNoise;
uniform sampler2D weatherCells;
uniform vec3 frontMap;
// The map stores mass and mass-weighted lift altitude for two forecast
// times. Sample it along the actual line of sight, including the clear
// air between the traveller and a distant wall. Do not paint over nearer
// dunes, trees or water. All billows live in planet space, even on rebase.
uniform sampler2D dustCells;
uniform vec3 dustOrigin,dustX,dustY,dustZ;
uniform int hasDust;
vec4 dustFront(vec3 ray,float limit,vec3 backdrop,float rain) {
    vec3 worldDir=mat3(dustX,dustY,dustZ)*ray;
    float up=dot(ray,radial);
    float reach=min(limit,3800.);
    // The lift map encodes 0..255 m of local ground elevation. Keep
    // the tops of the billows low even when viewed from a mountain.
    const float ceiling=225.;
    if(up>0.) reach=min(reach,max(0.,255.+ceiling-altitude)/up);
    vec3 flow=phase*vec3(4.6,0.,6.81);
    vec3 radiance=vec3(0.);
    float opacity=0.,veil=0.;
    float facing=pow(max(dot(ray,sun),0.),3.);
    float start=0.;
    // Short steps resolve the crossing and leave the immediate foreground
    // readable from inside the storm. Keep step locations independent of
    // the depth buffer so distant ridge silhouettes can't cut a seam.
    for(int i=0;i<26;++i) {
        if(start>=reach || opacity>.994)break;
        float u=float(i+1)/26.;
        float end=min(reach,3800.*u*(.092+.908*u));
        float t=.5*(start+end);
        float span=end-start;
        start=end;
        vec2 cell=vec2(1.,35./255.);
        if(frontMap.y>=0.) {
            vec4 mass=textureLod(dustCells,.5+(eye.xz+ray.xz*t)*frontMap.z,0.);
            cell=mix(mass.rg,mass.ba,frontMap.y);
        }
        if(cell.x<.017)continue;
        float altitudeHere=altitude+t*up;
        if(radius>0.)altitudeHere+=t*t*(1.-up*up)*.5/radius;
        float height=altitudeHere-cell.y*255./cell.x;
        if(height>=ceiling)continue;
        // An advancing tongue of heavy sand hugs the ground. Finer,
        // cooler dust rolls up over it, then frays along the cloud base.
        vec3 p=dustOrigin+worldDir*t+flow;
        vec2 roll=textureLod(peakNoise,vec2(p.x+.46*p.y,p.z-.67*p.y)*.000302,1.1).rg-.5;
        vec2 tuft=textureLod(peakNoise,vec2(p.x-.78*p.y,p.z+.49*p.y)*.00067
                             +roll*.067+vec2(.00041*phase,-.0012*phase),1.4).rg-.5;
        float curl=roll.r+.42*tuft.r+.22*roll.g;
        float pressure=cell.x+.12*curl;
        float top=32.+110.*smoothstep(.072,.72,pressure)+62.*curl;
        float level=max(0.,height)/max(top,18.);
        float core=smoothstep(.063,.38,pressure-.115*level);
        float rolloff=1.-smoothstep(.70,1.10,level+.09*tuft.y);
        float foot=core*rolloff*(.52+.71*cell.x+.57*tuft.x);
        float shelf=smoothstep(.18,.52,pressure)*smoothstep(.54,.91,level)
                    *(1.-smoothstep(1.02,1.43,level-.17*roll.g));
        float column=(.0096*foot+.0038*shelf)*(1.-smoothstep(2820.,3800.,t))
                     *(1.-smoothstep(146.,ceiling,height));
        float a=(1.-opacity)*(1.-exp(-span*column));
        vec3 base=mix(vec3(.335,.172,.106),vec3(.848,.469,.277),
                      smoothstep(-.19,.78,level+.37*curl+.19*(1.-core)));
        vec3 cloud=mix(vec3(.325,.227,.265),vec3(.724,.527,.493),
                       smoothstep(.85,1.39,level+.23*tuft.x-.24*roll.g));
        vec3 tint=mix(base,cloud,smoothstep(.72,1.,level+.15*tuft.x));
        tint+=.065*curl+.026*tuft.g+.079*facing+.075*(1.-core);
        // Thin high curls and distant banks share the surrounding
        // air colour. Weight by visible mass, including intervening dust.
        veil+=a*(.58*smoothstep(320.,2600.,t)+.18*smoothstep(.43,1.18,level));
        radiance+=a*tint;
        opacity+=a;
    }
    // The sand's pigment is only visible with direct light. Under
    // moonlight its shape comes from the weak, cool diffuse skylight.
    // Keep every term premultiplied so clear rays stay unchanged.
    float value=luma(radiance);
    float cover=max(rain,weather.y);
    float sunlit=smoothstep(.57,.98,climate.x)*(1.-.78*cover);
    vec3 night=vec3(.077,.105,.154)*(.50*opacity+.44*value);
    vec3 day=mix(vec3(.965,.955,1.)*value,radiance,(.65+.17*facing)*sunlit);
    vec3 dust=mix(night,day,climate.x)*(1.-.27*cover);
    // Limit the background contribution to ambient levels so stars
    // and lamps do not shine through a dense front. Lightning is added
    // once by the shared atmospheric pass after extinction.
    vec3 ambient=min(backdrop,mix(vec3(.097,.139,.225),vec3(.86,.89,.94),climate.x));
    dust+=(.94*ambient*opacity-dust)*(veil/max(.001,opacity));
    return vec4(dust,opacity);
}

// Integrate short, wind-stretched volumes only where the view ray crosses
// an uplift site. Clip the integration interval against land, water and
// objects, so a wisp can pass behind a tree or curl over a visible ridge.
vec3 ridgeClouds(vec3 base,vec3 ray,float limit){
    float optical=0.,lit=0.,sunward=0.;
    for(int i=0;i<peakCount;++i){
        vec3 rel=peakSite[i]-eye;
        vec3 air=peakAir[i];
        float reach=139.+113.*air.y;
        float along=dot(rel,ray);
        if(along< -1.6*reach || along>limit+1.6*reach) continue;
        vec3 gap=rel-ray*along;
        if(dot(gap,gap)>2.56*reach*reach)continue;
        vec3 wind=peakWind[i], vertical=normalize(radial+rel/radius);
        mat3 basis=transpose(mat3(wind,cross(vertical,wind),vertical));
        vec3 scaleM=vec3(reach,95.+79.*air.z,35.+31.*air.z);
        vec3 origin=(-basis*rel-vec3(reach*.19,0.,-21.+air.y*35.))/scaleM;
        vec3 direction=basis*ray/scaleM;
        float sq=dot(direction,direction);
        float mid=-dot(origin,direction)/sq;
        vec3 closest=origin+direction*mid;
        float chord=1.-dot(closest,closest);
        if(chord<=0.)continue;
        float halfLength=sqrt(chord/sq);
        float start=max(0.,mid-halfLength),end=min(limit,mid+halfLength);
        if(start>=end)continue;
        float stepM=(end-start)/6.;
        vec3 lightDir=basis*sun;
        float grazing=smoothstep(-.091,.17,lightDir.z);
        float drift=phase*(.0021+.0014*air.y);
        for(int j=0;j<6;++j){
            vec3 p=origin+direction*(start+(float(j)+.5)*stepM);
            // Cross two projections through the plume. A single plane
            // streaks diagonally when looking straight along the wind.
            vec3 q=p-vec3(drift*6.,0.,0.);
            vec2 st=vec2(.135*q.x+.084*q.z,.23*q.y+.148*q.z)+air.y*19.;
            vec2 crossST=vec2(.118*q.x-.201*q.z,.177*q.y-.115*q.z)-air.y*7.;
            vec2 flow=textureLod(peakNoise,crossST,1.).rg-.5;
            vec2 curl=.64*(textureLod(peakNoise,st+.064*flow,1.).rg-.5)+.62*flow;
            float fray=textureLod(peakNoise,st*1.83+.116*curl+vec2(0.,.17*drift),1.).g-.5;
            // Air climbs on the windward side and spills down the lee.
            float level=p.z+.69*p.x*p.x-.21*p.x+.17*p.y+.91*curl.x;
            float radialFall=1.-smoothstep(.44,1.,dot(p,p));
            float density=smoothstep(-.14,.46,.32-abs(level)+.94*curl.y+.46*fray);
            float amount=air.x*stepM*.026*radialFall*density;
            optical+=amount;
            float exposed=smoothstep(-.41,.52,level+.62*curl.y+.27*fray);
            lit+=amount*exposed;
            // On the dark side of a ridge only the upper, thinner wisps
            // catch the last warm light. The estimate stays in world space.
            float side=dot(p.xy,lightDir.xy);
            sunward+=amount*grazing*smoothstep(-.32,.72,side+.66*exposed+.34*lightDir.z);
        }
    }
    if(optical<=0.) return base;
    float facing=pow(max(0.,dot(ray,sun)),3.);
    float exposed=lit/optical;
    float direct=sunward/optical;
    float light=.06+(.16+.31*climate.y)*exposed+(.44+.21*facing)*direct;
    vec3 day=cloudScattering(cloudShade(climate.y),cloudSun(climate.y,facing),
                             light,weather.x,exposed,direct,facing);
    vec3 mist=mix(nightCloud*(.85+.24*exposed),day,climate.x);
    // Low clouds borrow the ambient colour of the very same patch of sky.
    mist=mix(mist,textureLod(skyAir,uv,0.).rgb,.26);
    return mix(base,mist,1.-exp(-optical));
}
void main(){
    vec2 pixel=1./vec2(textureSize(sceneTex,0));
    vec2 dx=vec2(pixel.x,0.),dy=vec2(0.,pixel.y);
    vec4 surface=texture(sceneTex,uv);
    // Keep the centre tag for material effects. Retain the footprint tag too
    // so a subpixel strip of mountain mixed into a sky pixel gets haze.
    vec4 filtered=surface;
    if(supersample!=0){
        vec2 p=(dx+dy)*.36,q=(dx-dy)*.36;
        filtered=.25*(texture(sceneTex,uv+p)+texture(sceneTex,uv-p)+
                      texture(sceneTex,uv+q)+texture(sceneTex,uv-q));
    }else if(aa==1){
        vec4 left=texture(sceneTex,uv-dx),right=texture(sceneTex,uv+dx);
        vec4 above=texture(sceneTex,uv+dy),below=texture(sceneTex,uv-dy);
        float l=luma(left.rgb),r=luma(right.rgb),a=luma(above.rgb),b=luma(below.rgb),mid=luma(surface.rgb);
        float spread=max(mid,max(max(l,r),max(a,b)))-min(mid,min(min(l,r),min(a,b)));
        if(spread>.058){
            vec2 edge=vec2(a-b,l-r);
            edge=pixel*edge/(.016+max(abs(edge.x),abs(edge.y)));
            vec4 along=(texture(sceneTex,uv+edge*.69)+texture(sceneTex,uv-edge*.69))*.5;
            filtered=mix(filtered,along,.63);
            filtered=mix(filtered,(left+right+above+below)*.25,.19);
        }
    }
    vec3 c=filtered.rgb;
    vec2 lens=uv*2.-1.+principal.xy;
    vec3 path=front+scale*(lens.x*aspect*rightDir+lens.y*upDir);
    float distanceToScene=depth(uv)*length(path);
    vec3 ray=normalize(path);
    float diffuseSkin=1.-smoothstep(.054,.135,abs(surface.a-.52));
    bool ground=terrain(surface.a);
    c=mix(contacts(dx,dy,c,ground,abs(surface.a-.98)<.007),c,.68*diffuseSkin);
    bool skyline=surface.a>.875 && filtered.a>.875 && filtered.a<.9999;
    if(airless==0 && radius>0. && (ground || skyline) && distanceToScene>(radius>500000. ? 2500. : 270.))
        c=distantRelief(c,distanceToScene*(1.-.75*aerialView*smoothstep(.12,.82,-dot(ray,radial))));
    float waterDepth=0.;
    if(airless==0 && radius>0. && (surface.a>.25 || altitude<swell(eye.xz)))c=ocean(c,ray,distanceToScene,surface.a,waterDepth);
    if(airless==0 && (radius<=0. || altitude>swell(eye.xz))){
        if(peakCount>0) c=ridgeClouds(c,ray,waterDepth>0. ? min(distanceToScene,waterDepth) : distanceToScene);
        float storm=weather.x,fog=weather.y;
        float airPath=waterDepth>0. ? min(distanceToScene,waterDepth) : distanceToScene;
        // Ocean and scene depth already clip the ray. A plane through
        // sea level cuts the sky in two on a curved world. Bound the
        // weather column at the outer shell instead, including rays
        // below horizontal which miss the entire planet.
        float mu=dot(ray,radial);
        float dip=0.;
        float rainRange=3140.;
        if(radius>0.){
            float ratio=radius/(radius+max(altitude,0.));
            dip=sqrt(max(0.,1.-ratio*ratio));
            float ceiling=clamp(.14*radius,65.,780.);
            float headroom=max(ceiling-altitude,.16*ceiling);
            float top=altitude+headroom;
            airPath=min(airPath,seaShell(top,mu));
            // Stay inside the forecast grid. Extending the last cell
            // indefinitely draws columns of weather on the sky.
            rainRange=min(3140.,.44/frontMap.x);
        }
        float elevation=(mu+dip)/(1.+dip);
        // Look through the air between the observer and the far slope.
        // The storm behind a ridge cannot obscure it. A distant front
        // can still veil the mountains before rain reaches the observer.
        float depthRain=.006*storm*storm*min(airPath,1750.);
        if(frontMap.y>=0. && airPath>45.) {
            float reach=min(airPath,rainRange);
            float wet=0.;
            for(int i=0;i<5;++i) {
                float t=(float(i)+.5)*reach*.2;
                vec4 cell=textureLod(weatherCells,.5+(eye.xz+t*ray.xz)*frontMap.x,0.);
                float rain=mix(cell.r,cell.b,frontMap.y);
                float rise=t*mu;
                if(radius>0.)rise+=.5*t*t*(1.-mu*mu)/(radius+altitude);
                wet+=rain*rain*(1.-smoothstep(300.,750.,rise));
            }
            float integrated=wet*reach*.2;
            // A short local segment keeps the nearby shower in sync with
            // the drops. Further out, visibility follows the storm cells.
            float rainPath=.004*min(airPath,330.)*storm*storm+.00078*integrated;
            float sampled=smoothstep(45.,min(270.,rainRange),airPath);
            depthRain=mix(depthRain,rainPath,sampled);
            storm=max(storm,sampled*.73*smoothstep(.02,.36,integrated/rainRange));
        }
        bool skyRay=distanceToScene>cameraFar-2. && waterDepth==0.;
        // At grazing incidence the water reflects this same line of sky.
        // Unify the last scatter so a rain bank cannot step in brightness
        // between the last water pixel and the first pixel above it.
        float limb=smoothstep(12.,36.,waterDepth)*smoothstep(-.002-.036*dip,0.,elevation);
        if(skyRay || limb>0.){
            float cap=.93*(1.-smoothstep(-.02,.77,elevation));
            depthRain=mix(depthRain,min(depthRain,cap),skyRay ? 1. : limb);
            if(limb>0.) c=mix(c,textureLod(skyAir,uv,0.).rgb,.83*limb);
        }
        float f=1.-exp(-depthRain-airPath*.019*fog);
        vec3 air=mix(vec3(.72,.785,.816),vec3(.327,.393,.48),storm);
        // Preserve the relief in the underside of the storm clouds.
        float clearing=smoothstep(0.,.42,elevation)*storm;
        c=mix(c,air*(.22+.78*climate.x),f*(.94-.38*clearing));
        if(hasDust!=0 && airPath>0.) {
            vec4 sand=dustFront(ray,airPath,c,storm);
            c=c*(1.-sand.a)+sand.rgb;
            f+=sand.a*(1.-f);
        }
        if(climate.z>0.){
            vec3 strike=impact-eye;
            float splash=exp(-length(strike-ray*airPath)*.026);
            float corona=exp(-length(normalize(strike+radial*130.)-ray)*4.);
            c+=climate.z*vec3(.68,.79,1.)*(.2+.7*f+1.8*splash+1.3*corona*f);
        }
    }
    if(airless==0 && radius>0. && basinAir<1.) {
        vec3 original=c;
        // Split the daylight palette between warm sun and violet skylight.
        // Soft highlight scatter samples the resolved scene, before UI.
        float day=climate.x*(1.-.54*weather.x);
        float value=luma(c);
        vec3 grade=mix(vec3(.049,.03,.061),vec3(.052,.027,-.018),smoothstep(.17,.85,value));
        float size=log2(max(1.,float(textureSize(sceneTex,0).y)/760.));
        vec3 halo=.39*textureLod(glow,uv,size+.42).rgb
                 +.34*textureLod(glow,uv,size+1.68).rgb
                 +.27*textureLod(glow,uv,size+3.29).rgb;
        c+=day*(grade-.026*c)*(.88-.39*value);
        c+=halo*(.438-.348*day)*(1.-.80*c);
        c+=vec3(.011,.009,.016)*(1.-day)*(1.-smoothstep(.04,.46,value));
        c=mix(c,original,basinAir);
    }
    // Project onto visible ground after the ocean and lighting passes.
    // Measure in the tangent plane so the ring wraps over steep slopes
    // without painting intervening walls, foliage or people.
    if(brushRadius>0.) {
        vec3 offset=eye+ray*distanceToScene-brushCenter;
        float metres=length(cross(offset,brushUp))*brushScale;
        float width=clamp(fwidth(metres),.002,.04*brushRadius);
        if(ground) {
            float edge=abs(metres-brushRadius)/width;
            float fill=1.-smoothstep(.58,1.,metres/brushRadius);
            c=mix(c,brushTint,.10*fill+.06*(1.-smoothstep(0.,1.,metres/brushRadius)));
            c=mix(c,vec3(.04,.07,.10),.64*(1.-smoothstep(1.6,2.9,edge)));
            c=mix(c,brushTint,1.-smoothstep(.7,1.7,edge));
        }
    }
    if(gridStep>0.) {
        // Use the nearest visible surface in this eye. Only water lacks
        // a depth buffer entry, so reuse the ocean pass's intersection.
        bool water=waterDepth>0.;
        vec3 offset=(eye-gridCenter)+ray*(water ? waterDepth : distanceToScene);
        vec2 cell=vec2(dot(offset,gridX),dot(offset,gridZ))/gridStep;
        float height=abs(dot(offset,gridNormal));
        float fade=gridFade*(1.-smoothstep(1.15,4.6,length(cell)));
        if(gridSurface==1) {
            // Keep the lines on the struck plane and off adjoining sides.
            vec3 normal=cross(dFdx(offset),dFdy(offset));
            float facing=abs(dot(normal,gridNormal))/max(length(normal),1.e-12);
            fade*=smoothstep(.85,.98,facing)*(1.-smoothstep(.004,.024,height));
            if(water || surface.a<.975)fade=0.;
        } else {
            fade*=1.-smoothstep(.16,max(.42,.88*gridStep),height);
            if(gridSurface==2 ? !water : water || !ground)fade=0.;
        }
        // Each snapped point is a cell centre. Measure widths before
        // wrapping to avoid derivative spikes along the repeating lines.
        vec2 width=max(fwidth(cell),vec2(.00001));
        vec2 edge=abs(fract(cell)-.5)/width;
        vec2 stroke=(1.-smoothstep(vec2(.25),vec2(1.35),edge))*
                    (1.-smoothstep(vec2(.10),vec2(.32),width));
        c=mix(c,vec3(1.),.82*fade*max(stroke.x,stroke.y));
    }
    color=vec4(c,1.);
}
