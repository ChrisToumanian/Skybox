// Facades are evaluated in stretched metres. Filter the lights, edges and
// spandrels separately so small towers resolve into colour at the horizon.
float strip(float x,float width,float pixel){
    return 1.-smoothstep(width-pixel,width+pixel,abs(x));
}
// Directional sky and ground return, shared across neighbouring panes.
// Stay in the chart's light frame so door motion and head turns both
// move the reflection, without a second scene render or another sampler.
vec3 windowDaylight(vec3 r) {
    float facing=max(0.,dot(r,sun));
    float warm=facing*facing*facing;
    float height=max(0.,r.y);
    float relief=noise(r.xz*5.7+cloudSeed);
    float line=.115*(relief-.42)+.028*noise(r.xz*49.)+.19*cityCover*relief;
    float clear=smoothstep(-.054,.065,r.y-line);
    vec3 rim=mix(vec3(.953,.684,.547),vec3(.97,.945,.884),climate.y);
    vec3 high=mix(vec3(.285,.338,.512),vec3(.186,.493,.712),climate.y);
    vec3 sky=mix(rim,high,1.-exp(-3.1*height));
    float cloud=noise(r.xz/(.32+height)*4.7+phase*vec2(.004,.002));
    sky=mix(sky,rim,.43*smoothstep(.39,.76,cloud));
    sky+=vec3(.24,.153,.058)*warm;
    vec3 land=mix(vec3(.098,.149,.157),vec3(.295,.282,.216),relief);
    land=mix(land,vec3(.173,.284,.202),humidAir*.52);
    vec3 horizon=mix(land,sky,clear);
    float veil=min(1.,.68*weather.x+.44*weather.y+.57*weather.z);
    return mix(horizon,vec3(.285,.338,.38)*(.58+.42*clear),veil);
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
            vec2 gaps=abs(fract(joint+.5)-.5)/vec2(3.19,7.82);
            float depth=min(gaps.x,gaps.y);
            float bed=strip(depth,.0053,.0019+jointAA*.45);
            float brick=1.-smoothstep(.024,.117,jointAA);
            stone*=1.+brick*(.24*(firing.x-.5)+vec3(.105,.044,.013)*(firing.y-.5));
            stone=mix(stone,vec3(.633,.531,.419),bed*brick*.73);
            float rim=strip(depth-.009,.0028,.002+jointAA*.38);
            stone*=1.+.115*rim*(1.-smoothstep(.004,.026,jointAA))*(.71+.58*firing.z);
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
        float roomTransmission=1.;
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
            vec3 reflectionColor=mix(vec3(.047,.104,.168),windowDaylight(view),sky);
            float glancing=pow(clamp(1.-abs(dot(normal,ray)),0.,1.),3.);
            float drape=(1.-smoothstep(.026,.08+.08*r.y,inset.x))*smoothstep(.59,.81,r.z);
            vec3 interior=mix(paneRGB*.72,vec3(.639,.465,.325),drape*.79);
            interior=mix(interior,vec3(.716,.612,.478),blind*.61);
            interior*=.59+.81*r.z;
            float transmission=.376+.32*glancing+(curtain?.17:0.);
            vec3 litPane=mix(interior,reflectionColor,transmission);
            // Top rail and jambs cast a soft return into the reveal.
            // A narrow reflection beneath the top rail follows the glass.
            float reveal=min(inset.x,pane.y-f.y);
            float shade=1.-smoothstep(.006,.074,reveal);
            litPane*=.99-.44*shade;
            float sill=strip(inset.y-.027,.005,.004+aa.y);
            litPane+=reflectionColor*.117*sill*(1.-glancing);
            float transom=strip(f.y-pane.y*.5,.008,aa.y);
            float frame=clamp(mullion+transom,0.,1.);
            // An occupied room lights the recess, leaving the lattice
            // dark. Merge the subpixel bars back into one light at range.
            float pool=1.-smoothstep(.03,.59,length(f-vec2(.21*r.y-.105,.071)));
            roomTransmission=mix(1.,(.69+.54*pool)*(1.-.92*frame)*(1.-.56*shade)
                                  *(1.-.36*blind-.23*drape)*(1.-.72*glancing),close);
            vec3 trim=mix(stone,vec3(.099,.088,.086),curtain?.61:.51);
            float edge=strip(f.y+.053,.005,aa.y)+strip(f.x+.013,.003,aa.x);
            float slot=strip(f.y+.029,.004,aa.y)+strip(f.x-.011,.003,aa.x);
            float trimFit=1.-smoothstep(.004,.026,max(aa.x,aa.y));
            litPane=mix(litPane,trim*(.89+(.53*edge-.28*slot)*trimFit),frame);
            paneRGB=mix(paneRGB,litPane*(.49+.51*inside),close);
            if(!curtain){
                // Soft recessed joints, return shadows and two darker
                // vertical runoff stains under the ends of each sill.
                vec2 course=uv.xy/vec2(1.41,.642);
                course.x+=.5*mod(floor(course.y),2.);
                vec2 seam=abs(fract(course+.5)-.5)*vec2(1.41,.642);
                float gap=min(seam.x,seam.y);
                float joint=strip(gap,.007,.002+.56*jointAA);
                float rim=strip(gap-.014,.006,.004+.53*jointAA);
                float streak=layer(uv.xy*vec2(4.7,.63));
                float run=strip(inset.x+.034,.035,.019+aa.x)
                         *(1.-smoothstep(.045,.205,abs(f.y+pane.y+.061)));
                float apron=strip(f.x,pane.x+.066,aa.x)*strip(f.y+pane.y+.084,.026,aa.y);
                float cap=strip(f.x,pane.x+.042,aa.x)*strip(f.y-pane.y-.042,.017,aa.y);
                float patina=(streak-.52)*.18+(buildHash(floor(course)).x-.5)*.09;
                float carving=(.086*rim-.264*joint)*(1.-smoothstep(.018,.071,jointAA));
                stone*=1.+close*(.22*ledge+.096*cap-.29*apron-.166*run*streak+
                            patina+(id==49?0.:carving));
            }
        }
        float occupancy=smoothstep(.79-.10*(1.-climate.y)-.19*(1.-climate.x),1.01,r.y)*smoothstep(.35,.71,r.z);
        float warm=occupancy*(.19+.11*(1.-climate.y)+.58*(1.-climate.x));
        if(id==46 && mod(cell.y,15.)<1.) paneRGB*=.61;
        glass=mix(4.*pane.x*pane.y,hole,fit);
        vec3 bulb=mix(vec3(1.,.592,.297),vec3(1.,.836,.606),r.z);
        glow=bulb*glass*warm*(.53+r.x*.48)*roomTransmission;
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
        float mark=smoothstep(.26,.76,.47*brush+.53*tuft+detail*.29*(fleck-.5));
        float exposure=uv.x*(.93+.18*uv.y)*(.91+.13*uv.z);
        // Gaps between small, overlapping sprays break up the dark core.
        vec2 cluster=vec2(p.x+.54*q.y,q.y-.25*p.x)*2.6+.29*drift;
        vec2 sampleUV=fract(cluster);
        vec2 leaflets=textureGrad(leaves,foliageUV(26.,sampleUV),
                                  dFdx(cluster)*sprayScale,dFdy(cluster)*sprayScale).rg;
        float edge=1.-smoothstep(.36,.5,max(abs(sampleUV.x-.5),abs(sampleUV.y-.5)));
        float tips=(leaflets.g-.22*leaflets.r)*detail*edge;
        return tint*exposure*(mix(vec3(.74,.83,.92),vec3(1.25,1.18,1.03),mark)+tips*.49);
    }
    if(id==57) {
        vec2 st=uv.xy;
        st.x+=.045*noise(st*vec2(6.,1.8))+.009*noise(st*vec2(24.,8.));
        float bark=layer(st*vec2(13.,2.));
        float detail=1.-smoothstep(.005,.032,length(fwidth(st)));
        float fibre=noise(st*vec2(70.,7.));
        float fissure=1.-smoothstep(.14,.42,.57*bark+.43*fibre);
        return mix(vec3(.184,.137,.113),vec3(.408,.329,.224),bark)
              *(1.+detail*(.38*(fibre-.5)-.44*fissure));
    }
    if(id==58 || id==59){
        bool head=id==58;
        vec3 lamp=head ? vec3(1.,.887,.711) : vec3(.89,.055,.026);
        if(mat.z>1.5){
            // The cab's illuminated roof insert has a diffuse face, not
            // the fluted optics or switched beams of its headlights.
            if(head && uv.y>1.47 && abs(uv.z)<.46 && abs(uv.x)<.41){
                glow=vec3(1.,.835,.56)*(.65-.36*climate.y);
                return vec3(.86,.747,.485);
            }
            float detail=1.-smoothstep(5.,23.,length(pos-eye));
            vec2 prism=uv.xy*vec2(143.,415.);
            vec2 cut=cos(prism)*(1.-smoothstep(vec2(.62),vec2(2.97),fwidth(prism)));
            float groove=dot(cut,vec2(.116,.089));
            float optic=.53+.47*max(0.,-dot(normal,ray))+.19*smoothstep(.55,1.,abs(cos(uv.x*34.)));
            // A red lens remains ruby in daylight. The bulb adds a hot
            // centre only when powered, leaving the prism facets visible.
            vec3 lens=head ? vec3(.679,.803,.931) : vec3(.633,.014,.019);
            lamp*=.94+detail*(groove*.48+optic-.96);
            lens*=.83+detail*(groove*.59+optic-.92);
            if(mat.z>3.5){
                bool lit=mat.z>5.5;
                glow=lit ? lamp*(head ? vec3(1.23) : vec3(1.12,1.62,1.11)) : vec3(0.);
                return lens*(lit ? .79 : head ? .47 : .81);
            }
            glow=lamp*(head?.72:.82)*(1.-.93*climate.y);
            return lens*.88;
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
    // Motor-pool materials use the high signal range. Keep the low range
    // available for the existing stretched pavement and grass assets.
    if(mat.z>1.5 && id==66) return vec3(.16,.239,.326);
    if(mat.z>1.5 && id==67) {
        float footprint=length(fwidth(uv));
        float grain=(noise((uv.xz+uv.y*vec2(.56,.91))*548.)-.5)
                     *(1.-smoothstep(.0015,.005,footprint));
        vec3 leather=vec3(.125,.118,.115)*(1.+.27*grain);
        if(uv.y>1.144 && uv.z<.59) {
            float pitch=uv.x/.012;
            float thread=1.-smoothstep(.29,.45,abs(fract(pitch)-.5));
            float line=strip(uv.z-.567,.00095,.00045+.46*footprint);
            float joint=strip(uv.z-.562,.0011,.00065+.46*footprint);
            leather*=1.-.46*joint;
            leather+=vec3(.523,.324,.174)*thread*line*(1.-smoothstep(.003,.009,footprint));
        }
        return leather;
    }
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
    // Narrow patches of resurfacing follow the lane, with an edge darkened
    // by the tar seal. Small centre reflectors fade out under minification.
    float repair=noise(st*vec2(.72,.111)+.11*scuff);
    asphalt*=1.-.118*smoothstep(.735,.794,repair)-.054*strip(repair-.735,.018,.007+pixel*.23);
    float stud=strip(x,.039,pixel)*strip(mod(st.y+3.,6.)-3.,.068,.01+.42*fwidth(st.y))*detail;
    asphalt=mix(asphalt,vec3(.77,.62,.42),.7*stud);
    float white=strip(off,.081,pixel)*step(.77,x)*step(.55,fract(st.y/6.));
    float yellow=strip(x-.113,.049,pixel*.56);
    float pigment=.921-detail*(.036+.44*smoothstep(.57,.81,.36*scuff+.64*chaff));
    return mix(mix(asphalt,vec3(.812,.783,.676),white*.82*pigment),vec3(.907,.593,.124),yellow*.855*pigment);
}

// The overhead shadow map also answers a much narrower question than the
// diffuse canopy term: can a drop reach this specific point on the ground?
uniform float snowFraction;
float rainSkyAccess(vec3 p){
    vec3 q=p-center;
    float edge=max(abs(q.x),abs(q.z));
    if(edge>=76.) return 1.;
    vec3 at=.5+.5*vec3(q.x,q.z,-q.y-.26)/vec3(80.,80.,1100.);
    return mix(textureLod(canopyMap,at,0.),1.,smoothstep(61.,76.,edge));
}

// Match the shaded storm bank and the narrow band of light under it. This
// reflection is directional, so a turn carries the sunset across the paint.
vec3 rainSky(vec3 r) {
    float high=smoothstep(.016,.76,r.y);
    float warm=(1.-climate.y)*pow(max(0.,dot(r,sun)),4.);
    vec3 low=mix(vec3(.639,.714,.761),vec3(.948,.665,.445),warm);
    vec3 sky=mix(low,vec3(.267,.334,.416),high);
    float cloud=noise(r.xz*5.2+vec2(.18,.71)*r.y);
    return sky*(.99-.23*weather.x+.21*(cloud-.5));
}

// Film over aggregate, softened edges of standing water and small rings at
// a raindrop impact. The same planet chart as the dune ripples anchors the
// marks as the camera moves. Keep the fine pattern local to the player.
float rainFilm(inout vec3 rgb,inout vec3 n,vec3 ray,float d,float rain,float light,bool road){
    float up=clamp(normalize(norm).y,0.,1.);
    float open=rain*smoothstep(.05,.77,up);
    if(!road && radius>0.) open*=smoothstep(.03,.34,uv.x);
    if(open<.001) return 0.;
    float paved=road ? (mat.y<61.5 ? 1. : .65) : 0.;
    float pores=road ? .15 : smoothstep(.24,.62,uv.z);
    float retention=smoothstep(.962,.999,up)*(1.-pores);
    float close=1.-smoothstep(22.,66.,d);
    float mottling=.5, pool=0.;
    if(close>0.){
        vec3 here=vec3(pos.xz,1.);
        vec2 p=vec2(dot(sandU,here),dot(sandV,here));
        float broad=noise(p*.5);
        float broken=noise(p*2.+.73*broad);
        float textureFade=1.-smoothstep(7.,26.,d);
        float chips=textureFade*(noise(p*8.)-.5);
        mottling+=close*(.63*(broad-.5)+.32*(broken-.5)+.14*chips);
        float rim=.73-.087*paved-.083*open;
        pool=retention*close*smoothstep(rim-.043,rim+.036,mottling);
        if(pool>.001){
            // A filled depression has a much flatter normal than the
            // rough aggregate around it. Give each ring a quiet interval.
            vec2 ripple=vec2(0.);
            if(d<13.){
                vec2 tile=p*3.;
                vec2 seed=vec2(noise(floor(tile)),noise(floor(tile)+47.));
                vec2 delta=fract(tile)-.5+.25*(seed-.5);
                float age=fract(phase*.92+seed.x);
                float radiusHere=length(delta);
                float wave=radiusHere-.38*age;
                float pulse=sin(53.*wave)*exp(-182.*wave*wave)*smoothstep(.04,.19,age)*(1.-smoothstep(.39,.83,age));
                ripple=.076*pulse*delta/max(.045,radiusHere)*(1.-smoothstep(5.,13.,d));
            }
            vec3 waterNormal=normalize(vec3(ripple.x,1.,ripple.y));
            n=normalize(mix(n,waterNormal,pool*smoothstep(.12,.8,open)*.92));
        }
    }
    rgb*=1.-open*(.225+.125*mottling+.093*paved+.051*pool)*vec3(1.06,1.,.915);
    vec3 r=reflect(ray,n);
    float film=open*(1.-.68*pores)*(.19+.32*paved+.16*mottling+.57*pool);
    float grazing=pow(1.-clamp(-dot(ray,n),0.,1.),4.);
    float gloss=film*(.041+.49*grazing+.148*pool)*smoothstep(-.065,.21,r.y);
    if(gloss>.005){
        float sky=1.;
        if(close>.01){
            // Dark silhouettes beneath the trees follow the reflected ray.
            float nearSky=rainSkyAccess(pos+3.4*r);
            sky=mix(1.,.57*nearSky+.43*rainSkyAccess(pos+9.8*r),close);
        }
        vec3 reflected=mix(vec3(.102,.134,.166),rainSky(r),sky);
        reflected=mix(vec3(.054,.081,.141),reflected,climate.x);
        rgb=mix(rgb,reflected,gloss);
    }
    float key=pow(max(0.,dot(r,sun)),mix(29.,102.,pool));
    rgb+=film*light*climate.x*key*(.45-.35*weather.x)*vec3(.97,.79,.61);
    return film;
}

// A continuous reflected horizon over the whole vehicle. Both glazing and
// clear coat see the same low-frequency sky, skyline and warm ground bounce.
// Use the reflection vector rather than a stripe painted into the door UVs.
vec3 roadReflection(vec3 r,float wet) {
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
    if(wet>.001) daylight=mix(daylight,rainSky(r),smoothstep(0.,.92,wet));
    vec3 street=vec3(.039,.057,.088)+vec3(.168,.185,.21)*shape;
    vec3 ground=mix(vec3(.061,.069,.088),vec3(.329,.264,.236),smoothstep(-.84,.0,horizon));
    vec3 reflection=mix(ground,mix(daylight,street,wall*.86),smoothstep(-.09,.105,horizon));
    reflection+=vec3(.251,.336,.422)*exp(-26.*abs(horizon-.104))*(.41+.59*shape);
    return reflection;
}

// Seed on the vehicle itself. The bright lower lip of each bead catches
// the sky, while the upper half picks up the dark reflection below it.
vec2 rainBeads(vec2 p,float detail) {
    vec2 cell=floor(p);
    float seed=noise(cell);
    vec2 drop=fract(p)-.5+.45*(vec2(seed,noise(cell+38.))-.5);
    float size=.059+.123*seed*seed;
    vec2 q=drop/size;
    float body=(1.-smoothstep(.46,1.1,dot(q,q)))*detail;
    return vec2(body,body*smoothstep(.03,.73,-q.y+.34*q.x));
}

vec4 roadGlass(vec3 n,vec3 ray,vec3 r) {
    float edge=1.-clamp(abs(dot(n,ray)),0.,1.);
    float fresnel=edge*edge*edge;
    float skylight=smoothstep(-.2,.56,r.y);
    vec3 tint=vec3(.033,.074,.092);
    float wet=weather.x*(1.-snowFraction);
    if(wet>.001) wet*=rainSkyAccess(pos);
    vec3 reflected=roadReflection(r,wet);
    // Laminated glass. Attenuate the view through the second pane so
    // the cockpit has depth even when parked in front of a bright wall.
    float upper=smoothstep(.92,1.68,uv.y);
    vec3 glass=mix(tint,reflected,.14+.29*skylight+.29*fresnel);
    glass*=mix(vec3(.62,.74,.82),vec3(1.),upper);
    glass+=(1.-.87*wet)*vec3(.92,.77,.54)*pow(max(0.,dot(r,sun)),150.);
    float opacity=mat.z>10. ? .32+.08*skylight+.39*fresnel :
                  .47+.08*skylight+.36*fresnel+.19*smoothstep(.04,.57,-uv.z);
    if(wet>.001){
        float detail=wet*(1.-smoothstep(1.3,5.,length(pos-eye)));
        if(detail>.001){
            vec2 p=vec2(uv.x+.91*uv.z,uv.y)*vec2(53.,39.);
            vec2 drops=rainBeads(p,detail);
            glass=glass*(1.-.51*drops.x)+vec3(.73,.84,.91)*drops.y;
            opacity+=.13*drops.x;
        }
    }
    glass*=.14+.86*climate.x;
    return vec4(glass,opacity);
}

vec3 rubberFinish(vec3 diffuse,float rim,float sunLobe) {
    vec3 rubber=diffuse*.82+vec3(.054,.068,.094)*(rim+.46*sunLobe);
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
    rubber+=vec3(.053,.059,.068)*wear*(.59+.41*shoulder);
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
        float treadFit=1.-smoothstep(.009,.047,pixel);
        rubber*=1.+detail*mix(.16*shoulder,relief,treadFit);
    }
    return rubber;
}

