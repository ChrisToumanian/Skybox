#version 330 core
in vec2 uv;
uniform sampler2D atlas;
out vec4 color;
void main(){color=texture(atlas,vec2(uv.x,1.-uv.y));}
