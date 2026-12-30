// The CPU subtracts the eye in double precision, then divides all positions
// and radii by the home radius. Rays and texture normals stay in world axes.
#include "solar.glsl"
uniform vec3 orbitHome;
uniform float orbitBlend,flightCover;
// Ground-to-orbit transition heights divided by the local planet radius.
uniform vec3 flightBand,flightWeather;
uniform float gasDepth;
uniform sampler2D orbitMap;
uniform sampler2D oldRegion,newRegion;
uniform vec3 oldNorth,oldEast,newNorth,newEast;
uniform float regionMix;

float flightHeight(float h){
    return (h-flightBand.x)/max(1.e-7,flightBand.y-flightBand.x);
}
float flightDeck(float t){
    return mix(flightBand.x,flightBand.y,t);
}
float upperClouds(float h){
    return smoothstep(.46,.97,flightHeight(h));
}

// Cross both sides of the shell on grazing rays. A cloud bank beyond the
// visible limb stays in view as the eye rises through the underside, and
// paths pointing through solid ground never include the far hemisphere.
vec4 flightClouds(vec3 ray,float pixel){
    float radius=length(orbitHome);
    float h=radius-1.;
    float t=flightHeight(h);
    if(t<=0. || t>=.97 || solarRock(activeInfo) || gasDepth>0.)return vec4(0.);
    float low=1.+flightDeck(.075);
    float high=1.+flightDeck(.47);
    float width=high-low;
    vec3 up=-orbitHome/radius;
    float mu=dot(up,ray);
    float axis=-mu*radius;
    float tangent=length(cross(ray,orbitHome));
    float enter=sqrt(max(0.,(high-tangent)*(high+tangent)));
    float first=max(0.,axis-enter);
    // Limit the integrated column at grazing incidence. Stretching a
    // fixed sample count across the whole shell creates sparkling rings.
    float reach=width*5.4;
    float path=clamp(axis+enter-first,0.,reach);

    vec3 light=normalize(orbitSun-orbitHome);
    float sunHeight=dot(up,light);
    float bright=smoothstep(-.15,.18,sunHeight);
    float blush=1.-smoothstep(.0,.31,abs(sunHeight));
    float glare=pow(max(0.,dot(light,ray)),6.);
    vec3 milk=mix(vec3(.065,.092,.158),vec3(.765,.854,.98),bright);
    milk+=vec3(.28,.043,-.083)*blush*bright+vec3(.24,.175,.113)*glare*bright;
    // A broad aerosol veil surrounds the crossing, even through a gap in
    // the cloud field. It disperses first overhead, last at the tangent.
    float storm=max(flightWeather.x,flightWeather.y*.65)*(1.-smoothstep(.32,.82,t));
    milk=mix(milk,mix(vec3(.057,.075,.112),vec3(.46,.53,.634),bright),storm*.61);
    float fade=smoothstep(0.,.25,t)*(1.-upperClouds(h));
    float moisture=smoothstep(.12,.84,max(flightCover,storm));
    float mist=mix(.47,1.,moisture)*fade*(1.-smoothstep(.24,.73,t))*(.11+.24*exp(-abs(mu)*4.)+.21*storm);
    vec4 fog=vec4(milk,1.)*mist;
    // Small planets can show a clear gap at the limb between the high
    // cloud shell and the surface. Fill that column with scattered light.
    if(axis>0.){
        float airy=smoothstep(.012,.12,flightDeck(.27));
        float rim=smoothstep(.74,1.,tangent)*(1.-smoothstep(1.,high,tangent));
        vec3 haze=mix(vec3(.032,.062,.138),vec3(.25,.55,.86),bright);
        haze=mix(haze,milk,.74-.51*smoothstep(.32,.89,t)+.18*storm);
        fog+=vec4(haze,1.)*(smoothstep(.0,.15,axis)*.67*rim*fade*airy*(1.-fog.a));
    }
    if(path<=0.)return fog;

    // Advect with the same seeded field used for the planet in space.
    // The broad flow need only be evaluated once per ray. Local volume
    // samples keep parallax and lighting as the camera passes through.
    float spin=6.2831853*activeInfo.z;
    mat2 wind=mat2(cos(spin),sin(spin),-sin(spin),cos(spin));
    float deep=first+path*(.32+.17*smoothstep(.0,.25,abs(mu)));
    vec3 bank=normalize(ray*deep-orbitHome);
    float footprint=pixel*deep/max(.16,abs(dot(bank,ray)));
    bank.xz=wind*bank.xz;
    float macro=t>.35 ? orbitClouds(bank,footprint,activeClimate) : .25;
    float frequency=max(12.,1.36/width);
    vec3 drift=vec3(.008,.0014,-.003)*phase*activeClimate.y+activeInfo.z*71.;
    float stepLength=path/12.;
    float densityStep=(.55+.77*moisture+.58*storm)*stepLength/width;
    float fine=1.-smoothstep(.08,.42,stepLength*frequency);
    vec3 rgb=vec3(0.);
    float pass=1.;
    for(int k=0;k<12;++k){
        float dist=(float(k)+.5)*stepLength;
        float along=first+dist;
        vec3 site=ray*along-orbitHome;
        float height=length(site);
        float z=(height-low)/width;
        vec3 q=site*frequency+drift;
        float foam=orbitNoise(q);
        float wisp=orbitNoise(orbitTurn*q*3.1+3.26);
        foam+=.36*wisp+.17*fine*orbitNoise(q*8.4+wisp);
        float bulk=.094+.157*moisture+.14*storm+.34*activeClimate.x+.41*foam+.53*(macro-.25)*smoothstep(.35,.87,t);
        float edge=max(z-.14,.24-1.45*z);
        float body=smoothstep(-.13,.18,bulk-edge)*smoothstep(.0,.15,z)*(1.-smoothstep(.81,1.,z));
        if(axis>0. && along>axis)body*=smoothstep(1.,1.+.44*width,tangent);
        body*=1.-smoothstep(.6*reach,reach,along-first);
        float density=1.-exp(-body*densityStep);
        float elevation=dot(site,light)/height;
        float day=smoothstep(-.15,.22,elevation);
        float blocker=orbitNoise(q+.46*light);
        float exposure=smoothstep(-.19,.96,z+.32*(foam-blocker)+.28*elevation);
        vec3 shade=mix(vec3(.05,.065,.114),vec3(.44,.51,.64),day);
        vec3 ivory=mix(vec3(1.,.52,.32),vec3(1.,.985,.98),smoothstep(-.075,.25,elevation));
        ivory*=.078+day*(.64+.35*sqrt(max(0.,elevation))+.24*glare);
        vec3 scatter=mix(shade,ivory,exposure)*(1.-.26*storm*(1.-exposure));
        scatter=mix(scatter,milk,.34*smoothstep(1.,8.,along/width));
        rgb+=pass*density*scatter;
        pass*=1.-density;
        if(pass<.018)break;
    }
    return fog+(1.-fog.a)*fade*vec4(rgb,1.-pass);
}

