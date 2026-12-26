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
        // Broad dampening along the skirting, below the bright capstone.
        // Use height from this building's base, not height above sea level.
        float skirt=1.-smoothstep(.15,1.42,uv.y+.23*drift);
        stone*=mix(vec3(1.),vec3(.58,.62,.67),skirt);
        float jointAA=max(fwidth(uv.x),fwidth(uv.y));
        if(id==49){
            vec2 joint=uv.xy*vec2(3.19,7.82);
            joint.x+=.5*mod(floor(joint.y),2.);
            vec3 firing=buildHash(floor(joint));
            float bed=strip(buildEdge(joint),.044,.019+jointAA*3.);
            float brick=1.-smoothstep(.024,.117,jointAA);
            stone*=1.+brick*(.24*(firing.x-.5)+vec3(.105,.044,.013)*(firing.y-.5));
            stone=mix(stone,vec3(.633,.531,.419),bed*brick*.73);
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
        float blind=smoothstep(.51,.76,r.x)*smoothstep(.45-r.y*.63-aa.y,.45-r.y*.63+aa.y,f.y);
        float mullion=strip(f.x,.016,aa.x)+.85*strip(f.y+.042,.016,aa.y);
        paneRGB=mix(paneRGB,vec3(.619,.557,.481),.66*blind);
        paneRGB=mix(paneRGB,stone*.69,min(1.,mullion)*fit*(1.-smoothstep(.04,.18,aa.x)));
        // At street level read the recess, a lit sill and an uneven blind
        // behind the glass. Fade out before the details become subpixel.
        float close=1.-smoothstep(.012,.065,max(aa.x,aa.y));
        if(close>.001) {
            vec2 inset=pane-abs(f);
            float inside=smoothstep(.0,.044,min(inset.x,inset.y));
            // Keep the reflection coherent across bays. Neighbouring
            // windows see the same opposite skyline at slightly different
            // heights. Blinds and dark curtains sit behind that reflection.
            vec3 view=reflect(ray,normal);
            float azimuth=dot(view.xz,vec2(.71,-.89))+.017*uv.x;
            float skyline=.053+.15*noise(vec2(azimuth*8.,1.))+seed*.15;
            float sky=smoothstep(-.27,.29,view.y-skyline+.22*f.y);
            vec3 bright=mix(vec3(.571,.764,.854),vec3(.98,.659,.409),.66*(1.-climate.y));
            vec3 reflectionColor=mix(vec3(.047,.104,.168),bright,sky);
            float glancing=pow(clamp(1.-abs(dot(normal,ray)),0.,1.),3.);
            float drape=(1.-smoothstep(.026,.08+.08*r.y,inset.x))*smoothstep(.59,.81,r.z);
            vec3 interior=mix(paneRGB*.72,vec3(.639,.465,.325),drape*.79);
            interior=mix(interior,vec3(.716,.612,.478),blind*.61);
            interior*=.59+.81*r.z;
            float transmission=.299+.31*glancing+(curtain?.17:0.);
            vec3 litPane=mix(interior,reflectionColor,transmission);
            float shade=1.-smoothstep(.006,.074,min(inset.x,pane.y-f.y));
            litPane*=.99-.46*shade;
            float transom=strip(f.y-pane.y*.5,.008,aa.y);
            float frame=clamp(mullion+transom,0.,1.);
            vec3 trim=mix(stone,vec3(.099,.088,.086),curtain?.61:.51);
            float edge=strip(f.y+.053,.005,aa.y)+strip(f.x+.013,.003,aa.x);
            litPane=mix(litPane,trim*(.82+.52*edge),frame);
            paneRGB=mix(paneRGB,litPane*(.49+.51*inside),close);
            if(!curtain){
                // Soft recessed joints, return shadows and two darker
                // vertical runoff stains under the ends of each sill.
                vec2 course=uv.xy/vec2(1.41,.642);
                course.x+=.5*mod(floor(course.y),2.);
                float joint=strip(buildEdge(course),.013,.004+jointAA);
                float streak=layer(uv.xy*vec2(4.7,.63));
                float run=strip(inset.x+.034,.035,.019+aa.x)
                         *(1.-smoothstep(.045,.205,abs(f.y+pane.y+.061)));
                float apron=strip(f.x,pane.x+.066,aa.x)*strip(f.y+pane.y+.084,.026,aa.y);
                float cap=strip(f.x,pane.x+.042,aa.x)*strip(f.y-pane.y-.042,.017,aa.y);
                float patina=(streak-.52)*.18+(buildHash(floor(course)).x-.5)*.09;
                stone*=1.+close*(.22*ledge+.096*cap-.29*apron-.166*run*streak+
                            patina-(id==49?0.:.205*joint*(1.-smoothstep(.027,.126,jointAA))));
            }
        }
        float occupancy=smoothstep(.95-.14*(1.-climate.y)-.3*(1.-climate.x),1.01,r.y)*smoothstep(.35,.71,r.z);
        float warm=occupancy*(.101+.155*(1.-climate.y)+.63*(1.-climate.x));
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
        vec2 slab=st/1.53;
        float pixel=length(fwidth(st));
        float seam=strip(buildEdge(slab),.009,.005+pixel*.26);
        float dust=buildHash(floor(slab)).g;
        float bevel=strip(buildEdge(slab)-.015,.006,.004+pixel*.26);
        float detail=1.-smoothstep(.034,.158,pixel);
        return vec3(.71,.68,.618)*(.786+.24*mottle+.112*dust+detail*(.127*chaff-.31*seam+.07*bevel));
    }
    // Six lanes. A double yellow line, a dashed white cadence and dark
    // wheel tracks continue at metre scale through each avenue section.
    float x=abs(st.x);
    float pixel=clamp(.48*fwidth(st.x),.015,.38);
    float off=mod(x+1.75,3.5)-1.75;
    float track=strip(abs(abs(off)-1.75)-.98,.31,.22);
    vec3 asphalt=vec3(.176,.216,.229)*(.79+.245*mottle-.088*track);
    float footprint=length(fwidth(st));
    float detail=1.-smoothstep(.014,.135,footprint);
    float scuff=noise(st*vec2(4.1,.315));
    // Dark joints between paving passes, polished wheel paths and
    // restrained stone flecks. Fade the fine aggregate before it shimmers.
    float chip=noise(st*84.);
    float grain=(1.-smoothstep(.008,.038,footprint))*(.181*(chip-.5)+.223*(chaff-.5));
    float tar=strip(off+.14*(scuff-.5),.027,pixel);
    asphalt*=1.+grain+detail*(.174*(scuff-.56)+.134*(noise(st*7.)-.52)-.171*tar);
    float white=strip(off,.081,pixel)*step(.77,x)*step(.55,fract(st.y/6.));
    float yellow=strip(x-.113,.049,pixel*.56);
    float pigment=.921-detail*(.036+.44*smoothstep(.57,.81,.36*scuff+.64*chaff));
    return mix(mix(asphalt,vec3(.812,.783,.676),white*.82*pigment),vec3(.907,.593,.124),yellow*.855*pigment);
}

