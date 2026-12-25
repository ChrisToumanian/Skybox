#version 330 core
#include "vegetation.glsl"
layout(location=0) in vec3 position;
layout(location=2) in vec3 material;
layout(location=3) in vec3 coords;
uniform vec3 lightX,lightY,sun,center,weather;
uniform float span,phase;
out vec3 cutout;
void main(){
    // Reflective window backing hides the room from outside but still
    // lets the sun enter. Drop the whole triangle before rasterization.
    if(material.x>4.5 && material.x<4.7 && material.y<-.5){
        gl_Position=vec4(2.,2.,2.,1.);
        cutout=vec3(0.);
        return;
    }
    vec3 v=plantPosition(position,material.x,coords.z,phase,weather)-center;
    cutout=vec3(coords.xy,material.x>4.5 && material.x<4.7 && material.y>41.5 && material.y<44.5 ? 45. : material.x);
    if(material.x>4.5 && material.x<4.7 && material.y>52.5 && material.y<56.5 && coords.x<0.)
        cutout=vec3(coords.x+2.,coords.y,26.);
    gl_Position=vec4(dot(lightX,v)/span,dot(lightY,v)/span,-dot(sun,v)/1100.,1.);
}