// Orthographic tangent tile, invariant at the meridian and poles. Beyond
// its useful resolution the planet atlas takes over again.
vec4 orbitTile(sampler2D patchMap,vec3 axis,vec3 east,vec3 n,vec4 base,float footprint){
    if(dot(n,axis)<.992 || footprint>.0011)return base;
    vec2 xy=vec2(dot(n,east),dot(n,cross(east,axis)));
    float weight=(1.-smoothstep(.29,.49,max(abs(xy.x),abs(xy.y))))*
                 (1.-smoothstep(.00023,.0011,footprint));
    if(weight<=0.)return base;
    float pixels=length(east)*float(textureSize(patchMap,0).x);
    return mix(base,textureLod(patchMap,.5+xy,max(0.,log2(footprint*pixels))),weight);
}
// Use the actual visible surface in the mixed pass. Once the landscape
// stops drawing, the atlas alpha supplies a coarse, continuous elevation.
// Keep the ocean and the independent cloud shell on their own radii.
vec3 terrainDirection(OrbitDisc sea,vec3 ray,float footprint){
    float height=length(orbitHome)-1.;
    if(height>=2. || sea.incidence<=.025)return sea.normal;
    float amount=1.-smoothstep(.7,2.,height);
    vec3 exact=sea.normal;
    float lock=0.;
    if(orbitBlend<1. && terrainFallback<1.){
        float z=cameraDistance(textureLod(surfaceDepth,uv,0.).r);
        float travel=z*inverseRadius/max(.001,dot(front,ray));
        float lateral=sea.impact*travel/(1.+height);
        lock=(1.-smoothstep(.80,1.,orbitBlend))*(1.-smoothstep(.38,.78,lateral/orbitReach))
             *(1.-smoothstep(.94,1.,z/cameraFar))*(1.-terrainFallback)*smoothstep(.025,.085,sea.incidence);
        // The scene buffer has the seabed, not the water surface.
        if(!solarRock(activeInfo))travel=min(travel,sea.range);
        exact=normalize(ray*travel-orbitHome);
        if(lock>=1.)return exact;
    }
    vec3 n=sea.normal;
    float slope=smoothstep(.025,.34,sea.incidence);
    float lod=max(0.,log2(footprint*.31831*float(textureSize(orbitMap,0).y)));
    for(int i=0;i<2;++i){
        float a=textureLod(orbitMap,solarUV(n),lod).a;
        float t=max(0.,(255.*a-32.)/223.);
        float h=(min(height,t*t*reliefScale)*amount-(surfaceRadius-1.))*slope/surfaceRadius;
        float rise=sqrt(max(0.,sea.incidence*sea.incidence+h*(2.+h)))-sea.incidence;
        n=normalize(sea.normal-ray*rise);
    }
    return normalize(mix(n,exact,lock));
}
vec3 orbitSurface(OrbitDisc sea,vec3 ray,vec3 light,float footprint){
    vec3 n=terrainDirection(sea,ray,footprint);
    // Orbit map rows run from the south pole to the north pole. Avoid taking
    // derivatives of wrapped longitude at the date line.
    vec2 st=solarUV(n);
    vec2 texel=1./vec2(textureSize(orbitMap,0));
    float lod=max(0.,log2(footprint*.31831/texel.y/max(.27,length(n.xz))));
    // Sub-texel variation hides the atlas grid on close coasts. Leave
    // the coordinates untouched while aligning with the local mesh.
    float closeUp=1.-smoothstep(.00065,.0024,footprint);
    vec3 site=orbitTurn*n+vec3(1.3,2.1,3.7)*activeInfo.z;
    vec2 variation=vec2(0.);
    if(closeUp>0.){
        variation=vec2(orbitField(site*106.),orbitField(site*194.+3.7));
        st+=variation*closeUp*smoothstep(.82,1.,orbitBlend)*vec2(.00024,.00048);
    }
    vec4 region=textureLod(orbitMap,st,lod);
    vec4 regional=orbitTile(newRegion,newNorth,newEast,n,region,footprint);
    if(regionMix<1.)regional=mix(orbitTile(oldRegion,oldNorth,oldEast,n,region,footprint),regional,regionMix);
    float land=smoothstep(.02,.112,regional.a);
    vec3 albedo=regional.rgb;
    // Centre the slope on the same texel as the colour. The encoded
    // height jumps at the shoreline, so omit water from the difference.
    vec2 delta=texel*exp2(lod);
    vec4 around=vec4(textureLod(orbitMap,st+vec2(delta.x,0.),lod).a,
                     textureLod(orbitMap,st-vec2(delta.x,0.),lod).a,
                     textureLod(orbitMap,st+vec2(0.,delta.y),lod).a,
                     textureLod(orbitMap,st-vec2(0.,delta.y),lod).a);
    around=mix(vec4(region.a),around,smoothstep(.02,.12,around));
    vec3 east=vec3(-n.z,0.,n.x)/max(length(n.xz),.001);
    vec3 slope=.5*(east*(around.x-around.y)+cross(east,n)*(around.z-around.w));
    float rock=solarRock(activeInfo)?1.:0.;
    vec3 terrainNormal=normalize(n-slope*(mix(1.8,2.7,rock)*land));
    if(closeUp>0. && land>.001){
        // The curvature of the sampled land separates sunlit shoulders
        // from incised valleys without drawing procedural contour lines.
        float curvature=region.a-dot(around,vec4(.25));
        float relief=smoothstep(.15,.57,regional.a);
        float steep=smoothstep(.005,.075,length(slope));
        float exposure=clamp(.8*curvature+.47*dot(terrainNormal-n,light),-.135,.135);
        // Only resolve facets larger than a pixel. Sample along the sun's
        // tangent to shade opposing faces of a broken ridge together.
        float facets=0.;
        float resolved=1.-smoothstep(.00047,.00165,footprint);
        if(resolved>0.){
            vec3 p=site*vec3(426.,284.,493.)+.87*variation.xyx;
            vec3 along=orbitTurn*(light-n*dot(n,light));
            float spur=orbitNoise(p);
            facets=resolved*(orbitNoise(p+.45*along)-spur);
            float fine=1.-smoothstep(.00016,.00068,footprint);
            if(fine>0.){
                vec3 shelf=orbitTurn*p*2.18+.35*spur;
                facets+=.55*fine*(orbitNoise(shelf+.37*(orbitTurn*along))-orbitNoise(shelf));
            }
        }
        float pigment=dot(variation,vec2(.115,.083));
        vec3 mineral=vec3(.069,.022,-.039)*variation.y*relief;
        float cut=facets*(.036+.18*relief+.16*steep);
        vec3 shade=vec3(exposure+cut+pigment*(.59+.57*relief))+mineral*(1.-rock);
        albedo*=1.+land*closeUp*mix(1.,.34,rock)*shade;
        float value=dot(albedo,vec3(.29,.59,.12));
        albedo=mix(albedo,vec3(value)*vec3(1.04,1.,.94),.16*closeUp*land*(1.-rock));
    }
    float h=length(orbitHome)-1.;
    // Allow a planet-sized distance to settle into the atlas parallax.
    // Collapsing the deck over one cloud thickness makes banks rush
    // across the surface of a small world as soon as we emerge.
    float top=flightDeck(.88);
    float deck=mix(flightDeck(.27),.0043,smoothstep(top,top+1.85,h));
    return solarLight(sea.normal,terrainNormal,ray,light,albedo,land,footprint,sea.incidence,
                      h,upperClouds(h),deck,activeInfo,activeClimate);
}

