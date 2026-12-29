#version 330 core
#include "vegetation.glsl"
#include "spray.glsl"
uniform vec3 lightX,lightY,sun,center,weather;
uniform float span,phase;
uniform int valley;

out vec3 cutout;
void main(){
    vec3 position,normal,material,coords;
    expandSpray(position,normal,material,coords);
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
    float vertical=valley==2 ? 68.+266.*abs(sun.y) : valley==1 ? 240.+450.*abs(sun.y) : span;
    if(valley==3) vertical=355.+1415.*abs(sun.y);
    gl_Position=vec4(dot(lightX,v)/span,dot(lightY,v)/vertical,-dot(sun,v)/(valley==3 ? 2330. : 1100.),1.);
}
