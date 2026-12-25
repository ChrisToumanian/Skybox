// Facades are evaluated in stretched metres. Filter the lights, edges and
// spandrels separately so small towers resolve into colour at the horizon.
float strip(float x,float width,float pixel){
    return 1.-smoothstep(width-pixel,width+pixel,abs(x));
}
vec3 citySurface(int id,vec3 normal,vec3 ray,inout vec3 glow,inout float glass){
    float seed=mat.z;
    if(id<=52){
        vec3 stone=id==46?vec3(.991,.932,.815):id==47?vec3(.174,.287,.345):
            id==48?vec3(.841,.732,.598):id==49?vec3(.487,.339,.268):
            id==50?vec3(.838,.746,.619):id==51?vec3(.725,.493,.278):vec3(.808,.795,.758);
        stone=mix(stone,vec3(.517,.592,.622),.28*smoothstep(.31,.95,seed));
        stone*=.80+.337*seed;
        if(abs(normal.y)>.6) return stone*.72;
        vec2 p=uv.xy/vec2(id==46?1.:id==47?1.47:id==51?2.7:2.43,id==46?4.33:3.35);
        if(id!=46) {
            p.x+=.5;
            p.x*=mix(.832,1.09,seed);
            p.y*=mix(.878,1.09,fract(seed*2.74));
        }
        vec2 cell=floor(p);
        vec2 f=fract(p)-.5;
        vec2 aa=clamp(.55*fwidth(p),.002,.32);
        float fit=1.-smoothstep(.32,1.24,max(fwidth(p).x,fwidth(p).y));
        vec3 r=buildHash(cell+seed*52.73);
        bool curtain=id==47||id==51;
        float drift=layer(uv.xy*vec2(.041,.019)+seed*13.);
        // The clear northern sky reflects in unlit ribbon windows. Break
        // up long strips with blinds, dark service bays and warm desk light.
        if(curtain) stone*=.80+.22*drift;
        stone*=.944+.111*drift+.058*(noise(uv.xy*.63)-.5);
        if(id==49){
            vec2 joint=uv.xy*vec2(3.3,7.4);
            joint.x+=.5*mod(floor(joint.y),2.);
            stone*=1.+(.15*noise(floor(joint))-.09+.144*strip(buildEdge(joint),.05,.025))*
                (1.-smoothstep(.05,.41,length(fwidth(joint))));
        }
        vec2 pane=id==46?vec2(.34,.34):id==47?vec2(.463,.411):id==51?vec2(.336,.496):
                  id==52?vec2(.319,.32):id==49?vec2(.277,.35):vec2(.245,.305);
        if(!curtain && id!=46) {
            // Alternating double windows and occasional blind masonry piers.
            f.x+=.037*sign(mod(cell.x,2.)-.5);
            if(mod(cell.x+floor(seed*4.),7.)==0. && id==48) pane.x=.11;
        }
        float hole=strip(f.x,pane.x,aa.x)*strip(f.y,pane.y,aa.y);
        // Keep the reflected sky, blinds and room lights on the street
        // side. Only an interior ray sees through to the glazed sheet.
        if(uv.z< -1. && dot(norm,ray)>0.) {
            vec2 rim=pane-abs(f);
            bool bars=abs(f.x)<.013 || abs(f.y+.042)<.011;
            if(!bars && min(rim.x,rim.y)>.016 && uv.y>.34) discard;
        }
        float bevel=strip(f.x,pane.x+.026,aa.x)*strip(f.y,pane.y+.026,aa.y);
        float ledge=strip(f.y+pane.y+.042,.032,aa.y)*strip(f.x,pane.x+.065,aa.x);
        stone*=1.+fit*(.10*ledge-.45*(bevel-hole)-.11*strip(f.y-.458,.023,aa.y));
        if(id==51) stone*=.79+.37*smoothstep(.21,.5,abs(f.x));
        if(id!=46 && !curtain) stone*=.94+.06*smoothstep(.035,.10,mod(p.y/4.,1.));
        float reflection=.39*drift+.56*noise(vec2(cell.x*.147+seed*9.,cell.y*.062))+.11*r.x;
        vec3 paneRGB=mix(vec3(.03,.079,.116),vec3(.351,.526,.617),smoothstep(.31,.82,reflection));
        if(!curtain) paneRGB*=.51+.389*seed;
        paneRGB+=vec3(.052,.072,.076)*r.z;
        float blind=smoothstep(.64,.79,r.x)*step(.5-r.y*.48,f.y);
        float mullion=strip(f.x,.016,aa.x)+.85*strip(f.y+.042,.016,aa.y);
        paneRGB=mix(paneRGB,vec3(.619,.557,.481),.66*blind);
        paneRGB=mix(paneRGB,stone*.69,min(1.,mullion)*fit*(1.-smoothstep(.04,.18,aa.x)));
        // At street level read the recess, a lit sill and an uneven blind
        // behind the glass. Fade out before the details become subpixel.
        float close=1.-smoothstep(.009,.061,max(aa.x,aa.y));
        if(close>.001) {
            vec2 inset=pane-abs(f);
            float inside=smoothstep(.0,.044,min(inset.x,inset.y));
            float transom=strip(f.y-pane.y*.5,.013,aa.y);
            vec3 reflected=vec3(.145,.198,.267)*smoothstep(-.15,.14,f.y+.18*ray.y+.31*(r.z-.5));
            float edge=1.-smoothstep(.013,.09,min(inset.x,pane.y-f.y));
            paneRGB=mix(paneRGB,(paneRGB*.72+reflected+vec3(.18,.136,.086)*blind)
                        *(.58+.42*inside)*(1.-.38*edge-.36*transom),close);
            float joint=strip(buildEdge(uv.xy/vec2(1.55,.73)),.011,.005+aa.y*4.);
            float streak=layer(uv.xy*vec2(3.9,.29));
            float apron=strip(f.x,pane.x+.06,aa.x)*strip(f.y+pane.y+.086,.026,aa.y);
            stone*=1.+close*(.047*ledge-.21*apron
                       +.13*(streak-.52)-(curtain||id==49?0.:.095*joint));
        }
        float occupancy=smoothstep(.95-.14*(1.-climate.y)-.3*(1.-climate.x),1.01,r.y)*smoothstep(.35,.71,r.z);
        float warm=occupancy*(.045+.14*(1.-climate.y)+.67*(1.-climate.x));
        if(id==46 && mod(cell.y,15.)<1.) paneRGB*=.61;
        glass=mix(4.*pane.x*pane.y,hole,fit);
        glow=vec3(1.,.671,.363)*glass*warm*(.53+r.x*.48);
        return mix(stone,paneRGB,glass);
    }
    if(id<=56){
        vec3 tint=id==53?vec3(.156,.284,.148):id==54?vec3(.313,.366,.172):
                  id==55?vec3(.171,.307,.238):vec3(.534,.404,.163);
        tint*=.86+.38*seed;
        if(uv.x<0.){
            // Reuse the hand-shaped broadleaf twigs of the wild trees.
            vec2 spray=texture(leaves,foliageUV(26.,uv.xy+vec2(2.,0.)),-.58).rg;
            if(spray.r<.325) discard;
            float freshtip=.56*uv.y+.44*spray.g/spray.r;
            return tint*mix(vec3(.69,.77,.78),vec3(1.48,1.32,1.08),freshtip);
        }
        // Warp the dapple pattern across the boughs. Project the smaller
        // marks on a second plane so a view under the crown stays soft.
        vec2 p=pos.xz+pos.y*vec2(.56,-.75);
        vec2 q=pos.xy+pos.z*vec2(-.68,.81);
        vec2 drift=vec2(noise(q*1.13),noise(p*.92));
        float brush=noise(p*1.64+drift*1.82);
        float tuft=noise(q*vec2(4.59,6.84)+drift*2.43);
        float detail=1.-smoothstep(.04,.19,length(fwidth(q)));
        float fleck=noise(p*vec2(11.8,17.6)+tuft*1.45);
        float mark=smoothstep(.36,.71,.47*brush+.53*tuft+detail*.29*(fleck-.5));
        float exposure=uv.x*(.82+.31*uv.y)*(.84+.19*uv.z);
        return tint*exposure*mix(vec3(.73,.79,.85),vec3(1.37,1.25,1.11),mark);
    }
    if(id==57) return vec3(.254,.178,.116)*(.69+.61*layer(uv.xy*vec2(13.,2.)));
    if(id==58 || id==59){
        bool head=id==58;
        vec3 lamp=head ? vec3(1.,.887,.711) : vec3(.89,.055,.026);
        if(mat.z>1.5){
            float detail=1.-smoothstep(5.,23.,length(pos-eye));
            float groove=cos(uv.y*415.)*.053+cos(uv.x*143.)*.06;
            float optic=.53+.47*max(0.,-dot(normal,ray))+.28*smoothstep(.55,1.,abs(cos(uv.x*34.)));
            lamp*=.9+detail*(groove*.44+optic-.96);
            if(mat.z>3.5){
                // The lens still reflects light when its bulb is off.
                bool lit=mat.z>5.5;
                glow=lit ? lamp*(head ? 1.23 : .52) : vec3(0.);
                return lamp*(lit ? .72 : .21)*(.78+.31*detail*optic);
            }
            glow=lamp*((head?.69:.51)-.38*climate.y);
            return lamp*(.51+.33*detail*optic);
        }
        glow=lamp*(1.45-.93*climate.y);
        return glow*.71;
    }
    if(id==71) return vec3(.069,.068,.079);
    if(id==60) {glass=.96;return vec3(.082,.193,.242);}
    if(id==62) return vec3(.546,.592,.612);
    if(id==63) return vec3(1.,.564,.039);
    if(id==64) return vec3(.952,.945,.922);
    if(id==65) return vec3(.061,.114,.162);
    if(id==69) return vec3(.041,.048,.063);
    if(id==70) return vec3(.386,.565,.427);
    vec2 st=uv.xy;
    float mottle=layer(st*.37);
    float chaff=noise(st*31.);
    if(id==67) return vec3(.286,.361,.151)*(.49+.62*mottle+.27*chaff);
    if(id==68) return vec3(.747,.653,.511)*(.72+.26*mottle+.27*chaff);
    if(id==66){
        float seam=strip(buildEdge(st/1.53),.009,.006+length(fwidth(st))*.26);
        return vec3(.71,.68,.618)*(.842+.18*mottle+.093*chaff-.19*seam);
    }
    // Six lanes. A double yellow line, a dashed white cadence and dark
    // wheel tracks continue at metre scale through each avenue section.
    float x=abs(st.x);
    float pixel=clamp(.48*fwidth(st.x),.015,.38);
    float off=mod(x+1.75,3.5)-1.75;
    float track=strip(abs(abs(off)-1.75)-.98,.31,.22);
    vec3 asphalt=vec3(.131,.22,.235)*(.71+.27*mottle+.24*chaff-.106*track);
    float detail=1.-smoothstep(.014,.135,length(fwidth(st)));
    float scuff=noise(st*vec2(4.1,.315));
    asphalt*=1.+detail*(.13*(scuff-.56)+.083*(noise(st*7.)-.52));
    float white=strip(off,.081,pixel)*step(.77,x)*step(.55,fract(st.y/6.));
    float yellow=strip(x-.113,.049,pixel*.56);
    float pigment=1.-detail*(.065+.21*smoothstep(.65,.91,.36*scuff+.64*chaff));
    return mix(mix(asphalt,vec3(.85,.84,.73),white*.84*pigment),vec3(.933,.654,.186),yellow*.87*pigment);
}