// One tilted spin axis for both the weather and the rings. Repeatable
// properties come from the same seed as the palette, independent of time.
float giantRandom(float seed,uint slot){
    uint x=uint(seed*16777216.)+slot*0x9e3779b9u;
    x=(x^(x>>16u))*0x7feb352du;
    x=(x^(x>>15u))*0x846ca68bu;
    return float((x^(x>>16u))&0xffffffu)/16777216.;
}
vec3 giantAxis(float seed){
    float yaw=6.2831853*giantRandom(seed,1u);
    float tilt=.22+.86*giantRandom(seed,2u);
    return vec3(sin(tilt)*cos(yaw),cos(tilt),sin(tilt)*sin(yaw));
}

// Inner dust, a brighter broad ring, a division, and an outlying ribbon.
// Smooth edges according to the projected radial footprint of a pixel.
float giantRings(float seed,float r,float width){
    float inner=1.13+.29*giantRandom(seed,3u);
    float span=.39+1.01*giantRandom(seed,4u);
    float t=(r-inner)/span;
    float w=max(.001,width/span);
    if(t<-.4 || t>1.4 || w>1.65)return 0.;
    float blur=min(.28,w);
    float band=smoothstep(-blur,.025+blur,t)*(1.-smoothstep(.986-blur,1.+blur,t));
    float split=.60+.16*giantRandom(seed,5u);
    float edge=abs(t-split);
    float gap=1.-smoothstep(.016-blur,.039+blur,edge);
    float radial=.43+.44*smoothstep(.08,.33,t)-.25*smoothstep(split-.02,split+.03,t);
    float grainA=orbitNoise(vec3(t*46.,33.*seed,41.));
    float grainB=orbitNoise(vec3(t*220.,113.*seed,27.));
    radial+=.135*grainA*(1.-smoothstep(.005,.04,w))+.105*grainB*(1.-smoothstep(.001,.008,w));
    radial*=1.-.93*gap*(1.-smoothstep(.035,.155,w));
    radial*=.59+.41*smoothstep(.001-blur,.012+blur,abs(t-.899));
    return clamp(radial*band,0.,.94)*(1.-smoothstep(.37,1.65,w));
}

