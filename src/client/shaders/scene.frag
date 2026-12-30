#version 330 core
#define FOLIAGE_VIEW
#include "vegetation.glsl"
uniform sampler2D leaves;
uniform float plantBlend;
in vec3 pos,norm,mat,uv;
in vec3 erosion;
in vec3 sandBounce;
in float river,groundContact,bedHeight;
in vec4 groundTint;
uniform vec3 sandU,sandV;
uniform float sandAir,humidAir;
flat in vec4 coating;
out vec4 color;
uniform vec3 climate,weather,tileColor;
uniform float phase,radius,alpineAir,eyeHeight,cityCover,aerialView;
float snowCover=0.;
uniform int lampCount,beamCount,thirdPerson,mobileCars;
uniform float mobileSpan;
uniform int padCount;
uniform vec3 padOrigin[6], padAxis[6];
uniform vec3 localFoot,torchOrigin[3],torchAxis[3];
uniform float torchPower[3];
uniform vec3 front,rightDir,upDir;
uniform vec3 lampPos[8],lampRGB[8],lampDir[8];
uniform sampler2D cabinetTex;
uniform sampler2DArray screenFrames;
uniform int screenFrame;
uniform vec3 screenLight;
uniform vec3 eye,sun,lightX,lightY,center;
uniform int airless;
uniform int highBasin,reliefWorld,detailPass,broadShadows;
uniform float cloudSeed;
uniform vec3 basinOrigin,eastB,upB,southB;
uniform vec3 worldOrigin,strataOrigin,worldX,worldY,worldZ;
uniform float propAlpha;
uniform sampler2D grain,groundMap,rockMap;
uniform sampler2DArray mossMap;
uniform sampler2D tireMap;
uniform vec3 tireRegion; // chart XZ centre and reciprocal span
uniform vec3 bootRegion;
uniform sampler2DShadow travelerMap,nearMap,farMap,oldNearMap,oldFarMap;
uniform vec3 previousSun,previousX,previousY,currentSun,currentX,currentY;
uniform vec3 farCenter,farSun,farX,farY,oldFarSun,oldFarX,oldFarY;
uniform float shadowMix,farShadowMix;
uniform sampler2DShadow canopyMap;
uniform sampler2DArray coatMaps;
uniform sampler2DArray fishMaps;

float noise(vec2 p){
    vec2 i=floor(p),f=fract(p); f=f*f*(3.-2.*f);
    return textureLod(grain,(i+f+.5)/256.,0.).r;
}
// Interpolate offset lattice slices in planet space. A single planar
// projection collapses to stripes wherever a slope is parallel to its axis.
// The z=0 slice retains the old local coordinates in the reference study.
float strata(vec3 p) {
    float z=floor(p.z), f=p.z-z;
    const vec2 stride=vec2(37.,113.);
    vec2 q=p.xy+mod(z,256.)*stride;
    return mix(noise(q),noise(q+stride),f*f*(3.-2.*f));
}
float layer(vec2 p){
    const mat2 r=mat2(1.68,1.23,-1.23,1.68);
    return .54*noise(p)+.27*noise(r*p)+.13*noise(r*r*p)+.06*noise(r*r*r*p);
}
float pcf(sampler2DShadow atlas,vec3 c,float texel){
    vec2 d=vec2(.42,.84)*texel;
    return .25*(texture(atlas,c+vec3(d,0))+texture(atlas,c-vec3(d,0))
        +texture(atlas,c+vec3(d.y,-d.x,0))+texture(atlas,c-vec3(d.y,-d.x,0)));
}
// Two cones of sky visibility from a cached overhead depth field. Raising
// the sample with radius avoids self-shadow on a planar hillside.
float coverAt(vec3 here){
    vec3 p=here-center;
    float extent=max(abs(p.x),abs(p.z));
    if(extent>76.)return 0.;
    vec3 at=.5+.5*vec3(p.x,p.z,-p.y)/vec3(80.,80.,1100.);
    float openSky=.46*pcf(canopyMap,at-vec3(0.,0.,.56/2200.),.61/160.)
                 +.54*pcf(canopyMap,at-vec3(0.,0.,2.18/2200.),2.41/160.);
    return (1.-openSky)*(1.-smoothstep(53.,76.,extent));
}
// Sample the four neighbouring texel centres on the receiver's tangent
// plane. Comparing a whole filter against a single depth produces a
// comb of false shadows on inclined sand, even in full daylight.
float terrainShadow(sampler2DShadow atlas,vec3 at,vec2 slope){
    vec2 grid=at.xy*3072.-.5;
    vec2 f=fract(grid),lo=-f/3072.,hi=(1.-f)/3072.;
    vec2 dx=vec2(hi.x,lo.y),dy=vec2(lo.x,hi.y);
    return mix(mix(texture(atlas,at+vec3(lo,dot(lo,slope))),
                   texture(atlas,at+vec3(dx,dot(dx,slope))),f.x),
               mix(texture(atlas,at+vec3(dy,dot(dy,slope))),
                   texture(atlas,at+vec3(hi,dot(hi,slope))),f.x),f.y);
}
// Keep the contact visibility premultiplied by its coverage. The two
// generations can have slightly different footprints at the cascade edge.
vec2 contactAt(sampler2DShadow atlas,vec3 n,vec3 dir,vec3 x,vec3 y){
    vec3 v=pos-center;
    vec2 p=vec2(dot(v,x),dot(v,y));
    float edge=max(abs(p.x),abs(p.y));
    if(edge>=47.) return vec2(0.);
    float weight=1.-smoothstep(37.,47.,edge);
    float slope=1.-max(dot(n,dir),0.);
    vec3 bias=vec3(dot(n,x),dot(n,y),-dot(n,dir));
    vec3 q=vec3(p,-dot(v,dir))+(.094*slope+.018)*bias-vec3(0.,0.,.025);
    return weight*vec2(pcf(atlas,.5+.5*q/vec3(48.,48.,1100.),1./2048.),1.);
}
// Use the capture's centre, basis and sun elevation for every tap,
// including the receiver-plane bias on sloping terrain.
float farAt(sampler2DShadow distantDepth,vec3 n,vec3 dir,vec3 x,vec3 y){
    vec3 v=pos-farCenter;
    vec3 p=vec3(dot(v,x),dot(v,y),-dot(v,dir));
    float slope=1.-max(dot(n,dir),0.);
    vec3 bias=vec3(dot(n,x),dot(n,y),-dot(n,dir));
    float farLight=1.;
    if(highBasin!=0){
        vec3 q=(p+(.38*slope+.13)*bias-vec3(0.,0.,.082))/vec3(1320.,240.+450.*abs(dir.y),1100.);
        float border=max(max(abs(q.x),abs(q.y)),abs(q.z));
        if(border<1.) farLight=mix(smoothstep(.06,.77,pcf(distantDepth,.5+.5*q,.92/3072.)),1.,smoothstep(.95,1.,border));
    }else if(broadShadows!=0){
        vec3 span=vec3(1770.,355.+1415.*abs(dir.y),2330.);
        vec3 q=(p+(.54*slope+.14)*bias-vec3(0.,0.,.18))/span;
        float border=max(max(abs(q.x),abs(q.y)),abs(q.z));
        if(border<1.) {
            vec2 tilt=bias.xy*span.xy/(span.z*max(.14,-bias.z));
            float lit=mat.x>=0. && mat.x<.5 ? terrainShadow(distantDepth,.5+.5*q,tilt)
                                              : pcf(distantDepth,.5+.5*q,.72/3072.);
            farLight=mix(smoothstep(.13,.78,lit),1.,smoothstep(.93,1.,border));
        }
    }else{
        float edge=max(abs(p.x),abs(p.y));
        if(edge>=588.) return 1.;
        vec3 q=p+(.74*slope+.12)*bias-vec3(0.,0.,.22);
        farLight=pcf(distantDepth,.5+.5*q/vec3(590.,590.,1100.),1./3072.);
        farLight=mix(farLight,1.,smoothstep(510.,588.,edge));
    }
    return farLight;
}
float visibility(vec3 n){
    vec2 local=contactAt(nearMap,n,currentSun,currentX,currentY);
    if(shadowMix<1.)
        local=mix(contactAt(oldNearMap,n,previousSun,previousX,previousY),local,shadowMix);
    if(local.y>=1.) return local.x;
    float distant=farAt(farMap,n,farSun,farX,farY);
    if(farShadowMix<1.)
        distant=mix(farAt(oldFarMap,n,oldFarSun,oldFarX,oldFarY),distant,farShadowMix);
    return local.x+(1.-local.y)*distant;
}
// Project across all three faces so detail keeps its scale on steep walls.
// Long cracks follow the local dip. Cross joints break up the sediment beds.
vec4 outcrop(inout vec3 n,vec3 p,float scale,float weight){
    vec3 axis=n*n;
    axis*=axis;
    axis/=max(.001,dot(axis,vec3(1.)));
    p*=scale;
    vec4 x=texture(rockMap,p.zy*vec2(1.,.77),-.63);
    vec4 y=texture(rockMap,p.xz,-.47);
    vec4 z=texture(rockMap,p.xy*vec2(1.,.77),-.63);
    vec3 bump=vec3(0.,x.g-.5,x.r-.5)*axis.x + vec3(y.r-.5,0.,y.g-.5)*axis.y +
              vec3(z.r-.5,z.g-.5,0.)*axis.z;
    n=normalize(n+weight*(bump-n*dot(n,bump)));
    return x*axis.x+y*axis.y+z*axis.z;
}
// Perturb the shading normal in metres, without per-vertex tangent storage.
// Taper the height field before a mortar joint gets thinner than one pixel.
vec3 reliefNormal(vec3 n,float h) {
    vec3 x=dFdx(pos),y=dFdy(pos);
    vec3 u=cross(y,n),v=cross(n,x);
    float det=dot(x,u);
    vec3 grad=(dFdx(h)*u+dFdy(h)*v)*sign(det)/max(1.e-10,abs(det));
    return normalize(n-grad*min(1.,.58/max(length(grad),.001)));
}

// The broad pigment of the soil tile makes smooth, low-frequency gusts
// without the gravel. Integer transforms of the 256 m wind chart keep
// them continuous across floating-origin changes. Smooth the mip's 32
// texels before taking derivatives of the resulting ripple height.
float sandFlow(vec2 at) {
    vec2 p=at*.125;
    vec2 cell=floor(p)+smoothstep(vec2(0.),vec2(1.),fract(p));
    float pigment=textureLod(groundMap,(cell+.5)/32.,4.).b;
    return clamp(.5+2.24*(pigment-.49),0.,1.);
}
// The same wind that built the ridges sorts the sand at centimetre scale.
// Filter each harmonic separately so foreshortened ripple crests disappear
// smoothly at speed. Use the packed soil slopes only for individual grains.
vec3 blownSand(inout vec3 n,float dist) {
    vec3 here=vec3(pos.xz,1.);
    vec2 p=vec2(dot(sandU,here),dot(sandV,here));
    float swell=sandFlow(mat2(3.,2.,-3.,5.)*p+vec2(23.,137.));
    float drift=sandFlow(mat2(7.,-4.,9.,17.)*p+vec2(83.,29.));
    vec2 bend=vec2(swell,drift)-.5;
    vec2 q=p+.31*bend;
    float whorl=noise(mat2(1.,1.,-1.,2.)*q+19.);
    float wandering=sandFlow(mat2(14.,5.,-8.,23.)*q+vec2(9.,193.));
    float broken=noise(mat2(3.,-2.,4.,7.)*q+whorl*.73);
    // Let one crest train taper out as another arrives. Persistent
    // overlap between two regular waves prints a plaid in the highlights.
    float runs=smoothstep(.34,.62,.53*swell+.28*drift+.19*wandering);
    float a=6.2831853*(dot(p,vec2(1249.,23.)/256.)+.87*drift+.97*swell+.126*whorl+.25*wandering+.033*broken);
    float b=6.2831853*(dot(p,vec2(1567.,77.)/256.)-.48*drift+.51*swell+.108*whorl+.23*wandering+.028*broken);
    if(reliefWorld!=0) {
        a+=5.4*wandering+.71*whorl;
        b+=3.1*drift-6.2831853*(173./256.)*p.y;
    }
    float span=max(fwidth(a),fwidth(b));
    float vis=(1.-smoothstep(.9,3.7,span))*(1.-smoothstep(16.,65.,dist));
    float fine=1.-smoothstep(.52,1.89,span);
    float ripple=mix(sin(b),sin(a),runs);
    ripple-=fine*.19*mix(sin(2.*b),sin(2.*a),runs);
    float relief=vis*(.06+.94*smoothstep(.26,.78,.42*drift+.58*swell))*smoothstep(.856,.99,n.y);
    if(reliefWorld!=0) relief*=smoothstep(.24,.66,.70*wandering+.30*whorl);
    float rut=0.;
    if(tireRegion.z>0.) {
        vec2 trackUV=.5+(pos.xz-tireRegion.xy)*tireRegion.z;
        rut=textureLod(tireMap,trackUV,0.).r*(1.-smoothstep(27.,40.,dist));
    }
    // Compress the wind ripples beneath each wheel. The shallow groove
    // catches light on its up-sun edge even after the pigment starts to fade.
    n=reliefNormal(n,(.00155+.0011*smoothstep(.34,.69,swell))*ripple*relief*(1.-rut)-.024*rut);
    // Carry the grit with the gusts at different rates, and rotate the
    // normal samples back out of their individual texture frames.
    const mat2 grains=mat2(421.,-157.,157.,421.)/256.;
    const mat2 chips=mat2(627.,553.,-553.,627.)/256.;
    const mat2 dust=mat2(1765.,-831.,831.,1765.)/256.;
    vec2 eddy=vec2(wandering,whorl)-.5;
    vec4 grainA=texture(groundMap,grains*(q+.14*eddy),.24);
    vec4 grainB=texture(groundMap,chips*(p-.17*bend.yx+.088*eddy.yx),.15);
    vec2 grit=transpose(grains)*(grainA.xy-.5)/length(grains[0])
             +.52*transpose(chips)*(grainB.xy-.5)/length(chips[0]);
    vec2 slope=sandU.xy*(grit.x/max(.1,length(sandU.xy)))+sandV.xy*(grit.y/max(.1,length(sandV.xy)));
    vec3 bump=vec3(slope.x,0.,slope.y);
    n=normalize(n+.26*(bump-n*dot(bump,n)));
    float fleck=(grainA.b-.5)*.057+(grainB.b-.5)*.112;
    float quartz=texture(groundMap,dust*(p+.084*eddy-.037*vec2(broken,drift)),-.4).b-.5;
    fleck+=.19*quartz+.058*smoothstep(.16,.23,quartz);
    float bed=sandFlow(mat2(1.,1.,-1.,1.)*p+vec2(141.,92.));
    // Fine cascades slide down the lee between wind-polished shoulders.
    float chute=.68*sandFlow(mat2(1.,-1.,29.,21.)*q)+.32*whorl;
    float slip=(1.-smoothstep(.84,.981,n.y))*(1.-smoothstep(43.,115.,dist));
    fleck+=slip*.103*(chute-.5);
    // Coarser grains settle on flats where the small ripples break up.
    float deposits=(1.-smoothstep(.27,.65,swell*.65+drift*.35));
    float speck=noise(mat2(71.,45.,-45.,71.)*(q+.073*eddy));
    float sandGrain=1.-smoothstep(.72,2.12,84.*length(fwidth(p)));
    fleck+=deposits*sandGrain*(.114*(speck-.5)-.23*smoothstep(.87,.961,speck));
    return mix(vec3(.76,.574,.405),vec3(.922,.795,.629),bed)*
        (1.+.023*ripple*relief+.042*(drift-.5)+fleck-.21*rut);
}

// Evaluate the slope of the Hermite interpolation itself. Differencing
// neighbouring pixels of the filtered 8-bit field made broad drifts shimmer
// when the eye was close to the snow. Return dH/dx, dH/dy and H.
vec3 driftNoise(vec2 p) {
    ivec2 cell=ivec2(floor(p));
    float a=texelFetch(grain,cell&255,0).r;
    float b=texelFetch(grain,(cell+ivec2(1,0))&255,0).r;
    float c=texelFetch(grain,(cell+ivec2(0,1))&255,0).r;
    float d=texelFetch(grain,(cell+1)&255,0).r;
    vec2 t=fract(p),u=t*t*(3.-2.*t);
    vec2 slope=6.*t*(1.-t)*vec2(mix(b-a,d-c,u.y),mix(c-a,d-b,u.x));
    return vec3(slope,mix(mix(a,b,u.x),mix(c,d,u.x),u.y));
}
const mat2 windBasis=mat2(.78,-.626,.626,.78);
// Central differences across the *track texture* keep the compressed
// edge stable at very close range. The red tyre and green sole channels
// cover different distances, so their slopes need different conversion.
float powderRim(inout vec3 n,vec2 at,int channel,float pressure) {
    if(pressure<.001) return 0.;
    vec2 slope=vec2(
        textureLodOffset(tireMap,at,0.,ivec2(1,0))[channel]-textureLodOffset(tireMap,at,0.,ivec2(-1,0))[channel],
        textureLodOffset(tireMap,at,0.,ivec2(0,1))[channel]-textureLodOffset(tireMap,at,0.,ivec2(0,-1))[channel]);
    float edge=smoothstep(0.,.26,pressure);
    vec3 grad=vec3(slope.x,0.,slope.y)*(channel==0?.14:.24);
    n=normalize(n+edge*(grad-n*dot(n,grad)));
    return edge*max(0.,length(slope)-.72*pressure);
}
// Wind packs the snow into long broken lips, with fine powder collecting
// below them. Fade each octave by the pixel footprint on the slope.
vec3 snowDrifts(inout vec3 n,vec2 p,float rough,float wav,float dist) {
    vec2 drift=p*vec2(.49,2.16)+vec2(wav,rough)*1.4;
    float footprint=length(fwidth(drift));
    float broad=1.-smoothstep(.34,1.1,footprint);
    float fine=1.-smoothstep(.057,.25,footprint);
    vec3 lee=driftNoise(drift*.43);
    lee.xy*=.43;
    vec3 crust=driftNoise(drift+.63*lee.z);
    crust.xy+=.63*(crust.x+crust.y)*lee.xy;
    vec3 tuft=driftNoise(drift*vec2(4.1,3.35)+.54*crust.z);
    tuft.xy=tuft.xy*vec2(4.1,3.35)+.54*(tuft.x+tuft.y)*crust.xy;
    float rim=smoothstep(.29,.72,lee.z+.33*(crust.z-.5));
    float edge=smoothstep(.32,.62,crust.z);
    float fresh=1.-smoothstep(28.,79.,dist);
    float packing=mix(.36,1.,smoothstep(.21,.8,rough+.41*(wav-.5)));
    vec2 bank=.058*lee.xy+(.024+.068*edge*(1.-edge))*crust.xy;
    vec2 slope=transpose(windBasis)*((broad*bank+.0047*fine*tuft.xy)*vec2(.49,2.16));
    vec3 grad=vec3(slope.x,dot(slope,vec2(.29,.51)),slope.y);
    n=normalize(n-(grad-n*dot(n,grad))*packing*fresh*snowCover);
    float scoop=broad*(.086*(rim-.5)+.044*(edge-.5))+.038*fine*(tuft.z-.5);
    return vec3(1.)+vec3(1.,.84,.59)*packing*fresh*scoop;
}

// The large wet patches come from the terrain. Resolve their edges into
// small cushions and individual dry leaves only within walking distance.
void forestFloor(inout vec3 base,inout vec3 n,float dist,float wet,float growth,
                 float litter,float height){
    float amount=wet*(1.-smoothstep(12.,39.,dist));
    vec3 here=vec3(pos.xz,1.);
    vec2 p=vec2(dot(sandU,here),dot(sandV,here))+.37*height*vec2(.69,-1.);
    vec2 dx=dFdx(p),dy=dFdy(p);
    if(amount<.001) return;
    vec4 matting=textureGrad(mossMap,vec3(.5*p,0.),.5*dx,.5*dy);
    // A second rotated scale breaks the tile repeat. Keep the two masks
    // separate so fragments of litter only lie on upward-facing surfaces.
    const mat2 turn=mat2(.875,.625,-.625,.875);
    vec4 tufts=textureGrad(mossMap,vec3(turn*p,0.),turn*dx,turn*dy);
    float tips=.62*matting.b+.38*tufts.b;
    float colony=smoothstep(.39,.63,growth+.59*(tips-.46));
    float crown=smoothstep(.26,.79,tips+.38*(growth-.47));
    vec3 moss=mix(vec3(.061,.112,.035),vec3(.42,.54,.105),crown);
    moss*=.73+.58*tufts.b;
    vec2 grad=matting.rg-.5+.64*transpose(turn)*(tufts.rg-.5);
    vec3 bump=vec3(grad.x,.37*dot(grad,vec2(.69,-1.)),grad.y);
    n=normalize(n+(bump-n*dot(n,bump))*(amount*colony*1.23));
    base=mix(base,moss,amount*colony*.91);
    float leaf=matting.a;
    vec3 ochre=mix(vec3(.165,.072,.025),vec3(.894,.568,.154),leaf*leaf);
    float bed=litter*smoothstep(.01,.45,growth-.21*tufts.b);
    base=mix(base,ochre,amount*bed*smoothstep(.045,.36,leaf)*(1.-smoothstep(6.,15.,dist)));
}

