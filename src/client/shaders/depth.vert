#version 330 core
#include "vegetation.glsl"
layout(location=0) in vec3 position;
layout(location=2) in vec3 material;
layout(location=3) in vec3 coords;
uniform vec3 lightX,lightY,sun,center,weather;
uniform float span,phase;
out vec3 cutout;
void main(){
    vec3 v=plantPosition(position,material.x,coords.z,phase,weather)-center;
    cutout=vec3(coords.xy,material.x);
    gl_Position=vec4(dot(lightX,v)/span,dot(lightY,v)/span,-dot(sun,v)/1100.,1.);
}
