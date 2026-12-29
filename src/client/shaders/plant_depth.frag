#version 330 core
#define FOLIAGE_VIEW
#include "vegetation.glsl"
in vec3 pos,mat,uv;
uniform sampler2D leaves;
uniform vec3 eye,localFoot;
uniform int thirdPerson;
uniform float plantBlend;

void main() {
    if (transitionHole(plantBlend)) discard;
    if (wholeTree(mat.x,uv.x)) {
        if (texture(leaves,foliageUV(mat.x,uv.xy),-.45).r<crownCutoff(fwidth(uv.xy))) discard;
        return;
    }
    float kind=floor(mat.x);
    bool wood=(kind>=20. && kind<22.) || (kind>=27. && kind<30.);
    if (thirdPerson!=0 && !wood && obscuresPlayer(pos-eye,localFoot-eye)) discard;
    if (kind>=10. && kind<18.) {
        if (texture(leaves,foliageUV(mat.x,uv.xy),-.68).r<sprayCutoff(kind)) discard;
    } else if (kind==26. && texture(leaves,foliageUV(mat.x,uv.xy),-.48).r<.325) discard;
}