// Ray / annulus intersection in body radii. Clip against the nearest
// opaque object, including the planet itself. Ring dust stays translucent
// and the far arc passes into the shadow cone on the night side.
vec4 giantRingLight(int i,vec3 ray,float pixel,float limit,float coverage){
    float radius=solarInfo[i].x,seed=solarInfo[i].z;
    vec3 pole=giantAxis(seed);
    vec3 view=solarLocal(i,ray);
    vec3 origin=-solarLocal(i,solarCenter[i])/radius;
    float cosView=dot(view,pole);
    if(abs(cosView)<.00001)return vec4(0.);
    float t=-dot(origin,pole)/cosView;
    if(t<=0. || (t*radius>=limit && coverage>=1.))return vec4(0.);
    vec3 at=origin+t*view;
    float r=length(at);
    if(r<.95 || r>3.39)return vec4(0.);
    float slope=dot(view,at)/(r*cosView);
    float width=t*pixel*sqrt(1.+slope*slope);
    float alpha=giantRings(seed,r,width);
    if(t*radius>=limit)alpha*=1.-coverage;
    alpha*=smoothstep(.001,.016,abs(cosView))*(1.-smoothstep(.21,.66,t*pixel));
    if(alpha<=0.)return vec4(0.);
    vec3 light=solarLocal(i,normalize(orbitSun-solarCenter[i]));
    float blur=.018+min(width,.21);
    float day=dot(at,light)<0.?smoothstep(1.-blur,1.+blur,length(cross(at,light))):1.;
    float opening=dot(light,pole);
    float brightness=.52+.42*sqrt(abs(opening));
    if(cosView*opening>0.)brightness*=.72;
    vec3 ice=mix(vec3(.971,.875,.747),solarTint[i],.41);
    vec3 color=ice*(.057+day*brightness)*(.81+.22*alpha);
    return vec4(color,alpha);
}

