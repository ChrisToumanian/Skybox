#version 330 core
#include "camera_depth.glsl"
uniform sampler2D atlas,depthTex;
uniform vec3 head,extent;
in vec2 uv;
out vec4 color;
void main(){
    // Test the traveler's head against the scene, allowing for the front of
    // the hat. One visibility decision keeps the whole caption legible.
    if(depthCloser(textureLod(depthTex,head.xy,0.).r,head.z))discard;
    color=texture(atlas,uv)*extent.z;
}
