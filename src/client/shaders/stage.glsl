// Shared clock, per-channel master and local UV-driven LED matrices.
// Integrate a soft beam along the visible ray only, stopping at geometry.
uniform int stageCount,deskCount;
uniform vec3 stagePos[10],stageAxis[10],stageTint[10],stageLens[10];
uniform vec3 deskPos[8],deskState[8];
vec3 showColor(float t) {
    return .55+.45*cos(vec3(0.,-2.094,2.094)+t);
}
vec3 ledSurface(float code,vec2 st){
    if(code<0.)return vec3(.026,.031,.048);
    int data=int(code+.5)-10;
    int ch=data/64;
    int role=data-ch*64;
    float best=1024.,t=mod(phase*2.,64.),power=1.;
    vec2 floorPos=st;
    for(int i=0;i<deskCount;++i){
        float distance2=dot(pos-deskPos[i],pos-deskPos[i]);
        if(distance2<best && int(deskState[i].x)==ch){
            best=distance2;t=deskState[i].z;power=deskState[i].y;
            floorPos=pos.xz-deskPos[i].xz;
        }
    }
    if(power<.5)return vec3(.026,.031,.048);
    float beat=.5+.5*cos(t*6.283185);
    if(role==31 || role==38 || role==39) {
        // Sweep one colour field across the whole floor. Only the inset
        // glass rim uses tile coordinates, including on the raised pads.
        vec2 q=abs(st-.5);
        float edge=max(q.x,q.y);
        float inset=smoothstep(.392,.487,edge);
        float wave=dot(floorPos,vec2(.57,.36))+.36*sin(floorPos.y-t*.785398);
        float hue=t*.392699+wave+(role==31 ? 0. : .94);
        vec3 glass=showColor(hue);
        float pulse=.5+.5*cos(wave*1.65-t*1.570796);
        float gain=role==31 ? .31+.30*pulse : .48+.24*pulse;
        return mix(vec3(.026,.034,.082),glass,gain+.10*beat)+inset*(glass*.33+.074);
    }
    vec3 col=showColor(t*.7854+st.x*2.);
    if(role>=26 && role<=30) {
        // Lenses are curved meshes. Their centre blooms while the
        // reflector rim keeps a dark return and a pale grazing glint.
        float aperture=clamp(abs(dot(normalize(norm),normalize(eye-pos))),0.,1.);
        float focus=pow(aperture,8.);
        float rim=pow(1.-aperture,3.);
        return col*(.43+.54*focus+.15*beat)+vec3(.85,.9,1.)*(.34*focus+.21*rim);
    }
    if(role>=35 && role<=37) {
        vec2 grid=vec2(104.,52.);
        vec2 p=(floor(st*grid)+.5)/grid;
        vec2 q=p-.5;
        float r=length(q*vec2(1.77,1.));
        float a=atan(q.y,q.x+.0001);
        // Resolve subpixel LEDs to their mean brightness at a distance.
        vec2 footprint=fwidth(st)*grid;
        float dots=1.-smoothstep(.29,.49,length(fract(st*grid)-.5));
        dots=mix(dots,.48,smoothstep(.26,.85,max(footprint.x,footprint.y)));
        float alpha;
        if(role==35){
            float meter=.18+.51*(.5+.5*sin(floor(p.x*22.)*.86+t*1.571))+.23*beat;
            alpha=step(p.y,meter)*(.66+.34*step(.096,fract(p.y*12.)));
            col=showColor(2.+p.y*3.+t*.3927);
        }else if(role==36){
            alpha=.24+.76*smoothstep(-.21,.77,cos(26.*r-t*3.14159+sin(5.*a+t*.785)));
            col=showColor(6.*r+t*.785+sin(a*4.));
        }else{
            alpha=1.-smoothstep(.115,.156,abs(fract((p.x+abs(q.y)*.41-t*.25)*4.)-.5));
            col=showColor(t*.785+p.x*2.);
        }
        return mix(vec3(.021,.017,.045),col*(.78+.59*dots),alpha);
    }
    return col*(1.+.38*beat);
}
vec3 stageLighting(vec3 ray,float depth,vec3 n,vec3 base){
    vec3 sum=vec3(0.);
    for(int i=0;i<stageCount;++i){
        vec3 rel=stagePos[i]-eye;
        vec3 axis=stageAxis[i],tint=stageTint[i];
        float scale=stageLens[i].y,phase0=stageLens[i].z;
        float spread=stageLens[i].x;
        float along=dot(rel,ray);
        if(along< -25.*scale || along>depth+25.*scale)continue;
        vec3 offset=pos-stagePos[i];
        if(spread<0.){
            if(spread< -1.5){
                vec3 mist=ray*clamp(along,0.,depth)-rel;
                mist.y*=3.1;
                float density=max(0.,1.-dot(mist,mist)/(16.*scale*scale));
                if(density>0.)sum+=density*density*vec3(.17,.15,.22)*(.78+.22*sin(mist.x*4.+mist.z*2.+phase0));
            }else if(dot(offset,offset)<196.*scale*scale){
                vec3 v=normalize(offset+vec3(.0001));
                vec2 p=vec2(atan(v.z,v.x)*5.093+phase0,sin(v.y*2.)*13.+phase0*.4);
                sum+=vec3(.57,.75,1.)*(1.-.58*climate.x)*(1.-smoothstep(.036,.158,length(fract(p)-.5)))*
                    (1.-smoothstep(3.,14.,length(offset)/scale));
            }
            continue;
        }
        float dp=dot(ray,axis);
        float c=clamp((along*dp-dot(rel,axis))/max(.0001,1.-dp*dp),0.,24.*scale);
        float u=clamp(along+c*dp,0.,depth);
        float k=clamp(dot(ray*u-rel,axis),0.,24.*scale);
        float radius=scale*.063+spread*k;
        vec3 delta=ray*u-rel-axis*k;
        float dist2=dot(delta,delta)/(radius*radius);
        if(dist2<5.) {
            float fog=(.32*exp(-dist2*1.53)+.067*exp(-dist2*.56))*(1.-smoothstep(6.,24.,k/scale));
            sum+=tint*fog*(spread<.02?2.1:1.);
        }
        float h=dot(offset,axis);
        if(h>0. && h<24.*scale){
            float r=spread*h+.28*scale;
            vec3 miss=offset-axis*h;
            float w=max(0.,1.-dot(miss,miss)/(r*r));
            sum+=tint*w*w*(1.-h/(24.*scale))*(.45+max(0.,-dot(n,axis)))*(.42+base);
        }
        sum+=tint*(.12*scale*scale/max(.42*scale*scale,dot(offset,offset)));
    }
    return min(sum,vec3(1.4));
}