// Swirl the coordinate field around a localized elliptical low. Both
// the storm eye and the latitude bands share this displaced field, so
// the surrounding cloud ribbons curl around the eye instead of crossing it.
float giantVortex(inout vec3 p,float lon,float lat,float size,float twist,float warp){
    float radial=sqrt(1.-lat*lat);
    vec3 center=vec3(radial*cos(lon),lat,radial*sin(lon));
    float z=dot(p,center);
    if(z<.75)return 0.;
    vec3 east=vec3(-sin(lon),0.,cos(lon)),north=cross(east,center);
    vec2 uv=vec2(dot(p,east),dot(p,north)*1.89)/size;
    float r=length(uv);
    float reach=1.-smoothstep(.12,1.94,r+.17*warp);
    if(reach<=0.)return 0.;
    float spin=twist*reach*reach;
    uv=mat2(cos(spin),sin(spin),-sin(spin),cos(spin))*uv;
    p=normalize(center*z+size*(uv.x*east+uv.y*north/1.89));
    return 1.-smoothstep(.32,.91,r+.12*warp);
}

vec3 orbitJovian(int i,vec3 n,vec3 light,float incidence,float footprint){
    float seed=solarInfo[i].z;
    vec3 tint=solarTint[i];
    vec3 pole=giantAxis(seed);
    vec3 east=normalize(cross(pole,vec3(0.,1.,0.)));
    vec3 p=vec3(dot(n,east),dot(n,pole),dot(n,cross(east,pole)));
    float latitude=p.y;
    float shifts=orbitNoise(vec3(4.9*latitude,3.1,37.*seed));
    float spin=phase*.0013+seed*6.28+.17*shifts;
    p.xz=mat2(cos(spin),sin(spin),-sin(spin),cos(spin))*p.xz;

    float broad=1.-smoothstep(.04,.21,footprint);
    float detail=1.-smoothstep(.008,.056,footprint);
    float fine=1.-smoothstep(.0013,.012,footprint);
    float swirls=orbitField(p*vec3(7.,13.,7.)+seed*57.)*broad;
    float lat=.21+.34*giantRandom(seed,8u);
    float size=.128+.095*giantRandom(seed,9u);
    float eye=giantVortex(p,0.,-lat,size,2.55,swirls);
    float pale=giantVortex(p,2.8,.43,.135,-2.12,swirls);
    pale+=giantVortex(p,-1.73,.19,.089,-1.94,swirls);
    float drift=orbitField(p*vec3(8.,24.,8.)+swirls*1.48+seed*31.);
    float eddy=orbitField(p*vec3(27.,72.,27.)+drift*1.2+swirls*2.);
    float lace=orbitField(p*vec3(114.,331.,114.)+eddy*1.6+drift*3.);
    float turbulence=.22+.78*smoothstep(-.41,.46,swirls+.36*shifts);
    float belt=p.y+turbulence*(.055*swirls+.021*drift*detail+.006*eddy*fine);

    // Independent weather systems with different lengths, not a series
    // of periodic stripes. Neutral zones separate ragged darker belts.
    vec3 offset=vec3(17.,48.,74.)*seed;
    float fronts=orbitNoise(offset+vec3(0.,belt*(5.2+2.6*seed),.57*p.x));
    float zones=orbitNoise(offset+vec3(.65*p.z,belt*14.6,19.));
    float streaks=orbitNoise(offset+vec3(1.4*p.x,belt*43.1,2.3*p.z));
    float layer=.68*fronts*broad+.45*zones*detail+.26*streaks*fine;
    layer+=turbulence*(.27*drift*detail+.22*eddy*fine+.146*lace*(1.-smoothstep(.0006,.004,footprint)));
    layer+=.17*(1.-smoothstep(.04,.28,abs(belt)));
    float contrast=.68+.32*giantRandom(seed,12u);
    vec3 shadow=tint*mix(vec3(.56,.44,.39),vec3(.40,.54,.69),smoothstep(-.2,.15,tint.b-tint.r));
    vec3 cream=mix(tint,vec3(.982,.952,.901),.38);
    vec3 cloud=mix(shadow,cream,smoothstep(-.89,.74,.12+contrast*layer));
    vec3 rust=mix(tint*.65,vec3(.80,.358,.175),.54*smoothstep(-.3,.24,tint.r-tint.b));
    cloud=mix(cloud,rust+.095*drift*detail,.80*eye*broad);
    cloud=mix(cloud,cream+.057*drift*detail,.86*pale*broad);
    cloud=mix(cloud,tint*.55,.67*smoothstep(.66,.98,abs(belt)));
    cloud*=1.+.052*swirls+.064*eddy*fine;

    // Soft, matte multiple scattering in the gas. The limb darkens gently.
    // The same annulus that lights the sky casts a shadow across the bands.
    float sun=dot(n,light),slope=dot(pole,light);
    float day=smoothstep(-.12,.23,sun);
    if(latitude*slope<0. && abs(slope)>.009 && day>0.){
        float r=length(n-light*(latitude/slope));
        float shade=giantRings(seed,r,(footprint+.004)/abs(slope));
        day*=1.-.65*shade*smoothstep(.009,.05,abs(slope));
    }
    float soft=.81+.19*sqrt(clamp(incidence,0.,1.));
    return cloud*(.047+day*(.25+.74*sqrt(max(sun,0.)))*soft);
}
vec3 orbitPhotosphere(vec3 n,float incidence,float footprint){
    float cells=orbitField(n*12.+.074*phase);
    cells+=.48*orbitNoise(n*81.)*(1.-smoothstep(.002,.021,footprint));
    return mix(vec3(1.16,.58,.145),vec3(1.35,1.107,.866),smoothstep(.0,.96,incidence))+
           vec3(.08,.18,.24)*cells;
}