// A continuous reflected horizon over the whole vehicle. Both glazing and
// clear coat see the same low-frequency sky, skyline and warm ground bounce.
// Use the reflection vector rather than a stripe painted into the door UVs.
vec3 roadReflection(vec3 r) {
    float sky=smoothstep(.055,.94,r.y);
    float facing=dot(r.xz,vec2(1.61,-1.23))+.056*uv.z+.036*uv.x;
    float shape=noise(vec2(facing*4.7,3.8));
    float horizon=r.y-.045+.041*uv.y-.048*shape;
    float wall=cityCover*(1.-smoothstep(.18+.34*shape,.26+.34*shape,horizon));
    float overcast=.27*weather.x;
    vec3 zenith=mix(vec3(.245,.484,.763),vec3(.55,.61,.67),overcast);
    vec3 haze=mix(vec3(.878,.924,.962),vec3(.956,.637,.413),1.-climate.y);
    vec3 daylight=mix(haze,zenith,sky);
    daylight+=.117*smoothstep(.49,.72,noise(r.xz*5.4+.51*r.y))*sky;
    vec3 street=vec3(.039,.057,.088)+vec3(.168,.185,.21)*shape;
    vec3 ground=mix(vec3(.061,.069,.088),vec3(.329,.264,.236),smoothstep(-.84,.0,horizon));
    vec3 reflection=mix(ground,mix(daylight,street,wall*.86),smoothstep(-.09,.105,horizon));
    reflection+=vec3(.251,.336,.422)*exp(-26.*abs(horizon-.104))*(.41+.59*shape);
    return reflection;
}

