// Shared by both the high cloud layer and the small volumes over ridges.
// daylight is the sun's twilight transition, noon includes polar skylight.
const vec3 nightCloud=vec3(.066,.094,.167);
vec3 cloudShade(float noon){
    return mix(vec3(.407,.318,.471),vec3(.517,.612,.732),noon);
}
vec3 cloudSun(float noon,float facing){
    return mix(mix(vec3(1.,.636,.518),vec3(1.,.893,.652),facing),
               vec3(1.,.995,.976),noon);
}
vec3 cloudScattering(vec3 shade,vec3 light,float lit,float shower,float exposed,float direct,float facing){
    vec3 source=mix(shade,light,clamp(lit,0.,1.));
    source=mix(source,vec3(.16,.207,.288),shower*(.8-.37*exposed));
    float rim=4.*shower*(1.-shower)*direct*exposed;
    return source+vec3(.29,.183,.087)*rim*(.4+.6*facing);
}