// Inside the high gas bands the camera can turn around and see the last
// patches of sky through the moving banks. Keep the noise fixed to the
// nearest giant so nearby billows move faster across the eye than far ones.
vec4 orbitGas(int i,vec3 ray){
    vec3 origin=-solarLocal(i,solarCenter[i])/solarInfo[i].x;
    vec3 view=solarLocal(i,ray);
    vec3 light=solarLocal(i,normalize(orbitSun-solarCenter[i]));
    vec3 up=origin/max(.001,length(origin));
    vec3 tint=solarTint[i];
    tint/=max(.001,max(tint.r,max(tint.g,tint.b)));
    float elevation=dot(up,view);
    float daylight=smoothstep(-.24,.43,dot(up,light));
    float glare=pow(max(dot(light,view),0.),7.);
    vec3 ambient=mix(tint,vec3(.57,.61,.73),.31)*(.13+.28*daylight);
    vec3 lit=mix(tint,vec3(1.,.964,.901),.56)*(.17+daylight*(.76+.32*glare));
    vec3 wind=vec3(.028,-.008,.013)*phase+solarInfo[i].z*47.;
    float depth=clamp(gasDepth,0.,1.);
    vec3 radiance=vec3(0.);
    float through=1.;
    for(int k=0;k<9;++k){
        float stepAlong=(float(k)+.5)/9.;
        float distanceAlong=.044*stepAlong*stepAlong;
        vec3 q=(origin+view*distanceAlong)*93.+wind;
        float plume=orbitField(q)+.22*orbitNoise(q*7.+wind);
        float cloud=smoothstep(-.22,.41,plume+.35*depth-.42*stepAlong*elevation);
        float sunward=orbitNoise(q+light*.58);
        float scatter=smoothstep(-.52,.60,plume-.68*sunward+.17*elevation);
        // Looking out through the top of the layer still shows space
        // while looking inward picks up the approaching cloud banks.
        float column=depth*mix(1.,depth,smoothstep(-.18,.48,elevation));
        float opacity=1.-exp(-column*(.039+.64*cloud)*(.48+stepAlong));
        radiance+=mix(ambient,lit,scatter)*through*opacity;
        through*=1.-opacity;
    }
    // No disc or star leaks through once the camera reaches cloud level.
    float fill=smoothstep(.44,1.,depth);
    radiance+=mix(ambient,lit,.39+.19*elevation)*through*fill;
    return vec4(radiance,1.-through*(1.-fill));
}