vec3 coachwork(int id,vec3 n,vec3 ray,vec3 base,vec3 diffuse,vec3 key,float light,float cover,float rocker,float wet,vec3 tint){
    float grazing=1.-clamp(abs(dot(n,ray)),0.,1.);
    float rim=grazing*grazing*grazing;
    vec3 r=reflect(ray,n);
    float sheen=clamp(dot(r,sun),0.,1.);
    float lit=light*smoothstep(-.07,.22,dot(n,sun));
    float lobe=pow(sheen,14.)*lit;
    // Baked trim. The alpha of its tone is a sheen, below full coverage.
    if((id==67 || id==68) && coating.a>.002 && coating.a<.995) {
        float gloss=coating.a;
        vec3 sky=roadReflection(r,wet)*(1.-.39*cover);
        float hot=pow(sheen,mix(9.,120.,gloss))*lit;
        vec3 metal=mix(vec3(1.),base*1.5,step(.75,gloss));
        return diffuse*(1.-.38*gloss*gloss)+sky*metal*gloss*(.035+.36*gloss*gloss+.34*rim)
              +key*hot*gloss*(.10+.55*gloss)+vec3(.030,.037,.046)*rim;
    }
    if(id==71) return rubberFinish(diffuse,rim,lobe)*(1.-.15*wet)+wet*vec3(.062,.079,.097)*rim;
    if(id==67) return diffuse+vec3(.044,.058,.073)*rim+key*.032*lobe;
    vec3 reflected=roadReflection(r,wet)*(1.-.39*cover);
    float spec=pow(sheen,151.)*lit;
    if(id==66) {
        // Convex, silver-backed mirrors use the same sky and street as
        // the clear coat. This avoids another camera per mirror per eye.
        vec3 silver=reflected*vec3(.77,.91,1.)+vec3(.025,.038,.06);
        return silver*(.94-.23*rim)+key*.36*spec;
    }
    if(id==60) {
        // Opaque mirrors, privacy glass on low-detail traffic and roof glass.
        if(abs(uv.x)>1.19 && uv.y>1.24){
            float gap=smoothstep(.0,.26,min(uv.y-1.27,2.6-uv.y));
            float lightBand=smoothstep(1.63,2.41,uv.y+.047*sin(uv.z*2.8));
            vec3 cabin=mix(vec3(.036,.069,.105),vec3(.145,.244,.299),lightBand);
            return mix(cabin,reflected,.22+.41*rim)*(.66+.34*gap)+key*.38*spec;
        }
        return mix(vec3(.054,.096,.141),reflected,.35+.54*rim)+key*.54*spec;
    }
    if(id==62) {
        float edge=smoothstep(-.35,.5,r.y);
        vec3 metal=mix(diffuse*.62,reflected,.56+.24*edge);
        return metal+vec3(.073,.096,.115)*grazing+key*(spec+.172*lobe);
    }
    if(id==58 || id==59) {
        vec3 reflectedTint=id==58 ? vec3(.16) : vec3(.114,.029,.027);
        return diffuse+reflected*reflectedTint+key*(spec+.093*lobe);
    }
    if(mat.z>=8.) return diffuse*.81+reflected*.075+key*.17*lobe;
    vec2 stroke=vec2(.71*uv.x+uv.z,uv.y+.196*uv.x-.089*uv.z);
    float brush=layer(stroke*vec2(2.05,15.))-.5;
    // Pearl coat over pigment. The lower door rolls into a shaded sill.
    // Preserve the selected colour through the crest of a broad highlight.
    vec3 pigment=diffuse*(.984+.094*brush)+base*.071*rocker;
    pigment*=mix(vec3(.694,.771,.872),vec3(1.),rocker);
    float top=smoothstep(.037,.74,n.y);
    float coat=id==69 ? .239 : id==70 ? .078 : .124;
    float fresnel=.029+.65*rim;
    vec3 bounce=mix(vec3(1.),sqrt(tint),.54);
    vec3 varnish=mix(pigment,reflected*bounce,clamp((.64+.36*rocker)*coat+fresnel,.0,.844));
    varnish+=key*(.942*spec+.068*lobe)+(.083*base+.015*tint)*top*rocker;
    // Broad broken ground and sky returns give the shoulder and the
    // rolled panels below it distinct shapes even on a dark finish.
    float accent=.81+.19*noise(vec2(uv.z*.62+uv.x*.73,uv.y*.74));
    float belt=smoothstep(-.052,.128,n.y)*(1.-smoothstep(.15,.432,n.y));
    float shade=(1.-smoothstep(-.23,-.02,n.y));
    varnish+=accent*rocker*bounce*(vec3(.064,.095,.135)*belt+vec3(.071,.053,.046)*shade);
    // A second softer lobe above the rocker catches the horizon. Keep
    // the bright sky line broken by broad undulations in the panel.
    float horizon=exp(-13.*abs(r.y-.106-.037*brush));
    float lowPanel=1.-smoothstep(.23,.59,uv.y+.014*brush);
    varnish+=vec3(.086,.104,.128)*grazing*grazing;
    varnish+=horizon*(.095+.11*rim)*reflected*rocker;
    varnish=mix(varnish,varnish*.87+vec3(.057,.041,.026),lowPanel*(1.-wet));
    if(wet>.001) {
        float film=wet*(.61+.39*top)*(.77+.23*rocker);
        // Reflections sharpen over a darkened base, especially on the
        // rolled shoulder. Keep cabin upholstery and lamps out of the coat.
        varnish=mix(varnish*(1.-.105*film),reflected,film*(.125+.21*rim));
        float lip=exp(-17.*abs(r.y-.165))*(.46+.54*accent);
        varnish+=film*reflected*(.19*lip+.094*top);
        float detail=film*(1.-smoothstep(1.65,5.7,length(pos-eye)));
        if(detail>.001){
            vec2 p=vec2(uv.z+.82*uv.x,uv.y+.71*uv.x)*65.;
            vec2 drops=rainBeads(p,detail);
            varnish+=reflected*(.32*drops.y-.089*drops.x);
        }
    }
    return varnish;
}