// Snow supply and exposure are shared by the walking and distant passes.
// The distribution follows the terrain, not the sun's current position.
float driftCover=-1., snowSupply=0., bankShelter=0., distantShore=0.;
void winterGround(){
    float alpine=smoothstep(113.,245.,uv.x)*(1.-smoothstep(.39,.61,uv.y));
    snowSupply=max(groundTint.a,alpine);
    if(uv.x>-.65 && uv.x<4.)
        distantShore=smoothstep(42.,185.,length(pos-eye))*smoothstep(-.65,-.12,uv.x)
                    *(1.-smoothstep(1.,4.,uv.x));
    if(snowSupply<=0. && (distantShore<=0. || uv.y>=.146)) return;
    mat3 axes=mat3(worldX,worldY,worldZ);
    vec3 world=strataOrigin+axes*pos;
    vec3 radial=normalize(worldOrigin+axes*pos), bed=axes*normalize(norm);
    // The mesh snow mask tapers to zero on submerged vertices. Interpolating
    // that mask across a coarse triangle exposes a wide, dark bank. Restore
    // the polar fraction from visitHabitats on the dry side of the actual
    // waterline, retaining the local wind and slope tests below.
    float polar=smoothstep(.90,.97,abs(radial.y))*(1.-smoothstep(.075,.146,uv.y));
    snowSupply=max(snowSupply,polar*distantShore);
    if(snowSupply<=0.) return;
    // Match the prevailing wind on the globe. Let it weaken towards
    // the poles instead of normalizing an ambiguous east direction.
    vec3 east=vec3(-radial.z,0.,radial.x), north=cross(east,radial);
    float lee=dot(bed,east+.19*(1.-radial.y*radial.y)*north);
    float pole=radial.y*dot(bed,north);
    float apron=strata(world*.021+cloudSeed*83.)-.5;
    float rim=strata(world*.112+apron*1.72)-.5;
    bankShelter=.57*lee+.43*pole+.24*erosion.x+.22*erosion.z+.77*apron+.32*rim;
    // Wind strips the lips of broad shelves. Snow gathers in sheltered
    // hollows first and spreads onto the shoulders as the pack thickens.
    float bank=snowSupply+2.25*snowSupply*(1.-snowSupply)*bankShelter;
    float shelf=dot(radial,bed)+.31*bankShelter+.06*erosion.y+.11*rim;
    driftCover=smoothstep(.063,.79,bank)*smoothstep(.61,.87,shelf+.16*snowSupply);
}

#include "littoral.glsl"
vec3 sandstone(inout vec3 n,float dist,out vec3 deposit){
    vec2 st=pos.xz+pos.y*vec2(.29,.51);
    float rough=layer(st*.24),wav=layer(st*.049);
    float stone=smoothstep(.04,.434,1.-n.y+mat.z*.32+(rough-.55)*.22);
    vec3 bedNormal=normalize(norm);
    float steep=1.-clamp(.21*n.y+.79*bedNormal.y,0.,1.);
    float cold=radius>0. ? 1.-smoothstep(.302,.414,uv.y) : 0.;
    float cliff=smoothstep(.033,.32,steep+mat.z*.12);
    // Intersect two fields of nearly vertical joints. Displace the strata
    // only slightly across a fracture, keeping entire beds legible.
    vec2 wall=pos.xz+vec2(.041,-.07)*bedHeight+vec2(wav,rough)*vec2(1.65,.65);
    float plates=noise(wall*.055);
    float flutes=noise(wall*.171+plates*1.38);
    float slots=noise(wall*.382+flutes*.42);
    float joint=abs(plates-.51+.17*(flutes-.5));
    float splitWidth=max(.017,fwidth(joint));
    float groove=(1.-smoothstep(.002,.016+splitWidth,joint))*(1.-smoothstep(.035,.24,splitWidth));
    groove*=smoothstep(.24,.7,flutes+.21*(slots-.5))*cliff;
    float flute=flutes-.5+.50*(slots-.5);
    float ledge=cliff*(.99+.51*rough);
    // Broad fluting remains visible from the valley. A second, offset
    // exposure breaks up the beds with finer weathering near the camera.
    vec3 rockPos=vec3(pos.x+.023*bedHeight,bedHeight,pos.z-.059*bedHeight);
    // Use the undeformed position for mip filtering. Long steep faces
    // otherwise average away fracture highlights at grazing angles.
    vec4 facets=outcrop(n,rockPos,.0158,ledge*1.8);
    vec4 grain=outcrop(n,rockPos+vec3(16.,7.,12.),.058,ledge*1.23);
    float rib=clamp(1.48*(facets.b-.47)+.62*(grain.b-.47),-.6,.6);
    // Jagged flutes cross individual beds. Keep the angular highlights
    // on the sides of the channels even when the cliff is in shadow.
    float tooth=abs(flutes+.18*slots-.57);
    float reliefFace=smoothstep(.01,.26,tooth)-.48;
    float crag=clamp(.24*flute+.29*reliefFace+.77*rib-.14*groove-.164*(facets.a-.17),-.63,.63);
    vec3 fracture=vec3(flute,0.,plates-.5);
    n=normalize(n+(fracture-n*dot(n,fracture))*ledge*.9);
    // Depositional beds have unequal thicknesses. Thin iron seams cross the
    // larger beds at a shallow angle and soften in the distance.
    float strike=pos.x*.022-pos.z*.014;
    float level=bedHeight+3.5*noise(pos.xz*.006)+.65*wav+.32*rough+strike+1.75*plates+.46*flute;
    float band=level*.158+noise(vec2(level*.057,4.3))*.83;
    float id=floor(band),f=fract(band);
    float pigment=noise(vec2(id*17.43,22.1));
    float width=max(fwidth(band),.001);
    vec3 red=mix(vec3(.432,.164,.144),vec3(.942,.583,.378),smoothstep(.12,.84,pigment));
    red=mix(vec3(.648,.371,.282),red,.42);
    float chalk=smoothstep(.604,.88,noise(vec2(2.3,id*6.27)));
    red=mix(red,vec3(.986,.769,.568),chalk*.51);
    float relief=noise(vec2(level*1.34,4.+wav*.45));
    float lamina=noise(vec2(level*6.4+rough*1.4,2.+strike));
    float seam=1.-smoothstep(.013,.058+min(width,.05),min(f,1.-f));
    float crossBed=noise(vec2(level*2.7+pos.x*.29+pos.z*.1+wav,17.));
    float fracturing=layer(pos.xz*.166+rough*.068);
    float split=abs(fracturing-.435);
    float fissure=(1.-smoothstep(.001,.016+fwidth(fracturing),split))*smoothstep(.47,.72,wav)
        *(1.-smoothstep(.015,.065,fwidth(fracturing)))*(1.-smoothstep(15.,84.,dist));
    float iron=smoothstep(.45,.69,rough*.65+wav*.4);
    red*=mix(vec3(.95,1.,1.),vec3(1.,.78,.71),iron);
    red*=.81+.28*relief+.13*crossBed+.082*lamina-.22*seam-.41*fissure;
    // Pale silt lenses taper out between coarser iron-rich beds.
    float lens=noise(vec2(strike+level*.027,id*1.37));
    float margin=max(.013,min(.18,width));
    float silt=1.-smoothstep(.032,.061+margin,abs(f-.23-.16*lens)/(lens+.24));
    red=mix(red,vec3(.988,.797,.61),.52*silt*smoothstep(.34,.71,lens));
    // A projecting lip above a darker, recessed bedding plane.
    float bench=fract((bedHeight+strike+2.1*wav+.34*fracturing)*.228);
    float definition=(1.-smoothstep(.05,.33,width))*smoothstep(.11,.58,1.-n.y);
    float lip=smoothstep(.24,.4,bench)*(1.-smoothstep(.4,.51,bench));
    float recess=smoothstep(.49,.58,bench)*(1.-smoothstep(.58,.69,bench));
    red*=.81+.34*fracturing+.15*(rough-.5)+definition*(.134*lip-.115*recess);
    red+=vec3(.193,.144,.081)*smoothstep(.72,.94,lamina)*(1.-smoothstep(25.,115.,dist));
    red=mix(red,vec3(.757,.407,.291),.7*smoothstep(.16,.86,width));
    vec3 sand=mix(vec3(.739,.495,.378),vec3(1.,.802,.644),smoothstep(.16,.84,wav+.26*mat.y));
    // Displace the ground texture only over dry sand. Reuse the broad
    // mineral fields for one axis and oblique fracture noise for the other.
    float sandCover=(1.-stone)*(1.-cold)*(1.-smoothstep(.29,.53,uv.z))*smoothstep(.11,1.4,uv.x);
    vec2 spread=sandCover*(vec2(rough,wav)-.5+.62*(vec2(flutes,slots)-.5));
    vec2 sandUV=st+spread*.72;
    // Fine, pale silt and dark deposits trace the dry channel and its banks.
    float channel=mat.y+.18*(rough-.5)+.05*(noise(sandUV*1.26)-.5);
    sand*=1.-.13*smoothstep(.34,.56,channel)*(1.-smoothstep(.57,.83,channel));
    sand=mix(sand,vec3(.972,.825,.666),.84*smoothstep(.58,.89,channel));
    sand+=.098*(rough-.5)+.055*(noise(windBasis*sandUV*2.6)-.5);
    vec2 wind=windBasis*sandUV;
    red=mix(red,vec3(.667,.367,.278),.34);
    // Iron-stained vertical joints cut across the resistant shelves.
    float cutFace=smoothstep(.34,.81,steep)*(1.-smoothstep(.057,.23,splitWidth));
    red*=1.+cutFace*(.24*reliefFace-.26*groove+.13*flute);
    red*=1.+(.15+.37*cliff)*crag-.13*groove;
    red*=vec3(.96,.987,1.066)*(1.-.114*cliff);
    red=mix(red,vec3(.594,.379,.313),.14*cliff);
    red=mix(red,sand,.22*erosion.y);
    vec3 albedo=mix(sand,red,stone);
    float grassland=0.,coast=0.,riverbed=0.;
    if(radius>0.){
        bool regional=groundTint.r>0.;
        float green=smoothstep(.29,.565,uv.z+.18*(rough-.5))*(1.-smoothstep(.32,.68,1.-n.y));
        float litter=layer(st*2.18+rough*1.7);
        if(!regional){
            vec3 meadow=mix(vec3(.216,.394,.204),vec3(.691,.676,.309),smoothstep(.22,.78,wav));
            vec3 floorTint=mix(vec3(.11,.222,.166),vec3(.489,.522,.207),.79*wav+.57*(litter-.5));
            floorTint=mix(floorTint,vec3(.389,.274,.153),smoothstep(.49,.79,.56*rough+.44*wav+.25*(litter-.5)));
            meadow=mix(meadow,floorTint,smoothstep(.62,.95,uv.z));
            meadow*=(.775+.42*litter+.079*(texture(groundMap,st*.91).b-.5));
            albedo=mix(albedo,meadow*(.82+.35*rough),green);
        }
        // Snow settles on benches and in lee gullies. Cut back to bedrock
        // along the exposed ribs. Use the shape of the ground before the
        // detail normal is applied, so the mask remains stable at a distance.
        float height=uv.x+9.*(wav-.5)+4.*(rough-.5);
        // Parallel cleavage in the rock leaves narrow snow ribbons down
        // couloirs. Vary their strike and break them at cross fractures.
        vec2 dip=pos.xz+vec2(.17,-.09)*bedHeight+vec2(wav,rough)*vec2(2.9,.76);
        float riblets=noise(.68*dip+2.4*flutes)-.5;
        float blade=smoothstep(.37,.56,plates+.52*flute+.27*riblets)-.5;
        float reliefIce=cliff*(.46*blade+.71*riblets+.78*flute);
        float shelter=.13*erosion.x+.073*erosion.y-.61*crag-.25*reliefIce;
        // Long tilted ribs emerge through the ice sheet in alternating
        // bands. Reserve smooth snow for shelves and the fans below them.
        vec2 splitRock=vec2(dip.x*.74+dip.y*.41,dip.y*.85-dip.x*.46);
        float fractureLine=noise(splitRock*vec2(.63,.111)+flute*.81)-.5;
        float bladeEdge=smoothstep(.085,.48,steep);
        float fang=clamp(1.78*fractureLine+.63*flute+.42*(slots-.5),-.7,.7);
        // Thin cap snow clings to some of the more inclined facets even
        // where the wind has swept the larger spurs bare.
        float ledges=clamp(.85*(facets.g-.5)+.31*(grain.g-.5)-.29*(facets.a-.16),-.31,.31);
        float retention=(1.-steep)*.72+.28*bedNormal.y+shelter+.074*(rough-.5)
                        +bladeEdge*(ledges-.067-.32*fang);
        float meltLine=42.+uv.y*169.;
        float high=smoothstep(meltLine,meltLine+72.,height);
        float snow=smoothstep(meltLine-13.,meltLine+28.,height)
                    *smoothstep(.75-.132*high,.85-.134*high,retention);
        snow=max(snow,smoothstep(277.,353.,height)*smoothstep(.483,.712,retention));
        snowCover=snow*cold;
        if(driftCover>=0.){
            snowCover=driftCover*smoothstep(.36,.83,retention+.24*snowSupply);
        }else if(regional){
            // Runnels hold small remnants of snow in the heath, then join
            // into continuous banks. Keep the ridges wind-scoured.
            float pack=groundTint.a;
            float drift=.84*(wav-.5)+1.42*(rough-.5)+.42*(litter-.5)+.51*erosion.x;
            snowCover=smoothstep(.105,.824,pack+2.4*pack*(1.-pack)*drift)
                *smoothstep(.78-.21*pack,.93-.18*pack,retention);
        }
        float striae=smoothstep(.26,.68,facets.b+.18*(grain.b-.51));
        vec3 slate=mix(vec3(.265,.287,.321),vec3(.45,.424,.383),wav);
        slate=mix(slate,mix(vec3(.144,.167,.193),vec3(.401,.39,.365),striae),.82*cliff);
        slate*=.89+.21*rough+(.21+.48*cliff)*crag-.16*groove+.51*reliefIce;
        slate*=1.+bladeEdge*(.49*fang-.19*groove);
        vec3 ribDir=vec3(.74,.17,.41);
        n=normalize(n+cold*bladeEdge*(ribDir-n*dot(ribDir,n))*fang*.68);
        vec3 powder=mix(vec3(.686,.747,.819),vec3(.893,.907,.927),smoothstep(.27,.86,1.-steep));
        powder*=.97+.046*rough+.08*crag*cliff;
        if(driftCover>=0.) {
            // Blue, wind-polished ice breaks through the thinner powder.
            powder*=mix(vec3(.76,.89,.98),vec3(1.),smoothstep(-.62,.05,bankShelter));
        }
        n=normalize(mix(n,bedNormal,.955*snowCover));
        if(snowCover>.001 && dist<80.)
            powder*=snowDrifts(n,wind,rough,wav,dist);
        vec3 beach=mix(vec3(.635,.498,.367),vec3(.989,.871,.696),.14+.52*wav+.33*rough);
        float wet=1.-smoothstep(.04,.57,uv.x+.32*(rough-.5)+.13*(litter-.5));
        if(regional){
            // Reuse the filtered fields from the rock pass. Broad clumps of
            // moss or straw break into fine litter at the edge of bare soil.
            float upland=smoothstep(72.+uv.y*151.,148.+uv.y*151.,uv.x);
            float marsh=smoothstep(.69,.81,uv.y)*smoothstep(.45,.62,uv.z)*(1.-smoothstep(3.,6.,uv.x));
            float clumps=.48*wav+.36*rough+.16*litter+.16*(litter-.5)+.095*erosion.y;
            float living=green*(1.-upland)*(1.-marsh);
            float heath=(1.-smoothstep(.15,.28,uv.y))*(1.-upland);
            float humid=smoothstep(.45,.735,uv.z);
            vec3 cover=groundTint.rgb*(.75+.21*wav+.26*litter+.13*(rough-.5));
            if(driftCover>=0.) {
                // Russet peat in damp tundra hollows, buff windblown silt
                // on exposed edges of the colder continental deserts.
                float frost=(1.-smoothstep(.24,.49,uv.y))*smoothstep(.0,.01,groundTint.a);
                vec3 soil=mix(vec3(.767,.661,.504),vec3(.321,.193,.114),smoothstep(.24,.53,uv.z));
                float drift=mix(-bankShelter,bankShelter,smoothstep(.24,.53,uv.z));
                cover=mix(cover,soil,.39*frost*smoothstep(-.07,.39,drift));
            }
            vec3 grass=mix(vec3(.797,.658,.292),vec3(.278,.452,.134),humid);
            grass=mix(grass,vec3(.55,.522,.29),heath);
            cover=mix(cover,grass,(.49*living+.18*heath)*smoothstep(.53,.762,clumps));
            // Warm red earth in the scrub, peat in wet forests and dark
            // tidal silt in the footprint of mangrove roots.
            vec3 earth=mix(vec3(.476,.236,.114),vec3(.229,.142,.084),humid);
            earth=mix(earth,vec3(.274,.211,.165),cold);
            cover=mix(cover,earth,(1.-smoothstep(.23,.456,clumps))*.61*living);
            cover*=1.-.31*marsh*smoothstep(.36,.68,rough+.29*erosion.x);
            float shale=max(max(cold,upland),.86*humid);
            float chalkBelt=(1.-shale)*smoothstep(.242,.39,uv.z);
            vec3 bed=mix(red,slate,shale);
            bed=mix(bed,vec3(.70,.612,.495)*(.8+.4*striae),.58*chalkBelt);
            float rockFace=max(cliff,stone*(1.-.79*living));
            albedo=mix(cover,bed,rockFace);
            albedo=mix(albedo,powder,snowCover);
            coast=(1.-smoothstep(-.41,1.68,uv.x+.38*(rough-.5)))*(1.-snowCover);
            beach=mix(beach,vec3(.419,.461,.486)*(.74+.53*litter),cold);
            beach=mix(beach,vec3(.269,.243,.169)*(.63+.69*rough),marsh);
            if(reliefWorld!=0 && highBasin==0)
                shoreDeposits(albedo,beach,wet,coast,steep,marsh,rough,litter);
            grassland=living*(1.-coast)*(1.-snowCover);
        }else{
            albedo=mix(albedo,mix(slate,powder,snow),cold);
            coast=1.-smoothstep(.72,4.6,uv.x+rough*.69);
            grassland=green*(1.-cold)*(1.-coast);
        }
        // A narrow line of wet silt below the gravel. The same seeded
        // channel controls water colour and the deposits above the water.
        // Keep the coarse beach pigment. Resolve the thin dark wash and
        // its mirror-like finish only where the wet strip is discernible.
        wet*=1.-.81*distantShore;
        shoreFilm*=1.-.92*distantShore;
        riverbed=smoothstep(.015,.42,river)*coast*(1.-.52*distantShore);
        float gravel=smoothstep(.28,.69,.58*rough+.27*litter+.15*wav+.16*steep);
        vec3 silt=mix(vec3(.291,.204,.126),vec3(.415,.393,.344),gravel);
        silt*=.67+.39*litter+.33*wav-.19*wet;
        beach=mix(beach,silt,.86*riverbed);
        beach*=1.-wet*vec3(.344,.324,.271);
        albedo=mix(albedo,beach,coast);
        if(uv.x<0.){
            float caustic=abs(layer(st*1.12+phase*.24)+layer(st*1.24-phase*.26)-1.);
            albedo+=.43*(1.-.66*riverbed)*(1.-smoothstep(.004,.055,caustic))*exp(uv.x*.12);
        }
    }
    // Two scales hide the repeat. The packed slope moves the small
    // highlights across the chips with the sun. Mipmaps filter grazing angles.
    const mat2 turn=mat2(.60,.80,-.80,.60);
    vec4 coarse=texture(groundMap,sandUV*.221,.22);
    vec4 fine=texture(groundMap,turn*(st-.56*spread.yx)*.517,.36);
    vec2 grad=(coarse.xy-.5)+transpose(turn)*(fine.xy-.5)*.45;
    float soil=smoothstep(.22,.74,rough+.23*(wav-.5)+.1*mat.y);
    float strength=mix(.438,.89,soil)*(1.-smoothstep(13.,51.,dist));
    if(radius>0.){
        strength*=mix(.79,1.,smoothstep(.2,2.9,uv.x));
        strength*=1.08+.13*cold+.29*riverbed;
    }
    strength*=(1.-.91*snowCover)*(1.-cold*.78*cliff);
    vec3 bump=vec3(grad.x,dot(grad,vec2(.29,.51)),grad.y);
    n=normalize(n+(bump-n*dot(bump,n))*(strength*.87));
    // A few small wind-scoured patches in dry sand. Let the crests
    // become less distinct than the broad pigment at grazing angles.
    // Low absolute humidity also occurs at altitude. Keep desert ripple
    // bands out of dry snowfields and glacial rock.
    float drifts=smoothstep(.392,.668,.76*rough+.24*(1.-wav)+.23*(coarse.b-.5));
    float gust=noise(turn*wind*.915+vec2(flutes,slots));
    float sweep=27.*wind.y+rough*12.+4.9*noise(wind*vec2(1.53,.74)+.58*gust)+.61*coarse.b;
    float crosswind=.817*sweep+wind.x*3.94+3.3*gust;
    float crest=mix(sin(sweep),sin(crosswind),smoothstep(.36,.64,gust));
    float rippleWeight=1.-smoothstep(.46,2.36,max(fwidth(sweep),fwidth(crosswind)));
    albedo+=sandCover*drifts*rippleWeight*(.028*crest+.007*crest*crest);
    // Streaks of silt between pebbles and fine mica use filtered texels even
    // close up. The high frequencies disappear at grazing angles.
    vec4 fleck=texture(groundMap,turn*turn*(st+.36*turn*spread)*1.18,.26);
    vec2 streak=wind*vec2(.086,.49)+vec2(rough*.04,wav*.18);
    float sediment=texture(groundMap,streak,.46).b-.5;
    float mineral=coarse.b-.5+.62*(fine.b-.5)+.36*(fleck.b-.5);
    float grit=coarse.a+.59*fine.a+.32*fleck.a;
    if(snowCover>0.) {
        // Mip-filtered grains replace subpixel white noise on the surface.
        vec3 ice=vec3(fleck.x-.5,0.,fleck.y-.5);
        float crystal=snowCover*(1.-smoothstep(7.,23.,dist));
        n=normalize(n+crystal*.255*(ice-n*dot(n,ice)));
        albedo+=crystal*vec3(.113,.103,.09)*(.77*(fleck.b-.5)+.39*(fine.b-.5)+.25*sediment);
    }
    // The same chip mask reads as broken ochre litter in the shade of
    // trees, pale shell fragments on the coast and dark scree in the hills.
    vec3 chips=mix(vec3(.051,.043,.038),vec3(.137,.074,.016),grassland);
    chips=mix(chips,vec3(.116,.104,.082),coast);
    chips+=vec3(.108,.115,.126)*riverbed;
    vec3 tint=mix(vec3(.447,.421,.39),vec3(.358,.329,.223),grassland);
    albedo+=strength*(tint*mineral+grit*chips
                      +sediment*mix(vec3(.105,.119,.064),vec3(.21,.146,.082),sandCover));
    // Narrow sunlit lips alongside the eroded channels. A short cross
    // fracture can cut the lip, but it never crosses an exposed joint.
    float jointMask=smoothstep(.16,.72,steep);
    float trace=facets.b+.41*(grain.b-.5)+.062*(slots-.5);
    float ramp=trace-.44+.024*relief;
    float fineCracks=(1.-smoothstep(.008,.036+fwidth(trace)*.26,abs(ramp)))
        *(1.-smoothstep(.057,.29,fwidth(trace)))*smoothstep(.31,.59,rough);
    float cleft=clamp((facets.a-.15)*1.96+(grain.a-.14)+.32*groove,0.,1.);
    float highlight=clamp(.87*(facets.r-.5)+.49*(facets.g-.5)+.24*(grain.r-.5),-.25,.25);
    float veinLight=1.+cliff*(.32*crag-.11*groove)+jointMask*(highlight-.28*fineCracks-.42*cleft);
    veinLight+=cliff*.051*(noise(sandUV*1.32)-.5);
    // Low angled planes break up the broad folds on bare rock. Keep
    // the sharper return on the raised side of a shear even in shade.
    float faceRock=cliff*(1.-snowCover)*(1.-.84*grassland);
    float cheek=facets.b-.49+.29*(grain.b-.48)+.075*(slots-.5);
    float bevel=max(.026,fwidth(cheek));
    float fault=smoothstep(-bevel,bevel,cheek)-.5;
    veinLight+=faceRock*(.29*fault-.11*(1.-smoothstep(.0,bevel,abs(cheek))));
    if(dist<71. && faceRock>.001){
        float nearFace=faceRock*(1.-smoothstep(16.,70.,dist));
        vec4 chipsRock=outcrop(n,rockPos,.338,nearFace*1.46);
        veinLight+=nearFace*(.56*(chipsRock.b-.47)-.33*(chipsRock.a-.17));
    }
    float carved=1.-.28*erosion.x*(.36+.64*cliff)-.263*erosion.z;
    albedo*=mix(max(.24,veinLight)*carved*(1.+.16*erosion.y),1.,snowCover);
    if(radius>0.){
        // Runoff and recessed joints stay green longer. Keep the tidal
        // strip, exposed faces, cold slopes and snowfields clear.
        float damp=smoothstep(.47,.76,uv.z)*smoothstep(.33,.54,uv.y)*(1.-snowCover);
        float ledge=smoothstep(.03,.57,bedNormal.y);
        float growth=.51*rough+.31*wav+.18*slots+.28*mineral+.13*erosion.x+.11*cleft;
        growth+=.17*erosion.z-.14*(1.-ledge)-.11*groove;
        forestFloor(albedo,n,dist,damp*smoothstep(.24,1.63,uv.x)*(.41+.59*ledge),
                    growth,smoothstep(.64,.91,bedNormal.y),bedHeight);
    }
    // Leave wind-polished sand and powder to their own relief. Loose
    // aggregate collects in drainages and thins beneath the turf.
    float tidal=coast*(1.-riverbed);
    float depth=(1.-snowCover)*(1.-.71*sandCover)*(1.-.53*tidal)*(1.-.76*shoreFilm);
    if(radius>0.) depth*=smoothstep(-.11,.13,uv.x);
    float loose=(.52+.48*soil)*(1.-.84*cliff)*(1.-.55*grassland);
    deposit=vec3(depth,max(loose,riverbed),grassland*(1.-cliff));
    if(tireRegion.z>0. && dist<40.){
        vec2 trackUV=.5+(pos.xz-tireRegion.xy)*tireRegion.z;
        float bare=(1.-smoothstep(.22,.62,stone))*(1.-smoothstep(.11,.31,steep));
        if(radius>0.) bare=max(snowCover,bare*(1.-smoothstep(.33,.57,uv.z))*smoothstep(.03,.28,uv.x));
        float rut=textureLod(tireMap,trackUV,0.).r*bare*(1.-smoothstep(27.,40.,dist));
        deposit.x*=1.-.79*rut;
        float lip=powderRim(n,trackUV,0,snowCover*rut);
        vec3 press=mix(vec3(.32,.365,.38),vec3(.36,.288,.194),snowCover);
        albedo*=1.+.109*lip-rut*press*clamp(.92+.45*mineral,.60,1.1);
    }
    return albedo*mix(.876+.168*rough+.087*noise(sandUV*.96),.997+.014*(rough-.5),snowCover);
}
#include "architecture.glsl"
#include "city.glsl"
#include "surface.glsl"
#include "ground_scans.glsl"
vec3 concrete(float dist,inout vec3 n){
    // One field across walls, caps and steps. Integral frequencies match
    // the 256 metre origin wrap in addBlock even across a batch boundary.
    float pixel=length(fwidth(uv));
    float fine=1.-smoothstep(.003,.017,pixel);
    float cement=.64*strata(uv*4.)+.36*strata(uv*14.)-.5;
    float mottling=.67*strata(uv*13.)+.33*strata(uv*31.)-.5;
    float speckle=(strata(uv*185.)-.5)*(1.-smoothstep(.0019,.007,pixel));
    float pore=smoothstep(.727,.917,strata(uv*71.)+.09*mottling)*fine;
    vec3 base=mix(vec3(.805,.79,.735),vec3(.50,.503,.51),mat.y);
    n=reliefNormal(n,.00074*fine*cement-.00091*pore);
    return base*(1.+.128*cement*(1.-smoothstep(.06,.27,pixel)))
         +(.14*mottling+.135*speckle-pore*.36)*(1.-smoothstep(3.,12.,dist));
}
// Weathered sawn timber. UVs are in metres along and across each board,
// so the growth rings and checks follow the bench when it turns.
vec3 weatheredTimber(vec2 p,float part,inout vec3 n) {
    if(part>3.5) return vec3(.115,.074,.047);
    if(part>2.5) return mix(vec3(.11,.095,.085),vec3(.263,.241,.21),noise(p*83.));
    vec2 knot=fract(p*vec2(1.24,3.36)+.41)-.5;
    float oval=length(knot*vec2(6.,3.7));
    float whorl=exp(-oval*oval*1.72);
    float age=layer(p*vec2(2.,13.));
    float across=p.y+.008*noise(p*vec2(4.6,9.))+.018*whorl+.012*age;
    float heart=part>1.5 ? length(p+vec2(.061,.112)) : across;
    float wave=heart*790.+noise(p*vec2(5.,41.))*2.4;
    float rings=sin(wave)*(1.-smoothstep(.68,3.14,fwidth(wave)));
    float streak=noise(vec2(p.x*3.2,across*204.))-.5;
    float pores=noise(p*vec2(43.,528.))-.5;
    float grain=layer(vec2(p.x*10.,across*108.))-.5;
    float split=abs(noise(vec2(p.x*3.6,across*39.))-.5);
    float mark=(1.-smoothstep(.002,.017+fwidth(split),split))*smoothstep(.43,.71,age+.24*grain);
    float detail=1.-smoothstep(.002,.012,fwidth(across));
    vec3 wood=mix(vec3(.329,.212,.153),vec3(.664,.578,.477),smoothstep(.18,.77,age+.39*grain));
    wood=mix(wood,vec3(.493,.452,.397),smoothstep(.26,.87,layer(p*6.))*.63);
    wood*=1.+.18*grain+.23*streak+.07*rings+detail*(.29*pores-.52*mark)-.36*whorl;
    vec3 along=dFdy(pos)*dFdx(p.x)-dFdx(pos)*dFdy(p.x);
    along*=inversesqrt(max(dot(along,along),1.e-16));
    n=normalize(n+along*detail*(streak*.22+pores*.16+rings*.064));
    // Sun-bleached ridges and narrow, dark checks in sawn timber.
    float pale=smoothstep(.49,.81,age+.16*grain);
    wood=mix(wood,vec3(.695,.593,.467),.21*pale);
    n=reliefNormal(n,detail*(.00075*streak-.0019*mark-.00057*whorl));
    return wood*(part>.5?.84:1.);
}
#include "stage.glsl"
// Broad islands of sunlight follow the planet through chart changes. The
// high layer drifts slowly, with a finer broken fringe over the same slope.
float cloudLight(){
    vec3 p=worldOrigin+worldX*pos.x+worldY*pos.y+worldZ*pos.z;
    vec3 deck=.0037*p+cloudSeed*167.+vec3(.004,.001,-.002)*phase;
    float billow=strata(deck);
    float fringe=strata(2.69*deck+.4*billow);
    float opening=smoothstep(.30,.66,.77*billow+.23*fringe);
    return mix(.61+.10*climate.y,1.,opening);
}
// The moon in sky.frag follows -sun. Keep enough diffuse return to see
// the ground underfoot, but lose the directional light behind a front.
// Airborne sand also warms the faint skylight reflected off the ground.
vec3 landscapeNight(vec3 c,float nl){
    float cloud=max(max(weather.x,.7*weather.y),weather.z);
    float moon=smoothstep(.015,.54,-sun.y)*max(0.,-nl)*(1.-.94*cloud);
    float value=dot(c,vec3(.27,.62,.11));
    vec3 sky=mix(vec3(.83,1.,1.24),vec3(1.14,.97,.84),weather.z);
    vec3 muted=mix(c,sky*value,.31+.33*weather.z);
    // Compress bright stone and foliage before adding the lamps and
    // flashlights. Retain separation among the darkest silhouettes.
    float gain=.84-.12*cloud+.17*moon;
    return muted*mix(1.,gain,smoothstep(.018,.095,value));
}
// A distant crown and the ridge beneath it scatter the same night sky.
vec3 nightAir(){
    return mix(vec3(.097,.139,.225),vec3(.073,.107,.156),weather.x);
}
// The same root pigment accompanies the branches, cards and skyline.
// Estimate the return from their surroundings before atmospheric haze.
// Limit the change on each side of the local value so deep branches and
// sunlit tips still read separately, especially against bright snow.
vec3 canopyBounce(vec3 crown,float d,float light,float snow){
    if(d<=34. || climate.x<=0. || coating.a!=0.) return crown;
    uvec2 bytes=uvec2(coating.gr*255.+.5);
    uint soil=bytes.x|(bytes.y<<8u);
    if(soil==0u) return crown;
    vec3 pigment=vec3(uvec3(soil&31u,(soil>>5u)&63u,soil>>11u))/vec3(31.,63.,31.);
    pigment=mix(pigment,vec3(.79,.84,.89),clamp(snow,0.,1.));
    float key=light*smoothstep(-.04,.17,sun.y)*(.18+.82*max(0.,sun.y));
    vec3 fill=mix(vec3(.46,.42,.52),vec3(.44,.50,.59),climate.y);
    vec3 beam=mix(vec3(.89,.61,.39),vec3(.69,.63,.51),climate.y);
    vec3 reflected=.88*(pigment*(fill+beam*key)+vec3(.046,.052,.072));
    const vec3 luma=vec3(.27,.62,.11);
    float ratio=dot(reflected,luma)/max(.025,dot(crown,luma));
    vec3 returnLight=mix(crown*clamp(ratio,.53,1.85),reflected,.41);
    float amount=.32*smoothstep(34.,142.,d)+.16*smoothstep(185.,650.,d);
    return mix(crown,returnLight,amount*climate.x*(1.-.70*weather.x));
}
// Average sunlit tips with shaded leaves at a distance. Compress only
// high returns, preserving autumn colour, dark evergreens and snow.
vec3 standColor(vec3 rgb,float d,float key,float snow){
    float value=dot(rgb,vec3(.27,.62,.11));
    float bright=mix(value,max(rgb.r,max(rgb.g,rgb.b)),.35);
    float shoulder=mix(.061,.211+.086*climate.y+key*(.069+.092*climate.y),climate.x);
    shoulder+=mix(.129,.27,climate.x)*snow;
    float excess=max(0.,bright-shoulder);
    float gain=(shoulder+excess/(1.+mix(16.,4.1,climate.x)*excess))/(shoulder+excess);
    return mix(rgb,vec3(value),.25+.12*smoothstep(112.,600.,d))*gain;
}
vec3 surfaceAir(vec3 rgb,vec3 v,float d,vec3 ray,bool city,float rain,float stand,float duneCover);
// Project the dust and exposed breccia in planet space. The close tiles
// repeat on whole cycles across a 256 m origin wrap, even at the poles.
float lunarGrain(sampler2D tile,vec3 coord,vec3 weights,inout vec3 bump,float amount) {
    vec3 x=texture(tile,coord.zy).rgb-.5;
    vec3 y=texture(tile,coord.xz).rgb-.5;
    vec3 z=texture(tile,coord.xy).rgb-.5;
    bump+=amount*(vec3(0.,x.g,x.r)*weights.x+vec3(y.r,0.,y.g)*weights.y+vec3(z.r,z.g,0.)*weights.z);
    return dot(vec3(x.b,y.b,z.b),weights);
}

