// The ocean and the seeded river network share a zero-height waterline.
// Vary the reach of wash on each bank, never the level of the water.
float shoreFilm=0.;
void shoreDeposits(inout vec3 soil,inout vec3 beach,inout float wet,inout float coast,
                   float steep,float marsh,float rough,float litter){
    float h=uv.x;
    float shelf=(1.-snowCover)*(1.-smoothstep(.065,.37,steep))*smoothstep(-.85,.02,h);
    if(shelf<=0. || h>=18.) return;

    // Exposed tongues of sand alternate with dark sheltered inlets.
    // Measure both fields on the planet, across terrain chart changes.
    vec3 p=worldOrigin+worldX*pos.x+worldY*pos.y+worldZ*pos.z;
    float cove=strata(.013*p+cloudSeed*71.);
    float shoal=strata(.081*p+1.8*cove);
    float shelter=smoothstep(.23,.74,.59*cove+.41*shoal+.13*erosion.x);
    float silt=max(max(marsh,river),shelter*.67);
    float runup=.39+.62*(1.-shelter)+.29*shoal;
    float level=h+.29*(rough-.5)+.15*(litter-.5);
    float swash=1.-smoothstep(.03,runup,level);
    wet=mix(wet,swash,shelf);
    shoreFilm=shelf*swash*smoothstep(-.03,.09,h)*(.41+.52*shoal);

    float sand=(1.-silt)*smoothstep(.38,.76,uv.y);
    float reach=1.-smoothstep(.13,1.53+1.63*sand,level);
    coast=mix(coast,reach*(1.-snowCover),shelf);
    beach=mix(beach,vec3(.963,.861,.687),.59*shelf*sand);
    beach=mix(beach,vec3(.208,.193,.151),.46*shelf*silt);

    // Broken pockets of washed-up litter and pale shell grit collect at
    // the dry edge. Use existing filtered chips for the finest fragments.
    float wrack=smoothstep(.36,.77,shoal+.41*(rough-.5))*(1.-swash);
    vec3 debris=mix(vec3(.179,.121,.075),vec3(.928,.849,.681),
                    (1.-silt)*smoothstep(.44,.76,litter));
    beach=mix(beach,debris,.49*shelf*wrack);

    // Beyond the immediate wash, pale gaps in island grass give way to
    // cooler patches of rooted sediment on the humid side of an inlet.
    float warm=smoothstep(.66,.81,uv.y)*smoothstep(.35,.55,uv.z);
    float backshore=warm*shelf*(1.-smoothstep(1.8,18.,h));
    vec3 matting=mix(vec3(.744,.625,.374),vec3(.128,.219,.111),shelter);
    soil=mix(soil,matting,backshore*(.14+.34*wrack+.13*marsh));
}

vec3 rainSky(vec3 r);
float shoreGlaze(inout vec3 rgb,vec3 n,vec3 ray,float light,float canopy,float rain){
    // A thin film fills the pores. It follows the smooth bed beneath the
    // grain and shares the sky, sun shadow and lamps with the rain pass.
    vec3 bed=normalize(mix(n,normalize(norm),.76));
    vec3 r=reflect(ray,bed);
    float film=shoreFilm*(1.-.72*rain);
    float rim=pow(1.-clamp(-dot(ray,bed),0.,1.),4.);
    float sky=film*(.035+.38*rim)*(1.-.77*canopy)*smoothstep(-.09,.17,r.y);
    rgb=mix(rgb,mix(vec3(.051,.073,.116),rainSky(r),climate.x),sky);
    float glint=pow(max(0.,dot(r,sun)),78.);
    rgb+=vec3(.52,.388,.196)*film*glint*light*climate.x;
    return film;
}
