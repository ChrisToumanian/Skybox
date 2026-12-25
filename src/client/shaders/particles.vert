#version 330 core
uniform vec3 eye,rightDir,upDir,front,weather,climate,radial,center;
uniform float scale,aspect,phase,altitude,radius,pixelScale,snowFraction;
uniform sampler2DShadow shelter;
out vec2 shape;
out vec4 pigment;
uniform int water;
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
    const float near=.055,far=6500.;
    gl_Position=vec4(dot(v,rightDir)/(aspect*scale),dot(v,upDir)/scale,
        ((far+near)*z-2.*near*far)/(far-near),z);
}
