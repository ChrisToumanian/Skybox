#version 330 core
in vec2 shape;
in vec4 pigment;
out vec4 color;
void main(){
    float mask=1.-smoothstep(.03,1.,dot(shape,shape));
    color=vec4(pigment.rgb,pigment.a*mask);
}
