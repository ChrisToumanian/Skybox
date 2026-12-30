#version 330 core
in vec2 uv;
out vec4 color;
uniform vec3 front,rightDir,upDir,principal;
uniform float aspect,scale,phase;
uniform sampler2D grain,orbitSkyAir;
uniform float orbitReach,inverseRadius,reliefScale,surfaceRadius,terrainFallback;
uniform sampler2D surfaceDepth;
#include "camera_depth.glsl"
#include "orbit.glsl"

void main(){
    vec2 xy=(uv*2.-1.+principal.xy)*vec2(aspect,1.)*scale;
    vec3 ray=normalize(front+rightDir*xy.x+upDir*xy.y);
    vec3 scene=orbitalView(ray);
    float alpha=orbitBlend;
    if(orbitBlend<1. && orbitReach>0.){
        // The near renderer ends in a square. Let the globe take over at
        // the edge of its inscribed circle, through a band of skylight.
        float r=length(orbitHome);
        float axial=dot(orbitHome,ray);
        float across=length(cross(orbitHome,ray));
        float depth=(r-surfaceRadius)*(r+surfaceRadius)/
                    max(.000001,axial+sqrt(max(0.,surfaceRadius*surfaceRadius-across*across)));
        float run=across*depth/r;
        // Only distant ground needs to conceal the edge of the mesh.
        // A sky ray already has the full-resolution celestial background.
        bool ground=axial>0. && across<surfaceRadius;
        float edge=ground?smoothstep(.40,.86,run/orbitReach)*smoothstep(0.,.18,orbitBlend):0.;
        float fill=ground?terrainFallback:0.;
        if(fill>0. && !solarRock(activeInfo)){
            // Deep water already has a continuous spherical surface.
            // Avoid replacing reflections with a flat atlas-coloured disc.
            vec3 site=normalize(ray*depth-orbitHome);
            float coast=textureLod(orbitMap,solarUV(site),0.).a;
            fill*=smoothstep(.006,.105,coast);
            float horizon=smoothstep(.70,1.,across);
            scene=mix(scene,textureLod(orbitSkyAir,uv,0.).rgb,.39*horizon*(1.-orbitBlend));
        }
        float groundBlend=max(orbitBlend,fill);
        alpha=mix(groundBlend,1.,edge);
        // Keep the sky continuous over this band. Only the distant ground
        // needs extra atmospheric scattering while still close to home.
        if(edge>0. && !solarRock(activeInfo)){
            float air=(alpha-groundBlend)/max(alpha,.0001);
            vec3 sky=textureLod(orbitSkyAir,uv,0.).rgb;
            scene=mix(scene,sky,air*(1.-.68*smoothstep(.12,.88,orbitBlend)));
        }
    }
    // The curved deck lies in front of both the current local terrain
    // and the orbital image. Collapse their weights before GL blending.
    float pixel=max(length(dFdx(ray)),length(dFdy(ray)));
    vec4 deck=flightClouds(ray,pixel);
    float remaining=alpha*(1.-deck.a);
    alpha=remaining+deck.a;
    color=vec4((deck.rgb+remaining*scene)/max(.000001,alpha),alpha);
}
