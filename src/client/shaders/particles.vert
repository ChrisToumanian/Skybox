#version 330 core
#include "camera_depth.glsl"
uniform vec3 eye,rightDir,upDir,front,weather,climate,radial,center;
uniform float scale,aspect,phase,altitude,radius,pixelScale,snowFraction;
uniform vec3 principal;
uniform sampler2DShadow shelter;
out vec2 shape;
out vec4 pigment;
uniform int water;
uniform vec3 tyreOrigin,tyreSide,tyreAxle,tyreSpeed;
uniform vec3 mouth,exhale,breathPhase;
uniform vec3 sandWind,sandEye,sandX,sandY,sandZ;
uniform float sandLift;
#include "swell.glsl"

uint scramble(uint x) {
    x^=x>>16; x*=0x7feb352du; x^=x>>15; x*=0x846ca68bu;
    return x^(x>>16);
}
float random(uint seed){return float(scramble(seed)>>8u)*(1./16777216.);}
const vec2 corners[6]=vec2[6](vec2(-1,-1),vec2(1,-1),vec2(-1,1),
                               vec2(-1,1),vec2(1,-1),vec2(1,1));
void main(){
    uint id=uint(gl_VertexID/6)*7u+183u;
    vec3 seed=vec3(random(id),random(id+1u),random(id+2u));
    float speed=random(id+3u),size=random(id+4u);
    if(water==4) {
        gl_Position=vec4(2.,2.,2.,1.);
        // Fine windblown grit and occasional, softer streaks of lifted
        // powder. Fade at the end of each hop and at the volume boundary.
        float life=.91+.86*random(id+6u);
        float age=fract(phase/life+random(id+5u));
        float t=age*life;
        bool veil=(id%29u)==0u;
        vec3 along=normalize(sandWind), crossWind=cross(radial,along);
        float speedMps=5.4+5.7*speed;
        float spin=phase*2.34+seed.z*39.;
        vec3 drift=along*(speedMps*t)+crossWind*(.41*sin(spin)+.22*t);
        drift+=radial*((.35+speed)*4.*age*(1.-age)+.19*sin(spin*1.87));
        mat3 basis=mat3(sandX,sandY,sandZ);
        vec3 v=transpose(basis)*(mod(seed*22.-sandEye+basis*drift+11.,22.)-11.);
        float z=dot(v,front),d=length(v);
        if(z<.32 || d>=10.7)return;
        float height=sandLift+dot(radial,v);
        if(radius>0. && altitude+dot(radial,v)<0.)return;
        float ground=1.-smoothstep(.45,7.,height);
        float alpha=smoothstep(.04,.52,weather.z)*(.40+.60*weather.z);
        alpha*=smoothstep(.04,.24,age)*(1.-smoothstep(.72,.98,age));
        alpha*=smoothstep(.45,1.45,d)*(1.-smoothstep(7.2,10.7,d));
        alpha*=mix(.42,1.,ground)*(1.-smoothstep(35.,145.,height));
        // The precipitation shadow map rejects grains under player roofs.
        vec3 p=eye+v-center;
        vec2 grid=(p.xz+p.y*vec2(.117,.047))/40.;
        if(max(abs(grid.x),abs(grid.y))<1.)
            alpha*=textureLod(shelter,.5+.5*vec3(grid,-(p.y+.03)/1100.),0.);
        if(alpha<.006)return;
        vec3 motion=along*speedMps+crossWind*(.96*cos(spin)+.22)
                    +radial*((.35+speed)*(4.-8.*age)/life+.83*cos(spin*1.87));
        vec2 screen=vec2(dot(motion,rightDir),dot(motion,upDir));
        float projectedSpeed=length(screen);
        vec2 axis=projectedSpeed>.001 ? screen/projectedSpeed : vec2(1.,0.);
        float width=veil ? .11+.25*size : .002+.005*size*size;
        float halfWidth=max(width,pixelScale*z*.88);
        float streak=veil ? .11 : .0015+.0025*size;
        shape=corners[gl_VertexID%6];
        vec2 delta=axis*shape.x*(halfWidth+streak*projectedSpeed)
                 +vec2(-axis.y,axis.x)*shape.y*halfWidth;
        v+=rightDir*delta.x+upDir*delta.y;
        float strength=length(sandWind);
        vec3 sand=mix(vec3(.32,.17,.09),vec3(1.,.78,.51),seed.x);
        float value=dot(sand,vec3(.27,.62,.11));
        float cover=max(weather.x,weather.y);
        float sunlit=smoothstep(.57,.98,climate.x)*(1.-.78*cover);
        vec3 grain=mix(vec3(.17,.214,.279)*value,mix(vec3(value),sand,sunlit),climate.x);
        grain=grain*(1.-.27*cover)+climate.z*value*vec3(.68,.79,1.);
        alpha*=strength*width/halfWidth*(veil ? .22*ground : .48+.46*size);
        pigment=vec4(grain,alpha);
        gl_Position=vec4(dot(v,rightDir)/(aspect*scale),dot(v,upDir)/scale,cameraClipZ(z),z);
        gl_Position.xy-=principal.xy*z;
        return;
    }
    if(water==3){
        // A short series of overlapping wisps slows, rises and disperses.
        // breathPhase contains seconds into exhalation, cold and exertion.
        gl_Position=vec4(2.,2.,2.,1.);
        float t=breathPhase.x-.052*float(gl_VertexID/6);
        float age=t/(.74+.24*speed);
        if(t<=0. || age>=1.)return;
        float moving=clamp(breathPhase.z,0.,1.);
        float travel=(.29+.084*speed)*(1.-exp(-4.*t))*(1.-.36*moving);
        vec3 v=mouth-eye+exhale*travel;
        v+=radial*(.052*t+.128*t*t)+vec3(.108,0.,.047)*t;
        v+=t*(seed-.5)*vec3(.146,.121,.146);
        float z=dot(v,front);
        if(z<.18)return;
        shape=corners[gl_VertexID%6];
        float r=.032+(.15+.056*size)*sqrt(age);
        v+=r*(rightDir*shape.x+upDir*shape.y*(.67+.24*age));
        float alpha=.059*breathPhase.y*smoothstep(0.,.126,t)*(1.-smoothstep(.16,1.,age));
        pigment=vec4(vec3(.898,.94,.986)*(.49+.51*climate.x),alpha*smoothstep(.18,.57,z));
        gl_Position=vec4(dot(v,rightDir)/(aspect*scale),dot(v,upDir)/scale,cameraClipZ(z),z);
        gl_Position.xy-=principal.xy*z;
        return;
    }
    if(water==2){
        // Cast drops from each contact patch along a short ballistic arc.
        // A second, low sheet spreads out from the leading edge of the tyre.
        gl_Position=vec4(2.,2.,2.,1.);
        float side=((gl_VertexID/6)&1)==0 ? -1.:1.;
        float axle=((gl_VertexID/6)&2)==0 ? -1.:1.;
        vec3 origin=tyreOrigin+side*tyreSide+axle*tyreAxle;
        float depth=-altitude-dot(origin-eye,radial);
        float wet=smoothstep(.0,.11,depth)*(1.-smoothstep(.72,1.34,depth));
        float force=clamp((length(tyreSpeed)-.52)/13.,0.,1.);
        if(wet*force<.002) return;
        float duration=.19+.31*speed;
        float age=fract(phase/duration+seed.y);
        float t=duration*age;
        bool sheet=seed.z<.38;
        // Keep the spray on the horizontal water plane on sloping shores.
        vec3 travel=tyreSpeed-radial*dot(tyreSpeed,radial);
        vec3 spray=normalize(tyreSide)*side*(1.3+4.75*seed.x)*(.32+.68*force);
        spray+=normalize(tyreAxle)*(.5-seed.y)*1.6;
        vec3 v=origin-eye+radial*depth;
        v+=t*(spray-radial*dot(spray,radial)-travel*(.06+.38*random(id+5u)));
        float rise=sheet?.035+.18*size:(.11+force*.91)*(.18+.82*speed);
        v+=radial*(swell((eye+v).xz)+.024+rise*4.*age*(1.-age));
        float z=dot(v,front);
        if(z<.14)return;
        float width=sheet?.061+.084*size:.006+.022*size*size;
        float r=max(pixelScale*z*.87,width);
        shape=corners[gl_VertexID%6];
        vec3 motion=spray-travel*.29+radial*(rise*(4.-8.*age)/duration);
        vec2 projected=vec2(dot(motion,rightDir),dot(motion,upDir));
        vec2 major=projected/max(.01,length(projected));
        vec2 offset=major*shape.x*(r+.002*length(projected))+vec2(-major.y,major.x)*r*shape.y;
        v+=rightDir*offset.x+upDir*offset.y;
        float alpha=wet*sqrt(force)*(1.-smoothstep(.46,1.,age))*(width/r);
        pigment=vec4(mix(vec3(.59,.84,.88),vec3(.99,1.,1.),seed.y)*(.27+.73*climate.x),
            alpha*(sheet?.28:.82)*smoothstep(.2,.62,z));
        gl_Position=vec4(dot(v,rightDir)/(aspect*scale),dot(v,upDir)/scale,cameraClipZ(z),z);
        gl_Position.xy-=principal.xy*z;
        return;
    }
    bool mote=water!=0;
    // Each drop has a stable changeover point at the snow line. Fade it
    // through zero as it changes paths so the wind never jumps with altitude.
    float frost=0.;
    if(!mote && snowFraction>0.)
        frost=smoothstep(0.,.12,1.12*snowFraction-random(id+5u));
    bool flake=frost>.5;
    float span=mote?15.:38.;
    vec3 fall=vec3(.117,-1.,.047);
    vec3 velocity=mote?vec3(.035,speed*.081-.03,.022):fall*(6.8+speed*4.7);
    if(flake)velocity=fall*(.63+speed*.91)+vec3(.14+.13*seed.y,0.,.07);
    vec3 path=span*seed+phase*velocity;
    if(mote)path+=.13*sin(seed.zxy*31.+phase*vec3(.53,.34,.47));
    if(flake){
        // Common gusts carry the field, with smaller eddies per flake.
        path.xz+=.64*sin(phase*vec2(.54,.39))+
                 .25*sin(seed.xz*31.+phase*vec2(.97,1.27));
    }
    // Periodic world positions. Only the invisible, far copy wraps around.
    vec3 v=mod(path-eye+.5*span,span)-.5*span;
    float z=dot(v,front),d=length(v);
    gl_Position=vec4(2.,2.,2.,1.);
    if(z<.15 || d>=span*.49)return;
    if(radius>0.){
        float level=altitude+dot(v,radial)-swell((eye+v).xz);
        if((level<0.)!=mote)return;
    }
    float alpha=(1.-smoothstep(.30,.49,d/span))*smoothstep(.28,1.1,d);
    vec3 p=eye+v-center;
    if(!mote){
        vec2 grid=(p.xz+p.y*fall.xz)/40.;
        if(max(abs(grid.x),abs(grid.y))<1.)
            alpha*=textureLod(shelter,.5+.5*vec3(grid,-(p.y+.03)/1100.),0.);
    }
    shape=corners[gl_VertexID%6];
    float width=mote?(.003+.008*size):(.002+.002*size);
    if(flake)width=.007+.013*size*size;
    float halfWidth=max(width,pixelScale*z*(mote||flake?1.05:.81));
    alpha*=min(1.,width/halfWidth)*abs(2.*frost-1.);
    if(mote){
        v+=halfWidth*(rightDir*shape.x+upDir*shape.y);
        pigment=vec4(.71,.91,.84,alpha*(.34+.42*size));
    }else if(flake){
        float tumble=sin(phase*(2.7+1.6*speed)+seed.y*31.);
        vec2 q=vec2(shape.x+.23*tumble*shape.y,shape.y*(.84+.16*tumble));
        v+=halfWidth*(rightDir*q.x+upDir*q.y);
        pigment=vec4(vec3(.91,.95,1.)+.22*climate.z,alpha*(.84+.15*size)*weather.x);
    }else{
        // Give the streak a real length along its velocity. It foreshortens
        // to a dot when looking up, and the other end has its own depth.
        vec3 side=cross(velocity,v);
        side=length(side)>.001?normalize(side):rightDir;
        v+=velocity*(.011*shape.y)+side*halfWidth*shape.x;
        pigment=vec4(.78,.87,.97,alpha*(.46+.28*size)*weather.x);
    }
    pigment.rgb*=.36+.64*climate.x;
    z=dot(v,front);
    gl_Position=vec4(dot(v,rightDir)/(aspect*scale),dot(v,upDir)/scale,
        cameraClipZ(z),z);
    gl_Position.xy-=principal.xy*z;
}