vec3 lunarSoil(inout vec3 n,float d) {
    mat3 axes=mat3(worldX,worldY,worldZ);
    vec3 p=strataOrigin+axes*pos;
    float mare=strata(p*.037+cloudSeed*19.)-.5;
    float stone=(strata(p*.357+mare)-.5)*(1.-smoothstep(240.,730.,d));
    // Shear and warp the finer dust octaves in body coordinates. Integer
    // transforms keep both the noise and its gradient continuous on rebase.
    vec3 dust=groundOrigin+axes*pos;
    vec3 folded=dust+vec3(.93,-.44,.63)*stone+vec3(.49,-.91,-.67)*mare;
    vec3 shear=folded+vec3(folded.z,-folded.x,folded.y);
    float ash=(strata(shear+cloudSeed*37.)-.5)*(1.-smoothstep(65.,270.,d));
    float rays=(strata(shear.yzx*3.+vec3(ash,-ash,.4*ash))-.5)*(1.-smoothstep(25.,106.,d));
    float variation=.91+.275*mare+.29*stone+.206*ash+.135*rays;
    if(d<140.) {
        vec3 normal=axes*n;
        vec3 weights=normal*normal;
        weights*=weights;
        weights/=dot(weights,vec3(1.));
        float fractured=smoothstep(-.22,.41,stone+.7*mat.y-.18*mat.z);
        vec3 bump=vec3(0.);
        // These pitches close on the same 256 m floating-origin wrap,
        // but do not line up with one another at the scale of a footprint.
        dust=folded+vec3(.1,-.14,.12)*ash;
        float chip=lunarGrain(rockMap,dust*.453125,weights,bump,.27+.39*fractured);
        float grit=lunarGrain(groundMap,shear*1.12109375,weights,bump,.24);
        float strataChip=lunarGrain(rockMap,shear*.11328125+vec3(.5,.3,.7),weights,bump,.28);
        chip=mix(chip,strataChip,.49+.36*stone);
        float fade=1.-smoothstep(65.,140.,d);
        n=normalize(n+transpose(axes)*(bump-normal*dot(bump,normal))*fade);
        variation+=fade*((.14+.21*fractured)*chip+.105*grit);
    }
    return groundTint.rgb*variation;
}

