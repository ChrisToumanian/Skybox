#version 330 core
in vec2 uv;
uniform sampler2D sceneTex;
uniform float daylight;
out vec4 color;
// Integrate a 4 x 4 footprint before thresholding each quadrant. This
// makes subpixel lights fade instead of flashing across a sparse kernel.
void main(){
    vec2 stepUV=1./vec2(textureSize(sceneTex,0));
    vec3 sum=vec3(0.);
    for(int i=0;i<4;++i) {
        vec2 offset=vec2(i&1,i>>1)*2.-1.;
        vec3 c=textureLod(sceneTex,uv+stepUV*offset,0.).rgb;
        float y=dot(c,vec3(.31,.59,.10));
        float key=mix(.39,.767,daylight);
        sum+=c*smoothstep(key,key+.25,y);
    }
    color=vec4(.25*sum,1.);
}
