#version 330 core
in vec2 uv;
uniform vec3 rightDir,upDir,front,sun;
uniform int highBasin,reliefWorld;
uniform float cloudSeed,basinAir;
uniform vec3 eastB,upB,southB;
uniform float scale,aspect;
uniform vec3 principal;
uniform sampler2D grain,cloudMap;
out vec4 color;
uniform float phase,coverage,baseRain,cityCover,sandAir;
uniform sampler2D forecastMap;
uniform vec3 forecastGrid;
uniform float forecastMix;
uniform vec3 climate,weather;
uniform vec3 planetDir,meteorHead,meteorTrail;
uniform float meteorPower,convection;

vec2 forecast(vec2 offset) {
    vec4 pair=textureLod(forecastMap,.5+(forecastGrid.xy+offset)*forecastGrid.z,0.);
    return mix(pair.rg,pair.ba,forecastMix);
}
// The red channel describes the height of each bank. Erode its sides
// with the drifting smaller lobes in green, leaving a mostly level base.
float bank(vec2 p, float lod, float shower, float cover){
    vec2 cells=textureLod(cloudMap,p,lod).rg;
    return (cells.r-.482+.27*shower+.13*(cover-.42))*2.72+(cells.g-.5)*.195;
}

vec4 cumulus(vec3 ray,float y,float facing,vec3 air,out float rainVeil){
    rainVeil=0.;
    if(ray.y<-.12 || (y<.017 && forecastMix<0.))return vec4(0.);
    // Compress the far end of the layer into the horizon haze.
    vec2 slope=ray.xz*inversesqrt(y*y+.014);
    vec2 wind=phase*vec2(.00112,.00039);
    vec2 base=slope*.142+vec2(.431,.297)+wind;
    // Warp the whole column together, so its edge stays continuous at low angles.
    vec2 rolling=textureLod(cloudMap,base*1.48-wind*.62,0.).rg-.5;
    vec2 fray=textureLod(cloudMap,base*4.35+rolling*.038-wind*2.83,0.).rg-.5;
    base+=.018*rolling+.0068*fray;
    // A low shelf on the advancing edge. Track precipitation along the
    // ray below it as well, so the rain extends down from the cloud and
    // doesn't disappear when the observer is still on the sunny side.
    vec2 reach=slope*.32;
    vec2 local=forecastMix<0. ? vec2(baseRain,coverage) : forecast(reach+.12*rolling+.052*fray);
    float shower=local.x;
    if(forecastMix>=0. && y<.52) {
        vec2 mid=reach*.67;
        float core=max(.83*shower,forecast(mid).r);
        core=max(core,.78*forecast(reach*.36).r);
        if(core>.018) {
            // Vertical streaks lean with the low-level wind and fray into
            // thinner strands. Wrap each frequency around the compass.
            float arc=atan(ray.z,ray.x)*.159154943+phase*.00048;
            vec2 gust=textureLod(cloudMap,vec2(arc,.21*y+.001*phase),1.).rg-.5;
            float lean=.026+.045*gust.y;
            vec2 fall=vec2(6.*(arc+lean*y)+.019*gust.x,.37*y+phase*.0032);
            vec2 veil=textureLod(cloudMap,fall,.8).rg;
            float strands=textureLod(cloudMap,fall*vec2(3.,1.6)+.024*veil,1.).g;
            float density=smoothstep(.23,.78,.65*veil.x+.23*strands+.12*(gust.x+.5));
            // Let strong cores disappear into the valley haze. In drier
            // margins the lighter shafts evaporate higher above the ground.
            float foot=ray.y+.074*gust.x+.035*(veil.y-.5)-.043*(1.-core);
            rainVeil=smoothstep(.018,.86,core)*(.48+.30*density)
                    *smoothstep(-.065,.055,foot)*(1.-smoothstep(.20,.52,y));
        }
    }
    if(y<.017)return vec4(0.);
    float relief=dot(rolling,vec2(.106,.32))+dot(fray,vec2(.09,.138));
    // Sheet-like stratocumulus in stable air. Strong updrafts build taller
    // sunlit columns that fan out along the wind above dark rain cores.
    float towers=max(shower,convection*(.34+.66*local.y));
    float sheets=(1.-convection)*smoothstep(.25,.78,local.y);
    float strength=smoothstep(-.15,.29,rolling.x+.56*rolling.y);
    float rise=towers*(.42+.58*strength);
    // Do not stretch the texture by the *local* rain amount. Across the
    // steep leading slope this would repeat entire rows of cloud texture.
    base.y*=1.+(1.-convection)*(forecastMix<0. ? smoothstep(.25,.78,coverage)*.68 : .29);
    float thickness=mix(.045,.022,sheets)+.069*rise;
    // Filter over the projected step length so the layer stays smooth
    // even when looking almost parallel to its base.
    float lod=.5*log2(1.+2.31*dot(slope,slope));
    // Small, time-independent offsets hide residual slicing during a pan.
    float jitter=textureLod(grain,(ray.xz+.42*ray.y)*3.1,0.).r-.5;
    float noon=climate.y;
    vec3 shade=mix(vec3(.407,.318,.471),vec3(.517,.612,.732),noon);
    vec3 light=mix(mix(vec3(1.,.636,.518),vec3(1.,.893,.652),facing),
                   vec3(1.,.995,.976),noon);
    shade*=1.-.24*rise-.15*sheets;
    vec3 scattered=vec3(0.);
    float cover=0.;
    for(int i=0;i<16;++i){
        float z=(float(i)+.5+.39*jitter)/16.;
        vec2 p=base+slope*(thickness*z);
        float anvil=rise*smoothstep(.53,.98,z);
        p+=vec2(.038,.013)*anvil;
        float top=bank(p,lod,shower,local.y)+relief;
        top=mix(top,top*.59+.19,sheets);
        top+=rise*(.22*strength+.09*fray.y)+.18*anvil;
        float extent=top-max(z,.29-z*1.53);
        float density=smoothstep(-.156,.185,extent);
        if(density<=0.)continue;

        // Estimate the depth of cloud between this sample and the sun.
        float blocker=bank(p+sun.xz*(.024+.022*rise),lod+.21,shower,local.y)+relief*.45;
        float shadow=blocker-z-.406*sun.y;
        float direct=1.-smoothstep(-.14,.63,shadow);
        float exposed=smoothstep(.03,.86,z);
        float lit=.079+.54*exposed+.49*direct+.25*relief;
        lit+=.27*rise*(exposed-.41)+.21*facing*direct*smoothstep(-.15,.27,extent);
        vec3 source=mix(shade,light,clamp(lit,0.,1.));
        source=mix(source,vec3(.16,.207,.288),shower*(.8-.37*exposed));
        float rim=4.*shower*(1.-shower)*direct*exposed;
        source+=vec3(.29,.183,.087)*rim*(.4+.6*facing);
        float alpha=density*(.39-.053*y);
        scattered+=(1.-cover)*alpha*source;
        cover+=(1.-cover)*alpha;
        if(cover>.988)break;
    }
    scattered=mix(scattered,cover*air,.57*(1.-smoothstep(.018,.245,y)));
    float fade=smoothstep(.017,.139,y);
    return vec4(scattered,cover)*fade;
}
uniform vec3 celestialX,celestialY,celestialZ;
// Three-dimensional cells keep stars fixed on the sphere across the poles
// and across the map seam. Vary both the size and temperature of the stars.
vec3 stars(vec3 p,float threshold,float radius){
    vec3 cell=floor(p);
    vec3 h=fract(cell*vec3(.1031,.1030,.0973));
    h+=dot(h,h.yxz+33.33);
    h=fract((h.xxy+h.yxx)*h.zyx);
    float seed=fract(dot(h,vec3(17.1,41.6,79.)));
    vec3 offset=fract(p)-(.22+.56*h);
    float d=dot(offset,offset)/(radius*radius);
    float power=smoothstep(threshold,1.,seed);
    vec3 tint=mix(vec3(.63,.81,1.),vec3(1.,.83,.65),h.y);
    return tint*power*(exp(-d*2.1)+.077*exp(-d*.34));
}
vec3 galaxy(vec3 dir){
    vec2 uv=dir.xy*.33+dir.z*vec2(.31,-.23);
    vec2 clouds=textureLod(cloudMap,uv,1.).rg-.5;
    vec2 dust=textureLod(cloudMap,uv*4.+clouds*.16,.55).rg-.5;
    float b=dot(dir,normalize(vec3(.62,.65,-.38)))+clouds.x*.12+dust.y*.037;
    float band=exp(-abs(b)*9.)*(.66+clouds.y*.76+dust.x*.51);
    band*=1.-.64*exp(-abs(b+dust.x*.033)*86.);
    vec3 glow=mix(vec3(.072,.103,.18),vec3(.196,.134,.126),.5+clouds.x);
    return glow*band+stars(dir*144.,.953,.18)*.84
                     +stars(dir*257.,.939,.21)*.38
                     +stars(dir*374.,.93-band*.19,.21)*(.19+.31*band);
}
// Coordinates anchored to the lunar disc, so the markings follow the
// moon through the sky and never crawl as the camera turns.
vec3 lunarSurface(vec3 ray){
    vec3 east=normalize(cross(celestialY,sun));
    vec3 north=cross(east,-sun);
    vec2 p=vec2(dot(ray,east),dot(ray,north))/.0192;
    float z=sqrt(max(0.,1.-dot(p,p)));
    vec2 q=p*(1.12-.20*z);
    vec2 rock=textureLod(cloudMap,q*.227+vec2(.14,.39),1.).rg;
    float seas=smoothstep(.41,.64,rock.r+.23*(rock.g-.5));
    float dust=textureLod(grain,(q*12.+83.)/256.,0.).r;
    float stone=.97-.29*seas+.082*(dust-.5);
    for(int i=0;i<11;i++){
        vec3 seed=fract(vec3(7.13,17.71,3.59)*(float(i)+1.)*vec3(.363,.273,.732));
        vec2 center=1.68*(seed.xy-.5);
        float d=length(q-center)-(.045+.13*seed.z);
        stone-=.16*(1.-smoothstep(-.062,.02,d));
        stone+=.085*(1.-smoothstep(.0,.062,abs(d)));
    }
    return vec3(.913,.936,.966)*stone*(.71+.29*z-.067*p.x);
}
void main(){
    vec2 xy=(uv*2.-1.+principal.xy)*vec2(aspect,1.)*scale;
    vec3 ray=normalize(front+rightDir*xy.x+upDir*xy.y);
    float angularPixel=length(dFdy(ray));
    float y=max(ray.y,0.);
    float angle=length(ray-sun);
    float warmth=pow(max(dot(ray,sun),0.),3.);
    vec3 horizon=mix(vec3(.98,.637,.555),vec3(1.,.769,.48),warmth);
    vec3 sky=mix(horizon,vec3(.91,.687,.677),smoothstep(.0,.26,y));
    sky=mix(sky,vec3(.259,.305,.525),1.-exp(-2.52*y));
    sky+=vec3(.167,.109,.046)*warmth*exp(-2.*y);
    sky+=vec3(.157,.137,.096)*exp(-angle*3.6);
    sky=mix(sky,vec3(1.,.657,.385),.36*warmth*(1.-smoothstep(.0,.12,y)));
    vec3 day=mix(vec3(.983,.942,.883),vec3(.156,.564,.737),1.-exp(-3.12*y));
    day+=vec3(.42,.34,.2)*exp(-angle*4.);
    sky=mix(sky,day,climate.y);
    // Suspended sand brightens the horizon. Preserve wet weather and
    // storm banks, thinning only the fair-weather convection over dry sand.
    float dry=sandAir*(1.-smoothstep(.01,.39,baseRain))*smoothstep(.08,.86,climate.y);
    vec3 arid=mix(vec3(.801,.779,.781),vec3(.264,.45,.725),1.-exp(-2.91*y));
    arid+=vec3(.45,.33,.20)*exp(-angle*3.3);
    sky=mix(sky,arid,dry);
    // A higher veil crosses the gaps in the lower cloud, at a slower pace.
    vec2 drift=ray.xz/(y+.19)*vec2(.072,.32)+vec2(.12,.55)+phase*vec2(.00037,.00019);
    vec2 layer=textureLod(cloudMap,drift,.65).rg;
    vec2 veil=textureLod(cloudMap,drift*vec2(1.32,2.46)+layer*.058,1.).rg;
    float wisps=smoothstep(.49,.806,.55*layer.x+.33*veil.x+.12*veil.y)*smoothstep(.035,.37,y);
    // High wind shears the ice layer into thin, curling cirrus ribbons.
    vec2 comb=drift*vec2(1.64,5.22)+vec2(veil.x,layer.x)*vec2(.11,.43);
    float ice=textureLod(cloudMap,comb,.85).g;
    float silk=wisps*(.124+.27*smoothstep(.26,.79,ice))*(1.-.48*baseRain);
    sky=mix(sky,mix(vec3(1.,.71,.57),vec3(.875,.926,.998),climate.y),silk);
    float rainVeil;
    vec4 cloud=cumulus(ray,y,warmth,sky,rainVeil);
    cloud*=1.-.86*dry*(1.-smoothstep(.12,.61,max(weather.x,rainVeil)));
    sky=sky*(1.-cloud.a)+cloud.rgb;
    float visible=1.-cloud.a*.91;
    // Aerosol and skylight opposite the setting sun above a dense skyline.
    float away=1.-smoothstep(-.36,.39,dot(ray,sun));
    float evening=away*cityCover*(1.-climate.y)*(1.-smoothstep(.08,.55,baseRain));
    vec3 opal=mix(vec3(1.,.728,.551),vec3(.953,.952,.894),smoothstep(-.022,.048,y));
    opal=mix(opal,vec3(.701,.944,.976),smoothstep(.044,.39,y));
    sky=mix(sky,opal,evening*(.967-.072*cloud.a));
    sky+=visible*(vec3(.238,.20,.143)*exp(-angle*9.)+.52*exp(-angle*38.));
    sky=mix(sky,vec3(1.,1.,.965),visible*(1.-smoothstep(.0105,.0145,angle)));
    vec3 night=mix(vec3(.108,.164,.27),vec3(.015,.026,.086),smoothstep(0.,.55,y));
    if(climate.x<1. && y>0.){
        vec3 dir=vec3(dot(ray,celestialX),dot(ray,celestialY),dot(ray,celestialZ));
        night+=galaxy(dir)*smoothstep(.0,.22,y);
        float size=max(.0021,angularPixel*1.12);
        float planet=length(ray-planetDir)/size;
        vec3 glow=vec3(1.,.69,.414)*(1.86*exp(-planet*planet)+.33*exp(-.14*planet*planet)
                    +.068*exp(-.008*planet*planet));
        if(meteorPower>0. && dot(ray,meteorHead)>.92){
            vec3 q=ray-meteorHead;
            float along=dot(q,meteorTrail);
            float lateral=dot(q,cross(meteorTrail,meteorHead))/max(.00083,angularPixel*.73);
            float core=exp(-lateral*lateral)+.116*exp(-.083*lateral*lateral);
            float trail=exp(-max(0.,along)*15.)*smoothstep(-.002,.001,along);
            float head=length(q)/.0027;
            // The head and the tail both pass behind cirrus and cumulus.
            // A trace of night sky still lights clouds, but never the streak.
            float clearSky=(1.-smoothstep(.015,.67,cloud.a))*(1.-smoothstep(.0,.42,silk));
            glow+=vec3(.824,.905,1.)*meteorPower*clearSky*(1.61*exp(-head*head)+core*trail);
        }
        night+=glow*smoothstep(.016,.164,y);
    }
    float moon=length(ray+sun);
    night+=vec3(.73,.855,1.)*.15*exp(-moon*11.);
    if(moon<.0202 && climate.x<1.)
        night=mix(night,lunarSurface(ray),1.-smoothstep(.0182,.0202,moon));
    sky=mix(mix(night,vec3(.066,.094,.167),cloud.a*.92),sky,climate.x);
    if(reliefWorld!=0){
        // Cloud undersides stay cool except where the low sun grazes them.
        float grazing=(1.-climate.y)*climate.x*(1.-weather.x);
        sky+=vec3(.082,.048,.016)*grazing*cloud.a*(1.-smoothstep(.03,.53,y));
        sky=mix(sky,sky*vec3(.93,.96,1.04),grazing*.40*(1.-visible));
    }
    if(reliefWorld!=0 && basinAir>0.){
        // A thin veil of high cloud and a lower layer catching first light.
        // Both track world directions through camera turns and zoom changes.
        float alt=dot(ray,upB);
        // Wrap the layer all the way around the horizon. Each octave
        // repeats a whole number of times so the atan seam is invisible.
        // A flat east projection squeezed the clouds into streaks at 90°.
        vec2 turn=vec2(0.);
        vec2 q=vec2(dot(ray,eastB),alt);
        if(highBasin==0) {
            if(abs(alt)<.999) turn.x=atan(q.x,dot(ray,southB))*.159154943;
            q.x=0.;
        }
        vec2 w=q*vec2(1.5,2.3)+vec2(1.5,1.74)+vec2(.52,-.27)*cloudSeed+phase*vec2(.00019,0.);
        vec2 bend=textureLod(cloudMap,w*.30+3.*turn,1.).rg-.5;
        vec2 veilUV=w*vec2(.56,1.32)+5.*turn+.024*bend;
        float stratus=textureLod(cloudMap,veilUV,.8).r;
        float billow=textureLod(cloudMap,w*vec2(2.9,3.8)+27.*turn+.043*bend,0.).r;
        vec3 mist=mix(vec3(.519,.575,.642),vec3(.649,.757,.845),smoothstep(.042,.17,alt));
        float belt=exp(-pow(abs(alt-.138+.039*(stratus-.5))/.021,2.));
        mist=mix(mist,vec3(.904,.797,.69),belt*(.19+.41*stratus));
        float puff=smoothstep(.51,.72,billow+.28*(stratus-.5))*exp(-pow(abs(alt-.112)/.007,2.));
        float fringe=textureLod(cloudMap,w*vec2(3.7,3.3)+35.*turn+.10*bend,.6).g;
        puff*=smoothstep(.28,.67,fringe+.16*(stratus-.5));
        mist=mix(mist,vec3(.956,.74,.612),puff*.55);
        float cap=textureLod(cloudMap,w*vec2(.83,2.24)+8.*turn+bend*.033,1.).r;
        float amber=smoothstep(.38,.79,cap+.11*fringe)*smoothstep(.06,.14,alt);
        mist=mix(mist,vec3(.982,.823,.666),amber*.24);
        mist=mix(mist,vec3(.437,.456,.562),.18*(1.-smoothstep(.23,.51,cap)));
        mist+=.058*(stratus-.5)+.024*(billow-.5);
        mist+=.049*(textureLod(cloudMap,w*6.+57.*turn,.8).r-.5)*smoothstep(.125,.17,alt);
        float low=1.-smoothstep(.171,.28,alt);
        sky=mix(sky,mist,basinAir*low*climate.x*(1.-climate.y)*(1.-weather.x)*(1.-smoothstep(.36,.82,dot(sun,ray))));
    }
    // Broken shafts of cold rain obscure the distant horizon, while the
    // brighter air outside the front can still catch the setting sun.
    vec3 rainAir=mix(vec3(.277,.254,.311),vec3(.342,.403,.492),climate.y);
    rainAir+=vec3(.36,.264,.17)*warmth*(1.-.48*rainVeil);
    sky=mix(sky,rainAir*mix(.154,1.,climate.x),rainVeil);
    color=vec4(sky,1.);
}
