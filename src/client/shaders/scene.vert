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
void main(){
    coating=paint.bgra;
    erosion=paint.rgb;
    pos=plantPosition(position,material.x,coords.z,phase,weather);norm=normal;mat=material;uv=coords;
    vec3 delta=pos-eye;
    float depth=dot(delta,front);
    gl_Position=vec4(dot(delta,rightDir)/(aspect*scale),dot(delta,upDir)/scale,
        cameraClipZ(depth),depth);
    gl_Position.xy-=principal.xy*gl_Position.w;
}
