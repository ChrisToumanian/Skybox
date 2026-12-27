#version 330 core
#include "camera_depth.glsl"
layout(location=0) in vec3 position;
layout(location=3) in vec3 coords;
uniform vec3 eye,rightDir,upDir,front;
uniform float aspect,scale;
uniform vec3 principal;
out vec2 channel;
void main(){
    channel=coords.xy;
    vec3 delta=position-eye;
    float d=dot(delta,front);
    gl_Position=vec4(dot(delta,rightDir)/(aspect*scale),dot(delta,upDir)/scale,
        cameraClipZ(d),d);
    gl_Position.xy-=principal.xy*gl_Position.w;
}
