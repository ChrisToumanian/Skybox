// One RGBA albedo/height layer and one tangent normal layer per scan.
// Divisors of the 256 m floating-origin period keep all taps world locked.
struct SoilSample {
    vec3 pigment;
    vec2 slope;
    float height;
};
SoilSample soilMix(SoilSample a,SoilSample b,float blend) {
    float t=clamp(blend+(b.height-a.height)*1.45*blend*(1.-blend)*4.,0.,1.);
    return SoilSample(mix(a.pigment,b.pigment,t),mix(a.slope,b.slope,t),mix(a.height,b.height,t));
}
SoilSample groundLayer(int layerIndex,mat2 tile,vec2 at,vec2 dx,vec2 dy,vec2 shift) {
    vec2 p=tile*at;
    vec2 u=tile*dx*.85,v=tile*dy*.85;
    float level=float(layerIndex*2+1);
    // Mean elevation of each scan. A centred offset keeps transitions
    // between adjacent deposits from dragging the surface sideways.
    const float datum[6]=float[6](.372,.443,.49,.62,.498,.56);
    if(dot(shift,shift)>1.e-10) {
        float z=textureGrad(mossMap,vec3(p,level),u,v).a-datum[layerIndex];
        p+=tile*shift*z;
    }
    vec4 c=textureGrad(mossMap,vec3(p,level),u,v);
    vec2 g=textureGrad(mossMap,vec3(p,level+1.),u,v).xy*2.-1.;
    float h=c.a-datum[layerIndex];
    vec2 slope=transpose(tile)*g/length(tile[0]);
    return SoilSample(c.rgb,slope,h);
}
float scanSurface(inout vec3 base,inout vec3 n,vec3 ray,vec3 dx,vec3 dy,
                  float dist,vec3 deposit,float sand,inout float shadow) {
    float pixel=max(length(dx),length(dy));
    float amount=(1.-smoothstep(13.,36.,dist))*(1.-smoothstep(.016,.079,pixel));
    amount*=radius>0. ? smoothstep(-.14,.10,uv.x) : 1.;
    if(amount<.005) return 0.;
    vec3 bed=normalize(norm);
    mat3 axes=mat3(worldX,worldY,worldZ);
    vec3 p=groundOrigin+axes*pos;
    dx=axes*dx; dy=axes*dy;
    vec3 axis=axes*bed;
    vec3 w=smoothstep(vec3(.44),vec3(.9),abs(axis));
    w*=w; w/=dot(w,vec3(1.));
    float facing=max(.0,-dot(ray,bed));
    vec3 shift=axes*(-ray-facing*bed)*(.029/max(.34,facing))*
               (1.-smoothstep(4.,10.,dist))*smoothstep(.16,.47,facing);
    float snow=smoothstep(.18,.87,snowCover);
    float turf=smoothstep(.12,.75,deposit.z)*(1.-sand);
    float rock=max(smoothstep(.14,.42,1.-bed.y),smoothstep(.35,.82,mat.z));
    float dry=max(sand,1.-smoothstep(.22,.39,uv.z))*(1.-rock);
    float damp=smoothstep(.39,.64,uv.z);
    vec3 pigment=vec3(0.),slope=vec3(0.);
    float height=0.;
    const mat2 sod=mat2(61.,22.,-22.,61.)/256.;
    const mat2 soil=mat2(-36.,83.,-83.,-36.)/256.;
    const mat2 flakes=mat2(113.,-63.,63.,113.)/256.;
    for(int i=0;i<3;++i) {
        if(w.z>.001) {
            vec2 q=p.xy;
            // Wrap continuously when the chart crosses the 256 m seam.
            // Two broad oblique wave fields warp the cells before the
            // small-scale breakup, keeping repeated details off a grid.
            const float radiansPerMetre=6.28318530718/256.;
            vec2 winds=sin(mat2(31.,-18.,17.,35.)*q*radiansPerMetre);
            vec2 warped=q+.53*winds;
            float field=noise(warped);
            float mosaic=.56*field+.29*noise(warped.yx*2.)+.15*noise(q*7.);
            q+=.41*winds+.22*vec2(field,noise(warped.yx+19.));
            float green=turf*smoothstep(.20,.53,mosaic+.05*damp);
            float stony=max(rock,(1.-turf)*smoothstep(.36,.68,mosaic));
            float duff=green*damp*smoothstep(.58,.81,mosaic);
            SoilSample m=SoilSample(vec3(0.),vec2(0.),0.);
            if(snow<.999) {
                if(green<.999 && dry<.999 && stony<.999)
                    m=groundLayer(1,soil,q,dx.xy,dy.xy,shift.xy);
                if(stony>.001 && green<.999 && dry<.999) {
                    SoilSample shale=groundLayer(3,sod,q,dx.xy,dy.xy,shift.xy);
                    m=soilMix(m,shale,stony);
                }
                if(dry>.001 && green<.999) {
                    SoilSample grains=groundLayer(4,flakes,q,dx.xy,dy.xy,shift.xy);
                    SoilSample fan=groundLayer(4,soil,q+18.3,dx.xy,dy.xy,shift.xy);
                    grains=soilMix(grains,fan,smoothstep(.19,.79,mosaic));
                    m=soilMix(m,grains,dry);
                }
                if(green>.001) {
                    SoilSample moss=groundLayer(0,sod,q,dx.xy,dy.xy,shift.xy);
                    m=soilMix(m,moss,green);
                    if(duff>.001) {
                        SoilSample leaves=groundLayer(2,flakes,q,dx.xy,dy.xy,shift.xy);
                        leaves.pigment*=1.52;
                        m=soilMix(m,leaves,duff);
                    }
                }
            }
            if(snow>.001) {
                SoilSample ice=groundLayer(5,soil,q,dx.xy,dy.xy,shift.xy);
                SoilSample powder=groundLayer(5,sod,q-7.6,dx.xy,dy.xy,shift.xy);
                ice=soilMix(ice,powder,smoothstep(.22,.83,mosaic));
                // Keep isolated depressions soft in compacted powder.
                ice.pigment=max(ice.pigment,vec3(.57));
                m=soilMix(m,ice,snow);
            }
            pigment+=w.z*m.pigment;
            height+=w.z*m.height;
            slope.xy+=w.z*m.slope;
        }
        w=w.yzx; p=p.yzx; dx=dx.yzx; dy=dy.yzx; shift=shift.yzx; slope=slope.yzx;
    }
    vec3 normalDelta=transpose(axes)*slope;
    normalDelta-=bed*dot(bed,normalDelta);
    float relief=amount*(1.-.68*sand)*(1.-.57*snow);
    n=normalize(mix(n,bed,relief*.66)+normalDelta*relief*.89);
    // Keep the biome's large-scale value and the colour differences
    // between individual grains, wet soil, straw and fragments of leaves.
    vec3 mean=mix(vec3(.56,.505,.39),vec3(.55,.52,.35),turf);
    mean=mix(mean,vec3(.604,.451,.322),dry);
    mean=mix(mean,vec3(.65),snow);
    vec3 ratio=clamp((pigment-mean)*2.25+1.,vec3(.21),vec3(1.88));
    vec3 filtered=base*ratio;
    filtered=mix(filtered,pigment*vec3(.83,.766,.72),(.23+.08*turf)*(1.-snow)*(1.-sand));
    filtered*=1.+clamp(height*.96,-.29,.21);
    base=mix(base,filtered,amount*(1.-.52*sand)*(1.-.68*snow));
    shadow=relief*.32*smoothstep(.02,.23,-height);
    return amount;
}