vec4 roadGlass(vec3 n,vec3 ray,vec3 r) {
    float edge=1.-clamp(abs(dot(n,ray)),0.,1.);
    float fresnel=edge*edge*edge;
    float skylight=smoothstep(-.2,.56,r.y);
    vec3 tint=vec3(.046,.106,.146);
    vec3 reflected=roadReflection(r);
    // Laminated glass. Attenuate the view through the second pane so
    // the cockpit has depth even when parked in front of a bright wall.
    vec3 glass=mix(tint,reflected,.23+.36*skylight+.25*fresnel);
    glass+=vec3(.92,.77,.54)*pow(max(0.,dot(r,sun)),150.);
    glass*=.14+.86*climate.x;
    float opacity=.33+.08*skylight+.45*fresnel;
    return vec4(glass,opacity);
}

vec3 rubberFinish(vec3 diffuse,float rim,float sunLobe) {
    vec3 rubber=diffuse*1.12+vec3(.054,.068,.094)*(rim+.46*sunLobe);
    if(mat.z<8.) return rubber;
    // Axle-local cylindrical mapping. Derive antialiasing from the linear
    // coordinates, not the wrapped angle, to avoid a line at the seam.
    float radius=mat.z-8.;
    vec2 p=vec2(uv.y-radius,uv.z)/radius;
    float radial=length(p);
    float pixel=length(fwidth(p));
    float detail=1.-smoothstep(.029,.099,pixel);
    float shoulder=smoothstep(.85,.997,radial);
    float wear=.36+.64*smoothstep(.0,.34,uv.y);
    rubber+=vec3(.073,.082,.094)*wear*(.64+.36*shoulder);
    if(detail>0. && radial>.49) {
        float angle=atan(p.y,p.x)*.15915494;
        // Moulded rings and broken raised lettering on the sidewall.
        float rib=smoothstep(.008,.012,abs(radial-.889))*(1.-smoothstep(.012,.029,abs(radial-.889)));
        float band=1.-smoothstep(.008,.021,abs(radial-.748));
        float stamps=(1.-smoothstep(.027,.047,abs(radial-.804)))
                     *smoothstep(.18,.28,abs(fract(angle*4.)-.5));
        float ridges=.46+.54*cos(angle*452.38934);
        float y=abs(uv.x)*19.;
        float blocks=abs(fract(angle*44.+.43*abs(fract(y*.5)-.5))-.5);
        float groove=1.-smoothstep(.041,.128,blocks);
        groove=max(groove,1.-smoothstep(.028,.129,abs(fract(y)-.5)));
        float relief=mix(.33*rib+.164*band+.32*stamps*ridges,.26-.667*groove,shoulder);
        rubber*=1.+detail*relief;
    }
    return rubber;
}