// Two lobes for the paint and clear finish. Broad warm/cool ribbons and
// broken, softbox-like reflections read across the silhouette on a turn.
// Evaluate this only on nearby cars. No scene captures or cube map updates.
vec3 coachwork(int id,vec3 n,vec3 ray,vec3 base,vec3 diffuse,vec3 key,float light,float cover,float rocker){
    float grazing=1.-clamp(abs(dot(n,ray)),0.,1.);
    vec3 r=reflect(ray,n);
    float top=smoothstep(-.24,.52,r.y);
    float sky=smoothstep(.07,.97,r.y);
    float sheen=clamp(dot(r,sun),0.,1.);
    vec3 gold=mix(vec3(1.1,.92,.76),vec3(1.04,.672,.328),1.-climate.y);
    vec3 skyCol=mix(vec3(.85,.913,.93),vec3(.24,.494,.751),sky);
    vec3 band=mix(vec3(.104,.12,.154),vec3(.244,.194,.169),smoothstep(-.83,-.19,r.y));
    vec3 reflected=mix(band,skyCol,top);
    // Vary reflected shapes with view angle and with position across a
    // panel. Large shapes and a narrow highlight along the belt line.
    float azimuth=dot(r.xz,vec2(2.72,-1.71))+dot(uv.xz,vec2(.068,.039));
    float sill=r.y+.033*uv.y+.017*sin(azimuth*7.);
    float blocks=smoothstep(.09,.34,abs(sin(azimuth*2.71)));
    float breaks=mix(.80,1.,smoothstep(.07,.74,abs(sin(azimuth*7.))));
    float mass=cityCover*(1.-smoothstep(.21,.44,sill))*smoothstep(-.14,-.015,sill);
    reflected=mix(reflected,vec3(.093,.136,.202)+vec3(.184,.156,.112)*blocks*breaks,mass*.67);
    reflected+=gold*.43*smoothstep(.23,.32,sill)*(1.-smoothstep(.32,.52,sill))*(.52+.48*blocks);
    reflected+=vec3(.43,.56,.66)*exp(-abs(sill-.021)*29.)*breaks*.48;
    reflected*=1.-.37*cover;
    float spec=pow(sheen,129.)*light;
    float lobe=pow(sheen,11.)*light;
    if(id==60) {
        // Smoke glass has a dark upper seal and a blue-green inner tint.
        vec3 glass=mix(vec3(.058,.126,.167),vec3(.027,.047,.081),smoothstep(.93,1.63,uv.y));
        // A reflected roofline and diagonal sky streaks move over the
        // glass, independently of the deeper cabin shadow.
        float stripe=dot(uv.xz,vec2(.84,.78))+uv.y*.95+azimuth*.35;
        float canopy=smoothstep(.98,1.46,uv.y+.2*r.y);
        glass+=vec3(.047,.091,.119)*(1.-canopy);
        float skyline=.17*noise(vec2(floor(azimuth*6.),3.))+.25;
        float row=smoothstep(skyline-.02,skyline+.01,r.y);
        glass+=vec3(.074,.10,.133)*row*cityCover;
        float glint=exp(-abs(stripe-.8)*7.)+.59*exp(-abs(stripe-.52)*31.);
        return mix(glass,reflected,.223+.53*grazing*grazing)+.117*glint+key*.64*spec;
    }
    if(id==62)
        return mix(diffuse*.69,reflected*.91,.68)+vec3(.13,.147,.172)*grazing+key*spec;
    vec2 stroke=vec2(.64*uv.x+uv.z,uv.y+.252*uv.x-.117*uv.z);
    float brush=layer(stroke*vec2(2.05,13.))-.51;
    if(id==71) {
        float rim=pow(grazing,3.);
        return (diffuse*.86+vec3(.075,.073,.089)*(rim+.064*brush)+.037*lobe);
    }
    if(id==58 || id==59) return diffuse+reflected*.105+key*spec;
    float f=.063+.63*pow(grazing,3.);
    float coat=id==69 ? .26 : id==70 ? .117 : .169;
    vec3 pigment=diffuse*(1.04+.135*brush)+base*.095*rocker;
    pigment=mix(pigment,pigment*vec3(.63,.734,.842),.45*(1.-rocker));
    vec3 clear=mix(pigment,reflected,clamp(coat+f,0.,.85));
    clear+=key*(.94*spec+.146*lobe);
    clear+=vec3(.089,.095,.126)*grazing*grazing;
    return clear;
}

