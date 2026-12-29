#version 330 core
#include "camera_depth.glsl"
#include "vegetation.glsl"
uniform float phase;
uniform vec3 weather;
layout(location=0) in vec3 position;
layout(location=1) in vec3 normal;
layout(location=2) in vec3 material;
layout(location=3) in vec3 coords;
layout(location=4) in vec4 paint;
flat out vec4 coating;
uniform vec3 eye,rightDir,upDir,front;
uniform float aspect,scale;
uniform vec3 principal;
out vec3 pos,norm,mat,uv;
out vec3 erosion;
out vec3 sandBounce;
out float river;
out vec4 groundTint;
// See groundCoords in mesh.cpp. Unpack before interpolation across a patch.
vec3 groundChannels(float value){
    uint b=uint(value);
    return vec3(uvec3(b,b>>8u,b>>16u)&uvec3(255u))/255.;
}
void main(){
    coating=paint.bgra;
    erosion=paint.rgb;
    pos=plantPosition(position,material.x,coords.z,phase,weather);norm=normal;mat=material;uv=coords;
    groundTint=vec4(0.);
    river=0.;
    sandBounce=vec3(0.);
    if(material.x<.5){
        // Terrain alpha holds five bits of horizon and a compass octant.
        // Interpolate vectors, never the discontinuous angles themselves.
        float key=floor(255.*paint.a+.5);
        float angle=.7853981634*floor(key/32.);
        sandBounce=mod(key,32.)/31.*vec3(1.,cos(angle),sin(angle));
        coating.a=0.;
        float code=floor(.5*material.y);
        mat.y-=2.*code;
        river=code/255.;
    }
    if(material.x<.5 && coords.y<-.5){
        vec3 fields=groundChannels(coords.z);
        uv.yz=fields.xy;
        groundTint=vec4(groundChannels(-coords.y-1.),fields.z);
    }
    vec3 delta=pos-eye;
    float depth=dot(delta,front);
    gl_Position=vec4(dot(delta,rightDir)/(aspect*scale),dot(delta,upDir)/scale,
        cameraClipZ(depth),depth);
    gl_Position.xy-=principal.xy*gl_Position.w;
}