// Two low beams share a cutoff and a direction. Evaluate only on real
// surfaces in front of the bumper, with no bright shaft or camera sprite.
uniform int headCount;
uniform vec3 headOrigin[4],tailOrigin[4],headAxis[4],headSide[4];
vec3 roadLight(vec3 point,vec3 n,vec3 base,vec3 ray,float film){
    float light=0.,gloss=0.,tail=0.;
    for(int i=0;i<headCount;++i){
        float size=length(headAxis[i]);
        vec3 forward=headAxis[i]/size;
        vec3 delta=(point-headOrigin[i])/size;
        float z=dot(delta,forward);
        if(z<0. && climate.x<.86){
            // Both tail lights cast short, low pools behind the car. Evaluate
            // on the receiving surface so the glow follows a slope or curb.
            vec3 back=(point-tailOrigin[i])/size;
            float depth=-dot(back,forward);
            if(depth>.0 && dot(back,back)<10.) {
                vec3 side=headSide[i];
                vec3 toLens=side*sign(dot(side,back))-back;
                float attenuation=max(0.,dot(toLens,n))/(.27+dot(toLens,toLens));
                float cone=smoothstep(0.,.35,depth)*(1.-smoothstep(1.7,3.,length(back)));
                tail+=attenuation*cone*(1.-smoothstep(.06,.86,climate.x));
            }
        }
        if(z<=0. || z>43. || dot(delta,delta)>1.42*z*z+4.) continue;
        float spacing=length(headSide[i]);
        vec3 side=headSide[i]/spacing;
        float slope=dot(delta,cross(forward,side))/(.38+z);
        float cone=smoothstep(-.52,-.165,slope)*(1.-smoothstep(-.042,.006,slope));
        float lateral=dot(delta,side);
        float offset=abs(lateral)-spacing;
        float x=abs(offset)/(.17+.27*z);
        float width=.28*(1.-smoothstep(.5,1.7,x))+.72*(1.-smoothstep(.1,.83,x));
        float falloff=smoothstep(.12,1.4,z)*(1.-smoothstep(29.,43.,z))/(1.+.0019*z*z);
        float beam=cone*width*falloff;
        light+=beam*(.56+.81*max(0.,-dot(n,normalize(delta))));
        if(film>.001 && beam>.001){
            vec3 mirrored=reflect(ray,n);
            // The pair of highlights stretches toward an approaching
            // driver. Resolve the two lenses separately, in scaled metres.
            float a=dot(mirrored,normalize( headSide[i]-delta));
            float b=dot(mirrored,normalize(-headSide[i]-delta));
            gloss+=film*beam*(pow(max(a,0.),128.)+pow(max(b,0.),128.));
        }
    }
    return vec3(1.,.918,.79)*(base*light+.42*gloss)*(1.61-.94*climate.x)
          +vec3(.55,.024,.01)*tail*(base+.025+.095*film);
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

vec3 cityLight(vec3 n,vec3 ray,vec3 base,float glass,float light,float cover,float rain){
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
        color*=vec3(1.017,.989,.934)*(.49+.278*up);
        color*=mix(vec3(.86,.955,1.06),vec3(1.285,1.106,.852),variation);
        color+=base*vec3(.75,.89,.67)*(.13+.21*up*nl+.12*edge*edge);
        color*=.72+.32*crown;
        if(uv.x<0.) color+=base*vec3(.28,.25,.12)*(.32+uv.y)*(.4+.6*light);
    }
    int finishId=int(mat.y+.5);
    if(finishId==61){
        float edge=1.-abs(dot(n,ray));
        vec3 reflection=reflect(ray,n);
        float gleam=pow(max(0.,dot(sun,reflection)),36.)*light;
        color+=.072*(.74+.26*up)*(1.-.71*cover)*
               (vec3(.215,.278,.361)*edge*edge+direct*.77*gleam);
    }
    if(mat.z>1.5) {
        // Pigment filters complementary wavelengths under clear enamel.
        // Apply this to distant traffic as well as the close-up finish.
        // Timber and fabrics share the same picker but keep their colours.
        vec3 tint=vec3(1.);
        if(coating.a>.995){
            float peak=max(.01,max(base.r,max(base.g,base.b)));
            vec3 transmission=base/peak;
            float chroma=1.-min(transmission.r,min(transmission.g,transmission.b));
            tint=mix(tint,.86*transmission*transmission,smoothstep(.14,.56,chroma));
            color*=tint;
            base*=tint;
        }
        float distanceToEye=length(pos-eye);
        float closeUp=1.-smoothstep(31.,78.,distanceToEye);
        float rocker=smoothstep(.14,.91,uv.y);
        color*=mix(vec3(.51,.52,.62),vec3(1.035,1.,1.),rocker);
        if(closeUp>0.) {
            vec3 finish=coachwork(finishId,n,ray,base,color,direct,light,cover,rocker,rain,tint);
            color=mix(color,finish,closeUp);
        }
        vec3 night=base*vec3(.124,.173,.245)+.006;
        // Keep an upward-facing edge return even in the dark, otherwise
        // black roofs and body lines disappear against a twilight road.
        float sky=smoothstep(.04,.76,reflect(ray,n).y)*(1.-.71*cover);
        night+=vec3(.028,.042,.069)*sky*(finishId==71 ? .29 : 1.);
        return mix(night,color,climate.x);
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
