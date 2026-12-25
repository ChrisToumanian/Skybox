#version 330 core
#include "camera_depth.glsl"
in vec2 shape;
in vec4 pigment;
out vec4 color;
uniform sampler2D depthTex;
uniform vec3 viewport;
void main(){
    if(!depthCloser(gl_FragCoord.z,textureLod(depthTex,gl_FragCoord.xy/viewport.xy,0.).r))discard;
    float mask=1.-smoothstep(.03,1.,dot(shape,shape));
    color=vec4(pigment.rgb,pigment.a*mask);
}
