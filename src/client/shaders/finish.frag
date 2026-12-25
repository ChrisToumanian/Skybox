#version 330 core
in vec2 uv;
uniform sampler2D sceneTex,depthTex;
uniform vec3 impact;
uniform float scale;
uniform int aa;
out vec4 color;
uniform sampler2D grain;
uniform float phase,radius,altitude,aspect;
uniform vec3 rightDir,upDir,front,sun,eye,radial,climate,weather;

float luma(vec3 c){return dot(c,vec3(.27,.62,.11));}
float depth(vec2 coord){
    float d=textureLod(depthTex,coord,0.).r;
    return .055/(1.-d*(1.-.055/6500.));
}
vec3 position(vec2 coord,vec2 slope){
    return vec3((coord*2.-1.)*slope,-1.)*depth(coord);
}
vec3 lesser(vec3 a,vec3 b){return abs(a.z)<abs(b.z)?a:b;}

// Short-range obscurance. Work in the camera frame so a half metre has
// the same meaning next to a block, underneath a bush or along an arroyo.
float contacts(vec2 dx,vec2 dy){
    vec2 slope=scale*vec2(dy.y/dx.x,1.);
    vec3 p=position(uv,slope);
    if(p.z< -75.)return 1.;
    vec3 x=lesser(position(uv+dx,slope)-p,p-position(uv-dx,slope));
    vec3 y=lesser(position(uv+dy,slope)-p,p-position(uv-dy,slope));
    vec3 n=normalize(cross(x,y));
    float radius=clamp(-p.z*.115,.24,3.1);
    vec2 size=radius/(-2.*p.z*slope);
    vec2 dir=vec2(.8,.6);
    float occlusion=0.;
    for(int i=0;i<14;i++){
        dir=mat2(-.73737,.67549,-.67549,-.73737)*dir;
        float t=(float(i)+.6)/14.;
        vec2 offset=dir*size*(.057+.94*t*t);
        vec2 q=(floor((uv+offset)/vec2(dx.x,dy.y))+.5)*vec2(dx.x,dy.y);
        vec3 v=position(q,slope)-p;
        float dist=max(.001,length(v));
        occlusion+=max(0.,dot(n,v)/dist-.05)*(1.-smoothstep(.0,radius,dist));
    }
    return 1.-min(.57,occlusion*.113)*(1.-smoothstep(35.,74.,-p.z));
}

float noise(vec2 p){
    vec2 f=fract(p); f=f*f*(3.-2.*f);
    return textureLod(grain,(floor(p)+f+.5)/256.,0.).r;
}
#include "swell.glsl"
float smallWave(vec2 p){
    return .044*noise(p*vec2(1.41,2.85)+phase*.83)+.018*noise(p*vec2(4.,6.5)-phase*1.26);
}
vec3 ocean(vec3 base, vec3 ray, float d){
    float dy=dot(radial,ray);
    float level=altitude-swell(eye.xz);
    float disc=dy*dy-2.*level/radius;
    bool under=level<0.;
    if(!under&&(disc<=0.||dy>=0.))return base;
    float t=under?radius*(sqrt(max(0.,disc))-dy):2.*level/(sqrt(disc)-dy);
    // Refine the near intersection against the rolling ocean surface.
    if(t<130.&&abs(dy)>.015){
        for(int i=0;i<4;i++){
            vec2 p=eye.xz+ray.xz*t;
            float next=(swell(p)-altitude-.5*t*t/radius)/dy;
            t=mix(t,clamp(next,.012,150.),.66);
        }
    }
    if(!under&&t>=d)return base;
    vec2 p=eye.xz+ray.xz*t;
    float e=.045+min(.51,t*.0018);
    vec2 a=vec2(e,0),b=a.yx;
    vec2 slope=vec2(swell(p+a)-swell(p-a),swell(p+b)-swell(p-b));
    slope+=vec2(smallWave(p+a)-smallWave(p-a),smallWave(p+b)-smallWave(p-b))*.65;
    slope*=1.-smoothstep(37.,135.,t);
    slope+=.17*e*(1.-smoothstep(100.,365.,t))*vec2(noise(p*.132+phase*.15)-.5,noise(p*.18-phase*.12)-.5);
    vec3 n=normalize(vec3(-slope.x,2.*e,-slope.y));
    vec3 refl=reflect(ray,n);
    float day=climate.x, sunlit=max(0.,dot(sun,refl));
    float fresnel=.035+.92*pow(clamp(1.-abs(dot(ray,n)),0.,1.),4.);
    vec2 shift=n.xz*vec2(.025,.037);
    vec2 distorted=clamp(uv+shift,.001,.999);
    vec3 through=textureLod(sceneTex,distorted,0.).rgb;
    vec3 deep=mix(vec3(.009,.052,.096),vec3(.029,.245,.346),day);
    if(under){
        float distanceInWater=min(d,t);
        vec3 surface=mix(vec3(.075,.329,.363),vec3(.375,.793,.834),smoothstep(.36,.95,dy+n.x*.13));
        surface+=vec3(.74,.82,.72)*pow(max(dot(ray,sun),0.),38.);
        surface*=.21+.79*day;
        if(t<d)base=surface;
        vec3 extinction=exp(-distanceInWater*vec3(.215,.083,.069));
        vec3 c=mix(deep,base*vec3(.71,1.,1.07),extinction);
        float shafts=noise(ray.xz*vec2(11.,2.)+eye.xz*.09+phase*.16);
        c+=vec3(.06,.19,.167)*shafts*shafts*smoothstep(-.62,.78,dy)*day;
        return c*max(.27,exp(level*.047));
    }
    float thickness=max(0.,d-t);
    float vertical=thickness*max(.046,-dy);
    vec3 shallow=vec3(.066,.653,.631)*(.23+.77*day);
    vec3 body=mix(shallow,deep,1.-exp(-thickness*.123));
    if(depth(distorted)>t*dot(ray,front))base=mix(base,through,.64*smoothstep(.1,1.,thickness));
    vec3 sea=mix(body,base,exp(-thickness*vec3(.69,.28,.25)));
    vec3 sky=mix(vec3(.96,.677,.566),vec3(.594,.786,.94),climate.y);
    sky=mix(sky,vec3(.263,.424,.649),smoothstep(.0,.86,refl.y));
    sky=mix(vec3(.054,.087,.169),sky,day);
    // Reproject the far bank in the water, using the existing scene and
    // depth buffers. Reject foreground silhouettes and off-screen samples.
    vec3 reflected=reflect(ray,radial);
    vec2 q=vec2(dot(reflected,rightDir)/aspect,dot(reflected,upDir));
    q=.5+.5*q/(scale*max(.1,dot(reflected,front)));
    q+=vec2(dot(n,rightDir),dot(n,front))*vec2(.042,.09);
    float ripple=noise(vec2(dot(p,rightDir.xz)*.071,t*.74+phase*.46))-.5;
    q.y+=ripple*.078-.008;
    float inside=smoothstep(0.,.055,min(min(q.x,1.-q.x),min(q.y,1.-q.y)));
    float farBank=depth(clamp(q,.001,.999));
    float valid=inside*smoothstep(t*.83,t*1.19,farBank)*(1.-smoothstep(1900.,4000.,farBank));
    vec3 reflection=textureLod(sceneTex,clamp(q,.001,.999),0.).rgb;
    sky=mix(sky,reflection,.38*valid);
    vec3 c=mix(sea,sky,clamp(fresnel+.05*ripple,0.,1.));
    c+=day*vec3(1.,.788,.47)*(1.12*pow(sunlit,760.)+.34*pow(sunlit,78.));
    float crest=noise(p*1.29+phase*.29)*.58+noise(p*4.6-phase*.38)*.42;
    float edge=vertical+.133*sin(phase*1.48+noise(p*.47)*5.)-.165*crest;
    float foam=(1.-smoothstep(.02,.41,edge))*smoothstep(.20,.54,crest);
    foam+=.38*(1.-smoothstep(.005,.093,abs(edge-.42)))*crest;
    c=mix(c,vec3(.933,.983,.941)*(.23+.77*day),clamp(foam,0.,1.)*(.17+.81*(1.-smoothstep(18.,136.,t))));
    return mix(c,sky,smoothstep(135.,2100.,t)*.68);
}

