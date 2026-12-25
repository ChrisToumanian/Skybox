#version 330 core
in vec2 channel;
uniform sampler2D depthTex;
uniform vec3 viewport;
out vec4 color;
void main(){
    if(gl_FragCoord.z>texture(depthTex,gl_FragCoord.xy/viewport.xy).r) discard;
    float d=abs(channel.x);
    vec3 halo=vec3(.33,.48,.96)*exp(-5.*d);
    vec3 core=vec3(1.8,1.95,2.)*exp(-175.*d*d);
    color=vec4((core+halo)*channel.y,0.);
}
