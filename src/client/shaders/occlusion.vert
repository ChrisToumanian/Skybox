#version 330 core
#include "camera_depth.glsl"
uniform vec3 eye,rightDir,upDir,front,principal,boxLow,boxHigh;
uniform float aspect,scale;
void main() {
    // Closed box, no facing assumptions. A single passing sample keeps
    // the entire patch, including the wind and lean padding in its bounds.
    const int strip[14]=int[14](0,1,2,3,7,1,5,0,4,2,6,7,4,5);
    int v=strip[gl_VertexID];
    vec3 d=mix(boxLow,boxHigh,vec3(v&1,(v>>1)&1,v>>2))-eye;
    float z=dot(d,front);
    gl_Position=vec4(dot(d,rightDir)/(aspect*scale),dot(d,upDir)/scale,cameraClipZ(z),z);
    gl_Position.xy-=principal.xy*z;
}