// Two low beams share a cutoff and a direction. Evaluate only on real
// surfaces in front of the bumper, with no bright shaft or camera sprite.
uniform int headCount;
uniform vec3 headOrigin[4],headAxis[4],headSide[4];
vec3 roadLight(vec3 point,vec3 n,vec3 base){
    float light=0.;
    for(int i=0;i<headCount;++i){
        float size=length(headAxis[i]);
        vec3 forward=headAxis[i]/size;
        vec3 delta=(point-headOrigin[i])/size;
        float z=dot(delta,forward);
        if(z<=0. || z>43. || dot(delta,delta)>1.42*z*z+4.) continue;
        float spacing=length(headSide[i]);
        vec3 side=headSide[i]/spacing;
        float slope=dot(delta,cross(forward,side))/(.38+z);
        float cone=smoothstep(-.52,-.165,slope)*(1.-smoothstep(-.042,.006,slope));
        float offset=abs(dot(delta,side))-spacing;
        float x=abs(offset)/(.17+.27*z);
        float width=.28*(1.-smoothstep(.5,1.7,x))+.72*(1.-smoothstep(.1,.83,x));
        float falloff=smoothstep(.12,1.4,z)*(1.-smoothstep(29.,43.,z))/(1.+.0019*z*z);
        light+=cone*width*falloff*(.56+.81*max(0.,-dot(n,normalize(delta))));
    }
    return vec3(1.,.918,.79)*base*light*(1.61-.94*climate.x);
}

