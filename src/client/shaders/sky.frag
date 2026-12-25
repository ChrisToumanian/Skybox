#version 330 core
in vec2 uv;
uniform vec3 rightDir,upDir,front,sun;
uniform float scale,aspect;
uniform sampler2D grain,cloudMap;
out vec4 color;
uniform float phase;
uniform vec3 climate,weather;

// The red channel describes the height of each bank. Erode its sides
// with the drifting smaller lobes in green, leaving a mostly level base.
float bank(vec2 p, float lod){
    vec2 cells=textureLod(cloudMap,p,lod).rg;
    return (cells.r-.482+.14*weather.x)*2.72+(cells.g-.5)*.195;
}

vec4 cumulus(vec3 ray,float y,float facing,vec3 air){
    if(y<.017)return vec4(0.);
    // Compress the far end of the layer into the horizon haze.
    vec2 slope=ray.xz*inversesqrt(y*y+.014);
    vec2 wind=phase*vec2(.00112,.00039);
    vec2 base=slope*.142+vec2(.431,.297)+wind;
    // Warp the whole column together, so its edge stays continuous at low angles.
    vec2 rolling=textureLod(cloudMap,base*1.48-wind*.62,0.).rg-.5;
    vec2 fray=textureLod(cloudMap,base*4.35+rolling*.038-wind*2.83,0.).rg-.5;
    base+=.018*rolling+.0068*fray;
    float relief=dot(rolling,vec2(.106,.32))+dot(fray,vec2(.09,.138));
    // Filter over the projected step length so the layer stays smooth
    // even when looking almost parallel to its base.
    float lod=.5*log2(1.+2.31*dot(slope,slope));
    // Small, time-independent offsets hide residual slicing during a pan.
    float jitter=textureLod(grain,gl_FragCoord.xy/256.,0.).r-.5;
    float noon=climate.y;
    vec3 shade=mix(vec3(.407,.318,.471),vec3(.517,.612,.732),noon);
    vec3 light=mix(mix(vec3(1.,.636,.518),vec3(1.,.893,.652),facing),
                   vec3(1.,.995,.976),noon);
    vec3 scattered=vec3(0.);
    float cover=0.;
    for(int i=0;i<16;++i){
        float z=(float(i)+.5+.39*jitter)/16.;
        vec2 p=base+slope*(.042*z);
        float top=bank(p,lod)+relief;
        float extent=top-max(z,.29-z*1.53);
        float density=smoothstep(-.156,.185,extent);
        if(density<=0.)continue;

        // Estimate the depth of cloud between this sample and the sun.
        float blocker=bank(p+sun.xz*.024,lod+.21)+relief*.45;
        float shadow=blocker-z-.406*sun.y;
        float direct=1.-smoothstep(-.14,.63,shadow);
        float exposed=smoothstep(.03,.86,z);
        float lit=.105+.58*exposed+.438*direct+.21*relief;
        vec3 source=mix(shade,light,clamp(lit,0.,1.));
        float alpha=density*(.39-.053*y);
        scattered+=(1.-cover)*alpha*source;
        cover+=(1.-cover)*alpha;
        if(cover>.988)break;
    }
    scattered=mix(scattered,cover*air,.57*(1.-smoothstep(.018,.245,y)));
    float fade=smoothstep(.017,.139,y);
    return vec4(scattered,cover)*fade;
}
void main(){
    vec2 xy=(uv*2.-1.)*vec2(aspect,1.)*scale;
    vec3 ray=normalize(front+rightDir*xy.x+upDir*xy.y);
    float y=max(ray.y,0.);
    float angle=length(ray-sun);
    float warmth=pow(max(dot(ray,sun),0.),3.);
    vec3 horizon=mix(vec3(.98,.637,.555),vec3(1.,.769,.48),warmth);
    vec3 sky=mix(horizon,vec3(.91,.687,.677),smoothstep(.0,.26,y));
    sky=mix(sky,vec3(.259,.305,.525),1.-exp(-2.52*y));
    sky+=vec3(.167,.109,.046)*warmth*exp(-2.*y);
    sky+=vec3(.157,.137,.096)*exp(-angle*3.6);
    sky=mix(sky,vec3(1.,.657,.385),.36*warmth*(1.-smoothstep(.0,.12,y)));
    vec3 day=mix(vec3(.845,.905,.966),vec3(.124,.385,.692),1.-exp(-3.12*y));
    day+=vec3(.42,.34,.2)*exp(-angle*4.);
    sky=mix(sky,day,climate.y);
    // A higher veil crosses the gaps in the lower cloud, at a slower pace.
    vec2 drift=ray.xz/(y+.19)*vec2(.072,.32)+vec2(.12,.55)+phase*vec2(.00037,.00019);
    vec2 layer=textureLod(cloudMap,drift,.65).rg;
    vec2 veil=textureLod(cloudMap,drift*vec2(1.32,2.46)+layer*.058,1.).rg;
    float wisps=smoothstep(.49,.806,.55*layer.x+.33*veil.x+.12*veil.y)*smoothstep(.035,.37,y);
    sky=mix(sky,mix(vec3(1.,.71,.57),vec3(.875,.926,.998),climate.y),wisps*.132);
    vec4 cloud=cumulus(ray,y,warmth,sky);
    sky=sky*(1.-cloud.a)+cloud.rgb;
    float visible=1.-cloud.a*.91;
    sky+=visible*(vec3(.238,.20,.143)*exp(-angle*9.)+.58*exp(-angle*32.));
    sky=mix(sky,vec3(1.,1.,.965),visible*(1.-smoothstep(.013,.018,angle)));
    vec3 night=mix(vec3(.108,.164,.27),vec3(.015,.026,.086),smoothstep(0.,.55,y));
    vec2 star=ray.xz/(1.+y)*535.;
    vec2 cell=floor(star);
    float seed=textureLod(grain,(cell+.5)/256.,0.).r;
    night+=smoothstep(.982,1.,seed)*(1.-smoothstep(.036,.35,length(fract(star)-.5)))*smoothstep(.0,.21,y);
    float moon=length(ray+sun);
    night+=vec3(.73,.855,1.)*(.19*exp(-moon*9.)+1.-smoothstep(.023,.025,moon));
    sky=mix(mix(night,vec3(.066,.094,.167),cloud.a*.92),sky,climate.x);
    sky+=.005*(texture(grain,gl_FragCoord.xy/256.).r-.5);
    color=vec4(sky,1.);
}
