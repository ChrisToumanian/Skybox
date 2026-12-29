uniform vec3 sandWind;
// Shared by the colour and shadow passes. The root's bend is zero.
vec3 plantPosition(vec3 p, float material, float bend, float seconds, vec3 weather){
    if(material<10.||bend<=0.)return p;
    bool submerged=material>=19.&&material<20.;
    float speed=submerged?.78:.98;
    float t=seconds*speed+dot(p.xz,vec2(.39,.28));
    float gust=.73*sin(t)+.22*sin(t*1.6+p.z*.31)+.05*sin(2.8*t+p.x);
    float power=submerged?.87:.31+.61*max(weather.x,weather.z);
    vec3 motion=vec3(gust,-.04*gust*gust,.22*cos(1.12*t)+.13*gust)*power;
    if(!submerged && weather.z>.01) {
        vec3 lean=sandWind*(.88+.29*gust);
        lean.y=-.18*dot(lean,lean);
        motion=mix(motion,lean+.24*motion,smoothstep(.01,.73,weather.z));
    }
    return p+motion*bend;
}
vec2 foliageUV(float material,vec2 st){
    // U = 2*(layer+1) + local U on a distant pack card. Round in the
    // gap between intervals to keep vertices at both edges in one cell.
    if(material<18. && st.x>1.5){
        float index=floor((st.x+.5)*.5)-1.;
        st.x-=2.*(index+1.);
        vec2 cell=vec2(mod(index,8.),floor(index/8.))*128.;
        return (vec2(16.,1040.)+cell+96.*clamp(st,0.,1.))/vec2(1024.,4096.);
    }
    float tile=floor(material)==26.?4.:floor(material)-10.;
    return (vec2(mod(tile,4.),floor(tile*.25))+clamp(st,0.,1.))*vec2(.25,.125);
}

// A fan catches powder across its upper surface, but hanging twigs expose
// the green fringe. Pigment remains continuous through the filtered mips.
vec3 evergreenColor(vec3 tint,vec2 st,float pigment,float up,float snow){
    float reach=smoothstep(.13,.83,st.y);
    tint*=mix(vec3(.81,.90,.97),vec3(.94,.99,.98),reach);
    if(snow<=0.) return tint;
    tint*=mix(vec3(1.),vec3(.64,.79,.92),snow);
    bool horizon=st.x>1.5;
    float top=horizon ? .48 : smoothstep(.26,.89,up);
    float deposit=(.23+.44*top+.21*reach)*snow;
    float weight=smoothstep(.51,.91,pigment+.64*deposit);
    vec3 ice=mix(vec3(.48,.56,.68),vec3(.92,.944,.973),.53*reach+.47*top);
    return mix(tint,ice,weight*deposit*1.13);
}

// One folded half-leaf, shared by the colour and shadow passes.
bool clippedLeaf(vec2 st){
    float y=st.y;
    float limit=min(y*2.95,min(.746+.389*y,(1.-y)*2.857));
    float lobes=.78+.19*cos(24.*(y-.29))+.033*cos(97.*y);
    return st.x>limit*lobes;
}
