#version 330 core
out vec2 uv;
uniform int stereo;
uniform vec3 center, basisX, basisY, principal, focal;
void main(){
    if(stereo==0) {
        uv=vec2((gl_VertexID<<1)&2,gl_VertexID&2);
        gl_Position=vec4(uv*2.-1.,0.,1.);
        return;
    }
    uv=vec2(gl_VertexID&1,(gl_VertexID>>1)&1);
    vec3 pt=center+basisX*(uv.x-.5)+basisY*(uv.y-.5);
    gl_Position=vec4(pt.xy*focal.xy+principal.xy*pt.z,0.,-pt.z);
}
