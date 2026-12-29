#version 330 core
#include "vegetation.glsl"
in vec3 cutout;
uniform sampler2D leaves;
void main(){
    if(wholeTree(cutout.z,cutout.x)){
        float mask=texture(leaves,foliageUV(cutout.z,cutout.xy),-.45).r;
        if(mask<crownCutoff(fwidth(cutout.xy))) discard;
        return;
    }
    if(cutout.z==45. && clippedLeaf(cutout.xy)) discard;
    if(((cutout.z>=10. && cutout.z<18.) || floor(cutout.z)==26.) && texture(leaves,foliageUV(cutout.z,cutout.xy)).r<.325)
        discard;
}
