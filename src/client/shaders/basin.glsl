// Low sun on dunes, foothills and high ranges. All masks live on the terrain in metres.
float bedNoise(vec3 p) {
    float cell=max(length(dFdx(p)),length(dFdy(p)));
    return mix(strata(p),.5,smoothstep(.43,1.38,cell));
}
float rockNoise(vec3 p) {
    if(radius>500000.) return .58*strata(p)+.28*strata(p.yzx*2.)+.14*strata(p.zxy*4.);
    return .58*strata(p)+.28*strata(p.yzx*2.09)+.14*strata(p.zxy*4.32);
}

float sandVisibility(vec3 n,float z) {
    float facing=dot(n,currentSun);
    if(detailPass==0 || z<236. || z>860. || facing<=.015) return visibility(n);
    vec3 local=pos-basinOrigin-16.*upB-548.*southB+n*.078;
    vec3 span=vec3(352.,68.+266.*abs(currentSun.y),1100.);
    vec3 q=vec3(dot(local,currentX),dot(local,currentY),-dot(local,currentSun)-.023);
    vec3 at=.5+.5*q/span;
    float edge=max(abs(at.x-.5),abs(at.y-.5));
    if(edge>.48)return visibility(n);
    // Filter on the receiver plane rather than on the texture plane.
    // Adjacent samples on the same inclined dune must not occlude it.
    vec2 slope=vec2(dot(n,currentX),dot(n,currentY))*span.xy/(span.z*max(.13,facing));
    vec2 du=vec2(.86,1.04)/3072.;
    float light=0.;
    for(int j=-1;j<=1;++j)for(int i=-1;i<=1;++i){
        vec2 d=du*vec2(i,j);
        light+=texture(oldFarMap,at+vec3(d,dot(d,slope)));
    }
    float weight=smoothstep(236.,295.,z)*(1.-smoothstep(792.,860.,z))*(1.-smoothstep(.44,.48,edge));
    return mix(visibility(n),smoothstep(.29,.65,light/9.),weight);
}
bool reliefGround(out float weight,out vec4 layerColor) {
    weight=0.;
    layerColor=vec4(0.);
    float dist=length(pos-eye);
    bool pine=mat.x< -1.;
    bool regional=highBasin!=0;
    vec3 p,world=vec3(0.);
    float dry=0.,hills=0.,sandCover=clamp(mat.x*4.,0.,1.);
    if(regional) {
        vec3 v=pos-basinOrigin;
        p=vec3(dot(v,eastB),dot(v,upB),dot(v,southB));
        weight=smoothstep(16.,61.,dist)*(1.-smoothstep(525.,707.,abs(p.x)))
              *smoothstep(-235.,-85.,p.z)*(1.-smoothstep(2280.,2590.,p.z));
    } else {
        // A continuous blend from the actual surface sample. The viewer's
        // location, heading and choice of landmark never select a biome.
        dry=(1.-smoothstep(.21,.41,uv.z))*smoothstep(.32,.62,uv.y);
        float alpine=smoothstep(74.,167.,uv.x)*(1.-smoothstep(.50,.79,uv.y));
        float faces=smoothstep(.065,.37,1.-norm.y+.15*mat.z);
        hills=max(alpine,smoothstep(48.,123.,uv.x)*(.42+.58*faces));
        float rock=hills*mix(.35,.86,max(alpine,dry));
        // Let gravel aprons run a little way up the mesa skirts. Preserve
        // the bedding and fractures of the exposed walls above them.
        float flats=.43*dry*smoothstep(4.,22.,uv.x)*(1.-smoothstep(.14,.61,mat.z+.47*faces));
        weight=mix(max(rock,flats),.96,smoothstep(.22,.91,sandCover))
              *smoothstep(15.,67.,dist)*(1.-smoothstep(2370.,3480.,dist))
              *(1.-smoothstep(.06,.55,river));
        world=strataOrigin+mat3(worldX,worldY,worldZ)*pos;
        // Only the fine wind ripples need a preferred orientation. Use
        // the same local wind frame as the near sand for those.
        vec3 here=vec3(pos.xz,1.);
        p=vec3(dot(sandU,here),uv.x-32.,dot(sandV,here));
    }
    if(!pine && weight<=0.) return false;
    vec3 n=pine ? upB : normalize(norm);
    float up=max(0.,dot(n,upB));
    vec2 st=p.xz;
    if(regional) {
        st+=vec2(.34,.77)*p.y;
        st+=vec2(noise(st*.23),noise(st*.29))*1.16*smoothstep(880.,960.,p.z);
    }
    vec3 field=regional ? vec3(st,0.) : world;
    float sunward=dot(sun,upB);
    float night=1.-climate.x;
    float high=climate.y;
    float direct=sandVisibility(n,p.z)*smoothstep(-.01,.044,sunward)*(1.-.88*weather.x);
    float opening=broadShadows!=0 ? cloudLight() : 1.;
    float dust=bedNoise(field*.16);
    float speck=bedNoise(field*3.28);
    float grainy=bedNoise(field*8.75);
    float fine=(speck-.5)*.63+(grainy-.5)*.37;
    float h=p.y;
    vec3 c=vec3(0.);
    float foothill=pine ? 1. : regional ? smoothstep(811.,942.,p.z+21.*(dust-.5))
                      : smoothstep(.03,.72,hills)*(1.-smoothstep(.02,.51,sandCover));
    if(foothill<1.) {
        // Grazing sunlight resolves the small ripples on the windward face.
        // Filter them as a footprint grows longer than a half wavelength.
        // Crosswind gusts change the spacing and direction of successive
        // trains. Avalanching slip faces lose their ripples altogether.
        float gust,drift,deposit=0.,brink=0.;
        if(regional) {
            gust=layer(st*vec2(.094,.16));
            drift=noise(st*.55+gust*.52);
        } else {
            // Broad mineral sources remain fixed across chart changes.
            // Only the short, filtered ripple phase uses the wind frame.
            deposit=strata(world*.018+cloudSeed*183.);
            gust=.63*bedNoise(world*.086+deposit)+.37*dust;
            drift=bedNoise(world*.55+deposit*.52);
            // Positive normal divergence marks convex rims. Divide out
            // the screen footprint so a long lens cannot widen the rim.
            vec3 dx=dFdx(pos),dy=dFdy(pos);
            float bend=dot(dFdx(n),dx)/max(.00001,dot(dx,dx))
                      +dot(dFdy(n),dy)/max(.00001,dot(dy,dy));
            brink=smoothstep(.036,.215,bend)*(1.-sandBounce.x)
                 *smoothstep(.34,.78,drift+.47*(gust-.5));
        }
        // Measure the carrier before modulation. Gusts already contain
        // filtered samples, whose second screen derivatives are undefined.
        float mainPhase=dot(st,vec2(18.3,.77)),crossPhase=dot(st,vec2(23.8,-4.31));
        float wave=mainPhase+6.8*drift+10.*gust+1.67*noise(st*1.27);
        float crosswind=crossPhase+7.1*noise(st*.48)+3.9*gust;
        float ripple=mix(sin(wave)*(1.-smoothstep(.72,2.7,fwidth(regional?wave:mainPhase))),
                         sin(crosswind)*(1.-smoothstep(.72,2.7,fwidth(regional?crosswind:crossPhase))),
                         smoothstep(.31,.74,dust));
        ripple*=smoothstep(.42,.73, gust+.26*(drift-.5))*smoothstep(.84,.96,up);
        float incident=max(0.,dot(n,sun)+.006*ripple+.026*(dust-.5)+brink*.066*(drift-.45));
        // One diffuse bounce, estimated from the sand visible above the
        // receiver's tangent plane. Exposed brinks see cooler skylight,
        // sheltered hollows receive light from the opposing sand face.
        float occlusion=detailPass!=0 ? erosion.x : sandBounce.x;
        vec2 dip=detailPass!=0 ? 2.*erosion.yz-1. : sandBounce.yz*.62/max(.05,occlusion);
        vec2 lightDir=detailPass!=0 ? vec2(dot(sun,eastB),dot(sun,southB)) : sun.xz;
        float facing=dot(dip,lightDir)
                      +sunward*sqrt(max(0.,1.-dot(dip,dip)));
        float reflected=smoothstep(-.06,.58,facing)*smoothstep(-.015,.10,sunward);
        float bounce=occlusion*(.28+.72*reflected)*(1.-.84*weather.x);
        vec3 shade=mix(vec3(.164,.155,.192),vec3(.327,.318,.349),high);
        shade*=1.-.47*occlusion;
        shade+=vec3(.244,.119,.046)*bounce+vec3(.025,.013,.008)*dust;
        vec3 lit=mix(vec3(.833,.366,.112),vec3(.972,.748,.483),high);
        // Keep the slip-face terminator tight, with a pixel of coverage
        // at shallow crossings. Diffuse bounce stays in the shade.
        float penumbra=clamp(.65*fwidth(regional?incident:dot(n,sun)),.014,.078);
        float crest=smoothstep(.058-penumbra,.058+penumbra,incident);
        float sunlit=pow(clamp(incident*1.43,0.,1.),.61)*direct*crest;
        // At high sun, keep the gradient across long windward slopes.
        // Reserve the orange grazing lobe for sunrise and sunset.
        if(broadShadows!=0) {
            float noon=high*smoothstep(.20,.63,sunward);
            lit=mix(lit,vec3(.663,.479,.288),noon);
            sunlit=mix(sunlit,incident*direct*crest,noon)*opening;
        }
        shade+=vec3(.023,.020,.016)*smoothstep(.08,.65,dot(n,southB));
        // A thin cover of windblown sand picks up light on the brink.
        float crestLight=smoothstep(.19,.59,1.-up+.13*drift)*smoothstep(.2,.82,incident);
        vec3 sand=shade+lit*sunlit*(.96+.073*crestLight-.21*occlusion);
        sand+=.015*(dust-.5)+.033*fine+.002*ripple+.023*(gust-.5);
        // Keep the dry tussocks in irregular clumps on rolling ground.
        // A blade is directional up close, a patch of grass is not.
        vec3 s=regional ? vec3(p.xz,0.) : world;
        s.xy+=1.37*vec2(strata(s/13.),strata(s/22.+vec3(8.,8.,0.)));
        float root=.65*bedNoise(s*.21)+.35*bedNoise(s*.48);
        float turf=bedNoise(s*(regional ? vec3(4.61,.95,1.) : vec3(1.74)));
        float stem=bedNoise(s*(regional ? vec3(35.,2.2,1.) : vec3(6.8)));
        float stemLight=smoothstep(.33,.84,.58*root+.51*turf+.28*stem-.20);
        vec3 earth=vec3(.118,.094,.093)+vec3(.123,.075,.052)*(root+.58*stem);
        float light=direct*opening*sqrt(clamp(dot(n,sun)*3.1+.31*stem-.13,0.,1.));
        // Integrate the longer surface footprint on the alluvial apron.
        // Broad colonies break into clumps as the grass approaches the eye.
        float warp=.24*(regional ? root : deposit);
        float colony=bedNoise(s*vec3(.091,.13,.113)+vec3(warp,warp,0.));
        light*=.52+.58*smoothstep(.23,.64,colony);
        earth+=vec3(.657,.35,.171)*light*(.18+.93*stemLight);
        earth*=.70+.32*smoothstep(.10,.73,turf+.31*(stem-.5));
        earth+=vec3(.16,.147,.123)*fine+(.17*stem-.085);
        float bank=smoothstep(.018,.102,mat.x+.035*(root-.5));
        if(regional && p.z<295.)earth=mix(earth,earth*vec3(.945,.94,.902),root);
        if(!regional) {
            // Wind sorts the sand into warmer exposed faces, cooler heavy
            // grains in hollows and occasional pale patches on the brink.
            float ochre=smoothstep(.23,.78,deposit+.34*(gust-.5));
            sand+=sunlit*(vec3(.074,-.027,-.046)*(ochre-.5)
                          +vec3(.105,.066,.034)*brink);
            sand+=vec3(.052,.018,-.009)*bounce*ochre;
            sand*=1.-.16*occlusion*smoothstep(.22,.68,.58*deposit+.42*dust);

            // Gravel below the cliffs collects a dark varnish. Intermittent
            // washes interrupt it with finer, pale silt and broken margins.
            float wash=smoothstep(.16,.83,mat.y+.27*erosion.x+.24*(root-.5));
            float gravel=clamp(.69*erosion.y+.53*mat.z+.31*(1.-up),0.,1.);
            float gravelLight=.40+.60*light;
            earth+=dry*gravelLight*(vec3(.130,.051,-.009)*(ochre-.5)
                        +vec3(.187,.158,.134)*wash
                        -vec3(.158,.072,.017)*gravel*(1.-wash));
        }
        c=mix(earth,sand,bank);
    }
    if(foothill>0.) {
        vec3 lowland=c;
        float crack,stone,grit;
        if(regional) {
            vec2 face=vec2(p.x+.19*p.z,p.y+.38*p.z);
            face+=vec2(noise(face*.21),noise(.18*face))*2.7;
            crack=layer(face*vec2(1.37,.47));
            stone=layer(face*.42);
            grit=layer(st*.77);
        } else {
            vec3 face=world+vec3(strata(world*.21),strata(world*.18),dust)*1.85;
            // Stretch joints vertically, following the planet's local up.
            vec3 fault=face-.56*normalize(worldOrigin+mat3(worldX,worldY,worldZ)*pos)*(bedHeight-32.);
            crack=rockNoise(fault*1.19);
            stone=rockNoise(face*.42);
            grit=rockNoise(world*.77);
        }
        float rough=(crack-.5)*.54+(grit-.5)*.51+fine*.52;
        float incidence=max(0.,dot(n,sun)+rough*.50);
        float light=direct*pow(min(1.,incidence*1.54),.73);
        float cold=smoothstep(94.,137.,h+14.*(stone-.53)+12.*(dust-.5))*smoothstep(1450.,1660.,p.z);
        // Snow survives in the couloirs and blows off steep exposed ribs.
        float slope=up+.48*rough+.17*(stone-.5);
        float snow=cold*smoothstep(.43,.72,slope-.26*smoothstep(168.,213.,h)+.32*smoothstep(213.,326.,abs(p.x)));
        float stand=smoothstep(1170.,1420.,p.z)*(1.-smoothstep(1510.,1710.,p.z))
                     *smoothstep(.11,.49,stone+.15*grit);
        if(!regional) {
            cold=max(groundTint.a,smoothstep(98.,219.,h+17.*(stone-.5))*(1.-smoothstep(.39,.61,uv.y)));
            snow=cold*smoothstep(.41,.83,slope+.16*erosion.x+.07*erosion.y);
            if(driftCover>=0.) {
                cold=snowSupply;
                snow=driftCover*smoothstep(.36,.83,slope+.24*snowSupply);
            }
            stand=smoothstep(.23,.46,uv.z)*(1.-smoothstep(112.,174.,h))
                 *smoothstep(.42,.72,up)*smoothstep(.15,.60,stone+.17*grit);
        }
        light*=mix(.32,1.,smoothstep(.08,.65,incidence));
        // Broken cloud cover over the ridges and shade pooled beneath
        // the krummholz line. Wind drives broad patches across the spurs.
        if(broadShadows!=0) {
            light*=opening;
        } else {
            float mottling=regional ? layer(.008*st+.004*p.y+.002*phase)
                                    : rockNoise(.008*world+.002*phase);
            float clearing=smoothstep(.37,.68,mottling+.16*(grit-.5));
            light*=mix(.40+.65*clearing,.85+.18*clearing,cold);
        }
        vec3 shale=mix(vec3(.178,.17,.183),vec3(.147,.163,.19),cold);
        vec3 sunlit=mix(vec3(1.08,.472,.216),vec3(.741,.387,.206),cold);
        vec3 tree=mix(vec3(.156,.155,.168),vec3(.171,.169,.169),dust);
        if(broadShadows!=0) sunlit=mix(sunlit,vec3(.592,.498,.424),high*cold);
        vec3 rock=shale+sunlit*light*(.62+.46*rough);
        rock+=(.19+.38*light)*rough+.125*(stone-.5)+.036*(dust-.5);
        rock=mix(rock,tree+.15*rough+vec3(.239,.117,.055)*light,stand*.89);
        vec3 ice=vec3(.347,.398,.473)+vec3(1.19,.685,.321)*light+.105*rough;
        if(broadShadows!=0) {
            float day=high*smoothstep(.15,.55,sunward);
            vec3 powder=vec3(.372,.434,.519)+vec3(.626,.552,.431)*opening*direct
                       *(.21*smoothstep(.015,.33,incidence)+.79*incidence)+.058*rough;
            ice=mix(ice,powder,day);
        }
        if(driftCover>=0.) {
            // Carry the warm light across entire rock shoulders rather
            // than brightening each fracture on the shadowed face.
            float shoulder=smoothstep(.04,.61,dot(n,sun))*(1.-high)*direct;
            rock+=vec3(.168,.084,.022)*shoulder*cold;
            ice*=mix(vec3(.76,.89,.98),vec3(1.),smoothstep(-.62,.05,bankShelter));
        }
        c=mix(rock,ice,snow);
        float alpenglow=smoothstep(127.,213.,h)*smoothstep(.06,.62,incidence);
        c+=vec3(.383,.221,.056)*alpenglow*direct*(1.-high);
        // Recesses between folded spurs collect lit mist, while the rock
        // faces above the inversion remain clear. Both bands drift slowly.
        vec2 drift=vec2(.003,-.0008)*phase+cloudSeed*87.;
        float vapor=regional ? layer(p.xz*.006+drift) : rockNoise(world*.006+vec3(drift,0.));
        float filament=regional ? layer(p.xz*.014+p.y*.007+drift) : rockNoise(world*.014+vec3(drift,0.));
        float level=(h-107.-68.*(vapor-.45)-13.*(filament-.5))/36.;
        float bank=exp(-level*level)*(regional ? smoothstep(1180.,1840.,p.z) : smoothstep(300.,1390.,dist));
        float amber=clamp(.23+.73*vapor+.16*filament,0.,1.);
        vec3 glow=mix(vec3(.546,.539,.63),vec3(1.,.747,.49),amber);
        if(pine) {
            vec3 needles=tree+vec3(.129,.071,.03)*light+.073*(mat.y-.5);
            c=mix(needles,ice,mat.z*(.12+.19*mat.y));
            c=canopyBounce(c,dist,direct,mat.z);
        }
        c=mix(c,glow,bank*(.11+.33*smoothstep(.30,.74,vapor))*(1.-high)*(pine?.44:1.));
        vec3 daylight=broadShadows!=0 ? mix(vec3(.89,1.02,1.14),vec3(.96,1.,1.05),snow)
                                      : vec3(.85,1.03,1.28);
        c=mix(c,c*daylight,high);
        c=mix(lowland,c,foothill);
    }
    if(night>0.) {
        // Match the ground underfoot as the two terrain passes overlap.
        // The distant pass already contains the sand's diffuse shading.
        vec3 tint=mix(vec3(.19,.27,.46),vec3(.36,.45,.52),sandCover);
        c=mix(c,landscapeNight(c*tint,dot(n,sun)),night);
    }
    // Only the standalone basin has its own atmosphere. Procedural relief
    // is a material layer under the same air as the surrounding ground.
    if(regional) {
        float layers=smoothstep(680.,1680.,p.z);
        float mist=1.-exp(-dist*(.000065+.00021*layers+.00032*weather.x));
        vec3 haze=mix(vec3(.695,.705,.748),vec3(.59,.688,.817),high);
        haze+=vec3(.044,.015,-.014)*(1.-high)*smoothstep(.0,.7,dot(normalize(pos-eye),sun));
        c=mix(c,mix(haze,nightAir(),night),mist);
    }
    // Texture is attached to the slope, including through a jump or zoom.
    // The finer grains already drop out as their footprint becomes subpixel.
    c+=mix(.012,.046,climate.x)*fine*(1.-smoothstep(210.,810.,dist));
    if(regional && broadShadows!=0) {
        float peak=max(c.r,max(c.g,c.b));
        if(peak>.79) c*=(.79+.21*(1.-exp(-4.7619*(peak-.79))))/peak;
    }
    layerColor=vec4(c,.90);
    return true;
}