void shadeScene(vec3 pixelX,vec3 pixelY,vec4 reliefLayer){
    // Fractional terrain material encodes the dune weight.
    float duneCover=clamp(4.*mat.x,0.,1.);
    vec3 v=pos-eye;
    float d=length(v);
    vec3 ray=v/max(.0001,d);
    vec3 n=normalize(norm);
    vec3 rawFace=cross(pixelX,pixelY);
    float area=dot(rawFace,rawFace);
    vec3 face=area>1.e-20 && area<1.e30 ? rawFace*inversesqrt(area) : n;
    if(dot(face,n)<0.)face=-face;

    // Material IDs are interpolated floats. Exact equality intermittently
    // uncovered the underlying lit material, especially at grazing angles.
    if(mat.x>4.5 && mat.x<4.7 && abs(mat.y-26.)<.25 && abs(uv.z)>9.){
        vec3 led=ledSurface(uv.z,uv.xy);
        if(stageCount!=0) led+=stageLighting(ray,d,n,led);
        color=vec4(led,1.);
        return;
    }

    if(mat.x>4.5&&mat.x<4.7&&mat.y<.5){
        // The authored normal points outwards even on tilted skylights
        // and articulated doors. The cabin uses a single blended sheet.
        bool outside=dot(ray,n)<0.;
        if(mat.y< -2.5 || (mat.y<-.5 && ((mat.y<-1.5)==outside))) discard;
        vec3 refl=reflect(ray,n);
        if(mat.z>1.5 && mat.y==0.) {
            color=roadGlass(n,ray,refl);
            if (mat.z>10.) color.a*=.21;
            return;
        }
        float grazing=pow(max(0.,1.-abs(dot(n,ray))),4.);
        float day=climate.x;
        bool cabin=mat.y==0. && mat.z>1.1 && mat.z<1.4;
        if(mat.y<-.5 || cabin){
            if(!outside){
                // Soft blue-green absorption when looking out. Keep the
                // tint continuous across divided lights and window seams.
                vec3 tint=mix(vec3(.018,.044,.064),vec3(.103,.236,.268),day);
                tint*=.88+.22*smoothstep(-.3,.72,refl.y);
                color=vec4(mix(tint,coating.rgb,.09*coating.a),.143+.24*grazing);
                return;
            }
            float key=visibility(n)*max(0.,dot(n,sun))*(1.-.9*weather.x);
            float glint=day*key*pow(max(0.,dot(refl,sun)),155.);
            vec3 reflected=mix(vec3(.026,.054,.086),windowDaylight(refl),day);
            reflected*=mix(.62+.21*key,.97,grazing);
            reflected+=glint*vec3(1.2,1.,.76);
            if(!cabin) reflected=roomLight(reflected,ray,n,grazing);
            // Retain transmission through the cabin gable. Stronger
            // grazing reflections fade toward the real room at night.
            float opacity=cabin ? mix(.225+.235*day,.88,grazing) : 1.;
            color=vec4(mix(reflected,coating.rgb,coating.a*.094),opacity);
            return;
        }
        vec3 glass=mix(vec3(.10,.22,.23),vec3(.66,.80,.89),smoothstep(-.4,.9,refl.y));
        glass=glass*(.18+.82*day)+day*vec3(1.,.85,.58)*pow(max(dot(refl,sun),0.),160.);
        float gleam=.5+.5*sin(uv.x*3.8+uv.y*1.7+refl.x*3.);
        glass+=vec3(.21,.22,.20)*gleam*day;
        // Keep the view through two successive panes readable at noon.
        // Reflections become stronger only along the edge of the glass.
        float opacity=.073+.44*grazing+.049*gleam;
        color=vec4(mix(glass,coating.rgb,coating.a*.38),opacity);
        return;
    }
    if(mat.x>3.5&&mat.x<4.5){
        vec2 border=(1.-abs(uv.xy))/max(fwidth(uv.xy),vec2(.0001));
        float edge=1.-smoothstep(.28,1.7,min(border.x,border.y));
        color=vec4(mix(vec3(1.,.977,.87),coating.rgb,coating.a*.75),.08+.58*edge);
        return;
    }
    vec3 albedo;
    float soilShadow=0.;
    vec3 emission=vec3(0.);
    bool city=mat.x>4.5 && mat.x<4.7 && mat.y>45.5 && mat.y<71.5;
    float glass=0.;
    bool diffuser=mat.x>=9.&&mat.x<10.&&mat.y>3.5&&mat.y<4.5;
    bool vegetation=mat.x>=10.;
    bool wood=(mat.x>=20.&&mat.x<22.)||(mat.x>=27.&&mat.x<30.);
    // Follow physical distance, including across the meshed tree / card
    // handoff. A change of lens must not relight the same stand.
    float stand=vegetation ? smoothstep(31.,137.,d) : 0.;
    float crownSnow=vegetation && coating.a==0. ? erosion.x : 0.;
    if(vegetation){
        // Cut back only the leaves blocking the view of the local player.
        if(thirdPerson!=0 && !wood){
            if (obscuresPlayer(v,localFoot-eye)) discard;
        }
        float kind=floor(mat.x);
        albedo=vec3(fract(mat.x),mat.yz);
        if(kind>=27.&&kind<30.){
            vec2 p=uv.xy*vec2(8.,1.08);
            float fluting=layer(p+noise(p*.7)*.91);
            albedo*=.75+.42*fluting+.12*smoothstep(.5,.54,fluting);
            float ridges=.007*fluting;
            if(kind==29.){
                // Fibrous leaf bases leave diagonal seams below the rosettes.
                float fiber=noise(uv.xy*vec2(63.,3.8)+fluting*2.);
                float seam=fract(uv.y*13.+fluting*2.7+uv.x*5.+fiber*.26);
                float bark=noise(vec2(uv.x*46.,uv.y*6.)+fluting*1.8);
                albedo*=.71+.31*fluting+.39*bark-.29*(1.-smoothstep(.02,.078,abs(bark-.5)));
                float scale=smoothstep(.0,.36,seam)*(1.-smoothstep(.77,1.,seam));
                vec4 plates=texture(rockMap,uv.xy*vec2(.69,.32));
                albedo*=.73+.37*fiber+.126*scale+.62*(plates.b-.5)-.35*plates.a;
                ridges+=.0029*scale+.006*(plates.b-plates.a)+.0028*fiber;
            }
            if(kind==28.){
                // Thin horizontal lenticels and the eye-shaped scar below
                // a lost branch, on a light papery ground.
                float eyeMark=noise(uv.xy*vec2(6.,23.)+fluting*.42);
                float scar=noise(uv.xy*vec2(7.,106.)+eyeMark*2.7+fluting*.59);
                float flecks=smoothstep(.66,.83,scar)*(1.-smoothstep(4.,12.,d));
                float mark=smoothstep(.61,.81,eyeMark)*(.38+.62*scar)+.48*flecks;
                albedo*=1.-min(.81,.83*mark);
                ridges-=.0023*mark;
            }else if(kind==27.){
                float split=noise(uv.xy*vec2(36.,3.65)+vec2(fluting*1.63,.0));
                float channel=1.-smoothstep(.023,.112,abs(split-.47));
                albedo*=.80+.31*split-.18*channel;
                ridges+=.004*split-.002*channel;
            }
            n=reliefNormal(n,ridges*(1.-smoothstep(4.,21.,d)));
        }else if(wood){
            float bark=layer(uv.xy*vec2(27.,1.4));
            float fine=noise(uv.xy*vec2(63.,11.)+bark*3.);
            float ridge=.008*bark+.002*fine;
            albedo*=.6+.61*bark+.25*fine;
            albedo+=vec3(.055,.033,.013)*smoothstep(.59,.71,fine);
            if(kind==21.){
                float ring=fract(uv.y*7.+.48*bark);
                albedo*=.71+.43*smoothstep(.0,.55,ring)+.21*smoothstep(.77,.97,ring);
                ridge+=.004*smoothstep(.06,.78,ring);
            }else{
                float split=smoothstep(.34,.58,.72*bark+.28*fine);
                albedo*=mix(vec3(.49,.52,.55),vec3(1.04,1.02,1.),split);
                ridge+=.0035*split;
            }
            n=reliefNormal(n,ridge*(1.-smoothstep(4.,21.,d)));
        }else if(kind==25.||kind==26.){
            if(kind==26.){
                vec2 mask=texture(leaves,foliageUV(mat.x,uv.xy),-.48).rg;
                if(mask.x<.325)discard;
                float pigment=mask.y/mask.x;
                albedo*=.593+.83*pigment;
                albedo+=vec3(.094,.064,.009)*smoothstep(.59,.84,pigment);
            }else{
                // Keep the mottling attached to the waving crown. The
                // UVs stay in the local frame as wind bends the branches.
                vec2 st=vec2(uv.y,uv.x*1.92)+n.xz*.27;
                float mottling=layer(st*5.9);
                float fleck=noise(st*vec2(15.,21.)+mottling*1.7);
                albedo*=.636+.24*mottling+.18*smoothstep(.48,.55,mottling)+.47*(fleck-.49);
            }
            albedo+=vec3(.032,.019,.058)*(1.-smoothstep(-.3,.7,n.y));
        }else{
            if(kind<18.){
                vec2 mask=texture(leaves,foliageUV(mat.x,uv.xy),-.68).rg;
                if(mask.x<sprayCutoff(kind))discard;
                // The leaf atlas stores a continuous pigment channel.
                // Yellow-green edges sit above cooler blue-green veins,
                // including in the filtered mip levels of distant sprays.
                float pigment=mask.y/mask.x;
                albedo*=.50+.867*pigment;
                albedo+=mix(vec3(.002,.014,.033),vec3(.082,.049,.005),
                            smoothstep(.29,.795,pigment))*(.41+.59*uv.y);
                // Whole-tree cards reserve low pigment for exposed wood.
                // Filter across twig edges in the same mip as the leaves.
                if(uv.x>1.5)albedo=mix(vec3(.235,.164,.107),albedo,smoothstep(.05,.19,pigment));
                if(kind<12. || crownSnow>0.)albedo=evergreenColor(albedo,uv.xy,pigment,n.y,crownSnow);
                if(kind==12.)albedo+=.095*(1.-smoothstep(.003,.021,abs(uv.x-.5)));
                if(kind==13.||kind==17.)albedo+=vec3(.055,.034,.009)*smoothstep(.45,1.,uv.y);
            }else if(kind==18.||kind==19.){
                float vein=abs(uv.x-.5);
                float ridge=1.-smoothstep(.005,.036,vein);
                float rim=smoothstep(.418,.497,vein);
                float fiber=noise(uv.xy*vec2(33.,2.));
                float detail=1.-smoothstep(3.,14.,d);
                albedo*=.91+.17*fiber+.17*ridge;
                if(kind==18.)albedo+=vec3(.206,.154,.061)*rim;
                n=reliefNormal(n,(.00049*fiber+.00073*ridge)*detail);
            }
            if(kind==23.){
                // Paired areoles in staggered rows on the cactus skin.
                vec2 p=uv.xy*vec2(14.,6.);
                p.x+=.5*mod(floor(p.y),2.);
                float spot=length(fract(p)-.5);
                float close=1.-smoothstep(4.,14.,d);
                albedo+=.062*(noise(uv.xy*67.)-.5);
                albedo=mix(albedo,vec3(.289,.163,.084),close*(1.-smoothstep(.04,.105,spot)));
                albedo+=vec3(.28,.18,.084)*close*(1.-smoothstep(.01,.046,spot));
            }
            // Preserve the authored upper face of two-sided cards. Flipping
            // the normal toward the camera caused abrupt flashes while turning.
            if(kind==13.||kind==16.||kind==17.||kind==24.){
                n=normalize(vec3(n.x*.51,.97+.26*n.y,n.z*.51));
                albedo*=.86+.14*smoothstep(.08,.75,uv.y);
            }else if(kind!=23.) n=normalize(vec3(n.x,.38+.72*abs(n.y),n.z));
        }
    }else if(mat.x<.5){
        vec3 soft=n;
        vec3 deposit=vec3(0.);
        if(airless!=0) albedo=lunarSoil(n,d);
        else if(duneCover<.999) {
            // Keep triangle derivatives out of snow retention and the cold
            // rock blend. A single flat normal here imprints every diagonal.
            float exposed=radius>0. ? smoothstep(.302,.414,uv.y) : 1.;
            if(groundTint.r>0.) exposed*=.66*(1.-groundTint.a);
            n=normalize(mix(n,face,exposed*(.032+.431*smoothstep(.03,.45,1.-n.y))));
            albedo=sandstone(n,d,deposit);
        } else albedo=vec3(0.);
        if(airless==0 && duneCover>.001) {
            vec3 sand=blownSand(soft,d);
            float cover=smoothstep(.01,.99,duneCover);
            n=normalize(mix(n,soft,cover));
            albedo=mix(albedo,sand,cover);
            deposit.x*=1.-cover;
        }
        // Shallow, soft-edged boot impressions in exposed soil and dunes.
        // Compact powder on snowy ground. Suppress on rock, grass and seabed.
        if(bootRegion.z>0. && d<36.) {
            vec2 delta=(pos.xz-bootRegion.xy)*bootRegion.z;
            float fade=1.-smoothstep(.34,.48,length(delta));
            float soil=1.-smoothstep(.10,.41,1.-norm.y+.32*mat.z);
            if(airless!=0) soil=1.-smoothstep(.09,.4,1.-norm.y);
            else if(radius>0.) soil=max(.80*snowCover,soil*(1.-smoothstep(.33,.57,uv.z))*smoothstep(.03,.15,uv.x));
            float depth=textureLod(tireMap,.5+delta,0.).g*fade*mix(soil,1.,duneCover);
            deposit.x*=1.-.79*depth;
            n=reliefNormal(n,-.006*(1.-snowCover)*depth);
            float lip=powderRim(n,.5+delta,1,snowCover*depth);
            albedo*=1.+.084*lip-depth*mix(vec3(.19,.21,.24),vec3(.362,.302,.207),snowCover);
        }
        if(airless==0 && d<36.) {
            float coverage=scanSurface(albedo,n,ray,pixelX,pixelY,d,deposit,duneCover,soilShadow);
            deposit.x*=1.-coverage;
            if(d<18. && deposit.x>.035)
                soilShadow+=soilRelief(albedo,n,ray,pixelX,pixelY,d,deposit);
        }
    }else if(mat.x>1.44 && mat.x<1.48){
        float ridges=layer(uv.xy*vec2(.72,1.64));
        float tooth=noise(uv.xy*31.)-.5;
        snowCover=1.;
        albedo=vec3(.843,.879,.917)*(.94+.108*ridges+.037*tooth);
        albedo*=.86+.14*smoothstep(-.002,.064,uv.z);
        n=reliefNormal(n,.012*ridges+.00067*tooth*(1.-smoothstep(8.,19.,d)));
    }else if(mat.x<1.5){
        vec3 rock=mix(vec3(.467,.259,.198),vec3(.9,.665,.495),mat.z);
        vec3 slate=mix(vec3(.29,.327,.349),vec3(.606,.563,.485),mat.z);
        albedo=mix(rock,slate,smoothstep(.29,.55,mat.y));
        int kind=int((mat.x-1.)*32.+.5);
        const vec3 mineral[11]=vec3[11](vec3(1.),vec3(1.09,.96,.91),vec3(1.09,1.1,1.12),
            vec3(.54,.62,.72),vec3(.59,.73,.86),vec3(.89,.91,.97),vec3(1.17,1.18,1.08),
            vec3(.84,.88,.86),vec3(.98,.62,.49),vec3(.86,.89,.92),vec3(.95,.89,.8));
        albedo*=mineral[clamp(kind,0,10)];
        if(uv.x>0.) {
            float retention=smoothstep(.19,.62,n.y+.17*(noise(pos.xz*4.)-.5));
            snowCover=uv.x*retention;
            albedo=mix(albedo,vec3(.812,.822,.848),snowCover);
        }
        vec2 st=pos.xz+pos.y*vec2(.51,.84);
        float grit=layer(st*3.3);
        float bed=noise(vec2((pos.y+dot(pos.xz,vec2(.21,.13)))*9.+.81*grit,mat.z*31.));
        albedo*=.88+.19*grit+.095*smoothstep(.48,.53,bed);
        // Radius and signed elevation are supplied by the stone emitter.
        // Keep the minerals continuous across split planes. Small polished
        // gravel has finer grain than the fractured body of an outcrop.
        float boulder=smoothstep(.075,.43,uv.z);
        float rise=smoothstep(-.13,.64,uv.y);
        vec4 chip=outcrop(n,pos,mix(1.91,.64,boulder),mix(.37,.76,boulder));
        float vein=pos.y+dot(pos.xz,vec2(.036,.09))+.031*grit;
        float layerWidth=max(fwidth(vein),.0001);
        if(kind==1 || kind==4 || kind==9 || kind==10){
            float scale=kind==4?81.:kind==9?54.:31.;
            float beds=sin(scale*vein+grit*1.74);
            float fine=1.-smoothstep(.34,2.6,scale*layerWidth);
            albedo*=1.+fine*(.079*beds-.15*smoothstep(.775,.994,beds));
        }
        if(kind==2 || kind==6)
            albedo+=.15*(noise(st*96.)-.5)*(1.-smoothstep(2.,11.,d));
        float seam=abs(noise(st*1.95+grit*.62)-.51);
        float crack=(1.-smoothstep(.004,.019+fwidth(seam),seam))*boulder;
        albedo*=.88+.26*grit+.51*(chip.b-.5)-.32*crack;
        float detail=1.-smoothstep(3.,17.,d);
        n=reliefNormal(n,detail*(.0023*grit-.0034*crack+.0015*bed));
        float highlight=smoothstep(.72,.89,bed)*(.46+.54*grit);
        albedo+=vec3(.119,.087,.052)*highlight-.081*chip.a;
        albedo*=mix(vec3(.68,.69,.73),vec3(1.08,1.055,1.01),rise);
        float patina=smoothstep(.45,.69,mat.y)*smoothstep(.59,.75,grit+.15*(chip.b-.5));
        albedo=mix(albedo,vec3(.206,.251,.129),patina*boulder*.61*(1.-snowCover));
        float level=eyeHeight+pos.y-eye.y;
        float upper=smoothstep(-.16,.73,norm.y+.25*crack);
        float wet=humidAir*boulder*(1.-snowCover)*smoothstep(.03,.46,level);
        forestFloor(albedo,n,d,wet,.67*grit+.33*chip.b+.18*upper-.11*rise,0.,level);
    }else if(mat.x<2.5){
        n=normalize(vec3(n.x*.64,.64+abs(n.y),n.z*.64));
        albedo=mix(vec3(.224,.36,.318),vec3(.725,.63,.347),mat.y)*mat.z;
    }else{
        if(mat.x>4.5){
            if(city){
                if(dot(n,ray)>0.) n=-n;
                albedo=citySurface(int(mat.y+.5),n,ray,emission,glass);
            } else if(mat.x<4.7){
                // Pigments for lime render, Istrian stone, iron, painted timber and fired clay.
                const vec3 tint[46]=vec3[46](
                    vec3(.46,.61,.62),vec3(1.,.94,.844),vec3(.905,.774,.651),
                    vec3(.54,.495,.435),vec3(.71,.326,.19),vec3(.315,.447,.398),
                    vec3(.387,.238,.116),vec3(.094,.09,.104),vec3(.105,.218,.18),
                    vec3(.316,.148,.076),vec3(.536,.316,.19),vec3(.825,.565,.161),
                    vec3(.927,.102,.045),vec3(.209,.322,.113),vec3(.723,.273,.129),
                    vec3(.127,.083,.051),vec3(1.,.886,.777),vec3(.947,.636,.349),
                    vec3(.853,.399,.292),vec3(.948,.649,.559),vec3(.112,.387,.423),
                    vec3(.635,.102,.081),vec3(.968,.659,.115),
                    vec3(.847,.604,.384),vec3(1.,.953,.851),vec3(.651,.467,.376),
                    vec3(.522,.776,.776),vec3(.294,.161,.149),vec3(.843,.251,.161),
                    vec3(.984,.710,.231),vec3(.514,.643,.322),vec3(.157,.341,.267),
                    vec3(.741,.349,.192),vec3(.506,.325,.263),vec3(.216,.204,.333),
                    vec3(1.,.898,.604),vec3(.263,.686,.675),vec3(.89,.529,.149),
                    vec3(.745,.274,.125),vec3(1.,.78,.306),vec3(1.,.894,.746),vec3(.834,.735,.632),
                    vec3(.89,.529,.149),vec3(.745,.274,.125),vec3(1.,.78,.306),
                    vec3(.599,.604,.619));
                int part=clamp(int(mat.y+.5),0,45);
                bool leaf=mat.y>41.5 && mat.y<44.5;
                if(leaf && clippedLeaf(uv.xy)) discard;
                albedo=tint[part];
                if(leaf) {
                    float vein=abs(fract((uv.y-.185*uv.x)*6.)-.5);
                    albedo*=.79+.31*uv.y+.16*uv.x+.13*(1.-smoothstep(.012,.067,vein));
                    albedo+=vec3(.149,.076,.021)*(1.-smoothstep(.015,.054,uv.x));
                }
                if(part==35) emission=vec3(1.,.695,.261)*(.83-.45*climate.y);
                vec2 st=uv.xy;
                bool plaster=part>=16 && part<=19;
                bool paving=part==41;
                if(!gl_FrontFacing) n=-n;
                // Coordinates for cut pieces travel with the object. For
                // continuous stonework align courses across adjacent sections.
                if(paving) st=abs(n.y)>.6 ? pos.xz : vec2(pos.x+pos.z,pos.y);
                if(part==2||part==3) st=vec2(pos.x+pos.z,pos.y);
                float footprint=length(fwidth(st));
                float detail=1.-smoothstep(.011,.054,footprint);
                float wash=layer(st*1.23);
                float fleck=(noise(st*43.)-.5)*(1.-smoothstep(.007,.029,footprint));
                float relief=0.;
                // Abrasion breaks through high ridges first but leaves
                // occluded joints intact. mat.z also carries a canoe flag.
                float pocket=clamp(mat.z-step(.5,mat.z),0.,.44);
                float crown=smoothstep(.008,.147,1.-abs(dot(face,n)));
                float wear=crown*detail*(1.-2.*pocket)*smoothstep(.17,.64,wash+.34*fleck);
                albedo*=.939+.122*wash+.073*fleck;
                if(mat.y>74.5 && mat.y<80.5) {
                    albedo=cabinWood(st,int(mat.y+.5)-75,wash,detail,relief);
                } else if(part==2 || part==3 || plaster || paving) {
                    vec2 cell=paving ? vec2(.82,.61) : vec2(.94,.432);
                    vec2 slab=st/cell;
                    float fit=1.-smoothstep(.032,.29,length(fwidth(slab)));
                    float chip=(noise(st*27.)-.5)*detail;
                    slab+=vec2(chip,noise(st.yx*31.)-.5)*.006*detail;
                    slab.x+=.5*mod(floor(slab.y),2.);
                    vec2 edge=fract(slab);
                    vec2 seam=min(edge,1.-edge)*cell;
                    // A small round-over where two cut edges meet. The
                    // mortar width stays in metres even on rectangular slabs.
                    vec2 corner=max(vec2(.017)-seam,0.);
                    float radius=max(min(seam.x,seam.y),.017)-length(corner)+.004*chip;
                    float aa=min(.026,.45*footprint);
                    float grout=(1.-smoothstep(.002-aa,.009+aa,radius))*.009/(.009+.6*aa);
                    float bevel=1.-smoothstep(.003-aa,.024+aa,radius);
                    float rim=bevel*(1.-grout);
                    float pigment=noise(floor(slab)*1.42)-.5;
                    float chalk=layer(st*6.7);
                    float strength=plaster ? .14+.24*smoothstep(.53,.79,wash) : 1.;
                    albedo*=1.+fit*strength*(.158*pigment+(.11+.08*chip)*rim-.39*grout);
                    albedo*=1.+(.105+.052*detail)*(chalk-.5);
                    relief=.0014*(chalk-.5)*detail;
                    // An analytic bevel keeps the narrow side of a flagstone
                    // continuous even when only one pixel falls on the joint.
                    if(paving && abs(n.y)>.6){
                        vec2 side=sign(edge-.5)*max(vec2(.024)-seam,0.);
                        side*=inversesqrt(max(.000001,dot(side,side)));
                        n=normalize(n+vec3(side.x,0.,side.y)*(.32*fit*rim));
                    }else relief-=.0039*fit*strength*(.57*grout+.43*bevel);
                    coatVariation=fit*strength*(.045*rim-.112*grout);
                    if(paving) {
                        albedo+=vec3(.042,.012,-.021)*pigment;
                        float veins=noise(st*vec2(4.,26.)+3.1*wash);
                        albedo*=.947+.102*veins;
                    }
                    if(plaster) {
                        float lime=smoothstep(.543,.81,wash+.17*(chalk-.5)+.13*chip);
                        float run=layer(st*vec2(3.3,.53));
                        albedo=mix(albedo,vec3(.93,.788,.608),.32*lime);
                        albedo*=1.-.158*smoothstep(.5,.81,run+.1*chip);
                        // Ragged islands of worn lime expose clay in bond
                        // near the waterline. Large trowel strokes survive
                        // at distances where the pores have filtered away.
                        float base=1.-smoothstep(.75,3.3,eyeHeight+pos.y-eye.y);
                        float strokes=noise(st*vec2(1.77,6.)+.51*wash);
                        float wear=wash*.39+chalk*.23+strokes*.09+run*.29+.185*base;
                        float worn=smoothstep(.762,.81,wear+.038*chip);
                        vec2 bricks=st/vec2(.34,.141);
                        bricks.x+=.5*mod(floor(bricks.y),2.);
                        vec2 mortar=abs(fract(bricks)-.5);
                        float joint=smoothstep(.415,.493,max(mortar.x,mortar.y))*fit;
                        float hue=noise(floor(bricks)*1.57);
                        vec3 clay=mix(vec3(.625,.306,.204),vec3(.882,.546,.364),hue);
                        clay=mix(clay,vec3(.89,.718,.57),joint*.64);
                        albedo*=1.+(strokes-.5)*.081-.07*smoothstep(.685,.8,wear);
                        albedo=mix(albedo,clay,worn*(.48+.52*fit));
                        relief+=detail*(.0017*(lime+.37*fleck)-.005*worn*(1.+joint));
                    }
                } else if(upholstery(part)) {
                    clothFinish(st,detail,albedo,relief);
                    albedo*=1.+.067*wear;
                } else if(hardware(part)) {
                    burnishedMetal(st,part,wash,detail,wear,albedo,relief);
                } else if(part==4 || part==1 || part==24 || part==32 || part==12 || part==31) {
                    // Kiln colour, chalk, small inclusions in the glaze.
                    float pin=smoothstep(.724,.905,noise(st*136.))*(1.-smoothstep(.002,.009,footprint));
                    bool enamel=part==12 || part==24 || part==31;
                    albedo*=1.+vec3(.11,.16,.21)*(wash-.5)-(enamel?.060:.112)*pin;
                    albedo=mix(albedo,vec3(.983,.838,.625),wear*(enamel?.066:.125));
                    coatVariation=enamel?.052*wash-.103*pin:.018*wear;
                    relief=detail*(enamel ? .00014*fleck-.00017*pin : .00053*fleck-.00072*pin);
                } else if(part==14){
                    vec2 courses=st*vec2(6.3,3.6);
                    float ribs=.5+.5*cos(courses.x*6.2832);
                    float fit=1.-smoothstep(.19,.77,length(fwidth(courses)));
                    float lip=fract(courses.y);
                    float fired=noise(floor(courses));
                    float tile=.73+.27*ribs+.21*fired-.21*exp(-12.*lip)+.064*smoothstep(.86,.99,lip);
                    albedo*=mix(.95,tile,fit);
                    albedo+=vec3(.061,.026,.008)*fit*(fired-.5);
                    relief=(.018*(ribs-.5)+.005*lip+.0012*fleck)*fit;
                } else if(joinery(part)) {
                    cabinetWood(st,part,wash,detail,albedo,relief);
                    vec3 heart=part==8 ? vec3(.607,.393,.202) : vec3(.836,.557,.301);
                    albedo=mix(albedo,heart,.116*wear);
                    coatVariation+=.095*wear;
                }
                n=reliefNormal(n,relief);
            }else if(mat.x<5.) {
                albedo=weatheredTimber(uv.xy,mat.y,n);
                if(mat.y>1.5 && mat.y<2.5) {
                    // End grain is denser and takes more stain than the
                    // adjacent boards. Checks follow the radial fibres.
                    vec2 cut=uv.xy+vec2(.061,.112);
                    float pixel=length(fwidth(cut));
                    float across=length(cut);
                    float detail=1.-smoothstep(.001,.006,pixel);
                    float check=abs(dot(cut,vec2(.37,.93)))+.00083*noise(cut*71.);
                    float split=(1.-smoothstep(.00026,.0017+pixel,check))*smoothstep(.019,.109,across);
                    albedo*=1.-detail*(.049+.299*split);
                    coatVariation=-.055;
                }
            }else albedo=vec3(fract(mat.x),mat.yz);
            if(mat.x>=6.&&mat.x<7.){
                vec2 footprint=fwidth(uv.xy);
                float brushed=(noise(uv.xy*vec2(76.,380.))-.5)*(1.-smoothstep(.001,.005,footprint.y));
                float tarnish=layer(uv.xy*vec2(19.,8.));
                albedo=mix(albedo,vec3(.142,.271,.253),.22*smoothstep(.57,.81,tarnish));
                float patina=layer(uv.xy*vec2(15.,23.));
                albedo*=.949+.12*brushed+.105*patina;
                if(uv.y>.18&&uv.y<.455){
                    float rib=cos(uv.x*75.398)*(1.-smoothstep(.01,.042,footprint.x));
                    albedo*=.946+.075*rib;
                }
                n=reliefNormal(n,.00013*brushed+.00034*patina*(1.-smoothstep(.01,.04,length(footprint))));
            }
            if(mat.x>=7.&&mat.x<8.){
                float edge=abs(uv.y-.774)*11.9;
                float flute=.93+.058*cos(uv.x*150.796);
                float pane=pow(abs(dot(n,ray)),3.);
                float reflectance=pow(1.-abs(dot(n,ray)),3.);
                flute*=.79+.23*pane+.08*reflectance;
                albedo=mix(albedo,vec3(1.,.974,.901),.69*(1.-edge*edge));
                float core=pow(max(0.,1.-edge*edge),5.)*.29;
                color=vec4(albedo*flute*(1.-.32*pow(edge,4.))+core*vec3(1.,.954,.79)+.08*reflectance,1.);
                return;
            }
            if(mat.x>=9.){
                // TV trim, glass, controls, case, then table shell, cap and inlay.
                if(mat.y>5.5){
                    float fresnel=1.-clamp(abs(dot(ray,n)),0.,1.);
                    albedo=mix(vec3(.60,.33,.116),vec3(1.,.825,.51),.16+.80*fresnel*fresnel);
                }else if(mat.y>4.5){
                    float topRelief=0.;
                    vec2 wood=uv.xz*vec2(1.4,2.4)+vec2(4.,8.);
                    albedo=vec3(.67,.475,.328);
                    cabinetWood(wood,6,noise(wood*1.76),1.,albedo,topRelief);
                    albedo*=vec3(.83,.69,.58)*(.80+.20*smoothstep(.32,.405,uv.y));
                    n=reliefNormal(n,topRelief);
                }else if(mat.y>3.5){
                    float frost=noise(uv.xy*148.+uv.z*87.)-.5;
                    float mould=sin(126.*uv.y)*(1.-smoothstep(.006,.02,fwidth(uv.y)));
                    albedo=vec3(.95,.46,.204)*(.965+.024*mould+.07*frost);
                }else if(mat.y>.5 && mat.y<1.5){
                    vec3 picture=texture(screenFrames,vec3(uv.xy,float(screenFrame))).rgb;
                    float tube=dot(uv.xy-.5,uv.xy-.5);
                    picture*=1.04-.47*tube;
                    // A soft, rounded shadow where the CRT meets its bezel.
                    vec2 gap=min(uv.xy,1.-uv.xy);
                    picture*=.66+.34*smoothstep(.002,.037,min(gap.x,gap.y));
                    float scan=.5+.5*cos(uv.y*6.28318*168.);
                    picture*=1.-.055*scan*(1.-smoothstep(.002,.006,fwidth(uv.y)));
                    float rim=pow(1.-abs(dot(ray,n)),3.);
                    float glancing=exp(-45.*abs(uv.y-.71-.15*uv.x));
                    vec3 glass=.085*glancing*vec3(.61,.72,.82)*climate.x+vec3(.12,.18,.25)*(.12+rim+.27*smoothstep(.36,.79,reflect(ray,n).y));
                    color=vec4(mix(vec3(.014,.018,.022),picture*1.07,mat.z)+glass,1.);
                    return;
                }else{
                    vec3 pigment=texture(cabinetTex,uv.xy).rgb;
                    bool casing=mat.y>2.5;
                    bool dial=mat.y>1.5 && !casing;
                    if(casing){
                        float grainLine=smoothstep(.01,.24,pigment.r-pigment.b);
                        vec3 oak=vec3(.35,.17,.083)+pigment*vec3(1.18,1.08,.9);
                        vec2 fiber=uv.xy*vec2(23.,206.);
                        float grain=(layer(fiber+.65*noise(uv.xy*12.))-.5)
                                    *(1.-smoothstep(.24,1.1,fwidth(fiber.y)));
                        oak*=1.+.171*grain;
                        n=reliefNormal(n,.00043*grain*grainLine);
                        albedo=mix(vec3(.105,.10,.118)+pigment*.81,oak,grainLine);
                    }else if(dial){
                        albedo=vec3(.28,.234,.187)+pigment*vec3(.88,.8,.68);
                    }else {
                        albedo=vec3(.079,.075,.089)+pigment*1.16;
                        // Recessed speaker grille below the two selector dials.
                        if (uv.z>0.) {
                            vec2 dots=uv.xy*vec2(236.,205.);
                            dots.x+=.5*mod(floor(dots.y),2.);
                            float hole=1.-smoothstep(.21,.32,length(fract(dots)-.5));
                            albedo*=1.-.67*hole*(1.-smoothstep(.26,.64,fwidth(dots.y)));
                        }
                    }
                    if(!casing) emission=screenLight*mat.z*.115;
                }
            }else if(mat.x>=8.){
                // Gold slip, a scalloped shoulder and a wash of cream under
                // the lip. The pattern follows the vessel as it is rotated.
                float y=uv.y;
                float theta=atan(uv.z,uv.x+.000001);
                float wheel=noise(vec2(y*77.,uv.x*3.));
                float w=max(.001,min(.032,fwidth(y)));
                vec3 cream=vec3(.979,.917,.748);
                vec3 gold=vec3(.988,.696,.266);
                albedo*=.72+.38*smoothstep(-.37,.148,y)+.087*wheel;
                albedo=mix(albedo,cream,smoothstep(.22-w,.22+w,y));
                float arc=.035+.040*cos(14.*theta);
                float scallop=1.-smoothstep(.004,.009+w,abs(y-arc));
                float lozenge=abs(y-.046)+.078*(1.+cos(14.*theta));
                float dotMark=1.-smoothstep(.011,.018+w,lozenge);
                float detail=1.-smoothstep(.012,.045,w);
                albedo=mix(albedo,cream,detail*max(scallop,dotMark));
                float line=min(abs(y-.119),abs(y+.077));
                float trim=1.-smoothstep(.004,.009+w,line);
                trim=max(trim,1.-smoothstep(.009,.014+w,abs(y+.446)));
                trim=max(trim,smoothstep(.45-w,.45+w,y));
                albedo=mix(albedo,gold,trim);
                float slip=layer(uv.xz*18.+y*3.);
                float pits=noise(vec2(theta*38.,y*236.));
                float turn=sin(y*323.+slip*.92)*(1.-smoothstep(.002,.012,w));
                albedo*=(.954+.081*slip+.017*turn+.031*wheel)*
                    (1.-.19*detail*smoothstep(.86,.93,pits));
                // Lip shadows and a dark, recessed interior.
                if(y>.025&&y<.49&&length(uv.xz)<.18&&dot(n,ray)>0.)
                    albedo*=.57;
                albedo*=1.-.19*(1.-smoothstep(.0,.017,abs(y-.424)));
                albedo*=.87+.13*smoothstep(-.486,-.36,y);
                n=reliefNormal(n,.00079*detail*(turn*.17+trim+.42*scallop));
                albedo+=vec3(.072,.048,.012)*trim*smoothstep(.21,.72,dot(reflect(ray,n),sun));
            }
            if(dot(n,ray)>0.)n=-n;
        }else if(mat.y<1.5){
            albedo=concrete(d,n);
        }else if(mat.y<3.5){
            vec2 p=uv.xy*mat.z*.5;
            if(uv.z<.5)p=p.yx;
            float detail=1.-smoothstep(.002,.014,length(fwidth(p)));
            float cut=layer(p*vec2(1.6,3.5));
            float vein=layer(p*vec2(1.82,18.)+cut*1.52);
            albedo=mix(vec3(.712,.559,.407),vec3(.992,.919,.778),vein);
            float beds=smoothstep(.31,.73,noise(p*vec2(2.4,29.)+vein));
            float voids=smoothstep(.728,.917,noise(p*vec2(52.,196.))+.13*(beds-.5))*detail;
            albedo-=.165*voids+.074*beds;
            n=reliefNormal(n,.0011*detail*(vein-beds)-.00076*voids);
            if(mat.y>2.5)albedo*=vec3(.68,.715,.737);
        }else if(mat.y>11.5){
            float carved;
            albedo=architecture(uv,mat.y,carved);
            n=reliefNormal(n,carved);
        }else if(mat.y>9.5){
            vec2 tile=(uv.xy+1.)*mat.z*2.;
            float aa=clamp(.54*length(fwidth(tile)),.0001,.12);
            vec2 seam=abs(fract(tile+.5)-.5);
            float joint=min(seam.x,seam.y);
            float fit=1.-smoothstep(.032,.116,aa);
            float border=mix(.936,smoothstep(.009-aa,.022+aa,joint),fit);
            float roll=smoothstep(.009-aa,.047+aa,joint);
            float glaze=layer(tile*2.7);
            n=reliefNormal(n,fit*(.0036*roll+.00061*glaze));
            coatVariation=fit*(.041*glaze-.53*(1.-border));
            vec3 tint=mat.y<10.5?tileColor:vec3(.18,.47,.495);
            vec3 firing=buildHash(floor(tile));
            tint*=.94+.09*firing.x+.082*(glaze-.5);
            vec3 grout=vec3(.531,.548,.56)+.066*glaze;
            albedo=mix(grout,tint+.043+.071*(1.-roll)*fit,border);
        }else{
            vec2 st=(uv.xy+1.)*(.5*mat.z);
            float lane=st.x*6.;
            vec3 seed=buildHash(vec2(floor(lane),43.));
            vec2 board=st.yx+seed.xy*5.;
            float width=fwidth(st.x);
            float detail=1.-smoothstep(.004,.023,width);
            float aa=min(.014,.53*width);
            float joint=abs(fract(lane+.5)-.5)/6.;
            float seam=(1.-smoothstep(.00072-aa,.0026+aa,joint))*.0026/(.0026+.48*aa);
            float roll=1.-smoothstep(.001-aa,.0058+aa,joint);
            albedo=coating.a>0.?coating.rgb:vec3(.689,.434,.249);
            float relief;
            cabinetWood(board,6,noise(board*1.76),detail,albedo,relief);
            albedo*=1.+.139*(seed.z-.5)+.053*detail*roll-.439*seam;
            n=reliefNormal(n,relief-.0026*roll*detail);
            if(mat.y>4.5&&coating.a==0.)albedo*=vec3(.51,.474,.419);
        }
    }

    if(city && coating.a>0. && mat.z>1.5){
        // The interpolated copy of the paint carries baked shade and dust.
        albedo=erosion.bgr;
        if(abs(mat.y-68.)<.5){
            // Sewn flutes across the seat inserts, up the back and along
            // the cushion. Fade them out before they can alias.
            float along=(uv.y>.835 ? uv.y : uv.z)/.0604;
            float pixel=fwidth(along);
            float groove=1.-smoothstep(.0,.17+pixel,.5-abs(fract(along)-.5));
            float seam=groove*(1.-smoothstep(.25,.7,pixel));
            albedo*=(1.-.46*seam)*(.95+.10*(1.-abs(2.*fract(along)-1.)));
        }
    }
    else if(coating.a>0.&&!(mat.x>2.5&&mat.x<3.5&&mat.y>3.5&&mat.y<5.5))albedo=mix(albedo,coating.rgb*(.44+.83*dot(albedo,vec3(.28,.56,.16))),.91);
    // Imported coats carry the original painted UVs. Tangent frames are
    // reconstructed from deformed positions so highlights follow the skin.
    bool swimmer=mat.x>=5. && mat.x<6. && uv.z< -29.5;
    bool pelt=mat.x>=5. && mat.x<6. && uv.z< -9.5 && !swimmer;
    if(swimmer){
        float fishLayer=floor(-uv.z-29.5);
        albedo*=texture(fishMaps,vec3(uv.xy,fishLayer)).rgb;
        // The upper atlas island runs from snout to tail. Scallop the
        // trailing edge of each scale and let the flank catch skylight.
        // The eye, webbed fins and smooth-skinned ray have separate UVs.
        vec2 scaleUV=(uv.xy-vec2(.016,.349))/vec2(.968,.284);
        vec2 rows=scaleUV*vec2(50.,fishLayer<3.5?7.:12.);
        vec2 footprint=fwidth(rows);
        float fit=1.-smoothstep(.21,.71,max(footprint.x,footprint.y));
        float side=smoothstep(.22,.33,scaleUV.x)*(1.-smoothstep(.65,.87,scaleUV.x));
        side*=1.-smoothstep(.47,.96,abs(scaleUV.y));
        if (fishLayer<8.5 && fit*side>.001){
            rows.y+=1.75*scaleUV.x-.76*sin(6.*scaleUV.x);
            vec2 cell=fract(rows+vec2(.5*mod(floor(rows.y),2.),0.))-.5;
            float arc=cell.x+.96*cell.y*cell.y;
            float seam=smoothstep(.18,.38,arc)*(1.-smoothstep(.38,.52,arc));
            float ridge=smoothstep(-.15,.11,arc)*(1.-smoothstep(.11,.30,arc));
            albedo*=1.+fit*side*(.145*ridge-.172*seam);
            albedo+=vec3(.027,.05,.073)*ridge*fit*side*clamp(1.+dot(n,ray),0.,1.);
        }
    }else if(pelt && uv.z< -25.5){
        // Keep the source coat's landmarks. Group the photographic fibres
        // into soft pigment masses, then break their edges with angled locks.
        vec3 paint=texture(coatMaps,vec3(uv.xy,32.),1.45).rgb;
        float value=dot(paint,vec3(.27,.58,.15));
        vec3 bind=(erosion-vec3(.5,0.,.5))*vec3(.20,.25,.50);
        bind.x=abs(bind.x);
        float ear=smoothstep(.132,.169,bind.y)*smoothstep(.110,.140,bind.z);
        vec2 flank=vec2(bind.z+.37*bind.y,bind.y+.48*bind.x-.37*bind.z);
        vec2 brush=mix(flank,vec2(bind.y,bind.x+.33*bind.z),ear);
        float broad=noise(brush*vec2(43.,114.))-.5;
        vec2 strokes=brush*vec2(83.,279.)+broad*vec2(.56,1.32);
        vec2 fp=fwidth(strokes);
        float fade=1.-smoothstep(.4,1.4,max(fp.x,fp.y));
        float lock=smoothstep(.38,.62,noise(strokes))-.5;
        float fleck=(.127*broad+.077*lock)*fade;
        float winter=smoothstep(.64,.93,albedo.b);
        float tone=mix(.39+value*1.06,.69+.46*value,winter)+fleck;
        vec3 fur=albedo*tone*mix(vec3(1.084,.984,.925),vec3(1.),winter);
        // Glaze the flank, line the eye, and tip the ears in dark umber.
        vec2 eyeUV=(bind.yz-vec2(.095,.202))/vec2(.015,.019);
        float rim=1.-smoothstep(.68,1.17,length(eyeUV)+fleck);
        float tips=ear*smoothstep(.216,.242,bind.y+fleck*.081);
        fur*=mix(vec3(1.),vec3(.38,.32,.34),max(tips,rim));
        float blaze=(1.-smoothstep(.004,.011,bind.x+.03*fleck))
                    *smoothstep(.203,.228,bind.z)*(1.-smoothstep(.09,.12,bind.y));
        float cream=max(smoothstep(.545,.761,value+fleck),1.-smoothstep(.008,.028,bind.y+.085*fleck));
        cream=max(cream,blaze*.84*smoothstep(.29,.55,value));
        vec3 white=mix(vec3(1.,.921,.756),vec3(.984,.99,1.),winter);
        fur=mix(fur,white*(.56+.45*value+fleck),cream*.88*(1.-.96*tips));
        // The belly blocks skylight on the inner sides of both folded legs.
        // The long rear feet sit farther from the centreline than the front.
        float inner=mix(.054,.030,smoothstep(-.016,.024,bind.z))-bind.x;
        float shelter=smoothstep(-.014,.014,inner)*(1.-smoothstep(.029,.079,bind.y))
                      *(1.-smoothstep(.096,.156,bind.z));
        fur*=mix(vec3(1.),vec3(.64,.68,.75),shelter);
        float pink=ear*smoothstep(.034,.17,paint.r-paint.g);
        fur=mix(fur,vec3(.68,.358,.29)*(.34+1.1*value),pink);
        float nose=smoothstep(.225,.233,bind.z)*(1.-smoothstep(.23,.43,value));
        albedo=mix(fur,vec3(.229,.099,.086),nose);
        // The two eye islands share the same iris in the supplied atlas.
        vec2 iris=(uv.xy-vec2(.260,.814))/.0357;
        if(dot(iris,iris)<1.08 && bind.z>.187){
            float highlight=1.-smoothstep(.08,.23,length(iris-vec2(.225,.21)));
            albedo=vec3(.036,.021,.026)+paint*vec3(1.33,1.10,.87)+vec3(.95,.94,.84)*highlight;
        }
    }else if(pelt){
        float layerIndex=2.*floor(-uv.z-9.5);
        vec3 paint=texture(coatMaps,vec3(uv.xy,layerIndex)).rgb;
        // Restore the doe's warm guard hairs where the baked source had
        // blue lighting and sharp overlapping patches across the withers.
        float withers=abs(layerIndex-10.)<.5 ? smoothstep(-.092,.019,paint.b-paint.r)
                       *smoothstep(.067,.195,paint.b) : 0.;
        paint=mix(paint,vec3(.497,.35,.248)*(.49+.81*paint.g),withers);
        vec3 tint=albedo/(.23+dot(albedo,vec3(.27,.53,.20)));
        vec3 warm=vec3(1.09,1.026,.957);
        float mask=smoothstep(.05,.42,paint.r)*(1.-smoothstep(.58,.93,paint.b));
        paint=mix(paint,paint*mix(warm,.53+1.04*tint,.68),mask*.47);
        float value=dot(paint,vec3(.27,.58,.15));
        albedo=clamp(mix(vec3(value),paint,1.105)*1.025+.012,.0,.94);
        // Lay tapered, broken locks along the flanks. The two displaced
        // bands in bind space stay in register through the run cycle.
        vec3 coatAt=vec3(abs(erosion.x-.5),erosion.y,erosion.z);
        vec2 brush=vec2(coatAt.z*3.12+.44*coatAt.y,coatAt.y+.64*coatAt.x);
        // Turn the coat down around the shoulder toward the elbow.
        float scapula=smoothstep(.44,.61,coatAt.z)*(1.-smoothstep(.72,.84,coatAt.z));
        brush.y-=scapula*(.12-.074*coatAt.y);
        float flank=smoothstep(.048,.148,coatAt.x)*(1.-smoothstep(.74,.87,coatAt.z));
        // Interrupt the flow with short crossing bunches. The mask is
        // shared with the fine fibre layer to keep both at the same roots.
        float undercoat=noise(brush*vec2(8.8,9.5));
        float lock=noise(brush*vec2(19.,26.)+undercoat*1.14);
        float blade=smoothstep(.41,.54,lock)-.46;
        float lip=smoothstep(.61,.74,lock)*(1.-smoothstep(.74,.81,lock));
        // Longer, coarser guard hairs on bears, wolves and foxes. A doe
        // or a cougar has a smoother coat with much less separation.
        float shag=layerIndex<3. || abs(layerIndex-6.)<.5 ||
                   (layerIndex>11.5 && layerIndex<16.5) || layerIndex>27.5 ? 1. : .37;
        float mark=(.082*blade+.077*(undercoat-.5)+.039*lip)*flank*shag;
        vec2 brushPixel=fwidth(brush);
        float lockFit=1.-smoothstep(.27,.92,max(brushPixel.x*19.,brushPixel.y*26.));
        // Species-specific guard hairs and markings track the bind pose.
        float tip=coatAt.z+.019*lockFit*(lock-.5);
        if(layerIndex<.5){
            // The original baked shoulder map has long horizontal streaks.
            // Recover a quieter base tone before laying silver guard hairs.
            float back=(1.-smoothstep(.59,.65,coatAt.z))*smoothstep(.23,.48,coatAt.y);
            vec3 base=vec3(.377,.270,.20)*(.64+.74*coatAt.y);
            albedo=mix(albedo,base,.42*back);
            float silver=back*smoothstep(.51,.83,coatAt.y+.073*blade*lockFit);
            albedo+=silver*vec3(.071,.063,.052)*(.66+.45*blade*lockFit);
        }else if(layerIndex<2.5){
            albedo*=1.-.29*(1.-smoothstep(.27,.305,tip));
            float silver=smoothstep(.37,.69,coatAt.y)*(1.-smoothstep(.61,.69,coatAt.z));
            albedo=mix(albedo,albedo*vec3(.80,.88,.95),silver*(.74-.53*blade*lockFit));
        }else if(layerIndex<4.5){
            albedo*=1.-.55*(1.-smoothstep(.23,.26,tip));
        }else if(layerIndex<6.5){
            float brushTip=1.-smoothstep(.327,.368,tip+.009*coatAt.y);
            albedo=mix(albedo,vec3(.867,.782,.661)*(.9+.14*undercoat),brushTip*.91);
        }else if(layerIndex<8.5){
            albedo=mix(vec3(value),albedo,.86)*vec3(.89,.90,.98);
            float plume=(1.-smoothstep(.34,.435,coatAt.z))*smoothstep(.18,.55,coatAt.y);
            albedo+=vec3(.132,.087,.039)*plume*(.61+.67*blade*lockFit);
        }else if(layerIndex<10.5){
            float bib=smoothstep(.582,.618,coatAt.z)*(1.-smoothstep(.67,.78,coatAt.y));
            albedo=mix(albedo,vec3(.695,.55,.392),bib*.54);
            float scruff=smoothstep(.462,.54,coatAt.z)*(1.-smoothstep(.597,.618,coatAt.z));
            scruff*=smoothstep(.49,.567,coatAt.y)*(1.-smoothstep(.69,.745,coatAt.y));
            vec3 neck=vec3(.433,.289,.194)*(.94+.14*undercoat);
            albedo=mix(albedo,neck,.92*scruff);
            withers=max(withers,scruff);
        }else if(layerIndex<12.5 || layerIndex>29.5){
            // Pearl guard hairs on the fox and warmer ivory on the bear.
            vec3 frost=layerIndex<12.5 ? vec3(.86,.925,.981) : vec3(.991,.908,.793);
            float shoulder=smoothstep(.42,.79,coatAt.y+.037*blade*lockFit);
            albedo=mix(albedo,frost*(.78+.155*shoulder+.065*undercoat),smoothstep(.18,.79,value)*.58);
        }else if(layerIndex<14.5){
            // Pale socks and a richer saddle, preserving the rack.
            float socks=1.-smoothstep(.182,.315,coatAt.y);
            albedo=mix(albedo,vec3(.36,.251,.185)*(.85+.21*undercoat),socks*.42);
            albedo*=vec3(1.078,.98,.92);
        }else if(layerIndex<16.5){
            albedo*=vec3(1.104,.998,.906)*(1.-.117*(1.-smoothstep(.28,.58,coatAt.y)));
        }else if(layerIndex<18.5){
            float bib=(1.-smoothstep(.385,.492,coatAt.y))*(1.-smoothstep(.62,.715,coatAt.z));
            albedo+=vec3(.118,.12,.122)*bib;
        }else if(layerIndex<20.5){
            float mane=smoothstep(.61,.84,coatAt.y+.061*blade*lockFit);
            albedo+=vec3(.086,.063,.036)*mane*flank;
        }else if(layerIndex<22.5){
            // Continue the zebra's facial striping across the unpainted
            // barrel and hocks, filtering tightly spaced lines at distance.
            float z=(coatAt.z-.5)*3.067;
            float y=coatAt.y;
            float saddle=smoothstep(-.34,.11,z);
            float rib=.023*sin(7.*y+3.4*z)+.016*saddle*sin(13.*z+6.*y);
            float croup=.096*sin(y*4.64-.77)+.037*coatAt.x;
            float stripe=(z+mix(croup,rib,saddle))*112.+1.46*undercoat;
            float legStripe=(y+.08*z+.036*coatAt.x)*144.+1.24*undercoat;
            float wide=mix(.12,.87,smoothstep(.014,.44,fwidth(stripe)));
            float body=mix(.51,smoothstep(-wide,wide,sin(stripe)),1.-smoothstep(.91,3.9,fwidth(stripe)));
            float legs=mix(.55,smoothstep(-.41,.41,sin(legStripe)),1.-smoothstep(.84,3.4,fwidth(legStripe)));
            float ink=mix(legs,body,smoothstep(.271,.41,y));
            vec3 bands=mix(vec3(.13,.114,.122),vec3(.82,.798,.735),ink)*(.94+.096*undercoat);
            float coverage=smoothstep(-.471,-.389,z)*(1.-smoothstep(.61,.741,y))*smoothstep(.066,.127,y);
            albedo=mix(albedo,bands,coverage);
        }else if(layerIndex<26.5){
            // Sharpen the cats' rosettes and tear marks while retaining the
            // pale underside of each muzzle.
            albedo=max(vec3(.034),(albedo-.31)*1.225+.31);
            if(layerIndex<24.5) albedo*=vec3(1.086,.995,.916);
        }else{
            albedo*=vec3(1.026,.924,.841);
        }
        albedo*=1.+mark*vec3(.84,1.,1.16)*lockFit;
        albedo+=vec3(.026,.015,.005)*smoothstep(.39,.86,coatAt.y)*flank;
        // Two tapered levels in rest space keep the fur from swimming
        // when the hindquarters flex. Suppress fibres on paws, eyes and nose.
        vec2 fibres=vec2(brush.x,brush.y+.018*undercoat+.012*lock)*vec2(62.,168.);
        vec2 texel=fwidth(fibres);
        float strandFit=1.-smoothstep(.19,.88,max(texel.x,texel.y));
        if(strandFit>.001){
            float strands=noise(fibres)-.5;
            float darkRoot=smoothstep(.17,.78,undercoat+.24*strands);
            float body=flank*smoothstep(.08,.42,coatAt.y);
            albedo*=1.+vec3(.89,.98,1.08)*body*strandFit*(.15+.18*shag)*strands*(.57+.65*darkRoot);
        }
        if(d<13.){
            vec3 dp1=dFdx(pos),dp2=dFdy(pos);
            vec2 st1=dFdx(uv.xy),st2=dFdy(uv.xy);
            vec3 a=cross(dp2,n),b=cross(n,dp1);
            vec3 tx=a*st1.x+b*st2.x,ty=a*st1.y+b*st2.y;
            float inv=inversesqrt(max(1.e-20,max(dot(tx,tx),dot(ty,ty))));
            vec3 relief=texture(coatMaps,vec3(uv.xy,layerIndex+1.)).rgb*2.-1.;
            float strength=layerIndex<.5?.34:.63;
            n=normalize(n+(tx*relief.x-ty*relief.y)*inv*strength*(1.-.89*withers)*(1.-smoothstep(5.,13.,d)));
        }
    }
    float nl=dot(n,sun);
    // Use geometric receiver normals on carved, painted and upholstered
    // surfaces. Fine grain in the shading normal must not shift the shadow.
    float light=visibility(mat.x<.5 || (mat.x>4.5 && mat.x<4.7) ? face : n);
    light*=1.-soilShadow;
    bool traveler=mat.x>=5. && mat.x<6.;
    if((thirdPerson!=0 || mobileCars!=0) && sun.y>.01){
        vec3 q=pos-localFoot-vec3(0.,.94,0.);
        vec3 p=vec3(dot(q,lightX),dot(q,lightY),-dot(q,sun));
        if(traveler && dot(q,q)<1.34){
            // The brim, straps and hood cast moving shadows on one another.
            // Bias by the geometric normal so folds don't shadow themselves.
            vec3 bias=vec3(dot(face,lightX),dot(face,lightY),-dot(face,sun));
            vec3 samplePos=p+(.0036*bias-vec3(0.,0.,.0021))*max(1.,mobileSpan*.68);
            vec3 at=.5+.5*samplePos/vec3(mobileSpan,mobileSpan,1100.);
            float shade=.45*pcf(travelerMap,at,.75/768.)+.55*pcf(travelerMap,at,1.8/768.);
            light*=mix(.15,1.,shade);
        }else if(!traveler && max(abs(p.x),abs(p.y))<mobileSpan-.02 && (mobileCars!=0 ? p.z>-18. : p.z>-.23) && p.z<26.){
            float bias=mobileCars!=0 ? .014+mobileSpan*.004 : .035;
            float width=mobileCars!=0 ? min(1.6,1.2/mobileSpan+.35+.13*abs(p.z)) : 1.2+.92*p.z;
            // Moving vehicles cast into a smaller shadow map. A depth
            // bias alone leaves diagonal stripes at grazing sun angles.
            vec3 offset=vec3(0.,0.,-bias);
            if(mobileCars!=0 && city && mat.z>1.5) {
                vec3 normal=vec3(dot(face,lightX),dot(face,lightY),-dot(face,sun));
                offset+=normal*(1.-max(0.,-normal.z))*mobileSpan*(2.6*width+1.)/384.;
            }
            vec3 at=.5+.5*(p+offset)/vec3(mobileSpan,mobileSpan,1100.);
            float shade=pcf(travelerMap,at,width/384.);
            float feather=smoothstep(mobileSpan*.87,mobileSpan,max(abs(p.x),abs(p.y)));
            light*=mix(1.,shade,(mobileCars!=0 ? .986 : .83)*(1.-feather)*(1.-smoothstep(15.,26.,p.z)));
        }
    }
    float canopy=coverAt(pos);
    bool road=city && mat.z<1.5 && (abs(mat.y-61.)<.5 || abs(mat.y-66.)<.5 || abs(mat.y-68.)<.5);
    float rain=weather.x*(1.-snowFraction)*(1.-smoothstep(.015,.41,snowCover));
    if(rain>.001){
        // Keep covered spaces dry, even when the viewer is standing in
        // rain. A nearby canopy still admits some diffuse skylight.
        rain*=1.-smoothstep(.25,.76,canopy);
        if(mat.x<.5 || road || (city && mat.z>1.5)) rain*=rainSkyAccess(pos);
        light*=1.-rain*(.53+.34*climate.y);
    }
    // Keep the light crossing a grove continuous with its open meadow.
    if(airless==0 && broadShadows!=0 && !city && (mat.x<.5 || vegetation)){
        if(mat.x<18.) light*=cloudLight();
        else if(stand>0.) light*=mix(1.,cloudLight(),stand);
    }else if(airless==0 && reliefWorld!=0 && !city && mat.x<.5 && d>24.){
        float openBand=layer(.0036*pos.xz+cloudSeed*167.+vec2(.004,.001)*phase);
        float keyLight=smoothstep(.26,.64,openBand);
        float oblique=1.-climate.y;
        light*=mix(1.,.67+.33*keyLight,smoothstep(24.,196.,d)*(.38+.62*oblique));
    }
    float wrap=smoothstep(-.08,.48,nl);
    float shade=clamp(.55+.45*n.y,0.,1.);
    vec3 ambient=mix(vec3(.218,.164,.223),vec3(.409,.409,.514),shade);
    vec3 diffuse=vec3(.935,.677,.414)*(.354*wrap+.654*max(nl,0.));
    vec3 rgb=ambient*albedo+vec3(.048,.035,.086)*shade+diffuse*albedo*light;
    vec3 midday=vec3(.058,.075,.109)*shade+albedo*(vec3(.43,.51,.61)*shade+vec3(.7,.65,.525)*light*max(nl,0.));
    // The blue sky stays bright on open, sun-facing plains at dusk.
    // Modulate the fill with surface orientation and shadow.
    float skyFill=max(0.,.62*n.y+.38*dot(n,sun));
    rgb+=skyFill*(1.-.61*light)*vec3(.136,.152,.148)*albedo;
    rgb=mix(rgb,midday,climate.y);
    // A cool, occluded sky and a small diffuse return from sunlit ground.
    // Keep the key light in canopy gaps and let nearby lamps light interiors.
    float cover=canopy*(1.-.66*light*wrap);
    vec3 bounced=mix(vec3(.119,.064,.042),vec3(.081,.097,.064),climate.y);
    rgb=rgb*(1.-vec3(.44,.4,.39)*cover)+albedo*bounced*(1.-shade)*(1.-.64*cover);
    if(mat.x<.5)rgb*=1.-.25*erosion.z*(1.-.71*light)*(1.-duneCover)*(1.-snowCover);
    vec3 nightFill=albedo*vec3(.16,.234,.35)*(.54+.46*shade)+.012;
    if(mat.x<.5 && duneCover>0.) {
        // The bright daytime sand pigment otherwise makes a luminous
        // patch around the camera where the relief pass fades out.
        float hollow=detailPass!=0 ? erosion.x : sandBounce.x;
        nightFill*=mix(vec3(1.),vec3(.78,.75,.77)*(1.-.23*hollow),duneCover);
    }
    rgb=mix(nightFill,rgb,climate.x);
    if(mat.x<.5 && radius>0. && uv.y<.39 && uv.x>27.){
        float skylight=smoothstep(27.,115.,uv.x)*(1.-smoothstep(.302,.414,uv.y));
        float rim=smoothstep(.38,.94,n.y)*smoothstep(.56,.85,albedo.b);
        float bounce=.56+.44*dot(n,normalize(vec3(-.65,.66,.38)));
        rgb+=climate.x*skylight*albedo*(vec3(.127,.215,.287)*bounce+vec3(.12,.12,.134)*rim)*(1.-.84*climate.y);
    }
    if(city){
        rgb=cityLight(n,ray,albedo,glass,light,cover,rain);
        if(mat.z>1.5 && sandAir>.001 && d<40.) {
            // The sky darkens the top coat. Sand bounce tints the rubber
            // and lower panels, with a thin dusty scuff along the sill.
            vec2 body=vec2(uv.z+.53*uv.x,uv.y);
            float grit=noise(body*vec2(16.,85.));
            float film=.12*grit+.21*layer(body*vec2(2.7,8.));
            float dust=1.-smoothstep(.24,.71,uv.y+.11-film);
            float weight=sandAir*climate.x*(1.-smoothstep(22.,40.,d))*(1.-weather.x);
            vec3 tan=vec3(.552,.378,.197)*(.29+.63*max(nl,0.)*light);
            vec3 coat=max(rgb*.906,rgb-.073);
            coat=mix(coat,tan,dust*(.21+film));
            coat+=.043*vec3(1.,.57,.24)*(1.-n.y)*(.37+.63*light)*smoothstep(.11,.59,uv.y);
            rgb=mix(rgb,coat,weight);
        }
    }else if(mat.x>4.5&&mat.x<4.7){
        float h=eyeHeight+pos.y-eye.y;
        rgb*=mix(vec3(.64,.69,.65),vec3(1.),smoothstep(.09,.7+.24*noise(pos.xz*3.),h));
        float rim=pow(1.-clamp(abs(dot(n,ray)),0.,1.),3.);
        float bright=light*max(0.,nl);
        vec3 bounce=albedo*vec3(.133,.075,.062)*(1.-.51*cover);
        // Retain the dark value of deep wood, metal and fabric in shade.
        // Reflect warm room colour under a roof, cool skylight outdoors.
        vec3 returnLight=mix(vec3(.036,.039,.064),vec3(.187,.127,.083)*sqrt(albedo),cover);
        rgb+=climate.x*returnLight*(1.-bright)*(.61+.39*shade);
        vec3 key=albedo*vec3(.134,.093,.046)*bright;
        rgb+=climate.x*(bounce+key+vec3(.075,.048,.034)*rim);
        if((mat.y>41.5 && mat.y<44.5) || (mat.y>36.5 && mat.y<39.5) || mat.y==13. || mat.y==30.){
            vec3 tint=mat.y>36.5 ? vec3(.97,.51,.23) : vec3(.62,.774,.29);
            float thin=.15+.29*light+max(0.,-nl)*(.12+.55*light);
            rgb+=albedo*tint*climate.x*thin;
        }
        if(mat.y==36.) {
            float ripples=noise(pos.xz*9.+phase*.7)*.63+noise(pos.xz*19.-phase)*.37;
            rgb+=climate.x*vec3(.34,.48,.49)*smoothstep(.59,.81,ripples);
        }
        int part=clamp(int(mat.y+.5),0,45);
        float cavity=clamp(mat.z-(mat.z>.5?1.:0.),0.,.44);
        rgb*=1.-vec3(.89,1.,1.06)*cavity*(1.-.61*bright);
        if(d<72.) {
            float bevel=smoothstep(.018,.24,1.-abs(dot(face,normalize(norm))));
            bool timber=mat.y>74.5 && mat.y<80.5;
            float metal=!timber && hardware(part)?1.:0.;
            float soft=upholstery(part)?1.:0.;
            float polish=timber ? (mat.y==77. ? .25 : .12) : metal>.5 ? (part==7?.48:.88) : joinery(part) ? .29 :
                         part==36 || part==24 || part==12 || part==31 ? .64 : part==41 ? .15 : .03;
            rgb+=finishLight(albedo,n,ray,light,cover,bevel,cavity,polish,soft,metal)
                     *(1.-smoothstep(35.,72.,d));
        }
        // Soft highlight shoulder leaves pale carved details legible in sun.
        vec3 excess=max(rgb-.805,vec3(0.));
        rgb=rgb-excess+excess/(1.+3.4*excess);
    }
    if(mat.x>4.7 && mat.x<5.) {
        rgb*=1.-mat.z*(1.-.64*light*max(nl,0.));
        rgb+=finishLight(albedo,n,ray,light,cover,0.,mat.z,mat.y>2.5?.51:.15,0.,mat.y>2.5?1.:0.);
    }else if(mat.x>2.5 && mat.x<3.5 && d<30.) {
        float seal=mat.y<3.5?.14 : mat.y<9.5?.245 : mat.y<11.5?.64:.16;
        rgb+=finishLight(albedo,n,ray,light,cover,0.,0.,seal,0.,0.)*(1.-smoothstep(15.,30.,d));
        rgb+=climate.x*cover*albedo*vec3(.148,.101,.075)*(.66+.34*n.y);
    }
    if(mat.x<.5 && duneCover>.01){
        // Soft diffuse light bouncing between dunes. Keep a pronounced
        // cool terminator on the lee side when the sun grazes the crest.
        float facingSun=max(nl,0.)*light;
        vec3 fill=vec3(.263,.313,.429)*(.66+.34*max(n.y,0.));
        float terminator=reliefWorld!=0 ? smoothstep(.014,.078,nl) : smoothstep(-.012,.17,nl);
        vec3 direct=vec3(.81,.794,.721)*(.232*terminator+.768*max(nl,0.))*light;
        vec3 sandLight=albedo*(fill+direct)+vec3(.046,.047,.067);
        if(reliefWorld!=0) {
            float hollow=detailPass!=0 ? erosion.x : sandBounce.x;
            vec2 dip=detailPass!=0 ? 2.*erosion.yz-1. : sandBounce.yz*.62/max(.05,hollow);
            float reflected=clamp(.17+.82*dot(sun,normalize(vec3(dip.x,.38,dip.y))),0.,1.);
            sandLight+=hollow*(vec3(.21,.095,.036)*reflected-.40*albedo*fill);
            float dusk=(1.-climate.y)*climate.x;
            sandLight*=mix(vec3(1.),vec3(1.12,.76,.56),dusk*smoothstep(.01,.25,facingSun));
        }
        sandLight+=.054*facingSun*pow(max(0.,dot(n,normalize(sun-ray))),7.);
        rgb=mix(rgb,sandLight,duneCover*climate.x*(.61+.39*climate.y)*(1.-weather.x*.7));
    }
    if(snowCover>0.) {
        // Blue skylight on the shaded side and warmer diffuse sun on snow.
        float direct=(.28*smoothstep(.005,.34,nl)+.72*max(nl,0.))*light;
        vec3 fill=mix(vec3(.186,.247,.344),vec3(.382,.473,.597),shade);
        vec3 warm=mix(vec3(.837,.574,.381),vec3(.64,.535,.42),climate.y);
        float moon=max(0.,-nl)*(1.-.85*weather.x)*smoothstep(-.09,.26,-sun.y);
        float wrapIce=pow(1.-clamp(dot(-ray,n),0.,1.),3.);
        float gleam=pow(max(0.,dot(n,normalize(sun-ray))),21.);
        vec3 snowLight=albedo*(fill+warm*direct)+vec3(.093,.1,.106)*gleam*direct;
        vec3 night=albedo*(vec3(.145,.181,.269)*(.73+.27*shade)+vec3(.206,.238,.28)*moon);
        snowLight=mix(night,snowLight,climate.x);
        snowLight+=vec3(.031,.047,.073)*wrapIce*(.52+.48*climate.x);
        snowLight*=1.-.23*cover;
        rgb=mix(rgb,snowLight,snowCover*.92);
    }
    // Roots and stones screen a little of the ambient sky. Apply this
    // after all ground blends so neither powder nor sand changes material.
    if(mat.x>=0. && mat.x<.5) {
        float direct=climate.x*light*max(nl,0.);
        rgb*=1.-.34*groundContact*(1.-.68*direct)*(1.-smoothstep(12.,27.,d));
    }
    // Material coordinates move with the cut of the garment. Filter
    // small details by distance to keep distant players steady in motion.
    if(traveler) {
        float nap=pow(1.-clamp(dot(n,-ray),0.,1.),2.7);
        float edge=nap*smoothstep(-.42,.55,nl)*light;
        float lit=light*max(0.,nl);
        vec3 halfDir=normalize(sun-ray);
        float glint=max(0.,dot(n,halfDir));
        vec3 tint=mix(vec3(1.,.743,.45),vec3(.98,.953,.87),climate.y);
        vec3 finish=.094*albedo*(1.-.66*light)+vec3(.026,.037,.058)*nap*shade;
        float detail=1.-smoothstep(2.,8.,d);
        vec2 p=uv.xy;
        if(uv.z<-.5){
            // Short soft guard hairs, long feather barbs, or a staggered
            // scale pattern. Filter the high-frequency layer as it recedes.
            float silk=.0;
            if(swimmer){
                // The detailed scale pattern lives in the painted coat.
                // Let a broad, pearly reflection travel across the flank
                // as it flexes. Rays have a softer, less reflective hide.
                float sheen=uv.z< -38.5 ? .27 : 1.;
                float pearl=smoothstep(.16,.72,dot(reflect(ray,n),sun));
                vec3 blue=mix(vec3(.12,.27,.32),vec3(.81,.93,.99),pearl);
                finish+=sheen*(blue*(.076*nap+.077*edge)+tint*.22*pow(glint,36.)*light);
            }else if(pelt){
                silk=uv.z> -11.5 ? .26 : .19;
                // Soft forward scatter on backlit guard hairs. Keep it
                // in the sun's colour and let nearby blockers cut it off.
                float scatter=smoothstep(.16,.96,dot(ray,sun))*(1.-smoothstep(.12,.63,nl));
                finish+=tint*nap*scatter*light*.14*sqrt(max(albedo,vec3(.0)));
            }else if(uv.z< -2.125 && uv.z> -2.5){
                // A single shaft per vane and diagonal barbs, both in
                // feather space so the pattern follows the flapping tip.
                float vane=abs(p.x-.5);
                float streak=p.y-.42*vane;
                vec2 fp=fwidth(vec2(p.x,streak));
                float shaft=(1.-smoothstep(.002,.026,vane))*(1.-smoothstep(.012,.053,fp.x));
                float barbs=(noise(vec2(streak*44.,p.x*8.))-.5)*(1.-smoothstep(.006,.024,fp.y));
                float taper=smoothstep(.12,.41,p.y)*(1.-smoothstep(.76,.98,p.y));
                rgb*=1.+detail*(.23*barbs+.22*shaft*taper);
                silk=.24;
            }else if(uv.z>-2.5){
                bool feather=uv.z< -1.5;
                float wave=noise(p*vec2(19.,6.))-.5;
                vec2 uvp=vec2(p.x+.014*wave+(feather?.15:.045)*p.y,p.y);
                vec2 px=fwidth(uvp);
                float fibres=(noise(uvp*vec2(382.,57.))-.5)*(1.-smoothstep(.0007,.0028,px.x));
                float clumps=(noise(uvp*vec2(95.,12.))-.5)*(1.-smoothstep(.003,.011,px.x));
                rgb*=1.+(.21*fibres+.215*clumps+.10*wave)*detail;
                silk=feather?.27:.2;
            }else{
                vec2 cells=p*vec2(121.,78.);
                vec2 px=fwidth(cells);
                float fit=detail*(1.-smoothstep(.23,.79,max(px.x,px.y)));
                cells.x+=.5*mod(floor(cells.y),2.);
                vec2 cell=fract(cells)-.5;
                float plate=length(cell*vec2(1.+.33*cell.y,.85));
                float lip=smoothstep(.2,.39,plate)*(1.-smoothstep(.39,.49,plate));
                rgb*=1.+fit*(.092*lip-.32*smoothstep(.39,.53,plate));
                finish+=tint*(.112+.078*lip*fit)*pow(glint,21.)*light;
            }
            finish+=silk*(tint*edge*.74+vec3(.43,.55,.7)*nap*shade*.47);
            finish+=tint*.071*pow(glint,17.)*light;
        }else if(uv.z>7.5){
            // A silver cup should not glow until the torch is raised.
            // Its beam and visible reflector share the same intensity.
            float sky=reflect(ray,n).y;
            finish+=vec3(.29,.36,.44)*smoothstep(.03,.67,sky)+tint*pow(glint,72.)*light;
            emission=vec3(1.6,1.52,1.31)*clamp(uv.y,0.,1.);
        }else if(uv.z>6.5){
            // Eye space in iris radii. Lid shadows and the tear duct travel
            // with the mesh, while both irises can turn together underneath.
            float r=length(p);
            float aa=clamp(.57*fwidth(r),.018,.52);
            float nearEye=1.-smoothstep(1.8,6.,d);
            float angle=atan(p.y,p.x+.0001);
            float striae=.058*sin(29.*angle+r*5.)+.047*sin(47.*angle-r*4.);
            float pool=smoothstep(-.55,.81,-p.y+striae*nearEye);
            vec3 iris=mix(vec3(.039,.098,.203),vec3(.106,.617,.839),pool);
            iris+=vec3(.064,.126,.145)*smoothstep(.32,.68,r)*pool;
            iris=mix(iris,vec3(.052,.071,.157),smoothstep(.75-aa,.98+aa,r));
            iris=mix(vec3(.023,.038,.097),iris,smoothstep(.41-aa,.52+aa,r));
            vec3 filterColor=mix(iris,vec3(1.),smoothstep(.99-aa,.99+aa,r));
            vec2 skyPoint=p-vec2(-.295,.29);
            float spot=exp(-dot(skyPoint,skyPoint)*53.);
            vec2 lowerPoint=p-vec2(.415,-.43);
            spot+=.21*exp(-dot(lowerPoint,lowerPoint)*88.);
            spot+=.24*exp(-dot(skyPoint,skyPoint)*22.)+.42*exp(-dot(lowerPoint,lowerPoint)*44.);
            float lens=pow(glint,128.)*light;
            // Soft reflection of the sky across the upper cornea.
            float skyArc=smoothstep(.02,.39,p.y+.23*p.x*p.x)*(1.-smoothstep(.66,1.,r));
            vec3 reflection=vec3(.072,.106,.144)*skyArc*nearEye*(.25+.75*shade);
            rgb=mix(rgb,albedo*vec3(.99,.954,.985),.49*climate.x);
            reflection+=vec3(.045,.106,.178)*skyArc*nearEye;
            rgb*=filterColor*(.71+.29*nearEye);
            finish=reflection+filterColor*(finish+.12*albedo*nearEye)+nearEye*
                   vec3(.86,.94,1.)*(.853*spot+.15*lens+.023*shade);
        }else if(uv.z>5.5){
            float sky=reflect(ray,n).y;
            float polish=smoothstep(.26,.77,sky);
            float shine=pow(glint,72.)*light;
            finish+=mix(vec3(.19,.27,.33),albedo,.51)*(.067+.43*polish+.33*nap)
                    +tint*(shine+.36*pow(glint,10.)*light+.22*edge);
        }else if(uv.z>4.5){
            // Painted grooves follow the sweep UVs, so the bands turn
            // with each curl instead of sliding across the animated hair.
            float bend=sin(43.*p.y+11.*p.x);
            float flow=p.x+.0029*bend+.0019*sin(69.*p.y-36.*p.x);
            float groove=flow*349.+1.34*sin(171.*p.x+19.*p.y)+.65*sin(97.*p.y);
            float cut=1.-smoothstep(.0,.45,1.-cos(groove));
            float turn=.5+.5*cos(groove-1.16);
            float stroke=turn*turn*turn*(.59+.41*sin(113.*p.x+41.*p.y));
            float path=flow*836.+1.02*sin(207.*p.x+54.*p.y);
            float fine=(.5+.5*cos(path))*(.5+.5*sin(58.*p.y+2.1*groove));
            float width=fwidth(p.x);
            float band=(.116*stroke-.123*cut)*(1.-smoothstep(.0016,.005,width));
            band+=(.072*fine-.018)*(1.-smoothstep(.00063,.0023,width));
            // A broad sky return keeps the valleys warm and translucent.
            // Concentrate reflected light on the ridges, away from roots.
            float key=smoothstep(-.55,1.05,nl)*(.36+.64*light);
            vec3 wash=mix(vec3(.76,.69,.728),vec3(.978,.978,.994),shade);
            vec3 base=albedo*(wash+.115*key*tint)*(1.-.26*cover);
            rgb=mix(rgb,base,.875*climate.x)*(1.+detail*band);
            finish=vec3(1.,.86,.774)*(.025+.034*key+.052*edge+.036*stroke*detail)
                  +vec3(.069,.061,.082)*nap;
        }else if(uv.z>3.5){
            // Soft sky fill on skin below a hat and warm transmitted light
            // at the terminator. Retain contrast on the dark brows and lids.
            float skin=smoothstep(.25,.66,albedo.r);
            // Approximate diffusion with a wide, warm red lobe and
            // sharper cool light. The sky return follows the head, keeping
            // the features legible under the brim and under overhangs.
            float frontFill=clamp(-dot(n,ray),0.,1.);
            float plane=.5*smoothstep(-.44,-.13,nl)+.5*smoothstep(.13,.52,nl);
            vec3 softKey=smoothstep(vec3(-.72,-.51,-.38),vec3(1.28,1.17,1.09),vec3(nl));
            vec3 fill=mix(vec3(.49,.35,.343),vec3(.586,.646,.716),shade);
            vec3 bounce=fill*(1.-.27*cover)+vec3(.114,.061,.043)*(1.-shade);
            vec3 skinLight=albedo*(bounce+(.13+.87*light)*mix(softKey,vec3(plane),.169)*tint*.618);
            skinLight+=vec3(.028,.031,.049)*shade+.034*frontFill*albedo;
            vec3 hot=max(skinLight-.714,vec3(0.));
            skinLight+=hot/(1.+2.9*hot)-hot;
            // Broad diffuse return over the sculpted planes. Retain the
            // painted value of the lid and lip lines in direct sunlight.
            vec3 fillLight=albedo*mix(vec3(.73,.61,.643),vec3(1.,.965,.982),shade);
            skinLight=mix(skinLight,fillLight,.51);
            rgb=mix(rgb,skinLight,.91*skin*climate.x);
            finish+=skin*(tint*(.023*pow(glint,47.)+.019*pow(glint,12.))*light+
                    vec3(.054,.021,.013)*softKey.r*(1.-softKey.b)*light+.052*tint*edge);
        }else if(uv.z>1.0625 && uv.z<1.375){
            // Fine jersey on the shirt and soft fleece on the turned hood.
            float fleece=step(1.19,uv.z);
            vec3 bounce=mix(vec3(.71,.627,.622),vec3(.978,.976,.984),shade);
            float weave=(noise(p*321.)-.5)*(1.-smoothstep(.001,.004,fwidth(p.x)));
            rgb=mix(rgb,albedo*bounce*(1.-.25*cover),(.43+.33*fleece)*climate.x);
            rgb*=1.+.041*weave*detail;
            finish=tint*(.044*edge+.028*lit);
        }else if(uv.z>.5){
            float wear=layer(p*vec2(58.,39.))-.5;
            vec2 footprint=fwidth(p);
            float fiber=(noise(p*268.)-.5)*(1.-smoothstep(.001,.004,max(footprint.x,footprint.y)));
            float leather=step(2.5,uv.z);
            float pants=step(1.5,uv.z)*(1.-leather);
            // Tailored shell, diagonal twill and leather have distinct
            // grain directions. Filter by projected thread spacing.
            vec2 thread=vec2(p.x+pants*.62*p.y,p.y-pants*.36*p.x)*vec2(1800.,2180.);
            vec2 fade=1.-smoothstep(vec2(.3),vec2(2.75),fwidth(thread));
            float weave=dot(fade,sin(thread+sin(thread.yx*.67)*.83));
            float crease=noise(p*vec2(7.,31.)+.4*wear)-.5;
            rgb*=1.+(.11*wear+(.12+.045*leather)*fiber+.035*(1.-leather)*weave)*detail
                +vec3(.084,.106,.124)*crease*(1.-smoothstep(4.,18.,d));
            finish+=sqrt(max(albedo,vec3(0.)))*vec3(.091,.075,.054)*nap*(1.-.7*leather);
            finish+=tint*edge*(.243-.073*leather);
            finish+=tint*(.07+.081*leather-.026*pants)*pow(glint,mix(12.,32.,leather))*light;
            finish+=vec3(.048,.036,.021)*nap*(.36+.64*lit);
        }
        rgb+=climate.x*finish;
    }
    if(vegetation&&!wood){
        // Diffuse sky return inside a clump, warm transmission through
        // young growth, and a restrained wax highlight along lit edges.
        float tip=mat.x>=25.&&mat.x<26. ? uv.x : uv.y;
        float exposure=smoothstep(.04,.86,tip);
        float wax=mat.x>=18.&&mat.x<20. ? 1. : .48;
        float facingSun=pow(max(.0,dot(ray,sun)),4.);
        float back=max(0.,-dot(n,sun));
        vec3 fill=(albedo*vec3(.139,.162,.169)+vec3(.019,.023,.035))*(1.-light*.79);
        // Transmission belongs to individual lit leaves. A distant
        // cutout represents a whole crown with many overlapping layers.
        float through=light*(.32*back+.37*facingSun)*(.42+.58*exposure)*(1.-.84*stand);
        rgb+=climate.x*(fill*(.55+.45*exposure)+albedo*vec3(1.21,1.04,.59)*through);
        float glossy=pow(max(0.,dot(reflect(ray,n),sun)),33.);
        float fresnel=pow(1.-clamp(abs(dot(ray,n)),0.,1.),3.);
        rgb+=climate.x*vec3(.89,.97,.83)*(.162*glossy*light+.062*fresnel*(1.-canopy))*wax;
        rgb*=.893+.107*exposure;
        // Deeper shade at the base of a spray, thin yellow-green tips in
        // canopy gaps. Leave flowers, submerged blades and snow alone.
        if(humidAir>0. && ((mat.x>=12. && mat.x<19.) || (mat.x>=24. && mat.x<27.))){
            float thin=exposure*exposure*light;
            float green=smoothstep(.0,.15,albedo.g-albedo.r);
            float growth=humidAir*green*climate.x;
            rgb*=1.-growth*(1.-thin)*vec3(.17,.12,.23);
            rgb+=growth*thin*albedo*vec3(.43,.18,.034)*(.43+facingSun);
        }
        if(mat.x>=25.&&mat.x<27.){
            rgb+=climate.x*(1.-light)*(.061*albedo+vec3(.015,.009,.019));
        }
        if(mat.x>=19.&&mat.x<20.)rgb+=vec3(.012,.104,.061)*climate.x*uv.y;
    }
    if(wood)rgb+=climate.x*(.113*albedo+vec3(.027,.015,.019))*(1.-light*.56);
    if(stand>0.){
        float key=light*smoothstep(-.09,.43,nl);
        rgb=mix(rgb,standColor(rgb,d,key,crownSnow),stand);
        rgb=canopyBounce(rgb,d,light,crownSnow);
    }
    if(mat.x>=6.&&mat.x<7.){
        vec3 reflection=reflect(ray,n);
        float highlight=pow(max(0.,dot(reflection,sun)),39.);
        rgb+=climate.x*(vec3(.097,.127,.132)*smoothstep(-.12,.45,reflection.y)
            +.51*highlight*light+.12*albedo);
    }
    bool polished=mat.x>2.5&&mat.x<3.5&&((mat.y>9.5&&mat.y<11.5)||
                     (mat.y>17.5&&mat.y<19.5)||(mat.y>23.5&&mat.y<29.5));
    if((mat.x>=8.&&mat.x<10.)||polished){
        vec3 r=reflect(ray,n);
        float grazing=pow(1.-clamp(-dot(n,ray),0.,1.),3.);
        float specular=pow(max(0.,dot(sun,r)),65.)*light;
        rgb+=climate.x*(.14*albedo+.62*specular+vec3(.48,.69,.83)*(.084+.263*grazing)*smoothstep(-.32,.79,r.y));
    }
    if(diffuser && mat.z>.5){
        // Pigment and light travel through the same continuous shell. Use
        // object-space thickness cues so no UV seam or bulb is visible.
        float height=clamp(.5+uv.y*1.20,0.,1.);
        float core=1.-smoothstep(.12,.39,length(uv.xz));
        float inside=core*smoothstep(.33,.74,height)*(1.-.84*smoothstep(.77,.98,height));
        float rim=pow(1.-clamp(abs(dot(n,ray)),0.,1.),2.);
        float facing=dot(n,normalize(vec3(.72,.40,.6)));
        vec3 apricot=vec3(.977,.553,.265)
            +vec3(.047,.088,.054)*(height*.65+facing*.35)
            +vec3(.065,.144,.085)*inside-vec3(.058,.097,.045)*rim;
        if(coating.a>.5) apricot=mix(apricot,coating.rgb*.86+vec3(.12),.82);
        vec3 sheen=vec3(1.,.86,.69)*pow(max(0.,dot(reflect(ray,n),sun)),19.)*light;
        float sunlit=smoothstep(.03,.81,climate.x);
        float foot=smoothstep(-.416,-.33,uv.y);
        float wrap=.49+.35*smoothstep(-.83,.83,facing)+.16*max(0.,n.y);
        vec3 diffuse=apricot*(.83+.17*foot)*mix(.93,wrap,sunlit);
        vec3 fresnel=vec3(.17,.193,.22)*rim*(.34+.66*foot);
        rgb=diffuse*(1.-.54*sunlit)+rgb*(.115+.55*sunlit)+(.29*sheen+fresnel)*sunlit;
    }
    float film=0.;
    if(rain>.001){
        if(road || mat.x<.5) film=rainFilm(rgb,n,ray,d,rain,light,road);
        else if(mat.x<1.5 || vegetation) rgb*=1.-rain*vec3(.144,.109,.086);
    }
    if(shoreFilm>0.) film=max(film,shoreGlaze(rgb,n,ray,light,canopy,rain));
    if(airless!=0 && mat.x>=0. && mat.x<.5){
        // Direct light and a faint neutral bounce, with the same opposition
        // brightening as the distant airless globe. No blue atmospheric fill.
        vec3 radial=normalize(worldOrigin+mat3(worldX,worldY,worldZ)*pos);
        float openSun=smoothstep(-.03,.018,dot(radial,mat3(worldX,worldY,worldZ)*sun));
        float opposition=pow(max(0.,dot(sun,-ray)),26.);
        float direct=openSun*light*smoothstep(0.,.11,nl)*(.18+.84*sqrt(max(0.,nl))+.17*opposition);
        rgb=albedo*(vec3(.073,.078,.091)+vec3(1.,.996,.98)*direct);
    }else if((mat.x<.5 || vegetation) && climate.x<1.)
        rgb=mix(landscapeNight(rgb,nl),rgb,climate.x);
    if(d<26.){
        for(int i=0;i<lampCount;++i){
            vec3 delta=lampPos[i]-pos;
            float d2=dot(delta,delta);
            if(d2>40.)continue;
            vec3 l=delta*inversesqrt(max(.00001,d2));
            float intensity=(1.-smoothstep(10.,40.,d2))/(.77+d2*.75);
            // Preserve warm practical lighting indoors even during the
            // day. Sky visibility alone misses the underside of a roof.
            float shelter=clamp(max(canopy,(1.-light)*.83),0.,1.);
            intensity*=(1.-.85*climate.x*(1.-.84*shelter))*(1.-smoothstep(17.,26.,d));
            float highlight=pow(max(0.,dot(l,reflect(ray,n))),28.);
            vec3 tint=lampRGB[i];
            // Shaded practicals have a soft pool of indirect fill on the
            // surfaces around them. Exclude screens and handheld lights.
            float spill=step(1.18,tint.r)*shelter;
            intensity*=1.+.76*spill*smoothstep(.0,.9,d2);
            if(diffuser && mat.z>.5) intensity*=.065;
            if(dot(lampDir[i],lampDir[i])>.5){
                float forward=dot(-l,lampDir[i]);
                tint*=3.3*smoothstep(-.42,.49,forward);
            }
            // Diffuse return from the floor and broad grazing response
            // of rough surfaces beyond the small specular core.
            float facing=clamp(.18+.89*dot(n,l),0.,1.);
            vec3 returnLight=vec3(1.,.81,.59)*(.075+.128*(1.-shade)+.13*spill);
            rgb+=mix(tint,sqrt(tint),.29)*intensity*(albedo*(returnLight+facing)+(.126+.39*film)*highlight);
        }
    }
    // The reflector projects a tight warm core through a colder spill.
    // Offset the lens to the right of the eye, converging at about 6 m.
    if((mat.x<.5 || road) && carCount>0 && d<27.) rgb*=carShadow(pos);
    if(mat.x<.5 && padCount>0 && d<11.) {
        float shelter=0.;
        for(int i=0;i<padCount;++i) {
            vec3 v=pos-padOrigin[i], axis=padAxis[i];
            float r2=dot(axis,axis);
            if(dot(v,v)>r2) continue;
            float along=dot(v,axis)/r2;
            vec3 offset=v-axis*along;
            float rr=along*along+3.75*dot(offset,offset)/r2;
            shelter=max(shelter,1.-smoothstep(.04,1.,rr));
        }
        rgb*=1.-.29*shelter*(1.-smoothstep(7.,11.,d));
    }
    if(thirdPerson!=0){
        vec3 feet=pos-localFoot;
        rgb*=1.-.38*exp(-9.*dot(feet.xz,feet.xz)-16.*feet.y*feet.y);
    }
    for(int i=0;i<beamCount;++i){
        vec3 delta=pos-torchOrigin[i],axis=torchAxis[i];
        float z=dot(delta,axis);
        if(z>.006 && z<38. && dot(delta,delta)<1.31*z*z+.01){
            vec3 right=normalize(cross(axis,abs(axis.y)<.98 ? vec3(0,1,0) : vec3(1,0,0)));
            vec2 p=vec2(dot(delta,right),dot(delta,cross(right,axis)))/(.48*z+.036);
            float r=length(p);
            float a=atan(p.y,p.x+.00001);
            float ripple=noise(p*15.)-.5;
            float rim=r*(1.+.003*sin(7.*a)+.005*ripple);
            float hot=(1.-smoothstep(.092,.255,r))*.84+.18*exp(-31.*r*r);
            float corona=.22*exp(-6.8*r*r)+.058*exp(-480.*(r-.245)*(r-.245));
            float spill=(.162+.022*cos(19.*rim)+.015*ripple)*(1.-smoothstep(.865,.982,rim));
            float lip=.064*exp(-1440.*(rim-.888)*(rim-.888))+.035*exp(-3200.*(rim-.952)*(rim-.952));
            vec3 profile=vec3(1.,.961,.862)*hot+vec3(1.,.814,.564)*corona+
                vec3(.82,.905,1.)*spill+vec3(.99,.841,.582)*lip;
            vec3 l=-normalize(delta);
            float range=length(delta);
            float lightFalloff=3.5*(1.-smoothstep(27.,38.,range))/(1.+.039*range*range);
            float gloss=pow(max(0.,dot(reflect(ray,n),l)),32.);
            rgb+=profile*torchPower[i]*lightFalloff*(albedo*(.16+.84*max(0.,dot(n,l)))+(.035+.24*film)*gloss);
        }
    }
    if(headCount>0) rgb+=roadLight(pos,n,albedo,ray,film);
    rgb+=emission;
    if(airless==0 && reliefWorld!=0 && mat.x<.5 && !city){
        float highlands=smoothstep(54.,172.,uv.x);
        float sideLight=(1.-climate.y)*climate.x*(1.-rain);
        float faceLight=smoothstep(.14,.78,nl)*light;
        vec3 rim=vec3(1.,.596,.231)*(highlands+.69*duneCover)*.24;
        rgb+=sideLight*rim*faceLight;
        rgb*=1.-vec3(.087,.063,.026)*sideLight*(1.-faceLight);
    }
    // Blend the rocks and sand into the regular ground before scattering.
    // The atmosphere must never inherit a material edge or the slope mask.
    rgb=mix(rgb,reliefLayer.rgb,reliefLayer.a);
    rgb=surfaceAir(rgb,v,d,ray,city,rain,stand,duneCover);
    if(stageCount!=0)rgb+=stageLighting(ray,d,n,rgb);
    // Preserve wall and snow chroma under direct sunlight before the
    // fixed point color buffer clips individual channels.
    float peak=max(rgb.r,max(rgb.g,rgb.b));
    if(peak>.79 && radius>0.) {
        float display=.79+.21*(1.-exp(-4.7619*(peak-.79)));
        rgb*=display/peak;
    }
    if(mat.x>=.5) rgb+=.003*(texture(grain,gl_FragCoord.xy/256.).r-.5);

    // Mark the opaque hull in the spare scene alpha channel. The ocean
    // composite must not flood the canoe's floor through its gunwales.
    bool hull=mat.x>4.5 && mat.x<4.7 && mat.z>.5 && !city;
    // Keep actor silhouettes separate from the shoreline foam. Skin
    // receives less screen-space occlusion than hard surfaces.
    bool complexion=traveler && uv.z>3.5 && uv.z<4.5;
    // Tag terrain separately so depth creases between neighbouring
    // triangles don't read as nearby objects in the contact pass.
    bool castStone=mat.x>2.5 && mat.x<3.5 && mat.y<1.5;
    color=vec4(rgb,hull ? 0. : complexion ? .52 : traveler ? .72 : mat.x<.5 ? .90 : castStone ? .98 : 1.);
}
vec3 surfaceAir(vec3 rgb,vec3 v,float d,vec3 ray,bool city,float rain,float stand,float duneCover){
    if(airless!=0) return rgb;
    float facing=clamp(dot(ray,sun),0.,1.);
    vec3 air=mix(vec3(.687,.515,.625),vec3(1.,.657,.394),pow(facing,4.));
    air=mix(air,vec3(.77,.856,.94),climate.y);
    air=mix(nightAir(),air,climate.x);
    // A valley often sits in much more haze than the adjoining ridges.
    // Integrate a low mist layer at three points on the view ray. Anchor
    // its wisps to the landscape, not to screen coordinates.
    float fog=1.-exp(-d*(.000875-.00023*smoothstep(12.,176.,pos.y)));
    bool built=city || (cityCover>.01 && mat.x>4.5 && mat.x<4.7);
    bool landscape=reliefWorld!=0 && highBasin==0 && !built;
    float upland=0.;
    const vec3 t=vec3(.112702,.5,.887298);
    vec3 heights=vec3(0.);
    float relative=eyeHeight+.5*v.y+.125*dot(v.xz,v.xz)/max(1.,radius);
    if(landscape){
        // Integrate the low layer along a straight sightline over the curved
        // planet. Sample above the surface, so a high overlook sees clear
        // air for most of the descent to a low mesa or its valley floor.
        vec3 start=worldOrigin+worldX*eye.x+worldY*eye.y+worldZ*eye.z;
        float inverseRadius=1./max(1.,length(start));
        float rise=dot(start*inverseRadius,worldX*v.x+worldY*v.y+worldZ*v.z);
        float bend=.5*max(0.,d*d-rise*rise)*inverseRadius;
        heights=eyeHeight+t*(rise+t*bend);
        relative=heights.y;
        vec3 density=1.-smoothstep(19.,196.,heights);
        float low=dot(density,vec3(5.,8.,5.)/18.);
        upland=(1.-low)*smoothstep(31.,137.,d);
        fog=1.-exp(-d*(.000283+(.000347+.00024*humidAir)*low+.00027*weather.x));
        vec3 clearAir=mix(vec3(.695,.705,.748),vec3(.59,.688,.817),climate.y);
        air=mix(air,clearAir,upland*climate.x);
        rain=weather.x*(1.-snowFraction);
    }else if(built){
        air=mix(air,mix(vec3(.102,.18,.259),vec3(.414,.642,.768),climate.x),.87);
        fog=1.-exp(-d*(.00024+weather.x*.00088));
    }
    if(alpineAir>.001 && d>60.) {
        float farHeight=eyeHeight+pos.y-eye.y+.5*dot(v.xz,v.xz)/max(1.,radius);
        float bank=0.;
        vec2 drift=phase*vec2(.00157,-.00059);
        for(int k=0;k<3;k++) {
            float a=landscape ? t[k] : .18+.32*float(k);
            vec2 p=eye.xz+a*v.xz;
            float local=landscape ? heights[k] : mix(eyeHeight,farHeight,a);
            vec2 f=p*vec2(.00235,.0031)+drift;
            float wisps=noise(f)*.68+noise(f*2.26+drift)*.32;
            float band=(local-83.-126.*wisps)/39.;
            bank+=exp(-band*band)*smoothstep(.29,.66,wisps);
        }
        vec3 polar=mix(vec3(.518,.461,.55),vec3(.579,.698,.82),climate.y);
        polar+=vec3(.204,.184,.137)*pow(facing,3.);
        polar=mix(vec3(.073,.111,.18),polar,climate.x);
        float heightHaze=1.-exp(-d*(.000642+.00022*bank));
        float w=alpineAir*smoothstep(60.,360.,d);
        fog=mix(fog,heightHaze,w);
        air=mix(air,polar,w*(1.-smoothstep(2000.,3650.,d)));
        vec3 mist=mix(polar,vec3(.848,.872,.915),.47*climate.x);
        rgb=mix(rgb,mist,min(.46,.235*bank)*w*climate.x);
    }
    // Cool low cloud at noon, with a sliver of warm sky beneath a bank
    // at sunset. The final composite handles long-distance extinction.
    if(rain>.001){
        float amber=(1.-climate.y)*pow(facing,5.);
        vec3 frontAir=mix(vec3(.398,.475,.545),vec3(.763,.558,.417),amber);
        air=mix(air,mix(nightAir(),frontAir,climate.x),rain);
    }
    // Mist collects below the ridgelines. A short extinction distance
    // here separates nearby silhouettes, forest and far slopes.
    float metres=max(0.,d-11.);
    // Follow the thinner, cooler air used by reliefGround on high slopes.
    // Let foreground branches retain their own lighting and transmission.
    if(!landscape && reliefWorld!=0 && stand>0.){
        float level=eyeHeight+v.y+.5*dot(v.xz,v.xz)/max(1.,radius);
        upland=stand*smoothstep(49.,149.,level);
    }
    float basin=1.-smoothstep(45.,202.,relative);
    float mist=basin*(.00061+.00103*alpineAir+.0019*weather.x);
    mist+=humidAir*.0022*(1.-smoothstep(156.,288.,relative))*(1.-cityCover);
    float scattered=(1.-exp(-metres*mist))*exp(-metres*.00139);
    vec3 haze=mix(air,vec3(.726,.81,.828),.59*climate.y);
    haze=mix(haze,vec3(.648,.768,.717)+.19*facing*facing,.57*humidAir);
    rgb=mix(rgb,haze,scattered*climate.x*(city?.27:1.-.61*upland));
    // Thin warm air separates rows of buildings in the middle distance.
    float aerial=climate.x*smoothstep(8.,116.,d)*(1.-smoothstep(145.,395.,d))*(1.-rain);
    if(!city) rgb=mix(rgb,vec3(.949,.757,.706),.139*aerial*(!landscape && mat.x<.5 ? 1.-duneCover : 1.-.61*upland));
    if(!landscape && reliefWorld!=0 && mat.x<.5 && !city){
        float highlands=smoothstep(54.,172.,uv.x);
        float sideLight=(1.-climate.y)*climate.x*(1.-rain);
        fog*=1.-.32*highlands-.28*duneCover;
        air=mix(air,vec3(.74,.64,.61),sideLight*highlands*.35);
    } else if(!landscape && upland>0.){
        fog*=1.-.32*upland;
        air=mix(air,mix(vec3(.695,.705,.748),vec3(.59,.688,.817),climate.y),
                upland*.81*climate.x*(1.-rain));
    }
    // Earth-scale mountains need thin air above the valley layer. Keep
    // nearby mist, dust and precipitation but let clear ridges recede in steps.
    bool wide=radius>500000.;
    if(wide && landscape){
        float thin=smoothstep(120.,2400.,relative);
        float haze=mix(.000083,.0000285,thin);
        float extinction=haze+.00038*weather.x+.00020*humidAir*(1.-.9*thin);
        // Integrate the first few hundred metres once. Cross-fading
        // two fog factors made a far ridge clearer than a nearer one.
        float nearby=mix(.080,.036,thin)*(1.-exp(-.004*d));
        fog=1.-exp(-d*extinction-nearby);
    }
    // The low layer is shallow seen from above. Retain the grazing
    // path and storm extinction instead of treating altitude as ground run.
    float overhead=0.;
    if(aerialView>0.){
        vec3 down=-normalize(worldOrigin+mat3(worldX,worldY,worldZ)*eye);
        float vertical=dot(mat3(worldX,worldY,worldZ)*ray,down);
        overhead=aerialView*smoothstep(.12,.82,vertical)*(1.-max(weather.x,weather.y));
        fog*=1.-.72*overhead;
    }
    rgb=mix(rgb,air,fog);
    float solar=climate.x*(1.-rain*(.64+.34*climate.y))*(1.-.68*upland);
    rgb+=solar*vec3(.24,.142,.067)*(1.-.74*sandAir)*pow(facing,10.)*(.05+.95*smoothstep(9.,400.,d));
    rgb+=solar*vec3(.21,.136,.073)*pow(facing,115.)*smoothstep(7.,190.,d);
    // On large worlds the resolve pass fades distant terrain into the
    // current sky along this sightline, before shared weather and grading.
    if(wide) return rgb;
    return mix(rgb,air,smoothstep(2200.,3600.,d)*(1.-overhead));
}
#include "basin.glsl"
void main(){
    color=vec4(0.);
    // Adjacent fragments can take different terrain paths at a region
    // boundary. Keep the footprint for both the face normal and soil mips.
    vec3 pixelX=dFdx(pos),pixelY=dFdy(pos);
    if (transitionHole(plantBlend)) discard;
    // Clip projected trees identically in the scene and shadow passes.
    bool projected=wholeTree(mat.x,uv.x);
    vec2 mask=vec2(0.);
    if(projected) {
        mask=texture(leaves,foliageUV(mat.x,uv.xy),-.45).rg;
        if(mask.x<crownCutoff(fwidth(uv.xy))) discard;
    }
    // Regional basin pines retain the local valley mist in reliefGround.
    if(projected && (mat.x>0. || mat.x< -3.5 || highBasin==0)) {
        bool alpine=mat.x<0.;
        float d=length(pos-eye);
        vec3 ray=(pos-eye)/max(.001,d);
        float pigment=clamp(mask.y/mask.x,0.,1.);
        float foliage=smoothstep(.08,.21,pigment);
        float crown=smoothstep(.13,.97,uv.y);
        // The card's constant normal is the root vertical. Reconstruct a
        // curved sun-facing shoulder in local U, even on mirrored trees.
        float side=(mod(uv.x+.5,2.)-1.)*(gl_FrontFacing ? -1. : 1.);
        vec3 n=normalize(norm*(.42+.48*crown)+cross(norm,ray)*(1.65*side)-.31*ray);
        float light=visibility(norm)*smoothstep(-.01,.09,sun.y)*(1.-.88*weather.x);
        if(broadShadows!=0) light*=cloudLight();
        float key=light*clamp(.14+.83*dot(n,sun),0.,1.);
        vec3 tint=alpine ? mix(vec3(.144,.259,.179),vec3(.251,.379,.227),mat.y)
                         : vec3(fract(mat.x),mat.yz);
        tint=mix(vec3(.267,.197,.145),tint,foliage);
        vec3 fill=mix(vec3(.35,.32,.46),vec3(.43,.51,.61),climate.y);
        vec3 beam=mix(vec3(.92,.59,.31),vec3(.68,.66,.49),climate.y);
        vec3 rgb=(tint*(fill+beam*key)+vec3(.043,.052,.082))*(.47+.73*pigment+.13*crown);
        // Wood stays visible underneath the powder on exposed boughs.
        float snow=clamp(alpine ? mat.z : erosion.x,0.,1.)*foliage;
        float powder=snow*(.18+.32*crown+.37*smoothstep(.34,.81,pigment));
        rgb=mix(rgb,vec3(.365,.42,.49)+.63*beam*key,powder);
        rgb=mix(landscapeNight(rgb*vec3(.13,.20,.37),dot(norm,sun)),rgb,climate.x);
        rgb=canopyBounce(standColor(rgb,d,key,snow),d,light,snow);
        if(reliefWorld!=0 && highBasin==0) {
            color=vec4(surfaceAir(rgb,pos-eye,d,ray,false,weather.x,1.,0.),alpine ? .90 : 1.);
            return;
        }
        // Dense lowland air clears with elevation. Keep the high ridges
        // on the same extinction curve as the surrounding rock and snow.
        vec3 haze=mix(vec3(.688,.669,.723),vec3(.59,.69,.81),climate.y);
        float altitude=eyeHeight+pos.y-eye.y+.5*dot(pos.xz-eye.xz,pos.xz-eye.xz)/max(1.,radius);
        float valley=1.-smoothstep(49.,149.,altitude);
        haze=mix(haze,mix(vec3(.766,.565,.582),vec3(.77,.856,.94),climate.y),valley);
        float air=.00028+(.00082+.00079*humidAir)*valley+.0012*weather.x+.00024*smoothstep(2180.,3530.,d);
        haze=mix(nightAir(),haze,climate.x);
        color=vec4(mix(rgb,haze,1.-exp(-d*air)),alpine ? .90 : 1.);
        return;
    }
    float weight=0.;
    vec4 distant=vec4(0.);
    if(airless==0 && reliefWorld!=0 && broadShadows!=0 && highBasin==0 && mat.x>=0. && mat.x<.5 && groundTint.r>0.)
        winterGround();
    if(airless==0 && reliefWorld!=0 && mat.x<.5 && reliefGround(weight,distant)) {
        if(highBasin!=0 && (mat.x< -1. || weight>=1.)) {
            color=distant;
            return;
        }
    }
    shadeScene(pixelX,pixelY,vec4(distant.rgb,highBasin==0 ? weight : 0.));
    if(highBasin!=0 && weight>0.) color=mix(color,distant,weight);
    if(propAlpha!=0.){
        float edge=pow(1.-abs(dot(normalize(norm),normalize(pos-eye))),3.);
        vec3 tint=propAlpha<0. ? vec3(1.,.24,.12) : vec3(.68,.98,.96);
        color.rgb=mix(color.rgb,tint,(propAlpha<0. ? .47 : .11)+.29*edge);
        color.a=abs(propAlpha);
    }
}