vec3 orbitalView(vec3 ray){
    float pixel=max(1.e-6,max(length(dFdx(ray)),length(dFdy(ray))));
    vec4 gas=vec4(0.);
    if(gasDepth>0.){
        int closest=-1;
        float smallest=1.e20;
        for(int i=0;i<solarCount;++i){
            if(solarInfo[i].y<1.5)continue;
            float r=length(solarCenter[i])/solarInfo[i].x;
            if(r<smallest){smallest=r;closest=i;}
        }
        if(closest>=0)gas=orbitGas(closest,ray);
        if(gas.a>=1.)return gas.rgb;
    }
    OrbitDisc home=orbitDisc(orbitHome,surfaceRadius,ray,pixel);
    OrbitDisc star=orbitDisc(orbitSun,orbitSizes.x,ray,pixel);
    OrbitDisc hit=home;
    int body=home.coverage>0.?1:0;
    if(star.coverage>0. && (body==0 || star.range<hit.range)){hit=star;body=2;}
    // Only the nearest solid disc can cover a ray. Keep distant planets
    // identifiable from behind, when only a dim crescent may be lit.
    vec3 marker=vec3(0.);
    int ringBody=-1;
    for(int i=0;i<solarCount;++i){
        float size=solarInfo[i].x;
        vec3 center=solarCenter[i];
        // Even when viewing away from a close planet, some of the ring
        // can lie ahead of the camera. Cull by impact before testing depth.
        if(solarInfo[i].y>1.5 && length(cross(ray,center))<3.4*size)ringBody=i;
        if(dot(ray,center)<=0.)continue;
        OrbitDisc disc=orbitDisc(center,size,ray,pixel);
        if(body!=0 && disc.range>=hit.range)continue;
        if(disc.coverage>0.){
            hit=disc;
            body=i+3;
            marker=vec3(0.);
        }
        // disc.pixel is one pixel in body radii. Retire the whole glow
        // as soon as the disc resolves, even on a backlit crescent.
        float weight=smoothstep(.58,1.7,disc.pixel);
        if(weight>0.){
            if(solarInfo[i].y>1.5)weight*=1.-.78*disc.coverage;
            marker+=weight*solarBeacon(i,ray,pixel);
        }
    }
    vec3 light=normalize(orbitSun-orbitHome);
    vec3 background=vec3(0.);
    if(hit.coverage<1.){
        background=vec3(.004,.005,.010)+galaxy(ray,pixel);
        if(dot(ray,orbitSun)>0. && star.impact<22.){
            float r=max(0.,star.impact-1.);
            vec3 corona=normalize(cross(ray,orbitSun/length(orbitSun))+vec3(.000001));
            float rays=.8+.27*orbitField(corona*18.+.013*phase)+
                       .16*orbitField(corona*37.+r*2.5-.056*phase);
            background+=vec3(1.,.73,.45)*(.86*exp(-r*4.5)*rays+.26*exp(-r*.85)+.072*exp(-r*.19));
        }
    }
    vec3 c=background;
    if(body!=0){
        float footprint=max(1.e-7,hit.pixel-pixel*hit.incidence)/max(.12,hit.incidence);
        if(body==1) c=orbitSurface(hit,ray,light,footprint);
        if(body==2) c=orbitPhotosphere(hit.normal,hit.incidence,footprint);
        if(body>=3){
            int i=body-3;
            if(solarInfo[i].y>1.5)
                c=orbitJovian(i,solarLocal(i,hit.normal),
                        solarLocal(i,normalize(orbitSun-solarCenter[i])),hit.incidence,footprint);
            else c=solarSurface(i,hit,ray,pixel);
        }
        c=mix(background,c,hit.coverage);
    }
    c+=marker;
    if(ringBody>=0){
        vec4 ring=giantRingLight(ringBody,ray,pixel,hit.range,body==0?0.:hit.coverage);
        c=mix(c,ring.rgb,ring.a);
    }
    if(!solarRock(activeInfo) && home.impact<1.085 && (body==0 || home.range<=hit.range)){
        float sky=smoothstep(-.24,.38,dot(home.normal,light));
        // At low orbit, a ray pointing just above the local horizontal
        // still crosses air. Approximate the remaining Gaussian slant column
        // on both sides of the tangent instead of clipping at a plane.
        float eyeHeight=max(0.,length(orbitHome)-1.);
        float falloff=mix(346.,124.,smoothstep(.018,.155,eyeHeight));
        float slope=dot(ray,orbitHome)*sqrt(falloff);
        float height=slope>0.?max(0.,home.impact-1.):eyeHeight;
        float column=slope>0.?1.-.5*exp(-slope):.5/(1.-slope);
        vec3 air=mix(vec3(.08,.22,.55),vec3(.37,.78,1.),sky);
        float rim=orbitBlend*(1.-smoothstep(1.9,2.55,eyeHeight));
        c+=air*(.085+.93*sky)*rim*(1.-home.coverage)*column*exp(-height*falloff);
    }
    return gas.rgb+c*(1.-gas.a);
}