vec3 coachwork(int id,vec3 n,vec3 ray,vec3 base,vec3 diffuse,vec3 key,float light,float cover,float rocker){
    float grazing=1.-clamp(abs(dot(n,ray)),0.,1.);
    float rim=grazing*grazing*grazing;
    vec3 r=reflect(ray,n);
    float sheen=clamp(dot(r,sun),0.,1.);
    float lit=light*smoothstep(-.07,.22,dot(n,sun));
    float lobe=pow(sheen,14.)*lit;
    if(id==71) return rubberFinish(diffuse,rim,lobe);
    vec3 reflected=roadReflection(r)*(1.-.39*cover);
    float spec=pow(sheen,151.)*lit;
    if(id==60) {
        // Opaque mirrors, privacy glass on low-detail traffic and roof glass.
        return mix(vec3(.054,.096,.141),reflected,.35+.54*rim)+key*.54*spec;
    }
    if(id==62) {
        float edge=smoothstep(-.35,.5,r.y);
        vec3 metal=mix(diffuse*.62,reflected,.56+.24*edge);
        return metal+vec3(.073,.096,.115)*grazing+key*(spec+.172*lobe);
    }
    if(id==58 || id==59) return diffuse+reflected*.114+key*spec;
    if(mat.z>=8.) return diffuse*.81+reflected*.075+key*.17*lobe;
    vec2 stroke=vec2(.71*uv.x+uv.z,uv.y+.196*uv.x-.089*uv.z);
    float brush=layer(stroke*vec2(2.05,15.))-.5;
    // Pearl coat over pigment. The lower door rolls into a shaded sill.
    // Preserve the selected colour through the crest of a broad highlight.
    vec3 pigment=diffuse*(1.035+.152*brush)+base*.094*rocker;
    pigment*=mix(vec3(.694,.771,.872),vec3(1.),rocker);
    float top=smoothstep(.037,.74,n.y);
    float coat=id==69 ? .289 : id==70 ? .112 : .165;
    float fresnel=.056+.68*rim;
    vec3 varnish=mix(pigment,reflected,clamp((.64+.36*rocker)*coat+fresnel,.0,.844));
    varnish+=key*(.942*spec+.105*lobe)+(.119*base+.033)*top*rocker;
    // Broad broken ground and sky returns give the shoulder and the
    // rolled panels below it distinct shapes even on a dark finish.
    float accent=.81+.19*noise(vec2(uv.z*.62+uv.x*.73,uv.y*.74));
    float belt=smoothstep(-.052,.128,n.y)*(1.-smoothstep(.15,.432,n.y));
    float shade=(1.-smoothstep(-.23,-.02,n.y));
    varnish+=accent*rocker*(vec3(.094,.134,.181)*belt+vec3(.101,.069,.056)*shade);
    varnish+=vec3(.086,.104,.128)*grazing*grazing;
    return varnish;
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
uniform vec3 carBase[8],carLong[8],carSide[8],carUp[8];
uniform float carFade[8];
float carShadow(vec3 point) {
    float dark=0.;
    for(int i=0; i<carCount; ++i) {
        vec3 gap=point-carBase[i];
        // Project into the actual wheel plane, including pitch and roll.
        float lift=abs(dot(gap,carUp[i]));
        vec2 p=abs(vec2(dot(gap,carLong[i]),dot(gap,carSide[i])));
        if(lift>.89 || p.x>1.4 || p.y>1.6) continue;
        vec2 q=max(p-vec2(.47,.33),0.)*vec2(1.32,.96);
        float chassis=.72*(1.-smoothstep(.03,1.,length(q)))*(1.-smoothstep(.04,.89,lift));
        float wheel=(1.-smoothstep(.035,.44,length((p-vec2(.63,.78))*vec2(1.8,1.))));
        dark=max(dark,carFade[i]*(chassis+.54*wheel*(1.-smoothstep(.02,.27,lift))));
    }
    return 1.-.57*dark;
}

vec3 cityLight(vec3 n,vec3 ray,vec3 base,float glass,float light,float cover){
    bool facade=mat.y<52.5;
    bool leaf=mat.y>52.5 && mat.y<56.5;
    float up=smoothstep(-.54,.91,n.y);
    float altitude=eyeHeight+pos.y-eye.y;
    float dusk=1.-climate.y;
    float exposed=facade ? (uv.z< -1. ? smoothstep(.0,75.,uv.y) : smoothstep(.0,.88,uv.z)) : up;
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
        vec3 fill=mix(vec3(.081,.058,.039),vec3(.067,.087,.124),exposed);
        color+=fill*(.52+.32*glass)*(1.-.48*cover);
        // The bottom storeys receive a warm bounce off the pavement,
        // while higher windows brighten with the reflected sky.
        color+=vec3(.172,.111,.064)*base*(1.-exposed)*(1.-.63*glass);
        color*=.74+.26*smoothstep(.0,1.29,uv.y);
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
    if(finishId==61){
        float wet=weather.x;
        float edge=1.-abs(dot(n,ray));
        vec3 reflection=reflect(ray,n);
        float gleam=pow(max(0.,dot(sun,reflection)),36.)*light;
        float shine=.072+.39*wet;
        color*=1.-.226*wet;
        color+=shine*(.74+.26*up)*(1.-.71*cover)*
               (vec3(.215,.278,.361)*edge*edge+direct*.77*gleam);
    }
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
