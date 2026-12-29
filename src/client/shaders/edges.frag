#version 330 core
in vec2 uv;
out vec4 color;
uniform sampler2D composite;

float light(vec2 at){
    return dot(textureLod(composite,at,0.).rgb,vec3(.27,.62,.11));
}

// Follow the seam halfway between the two pixel rows. On a straight run
// their average is constant. A step in either direction changes the sign
// of the deviation, telling us which row needs fractional coverage.
vec2 endOfRun(vec2 start,vec2 stepUV,float expected,float tolerance){
    const float offsets[9]=float[9](1.,2.,3.,4.,6.,9.,13.,19.,27.);
    for(int i=0;i<9;++i){
        float delta=light(start+stepUV*offsets[i])-expected;
        if(abs(delta)>tolerance) return vec2(offsets[i]-.5,delta);
    }
    return vec2(32.,0.);
}
void main(){
    vec2 pixel=1./vec2(textureSize(composite,0));
    vec2 x=vec2(pixel.x,0.),y=vec2(0.,pixel.y);
    color=textureLod(composite,uv,0.);
    float m=dot(color.rgb,vec3(.27,.62,.11));
    float w=light(uv-x),e=light(uv+x),n=light(uv+y),s=light(uv-y);
    float peak=max(m,max(max(w,e),max(n,s)));
    float span=peak-min(m,min(min(w,e),min(n,s)));
    if(span<max(.015,peak*.055)) return;

    float nw=light(uv-x+y),ne=light(uv+x+y);
    float sw=light(uv-x-y),se=light(uv+x-y);
    float acrossY=2.*abs(n+s-2.*m)+abs(nw+sw-2.*w)+abs(ne+se-2.*e);
    float acrossX=2.*abs(w+e-2.*m)+abs(nw+ne-2.*n)+abs(sw+se-2.*s);
    bool horizontal=acrossY>acrossX;
    vec2 side=horizontal ? y : x;
    vec2 along=horizontal ? x : y;
    float a=horizontal ? n : e,b=horizontal ? s : w;
    if(abs(b-m)>abs(a-m)){ side=-side; a=b; }
    float contrast=abs(a-m);
    if(contrast<.4*span) return;
    vec2 seam=uv+.5*side;
    float mean=.5*(m+a);
    vec2 lo=endOfRun(seam,-along,mean,.29*contrast);
    vec2 hi=endOfRun(seam, along,mean,.29*contrast);
    vec2 nearEnd=lo.x<hi.x ? lo : hi;
    float coverage=nearEnd.y*(m-mean)<0. ? .5-nearEnd.x/(lo.x+hi.x) : 0.;
    // Short, isolated features (e.g. leaves) have no continuous run.
    float surround=(2.*(n+s+w+e)+nw+ne+sw+se)/12.;
    coverage=max(coverage,.14*smoothstep(.36,.82,abs(m-surround)/span));
    color.rgb=mix(color.rgb,textureLod(composite,uv+side,0.).rgb,coverage);
}
