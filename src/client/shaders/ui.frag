#version 330 core
in vec2 uv;
uniform sampler2D atlas;
out vec4 color;
uniform int stereo;
uniform float panelAspect;
uniform vec3 pointerState;
void main(){
    vec2 p=uv;
    color=stereo==2 ? vec4(0.) : texture(atlas,vec2(p.x,1.-p.y));
    if(stereo==2) p=(uv-.5)*.04+.5;
    // Draw on the GPU so hand motion alone does not repaint the UI atlas.
    if(pointerState.x>=0.){
        vec2 v=(p-pointerState.xy)*vec2(1.,1./panelAspect);
        float d=length(v);
        float state=pointerState.z;
        float r=state>=2. ? .012 : state>.8 ? .0034 : state>.1 ? .006 : .0044;
        float aa=max(.0006,fwidth(d));
        float edge=1.-smoothstep(r+.0007,r+.0007+aa,d);
        float fill=1.-smoothstep(r-.0006,r-.0006+aa,d);
        vec3 tint=state>=2. ? vec3(1.,.27,.12) : state>.8 ? vec3(.34,.91,1.) :
                  state>.1 ? vec3(1.,.77,.36) : vec3(1.);
        if(state>=2.) {
            float arc=fract(atan(v.x,v.y)/6.2831853+1.);
            fill*=mix(.2,1.,step(arc,state-2.));
            edge*=smoothstep(.007,.009,d);
        }
        color=mix(color,vec4(mix(vec3(.056,.063,.077),tint,fill),1.),edge);
    }
}
