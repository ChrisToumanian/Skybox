// The same normalized, world-anchored wave field as ocean::Sea.
// The CPU supplies reduced phase offsets even on Earth-sized worlds.
uniform vec3 windA,windB,windC,windY;
uniform sampler2D riverMap;
uniform vec3 riverRegion;
uniform float seaEnergy;
float swell(vec2 p) {
    vec3 at=vec3(p,1.);
    float r2=dot(p,p);
    float sag=-r2/(radius+sqrt(max(0.,radius*radius-r2)));
    vec3 angle=vec3(dot(at,windA),dot(at,windB),dot(at,windC))+sag*windY;
    float openSea=textureLod(riverMap,.5+(p-riverRegion.xy)*riverRegion.z,0.).g;
    float amplitude=mix(.048,3.048,seaEnergy)*mix(.067,1.,openSea);
    return amplitude*dot(sin(angle),vec3(.55,.29,.16));
}
