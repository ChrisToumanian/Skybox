#version 330 core
uniform vec3 origin,extent,region;
out vec2 uv;
void main(){
    vec2 corner=vec2(gl_VertexID&1,gl_VertexID>>1);
    vec2 p=origin.xy+corner*extent.xy;
    gl_Position=vec4(2.*p-1.,0.,1.);
    uv=vec2(corner.x*region.x,region.z+(1.-corner.y)*region.y);
}