uniform int carCount;
uniform vec3 carBase[8],carLong[8],carSide[8];
float carShadow(vec3 point) {
    float dark=0.;
    for(int i=0; i<carCount; ++i) {
        vec3 gap=point-carBase[i];
        float size=carSide[i].z;
        if (abs(gap.y)>.45*size || dot(gap.xz,gap.xz)>14.*size*size) continue;
        vec2 heading=carLong[i].xy;
        vec2 local=vec2(dot(gap.xz,heading)*carLong[i].z,dot(gap.xz,vec2(heading.y,-heading.x))*carSide[i].x);
        vec2 box=max(abs(local)-vec2(.73,.69),0.)*vec2(1.51,1.);
        dark=max(dark,(1.-smoothstep(.0,.71,length(box)))*carSide[i].y);
    }
    return 1.-.57*dark;
}

vec3 cityLight(vec3 n,vec3 ray,vec3 base,float glass,float light,float cover){
    bool facade=mat.y<52.5;
    bool leaf=mat.y>52.5 && mat.y<56.5;
    float up=smoothstep(-.54,.91,n.y);
    float altitude=eyeHeight+pos.y-eye.y;
    float dusk=1.-climate.y;
    float exposed=facade ? smoothstep(.0,.88,uv.z) : up;
    float nl=max(0.,dot(n,sun));
    float occlusion=(1.-.43*cover)*(.79+.21*up);
    vec3 ambient=mix(vec3(.398,.593,.689),vec3(.68,.769,.818),exposed);
    vec3 direct=mix(vec3(1.18,.975,.763),vec3(1.33,.709,.215),dusk);
    // Account for the height of the surrounding street canyon outside
    // the shadow cascades. Keep the roofline exposed in raking sun.
    float street=1.-smoothstep(72.,94.,altitude+32.*(fract(mat.z)-.5));
    float shade=cityCover*street*pow(dusk,.54);
    float sunlit=light*(.84*nl+.16*smoothstep(.035,.55,nl))*(1.-.99*shade);
    ambient*=mix(vec3(.986,1.,1.),vec3(.896,.928,.989),shade);
    vec3 color=base*(ambient*occlusion + sunlit*direct);
    color+=vec3(.023,.038,.065)*up*occlusion;
    if(facade){
        float hue=mat.z;
        color*=mix(vec3(.83,.89,.946),vec3(1.096,1.056,1.),hue);
        color+=vec3(.054,.098,.116)*(1.-exposed)*(.46+.54*glass);
    }
    if(leaf){
        // Sky filters through the underside. Use wrapped light instead of
        // switching abruptly between backlit and frontlit leaves.
        float crown=smoothstep(.27,.91,uv.z);
        float edge=1.-abs(dot(n,ray));
        float variation=noise((pos.xy+pos.z*vec2(.83,-.49))*.056);
        color*=vec3(.987,.912,.798)*(.38+.243*up);
        color*=mix(vec3(.86,.955,1.06),vec3(1.285,1.106,.852),variation);
        color+=base*vec3(.75,.89,.67)*(.13+.21*up*nl+.12*edge*edge);
        color*=.72+.32*crown;
        if(uv.x<0.) color+=base*vec3(.28,.25,.12)*(.32+uv.y)*(.4+.6*light);
    }
    int finishId=int(mat.y+.5);
    if((finishId==61 || finishId==66) && distance(pos,eye)<26.) color*=carShadow(pos);
    if(mat.z>1.5) {
        float distanceToEye=length(pos-eye);
        float closeUp=1.-smoothstep(31.,78.,distanceToEye);
        float rocker=smoothstep(.14,.91,uv.y);
        color*=mix(vec3(.51,.52,.62),vec3(1.035,1.,1.),rocker);
        if(closeUp>0.) {
            vec3 finish=coachwork(finishId,n,ray,base,color,direct,light,cover,rocker);
            color=mix(color,finish,closeUp);
        }
        return mix(base*vec3(.082,.135,.208)+.005,color,climate.x);
    }
    if(finishId==65 || finishId==63 || finishId==69 || finishId==70) {
        vec3 r=reflect(ray,n);
        float fresnel=.09+.54*pow(1.-abs(dot(ray,n)),3.);
        vec3 reflected=mix(vec3(.049,.062,.08),vec3(.43,.62,.76),smoothstep(-.2,.56,r.y));
        color=mix(color,reflected,fresnel)+direct*pow(max(0.,dot(r,sun)),74.)*light;
    }
    if(glass>.001 || finishId==62){
        vec3 r=reflect(ray,n);
        float side=pow(1.-abs(dot(ray,n)),3.);
        float spec=pow(max(dot(r,sun),0.),58.)*light;
        color+=(vec3(.032,.083,.113)*(.23+.78*up+side)+direct*spec*.73)*max(glass,.55);
    }
    return mix(base*.174*vec3(.58,.73,1.)+.009,color,climate.x);
}