void main(){
    vec2 pixel=1./vec2(textureSize(sceneTex,0));
    vec2 dx=vec2(pixel.x,0.),dy=vec2(0.,pixel.y);
    vec3 c=texture(sceneTex,uv).rgb;
    vec3 left=texture(sceneTex,uv-dx).rgb,right=texture(sceneTex,uv+dx).rgb;
    vec3 above=texture(sceneTex,uv+dy).rgb,below=texture(sceneTex,uv-dy).rgb;
    float l=luma(left),r=luma(right),a=luma(above),b=luma(below),mid=luma(c);
    float spread=max(mid,max(max(l,r),max(a,b)))-min(mid,min(min(l,r),min(a,b)));
    if(aa!=0 && spread>.058){
        vec2 edge=vec2(a-b,l-r);
        edge=pixel*edge/(.016+max(abs(edge.x),abs(edge.y)));
        vec3 along=(texture(sceneTex,uv+edge*.69).rgb+texture(sceneTex,uv-edge*.69).rgb)*.5;
        c=mix(c,along,.63);
        c=mix(c,(left+right+above+below)*.25,.19);
    }
    vec3 path=front+scale*((uv.x*2.-1.)*aspect*rightDir+(uv.y*2.-1.)*upDir);
    float distanceToScene=depth(uv)*length(path);
    vec3 ray=normalize(path);
    c*=contacts(dx,dy);
    if(radius>0.)c=ocean(c,ray,distanceToScene);
    if(radius<=0.||altitude>swell(eye.xz)){
        float storm=weather.x,fog=weather.y,dust=weather.z;
        float airPath=distanceToScene;
        if(radius>0.&&dot(ray,radial)<-.02)airPath=min(airPath,altitude/(-dot(ray,radial)));
        float f=1.-exp(-airPath*(.006*storm+.019*fog+.013*dust));
        vec3 air=mix(vec3(.72,.785,.816),vec3(.327,.393,.48),storm);
        air=mix(air,vec3(.868,.554,.33)+.115*noise(ray.xz*4.+phase*.35),dust);
        // Preserve the relief in the underside of the storm clouds.
        float clearing=smoothstep(0.,.42,dot(radial,ray))*storm;
        c=mix(c,air*(.22+.78*climate.x),f*(.94-.38*clearing));
        if(climate.z>0.){
            vec3 strike=impact-eye;
            float splash=exp(-length(strike-ray*airPath)*.026);
            float corona=exp(-length(normalize(strike+radial*130.)-ray)*4.);
            c+=climate.z*vec3(.68,.79,1.)*(.2+.7*f+1.8*splash+1.3*corona*f);
        }
    }
    color=vec4(c,1.);
}
