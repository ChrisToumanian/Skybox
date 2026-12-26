#version 330 core
#include "camera_depth.glsl"
in vec2 shape;
in vec4 pigment;
out vec4 color;
uniform sampler2D depthTex;
uniform sampler2D breathNoise;
uniform int water;
uniform vec3 breathPhase;
uniform vec3 viewport;
void main(){
    float depth=textureLod(depthTex,gl_FragCoord.xy/viewport.xy,0.).r;
    if(!depthCloser(gl_FragCoord.z,depth))discard;
    float mask=1.-smoothstep(.03,1.,dot(shape,shape));
    if(water==3){
        // Break up the vapour without a rigid outline at the cheek or scarf.
        vec2 p=shape*2.7+breathPhase.x*vec2(.7,-2.1);
        float density=texture(breathNoise,p/256.).r;
        mask*=mask*(.54+.57*density+.31*texture(breathNoise,p*(2.83/256.)).r);
        mask*=smoothstep(0.,.069,cameraDistance(depth)-cameraDistance(gl_FragCoord.z));
    }
    color=vec4(pigment.rgb,pigment.a*mask);
}
