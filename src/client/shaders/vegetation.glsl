// Shared by the colour and shadow passes. The root's bend is zero.
vec3 plantPosition(vec3 p, float material, float bend, float seconds, vec3 weather){
    if(material<10.||bend<=0.)return p;
    bool submerged=material>=19.&&material<20.;
    float speed=submerged?.78:.98;
    float t=seconds*speed+dot(p.xz,vec2(.39,.28));
    float gust=.73*sin(t)+.22*sin(t*1.6+p.z*.31)+.05*sin(2.8*t+p.x);
    float power=submerged?.87:.31+.61*max(weather.x,weather.z);
    return p+vec3(gust,-.04*gust*gust,.22*cos(1.12*t)+.13*gust)*(power*bend);
}
vec2 foliageUV(float material,vec2 st){
    float tile=floor(material)==26.?4.:floor(material)-10.;
    return (vec2(mod(tile,4.),floor(tile*.25))+clamp(st,0.,1.))*vec2(.25,.5);
}

// One folded half-leaf, shared by the colour and shadow passes.
bool clippedLeaf(vec2 st){
    float y=st.y;
    float limit=min(y*2.95,min(.746+.389*y,(1.-y)*2.857));
    float lobes=.78+.19*cos(24.*(y-.29))+.033*cos(97.*y);
    return st.x>limit*lobes;
}
