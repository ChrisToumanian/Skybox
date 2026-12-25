#version 330 core
layout(location=0) in vec3 position;
layout(location=3) in vec3 coords;
uniform vec3 eye,rightDir,upDir,front;
uniform float aspect,scale;
out vec2 channel;
void main(){
    channel=coords.xy;
    vec3 delta=position-eye;
    float d=dot(delta,front);
    const float near=.055,far=6500.;
    gl_Position=vec4(dot(delta,rightDir)/(aspect*scale),dot(delta,upDir)/scale,
        ((far+near)*d-2.*near*far)/(far-near),d);
}
