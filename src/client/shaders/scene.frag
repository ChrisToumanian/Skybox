#version 330 core
#include "vegetation.glsl"
uniform sampler2D leaves;
in vec3 pos,norm,mat,uv;
in vec3 erosion;
flat in vec4 coating;
out vec4 color;
uniform vec3 climate,weather,tileColor;
uniform float phase,radius,alpineAir,eyeHeight;
float snowCover=0.;
uniform int lampCount,flashlight,thirdPerson;
uniform vec3 cameraOffset,localFoot;
uniform vec3 front,rightDir,upDir;
uniform vec3 lampPos[8],lampRGB[8],lampDir[8];
uniform sampler2D cabinetTex;
uniform sampler2DArray screenFrames;
uniform int screenFrame;
uniform vec3 screenLight;
uniform vec3 eye,sun,lightX,lightY,center;
uniform vec3 gridOrigin,gridX,gridY,gridZ,hitPoint;
uniform float gridAlpha,cell,propAlpha;
uniform sampler2D grain,groundMap,rockMap;
uniform sampler2DShadow travelerMap,nearMap,farMap,oldNearMap,oldFarMap;
uniform vec3 previousSun,previousX,previousY,currentSun,currentX,currentY;
uniform float shadowMix;

float noise(vec2 p){
    vec2 i=floor(p),f=fract(p); f=f*f*(3.-2.*f);
    return textureLod(grain,(i+f+.5)/256.,0.).r;
}
float layer(vec2 p){
    const mat2 r=mat2(1.68,1.23,-1.23,1.68);
    return .54*noise(p)+.27*noise(r*p)+.13*noise(r*r*p)+.06*noise(r*r*r*p);
}
float pcf(sampler2DShadow atlas,vec3 c,float texel){
    vec2 d=vec2(.42,.84)*texel;
    return .25*(texture(atlas,c+vec3(d,0))+texture(atlas,c-vec3(d,0))
        +texture(atlas,c+vec3(d.y,-d.x,0))+texture(atlas,c-vec3(d.y,-d.x,0)));
}
float shadowAt(sampler2DShadow closeDepth,sampler2DShadow distantDepth,vec3 n,vec3 dir,vec3 x,vec3 y){
    vec3 v=pos-center;
    vec3 p=vec3(dot(v,x),dot(v,y),-dot(v,dir));
    float slope=1.-max(dot(n,dir),0.);
    float edge=max(abs(p.x),abs(p.y));
    vec3 bias=vec3(dot(n,x),dot(n,y),-dot(n,dir));
    float farLight=1.,closeLight=1.;
    if(edge>37.&&edge<588.){
        vec3 q=p+(.74*slope+.12)*bias-vec3(0.,0.,.22);
        farLight=pcf(distantDepth,.5+.5*q/vec3(590.,590.,1100.),1./3072.);
        farLight=mix(farLight,1.,smoothstep(510.,588.,edge));
    }
    if(edge<47.){
        vec3 q=p+(.094*slope+.018)*bias-vec3(0.,0.,.025);
        closeLight=pcf(closeDepth,.5+.5*q/vec3(48.,48.,1100.),1./2048.);
    }
    return mix(closeLight,farLight,smoothstep(37.,47.,edge));
}
float visibility(vec3 n){
    float next=shadowAt(nearMap,farMap,n,currentSun,currentX,currentY);
    if(shadowMix>=1.)return next;
    return mix(shadowAt(oldNearMap,oldFarMap,n,previousSun,previousX,previousY),next,shadowMix);
}
// Project across all three faces so detail keeps its scale on steep walls.
// Long cracks follow the local dip. Cross joints break up the sediment beds.
vec4 outcrop(inout vec3 n,vec3 p,float scale,float weight){
    vec3 axis=n*n;
    axis*=axis;
    axis/=max(.001,dot(axis,vec3(1.)));
    p*=scale;
    vec4 x=texture(rockMap,p.zy*vec2(1.,.77),-.63);
    vec4 y=texture(rockMap,p.xz,-.47);
    vec4 z=texture(rockMap,p.xy*vec2(1.,.77),-.63);
    vec3 bump=vec3(0.,x.g-.5,x.r-.5)*axis.x + vec3(y.r-.5,0.,y.g-.5)*axis.y +
              vec3(z.r-.5,z.g-.5,0.)*axis.z;
    n=normalize(n+weight*(bump-n*dot(n,bump)));
    return x*axis.x+y*axis.y+z*axis.z;
}
vec3 sandstone(inout vec3 n,float dist){
    vec2 st=pos.xz+pos.y*vec2(.29,.51);
    float rough=layer(st*.24),wav=layer(st*.049);
    float stone=smoothstep(.04,.434,1.-n.y+mat.z*.32+(rough-.55)*.22);
    vec3 bedNormal=normalize(norm);
    float steep=1.-clamp(.21*n.y+.79*bedNormal.y,0.,1.);
    float cold=radius>0. ? 1.-smoothstep(.302,.414,uv.y) : 0.;
    float cliff=smoothstep(.033,.32,steep+mat.z*.12);
    // Intersect two fields of nearly vertical joints. Displace the strata
    // only slightly across a fracture, keeping entire beds legible.
    vec2 wall=pos.xz+vec2(.041,-.07)*uv.x+vec2(wav,rough)*vec2(1.65,.65);
    float plates=noise(wall*.055);
    float flutes=noise(wall*.171+plates*1.38);
    float slots=noise(wall*.382+flutes*.42);
    float joint=abs(plates-.51+.17*(flutes-.5));
    float splitWidth=max(.017,fwidth(joint));
    float groove=(1.-smoothstep(.002,.016+splitWidth,joint))*(1.-smoothstep(.035,.24,splitWidth));
    groove*=smoothstep(.24,.7,flutes+.21*(slots-.5))*cliff;
    float flute=flutes-.5+.50*(slots-.5);
    float ledge=cliff*(.99+.51*rough);
    // Broad fluting remains visible from the valley. A second, offset
    // exposure breaks up the beds with finer weathering near the camera.
    vec3 rockPos=vec3(pos.x+.023*uv.x,uv.x,pos.z-.059*uv.x);
    // Use the undeformed position for mip filtering. Long steep faces
    // otherwise average away fracture highlights at grazing angles.
    vec4 facets=outcrop(n,rockPos,.0158,ledge*1.8);
    vec4 grain=outcrop(n,rockPos+vec3(16.,7.,12.),.058,ledge*1.23);
    float rib=clamp(1.48*(facets.b-.47)+.62*(grain.b-.47),-.6,.6);
    // Jagged flutes cross individual beds. Keep the angular highlights
    // on the sides of the channels even when the cliff is in shadow.
    float tooth=abs(flutes+.18*slots-.57);
    float reliefFace=smoothstep(.01,.26,tooth)-.48;
    float crag=clamp(.24*flute+.29*reliefFace+rib-.14*groove-.164*(facets.a-.17),-.63,.63);
    vec3 fracture=vec3(flute,0.,plates-.5);
    n=normalize(n+(fracture-n*dot(n,fracture))*ledge*.9);
    // Depositional beds have unequal thicknesses. Thin iron seams cross the
    // larger beds at a shallow angle and soften in the distance.
    float strike=pos.x*.022-pos.z*.014;
    float level=uv.x+3.5*noise(pos.xz*.006)+.65*wav+.32*rough+strike+1.75*plates+.46*flute;
    float band=level*.158+noise(vec2(level*.057,4.3))*.83;
    float id=floor(band),f=fract(band);
    float pigment=noise(vec2(id*17.43,22.1));
    float width=max(fwidth(band),.001);
    vec3 red=mix(vec3(.432,.164,.144),vec3(.942,.583,.378),smoothstep(.12,.84,pigment));
    red=mix(vec3(.648,.371,.282),red,.42);
    float chalk=smoothstep(.604,.88,noise(vec2(2.3,id*6.27)));
    red=mix(red,vec3(.986,.769,.568),chalk*.51);
    float relief=noise(vec2(level*1.34,4.+wav*.45));
    float lamina=noise(vec2(level*6.4+rough*1.4,2.+strike));
    float seam=1.-smoothstep(.013,.058+min(width,.05),min(f,1.-f));
    float crossBed=noise(vec2(level*2.7+pos.x*.29+pos.z*.1+wav,17.));
    float fracturing=layer(pos.xz*.166+rough*.068);
    float split=abs(fracturing-.435);
    float fissure=(1.-smoothstep(.001,.016+fwidth(fracturing),split))*smoothstep(.47,.72,wav)
        *(1.-smoothstep(.015,.065,fwidth(fracturing)))*(1.-smoothstep(15.,84.,dist));
    float iron=smoothstep(.45,.69,rough*.65+wav*.4);
    red*=mix(vec3(.95,1.,1.),vec3(1.,.78,.71),iron);
    red*=.81+.28*relief+.13*crossBed+.082*lamina-.22*seam-.41*fissure;
    // Pale silt lenses taper out between coarser iron-rich beds.
    float lens=noise(vec2(strike+level*.027,id*1.37));
    float margin=max(.013,min(.18,width));
    float silt=1.-smoothstep(.032,.061+margin,abs(f-.23-.16*lens)/(lens+.24));
    red=mix(red,vec3(.988,.797,.61),.52*silt*smoothstep(.34,.71,lens));
    // A projecting lip above a darker, recessed bedding plane.
    float bench=fract((uv.x+strike+2.1*wav+.34*fracturing)*.228);
    float definition=(1.-smoothstep(.05,.33,width))*smoothstep(.11,.58,1.-n.y);
    float lip=smoothstep(.24,.4,bench)*(1.-smoothstep(.4,.51,bench));
    float recess=smoothstep(.49,.58,bench)*(1.-smoothstep(.58,.69,bench));
    red*=.81+.34*fracturing+.15*(rough-.5)+definition*(.134*lip-.115*recess);
    red+=vec3(.193,.144,.081)*smoothstep(.72,.94,lamina)*(1.-smoothstep(25.,115.,dist));
    red=mix(red,vec3(.757,.407,.291),.7*smoothstep(.16,.86,width));
    vec3 sand=mix(vec3(.739,.495,.378),vec3(1.,.802,.644),smoothstep(.16,.84,wav+.26*mat.y));
    // Fine, pale silt and dark deposits trace the dry channel and its banks.
    float channel=mat.y+.18*(rough-.5)+.05*(noise(st*1.26)-.5);
    sand*=1.-.13*smoothstep(.34,.56,channel)*(1.-smoothstep(.57,.83,channel));
    sand=mix(sand,vec3(.972,.825,.666),.84*smoothstep(.58,.89,channel));
    sand+=.098*(rough-.5)+.055*(noise(st*2.6)-.5);
    vec2 wind=mat2(.78,-.626,.626,.78)*st;
    red=mix(red,vec3(.667,.367,.278),.57);
    red*=1.+(.19+.47*cliff)*crag-.16*groove;
    red*=vec3(.96,.987,1.066)*(1.-.114*cliff);
    red=mix(red,vec3(.594,.379,.313),.14*cliff);
    red=mix(red,sand,.22*erosion.y);
    vec3 albedo=mix(sand,red,stone);
    if(radius>0.){
        float green=smoothstep(.29,.565,uv.z+.18*(rough-.5))*(1.-smoothstep(.32,.68,1.-n.y));
        vec3 meadow=mix(vec3(.255,.459,.228),vec3(.797,.801,.358),smoothstep(.22,.78,wav));
        float litter=layer(st*2.18+rough*1.7);
        vec3 floorTint=mix(vec3(.11,.222,.166),vec3(.489,.522,.207),.79*wav+.57*(litter-.5));
        floorTint=mix(floorTint,vec3(.389,.274,.153),smoothstep(.49,.79,.56*rough+.44*wav+.25*(litter-.5)));
        meadow=mix(meadow,floorTint,smoothstep(.62,.95,uv.z));
        meadow*=(.797+.39*litter+.079*(texture(groundMap,st*.91).b-.5));
        albedo=mix(albedo,meadow*(.82+.35*rough),green);
        // Snow settles on benches and in lee gullies. Cut back to bedrock
        // along the exposed ribs. Use the shape of the ground before the
        // detail normal is applied, so the mask remains stable at a distance.
        float height=uv.x+9.*(wav-.5)+4.*(rough-.5);
        // Parallel cleavage in the rock leaves narrow snow ribbons down
        // couloirs. Vary their strike and break them at cross fractures.
        vec2 dip=pos.xz+vec2(.17,-.09)*uv.x+vec2(wav,rough)*vec2(2.9,.76);
        float riblets=noise(.68*dip+2.4*flutes)-.5;
        float blade=smoothstep(.37,.56,plates+.52*flute+.27*riblets)-.5;
        float reliefIce=cliff*(.46*blade+.71*riblets+.78*flute);
        float shelter=.13*erosion.x+.073*erosion.y-.61*crag-.25*reliefIce;
        float retention=(1.-steep)*.72+.28*n.y+shelter+.074*(rough-.5);
        float meltLine=42.+uv.y*169.;
        float high=smoothstep(meltLine,meltLine+72.,height);
        float snow=smoothstep(meltLine-13.,meltLine+28.,height)
                    *smoothstep(.75-.132*high,.85-.134*high,retention);
        snow=max(snow,smoothstep(277.,353.,height)*smoothstep(.483,.712,retention));
        snowCover=snow*cold;
        float striae=smoothstep(.26,.68,facets.b+.18*(grain.b-.51));
        vec3 slate=mix(vec3(.296,.304,.33),vec3(.472,.454,.437),wav);
        slate=mix(slate,mix(vec3(.17,.182,.199),vec3(.407,.391,.377),striae),.82*cliff);
        slate*=.89+.21*rough+(.25+.65*cliff)*crag-.22*groove+.51*reliefIce;
        vec3 powder=mix(vec3(.686,.747,.819),vec3(.883,.886,.879),smoothstep(.27,.86,1.-steep));
        powder*=.989+.021*rough+.05*crag*cliff;
        albedo=mix(albedo,mix(slate,powder,snow),cold);
        n=normalize(mix(n,bedNormal,.955*snowCover));
        vec3 beach=mix(vec3(.705,.55,.381),vec3(.996,.86,.646),.23+.52*wav+.28*rough);
        beach*=.74+.26*smoothstep(.13,.86,uv.x);
        albedo=mix(beach,albedo,smoothstep(.72,4.6,uv.x+rough*.69));
        if(uv.x<0.){
            float caustic=abs(layer(st*1.12+phase*.24)+layer(st*1.24-phase*.26)-1.);
            albedo+=.43*(1.-smoothstep(.004,.055,caustic))*exp(uv.x*.12);
        }
    }
    // Two scales hide the repeat. The packed slope moves the small
    // highlights across the chips with the sun. Mipmaps filter grazing angles.
    const mat2 turn=mat2(.60,.80,-.80,.60);
    vec4 coarse=texture(groundMap,st*.221,.22);
    vec4 fine=texture(groundMap,turn*st*.517,.36);
    vec2 grad=(coarse.xy-.5)+transpose(turn)*(fine.xy-.5)*.45;
    float soil=smoothstep(.22,.74,rough+.23*(wav-.5)+.1*mat.y);
    float strength=mix(.414,.917,soil)*(1.-smoothstep(13.,51.,dist));
    if(radius>0.){
        strength*=mix(.79,1.,smoothstep(.2,2.9,uv.x));
        strength*=1.08+.13*cold;
    }
    strength*=(1.-.91*snowCover)*(1.-cold*.78*cliff);
    vec3 bump=vec3(grad.x,dot(grad,vec2(.29,.51)),grad.y);
    n=normalize(n+(bump-n*dot(bump,n))*(strength*.64));
    // A few small wind-scoured patches in dry sand. Let the crests
    // become less distinct than the broad pigment at grazing angles.
    float sandCover=(1.-stone)*(1.-smoothstep(.29,.53,uv.z))*smoothstep(.11,1.4,uv.x);
    float drifts=smoothstep(.392,.668,.76*rough+.24*(1.-wav)+.23*(coarse.b-.5));
    float sweep=27.*wind.y+rough*12.+4.9*noise(wind*vec2(1.53,.74))+.61*coarse.b;
    float crest=mix(sin(sweep),sin(.83*sweep+wind.x*3.94),smoothstep(.22,.78,noise(wind*.915)));
    float rippleWeight=1.-smoothstep(.46,2.36,fwidth(sweep));
    albedo+=sandCover*drifts*rippleWeight*(.028*crest+.007*crest*crest);
    // Streaks of silt between pebbles and fine mica use filtered texels even
    // close up. The high frequencies disappear at grazing angles.
    vec4 fleck=texture(groundMap,turn*turn*st*1.18,.26);
    vec2 streak=wind*vec2(.086,.49)+vec2(rough*.04,wav*.18);
    float sediment=texture(groundMap,streak,.46).b-.5;
    float mineral=coarse.b-.5+.62*(fine.b-.5)+.36*(fleck.b-.5);
    float grit=coarse.a+.59*fine.a+.32*fleck.a;
    albedo+=strength*(.244*mineral*vec3(1.,.903,.787)+grit*vec3(.061,.054,.045)
                      +sediment*mix(vec3(.079,.102,.053),vec3(.21,.146,.082),sandCover));
    // Narrow sunlit lips alongside the eroded channels. A short cross
    // fracture can cut the lip, but it never crosses an exposed joint.
    float jointMask=smoothstep(.16,.72,steep);
    float trace=facets.b+.41*(grain.b-.5)+.062*(slots-.5);
    float ramp=trace-.44+.024*relief;
    float fineCracks=(1.-smoothstep(.008,.036+fwidth(trace)*.26,abs(ramp)))
        *(1.-smoothstep(.057,.29,fwidth(trace)))*smoothstep(.31,.59,rough);
    float cleft=clamp((facets.a-.15)*1.96+(grain.a-.14)+.32*groove,0.,1.);
    float highlight=clamp(.87*(facets.r-.5)+.49*(facets.g-.5)+.24*(grain.r-.5),-.25,.25);
    float veinLight=1.+cliff*(.32*crag-.11*groove)+jointMask*(highlight-.28*fineCracks-.42*cleft);
    veinLight+=cliff*.051*(noise(st*1.32)-.5);
    float carved=1.-.28*erosion.x*(.36+.64*cliff)-.263*erosion.z;
    albedo*=mix(veinLight*carved*(1.+.16*erosion.y),1.,snowCover*.87);
    albedo+=strength*(.19*mineral+.084*grit);
    return albedo*mix(.876+.168*rough+.087*noise(st*.96),.997+.014*(rough-.5),snowCover);
}
vec3 concrete(float dist){
    vec2 st=uv.xy*mat.z*.5;
    float mottling=layer(st*13.)-.5;
    float speckle=noise(st*185.);
    float pore=smoothstep(.78,.97,noise(st*71.)+.09*mottling);
    vec3 base=mix(vec3(.805,.79,.735),vec3(.50,.503,.51),mat.y);
    return base+(.119*mottling+.12*(speckle-.5)-pore*.29)*(1.-smoothstep(3.,12.,dist));
}
void shadeScene(){
    vec3 v=pos-eye;
    float d=length(v);
    vec3 ray=v/max(.0001,d);
    vec3 n=normalize(norm);
    vec3 face=normalize(cross(dFdx(pos),dFdy(pos)));
    if(dot(face,n)<0.)face=-face;

    if(mat.x>3.5&&mat.x<4.5){
        vec2 border=(1.-abs(uv.xy))/max(fwidth(uv.xy),vec2(.0001));
        float edge=1.-smoothstep(.28,1.7,min(border.x,border.y));
        color=vec4(mix(vec3(1.,.977,.87),coating.rgb,coating.a*.75),(.08+.58*edge)*gridAlpha);
        return;
    }
    vec3 albedo;
    vec3 emission=vec3(0.);
    bool diffuser=mat.x>=9.&&mat.x<10.&&mat.y>3.5;
    bool vegetation=mat.x>=10.;
    bool wood=(mat.x>=20.&&mat.x<22.)||(mat.x>=27.&&mat.x<30.);
    if(vegetation){
        float kind=floor(mat.x);
        albedo=vec3(fract(mat.x),mat.yz);
        if(kind>=27.&&kind<30.){
            vec2 p=uv.xy*vec2(8.,1.08);
            float fluting=layer(p+noise(p*.7)*.91);
            albedo*=.75+.42*fluting+.12*smoothstep(.5,.54,fluting);
            if(kind==29.){
                // Fibrous leaf bases leave diagonal seams below the rosettes.
                float fiber=noise(uv.xy*vec2(63.,3.8)+fluting*2.);
                float seam=fract(uv.y*13.+fluting*2.7+uv.x*5.+fiber*.26);
                float bark=noise(vec2(uv.x*46.,uv.y*6.)+fluting*1.8);
                albedo*=.71+.31*fluting+.39*bark-.29*(1.-smoothstep(.02,.078,abs(bark-.5)));
                float scale=smoothstep(.0,.36,seam)*(1.-smoothstep(.77,1.,seam));
                vec4 plates=texture(rockMap,uv.xy*vec2(.69,.32));
                albedo*=.73+.37*fiber+.126*scale+.62*(plates.b-.5)-.35*plates.a;
                n=normalize(n+vec3(plates.r-.5,plates.g-.5,plates.r-.5)*.51);
            }
            if(kind==28.){
                float scar=noise(uv.xy*vec2(9.5,25.)+fluting*.74);
                albedo*=1.-.69*smoothstep(.74,.85,scar);
            }
        }else if(wood){
            float bark=layer(uv.xy*vec2(27.,1.4));
            float fine=noise(uv.xy*vec2(85.,8.)+bark*3.);
            albedo*=.55+.7*bark+.26*fine;
            if(kind==21.){
                float ring=fract(uv.y*7.+.48*bark);
                albedo*=.71+.43*smoothstep(.0,.55,ring)+.21*smoothstep(.77,.97,ring);
            }else albedo*=.76+.32*smoothstep(.25,.47,bark);
        }else if(kind==25.||kind==26.){
            if(kind==26.){
                vec2 mask=texture(leaves,foliageUV(mat.x,uv.xy),-.48).rg;
                if(mask.x<.325)discard;
                albedo*=.58+.82*(mask.y/mask.x);
            }else{
                vec2 st=pos.xz+pos.y*vec2(.49,1.28)+.32*noise(pos.xy*4.);
                float mottling=layer(st*3.4+uv.y);
                float fleck=noise(st*vec2(12.,18.)+mottling*3.);
                albedo*=.76+.28*mottling+.168*smoothstep(.48,.55,mottling)+.131*(fleck-.49);
            }
            albedo+=vec3(.032,.019,.058)*(1.-smoothstep(-.3,.7,n.y));
        }else{
            if(kind<18.){
                vec2 mask=texture(leaves,foliageUV(mat.x,uv.xy),-.68).rg;
                if(mask.x<(kind==12.?.43:kind==16.?.195:.349))discard;
                albedo*=.445+.933*(mask.y/mask.x);
                if(kind==12.)albedo+=.095*(1.-smoothstep(.003,.021,abs(uv.x-.5)));
                if(kind==13.||kind==17.)albedo+=vec3(.055,.034,.009)*smoothstep(.45,1.,uv.y);
            }else if(kind==18.||kind==19.){
                float vein=abs(uv.x-.5);
                float ridge=1.-smoothstep(.005,.036,vein);
                float rim=smoothstep(.418,.497,vein);
                albedo*=.92+.17*noise(uv.xy*vec2(23.,2.))+.21*ridge;
                if(kind==18.)albedo+=vec3(.225,.153,.035)*rim;
            }
            if(kind==23.){
                // Paired areoles in staggered rows on the cactus skin.
                vec2 p=uv.xy*vec2(14.,6.);
                p.x+=.5*mod(floor(p.y),2.);
                float spot=length(fract(p)-.5);
                float close=1.-smoothstep(4.,14.,d);
                albedo+=.062*(noise(uv.xy*67.)-.5);
                albedo=mix(albedo,vec3(.289,.163,.084),close*(1.-smoothstep(.04,.105,spot)));
                albedo+=vec3(.28,.18,.084)*close*(1.-smoothstep(.01,.046,spot));
            }
            if(dot(n,ray)>0.)n=-n;
            if(kind==13.||kind==16.||kind==17.||kind==24.){
                n=normalize(vec3(n.x*.51,.97+.26*n.y,n.z*.51));
                albedo*=.86+.14*smoothstep(.08,.75,uv.y);
            }else n=normalize(n+vec3(0.,.49,0.));
        }
    }else if(mat.x<.5){
        n=normalize(mix(n,face,.032+.431*smoothstep(.03,.45,1.-n.y)));
        albedo=sandstone(n,d)*(1.+mat.x);
    }else if(mat.x<1.5){
        vec3 rock=mix(vec3(.467,.259,.198),vec3(.9,.665,.495),mat.z);
        vec3 slate=mix(vec3(.29,.327,.349),vec3(.606,.563,.485),mat.z);
        albedo=mix(rock,slate,smoothstep(.29,.55,mat.y));
        if(uv.x>0.) {
            float retention=smoothstep(.19,.62,n.y+.17*(noise(pos.xz*4.)-.5));
            snowCover=uv.x*retention;
            albedo=mix(albedo,vec3(.812,.822,.848),snowCover);
        }
        vec2 st=pos.xz+pos.y*vec2(.51,.84);
        float grit=layer(st*3.3);
        float bed=noise(vec2((pos.y+dot(pos.xz,vec2(.21,.13)))*9.+.81*grit,mat.z*31.));
        albedo*=.88+.19*grit+.095*smoothstep(.48,.53,bed);
        vec4 chip=outcrop(n,pos,.51,.48);
        float seam=abs(noise(st*1.95+grit*.62)-.51);
        float crack=1.-smoothstep(.004,.019+fwidth(seam),seam);
        albedo*=.91+.24*grit+.39*(chip.b-.5)-.31*crack;
        albedo+=.063*smoothstep(.81,.87,bed)-.068*chip.a;
    }else if(mat.x<2.5){
        n=normalize(vec3(n.x*.64,.64+abs(n.y),n.z*.64));
        albedo=mix(vec3(.224,.36,.318),vec3(.725,.63,.347),mat.y)*mat.z;
    }else{
        if(mat.x>4.5){
            albedo=vec3(fract(mat.x),mat.yz);
            if(mat.x>=6.&&mat.x<7.){
                float brushed=noise(uv.xy*vec2(76.,380.));
                float patina=layer(uv.xy*vec2(15.,23.));
                albedo*=.895+.12*brushed+.105*patina;
                if(uv.y>.18&&uv.y<.455){
                    float rib=cos(uv.x*75.398);
                    albedo*=.946+.075*rib;
                }
            }
            if(mat.x>=7.&&mat.x<8.){
                float edge=abs(uv.y-.774)*11.9;
                float flute=.93+.058*cos(uv.x*150.796);
                float pane=pow(abs(dot(n,ray)),3.);
                float reflectance=pow(1.-abs(dot(n,ray)),3.);
                flute*=.79+.23*pane+.08*reflectance;
                albedo=mix(albedo,vec3(1.,.974,.901),.69*(1.-edge*edge));
                float core=pow(max(0.,1.-edge*edge),5.)*.29;
                color=vec4(albedo*flute*(1.-.32*pow(edge,4.))+core*vec3(1.,.954,.79)+.08*reflectance,1.);
                return;
            }
            if(mat.x>=9.){
                // 0 trim, 1 glass, 2 controls, 3 wooden case, 4 diffuse molded table
                if(mat.y>3.5){
                    albedo=vec3(.95,.47,.23);
                }else if(mat.y>.5 && mat.y<1.5){
                    vec3 picture=texture(screenFrames,vec3(uv.xy,float(screenFrame))).rgb;
                    float scan=.5+.5*cos(uv.y*6.28318*168.);
                    picture*=1.-.055*scan*(1.-smoothstep(.002,.006,fwidth(uv.y)));
                    float rim=pow(1.-abs(dot(ray,n)),3.);
                    vec3 glass=vec3(.12,.18,.25)*(.12+rim+.27*smoothstep(.36,.79,reflect(ray,n).y));
                    color=vec4(picture*(.91+.16*mat.z)+glass,1.);
                    return;
                }else{
                    vec3 pigment=texture(cabinetTex,uv.xy).rgb;
                    bool casing=mat.y>2.5;
                    bool dial=mat.y>1.5 && !casing;
                    if(casing){
                        float grainLine=smoothstep(.01,.24,pigment.r-pigment.b);
                        vec3 oak=vec3(.35,.17,.083)+pigment*vec3(1.18,1.08,.9);
                        albedo=mix(vec3(.105,.10,.118)+pigment*.81,oak,grainLine);
                    }else if(dial){
                        albedo=vec3(.28,.234,.187)+pigment*vec3(.88,.8,.68);
                    }else {
                        albedo=vec3(.079,.075,.089)+pigment*1.16;
                        // Recessed speaker grille below the two selector dials.
                        if (uv.z>0.) {
                            vec2 dots=uv.xy*vec2(236.,205.);
                            dots.x+=.5*mod(floor(dots.y),2.);
                            float hole=1.-smoothstep(.21,.32,length(fract(dots)-.5));
                            albedo*=1.-.67*hole*(1.-smoothstep(.26,.64,fwidth(dots.y)));
                        }
                    }
                    if(!casing) emission=screenLight*mat.z*.115;
                }
            }else if(mat.x>=8.){
                // Gold slip, a scalloped shoulder and a wash of cream under
                // the lip. The pattern follows the vessel as it is rotated.
                float y=uv.y;
                float theta=atan(uv.z,uv.x+.000001);
                float wheel=noise(vec2(y*77.,uv.x*3.));
                float w=max(.001,min(.032,fwidth(y)));
                vec3 cream=vec3(.979,.917,.748);
                vec3 gold=vec3(.988,.696,.266);
                albedo*=.72+.38*smoothstep(-.37,.148,y)+.087*wheel;
                albedo=mix(albedo,cream,smoothstep(.22-w,.22+w,y));
                float arc=.035+.040*cos(14.*theta);
                float scallop=1.-smoothstep(.004,.009+w,abs(y-arc));
                float lozenge=abs(y-.046)+.078*(1.+cos(14.*theta));
                float dotMark=1.-smoothstep(.011,.018+w,lozenge);
                float detail=1.-smoothstep(.012,.045,w);
                albedo=mix(albedo,cream,detail*max(scallop,dotMark));
                float line=min(abs(y-.119),abs(y+.077));
                float trim=1.-smoothstep(.004,.009+w,line);
                trim=max(trim,1.-smoothstep(.009,.014+w,abs(y+.446)));
                trim=max(trim,smoothstep(.45-w,.45+w,y));
                albedo=mix(albedo,gold,trim);
                float slip=layer(uv.xz*18.+y*3.);
                float pits=noise(vec2(theta*38.,y*236.));
                float turn=sin(y*323.+slip*.92);
                albedo*=(.954+.081*slip+.017*turn+.031*wheel)*
                    (1.-.19*detail*smoothstep(.86,.93,pits));
                // Lip shadows and a dark, recessed interior.
                if(y>.025&&y<.49&&length(uv.xz)<.18&&dot(n,ray)>0.)
                    albedo*=.57;
                albedo*=1.-.19*(1.-smoothstep(.0,.017,abs(y-.424)));
                albedo*=.87+.13*smoothstep(-.486,-.36,y);
                n=normalize(n+vec3(0.,.022*turn*detail,0.));
            }
            if(dot(n,ray)>0.)n=-n;
        }else if(mat.y<1.5)albedo=concrete(d);
        else if(mat.y<3.5){
            vec2 p=uv.xy*mat.z;
            float vein=layer(p*vec2(1.1,9.)+layer(p*3.));
            albedo=mix(vec3(.712,.559,.407),vec3(.992,.919,.778),vein);
            albedo-=.18*smoothstep(.75,.917,noise(p*vec2(71.,145.)));
            if(mat.y>2.5)albedo*=vec3(.68,.715,.737);
        }else if(mat.y>9.5){
            vec2 tile=(uv.xy+.9999)*2.;
            vec2 seam=abs(fract(tile+.5)-.5);
            float border=smoothstep(.011,.026+fwidth(tile.x),min(seam.x,seam.y));
            float glint=pow(max(0.,dot(reflect(ray,n),sun)),22.);
            vec3 tint=mat.y<10.5?tileColor:vec3(.18,.47,.495);
            tint*=.93+.07*noise(floor(tile)*9.7);
            albedo=mix(vec3(.57,.58,.61),tint*(.91+.10*noise(floor(tile)*7.))+
                    .084*layer(tile*4.)+.4*glint,border);
        }else{
            vec2 st=uv.xy*.5+.5;
            float plank=floor(st.x*6.);
            vec2 board=vec2(fract(st.x*6.),st.y);
            float seed=noise(vec2(plank,43.));
            float knot=length((board-vec2(.23+.47*seed,seed))*vec2(1.3,5.));
            float bend=.073*noise(vec2(st.y*3.,plank))*2.+.115*exp(-3.*knot);
            float fiber=board.x+bend+.017*noise(st*vec2(8.,12.));
            float ring=sin(fiber*58.+3.*noise(vec2(fiber*5.,plank)))*.045;
            float grainLine=layer(vec2(18.*fiber+seed*21.,st.y*4.));
            float joint=min(board.x,1.-board.x);
            float join=1.-smoothstep(.006,.034+fwidth(st.x),joint);
            vec3 stain=coating.a>0.?coating.rgb:vec3(.689,.434,.249);
            albedo=stain*(.7+.51*grainLine+.115*seed+ring-.16*exp(-9.*knot))*(1.-.51*join);
            if(mat.y>4.5&&coating.a==0.)albedo*=vec3(.51,.474,.419);
        }
    }

    if(coating.a>0.&&!(mat.x>2.5&&mat.x<3.5&&mat.y>3.5&&mat.y<5.5))albedo=mix(albedo,coating.rgb*(.44+.83*dot(albedo,vec3(.28,.56,.16))),.91);
    float nl=dot(n,sun);
    float light=visibility(mat.x<.5 ? face : n);
    if(thirdPerson!=0 && sun.y>.01){
        vec3 q=pos-localFoot-vec3(0.,.94,0.);
        vec3 p=vec3(dot(q,lightX),dot(q,lightY),-dot(q,sun));
        if(max(abs(p.x),abs(p.y))<1.22 && p.z>-.23 && p.z<26. && (mat.x<4.5 || mat.x>=6.)){
            vec3 at=.5+.5*(p-vec3(0.,0.,.035))/vec3(1.24,1.24,1100.);
            float shade=pcf(travelerMap,at,(1.2+.92*p.z)/384.);
            light*=mix(1.,shade,.83*(1.-smoothstep(15.,26.,p.z)));
        }
    }
    float wrap=smoothstep(-.08,.48,nl);
    float shade=clamp(.55+.45*n.y,0.,1.);
    vec3 ambient=mix(vec3(.218,.164,.223),vec3(.409,.409,.514),shade);
    vec3 diffuse=vec3(.935,.677,.414)*(.354*wrap+.654*max(nl,0.));
    vec3 rgb=ambient*albedo+vec3(.048,.035,.086)*shade+diffuse*albedo*light;
    vec3 midday=vec3(.058,.075,.109)*shade+albedo*(vec3(.43,.51,.61)*shade+vec3(.7,.65,.525)*light*max(nl,0.));
    // The blue sky stays bright on open, sun-facing plains at dusk.
    // Modulate the fill with surface orientation and shadow.
    float skyFill=max(0.,.62*n.y+.38*dot(n,sun));
    rgb+=skyFill*(1.-.61*light)*vec3(.136,.152,.148)*albedo;
    rgb=mix(rgb,midday,climate.y);
    rgb=mix(albedo*vec3(.16,.234,.35)*(.54+.46*shade)+.012,rgb,climate.x);
    if(mat.x<.5 && radius>0. && uv.y<.39 && uv.x>27.){
        float skylight=smoothstep(27.,115.,uv.x)*(1.-smoothstep(.302,.414,uv.y));
        float rim=smoothstep(.38,.94,n.y)*smoothstep(.56,.85,albedo.b);
        float bounce=.56+.44*dot(n,normalize(vec3(-.65,.66,.38)));
        rgb+=climate.x*skylight*albedo*(vec3(.127,.215,.287)*bounce+vec3(.12,.12,.134)*rim)*(1.-.84*climate.y);
    }
    if(snowCover>0.) {
        // Blue skylight on the shaded side and warmer diffuse sun on snow.
        float direct=(.28*smoothstep(-.06,.34,nl)+.72*max(nl,0.))*light;
        vec3 fill=mix(vec3(.186,.247,.344),vec3(.382,.473,.597),shade);
        vec3 warm=mix(vec3(.837,.574,.381),vec3(.64,.535,.42),climate.y);
        float dust=(noise(uv.x*vec2(9.,-3.)+pos.xz*127.)-.5)*(1.-smoothstep(1.6,6.,d));
        vec3 snowLight=albedo*(fill+warm*direct)+.026*dust;
        snowLight=mix(albedo*vec3(.165,.228,.338),snowLight,climate.x);
        rgb=mix(rgb,snowLight,snowCover*.92);
    }
    // Material coordinates move with the cut of the garment. Filter
    // small details by distance to keep distant players steady in motion.
    if(mat.x>=5.&&mat.x<6.) {
        float nap=pow(1.-clamp(dot(n,-ray),0.,1.),2.7);
        float edge=nap*smoothstep(-.42,.55,nl)*light;
        float sunlit=light*max(0.,nl);
        float glint=max(0.,dot(n,normalize(sun-ray)));
        vec3 tint=vec3(1.,.859,.661);
        vec3 finish=.14*albedo*(1.-.66*light)+vec3(.032,.045,.062)*nap*shade;
        float detail=1.-smoothstep(2.,9.,d);
        vec2 p=uv.xy;
        if (uv.z>4.5) {
            float fibers=noise(p*vec2(373.,14.))-.5;
            rgb*=1.+.26*detail*fibers;
            finish+=tint*(.155+.18*detail*fibers)*pow(glint,28.)*light+.23*tint*edge;
        } else if (uv.z>3.5) {
            finish+=vec3(.138,.077,.049)*albedo*(1.-sunlit)+.065*tint*pow(glint,23.)*light;
        } else if (uv.z>.5) {
            float wear=layer(p*vec2(58.,39.))-.5;
            float fiber=noise(p*183.)-.5;
            float leather=step(2.5,uv.z);
            float pants=step(1.5,uv.z)*(1.-leather);
            rgb*=1.+(.106*wear+.113*fiber)*detail;
            finish+=tint*edge*(.21-.073*leather);
            finish+=tint*(.081+.045*leather-.036*pants)*pow(glint,mix(14.,32.,leather))*light;
            finish+=vec3(.034,.026,.016)*nap*(.36+.64*sunlit);
        }
        rgb+=climate.x*finish;
    }
    if(vegetation&&!wood){
        // Thin leaves transmit warm light, particularly along a sunlit edge.
        float facingSun=pow(max(.0,dot(ray,sun)),4.);
        float back=max(0.,-dot(n,sun));
        rgb+=albedo*vec3(1.16,1.04,.66)*climate.x*
            (.089+.123*max(0.,sun.y)+light*(.19*back+.29*facingSun));
        if(mat.x>=25.&&mat.x<27.){
            rgb+=climate.x*(1.-light)*(.148*albedo+vec3(.034,.023,.046));
        }
        if(mat.x>=19.&&mat.x<20.)rgb+=vec3(.012,.104,.061)*climate.x*uv.y;
    }
    if(wood)rgb+=climate.x*(.113*albedo+vec3(.027,.015,.019))*(1.-light*.56);
    if(mat.x>=6.&&mat.x<7.){
        vec3 reflection=reflect(ray,n);
        float highlight=pow(max(0.,dot(reflection,sun)),39.);
        rgb+=climate.x*(vec3(.097,.127,.132)*smoothstep(-.12,.45,reflection.y)
            +.51*highlight*light+.12*albedo);
    }
    if((mat.x>=8.&&mat.x<10.)||(mat.x>2.5&&mat.x<3.5&&mat.y>9.5)){
        vec3 r=reflect(ray,n);
        float grazing=pow(1.-clamp(-dot(n,ray),0.,1.),3.);
        float specular=pow(max(0.,dot(sun,r)),65.)*light;
        rgb+=climate.x*(.14*albedo+.62*specular+vec3(.48,.69,.83)*(.084+.263*grazing)*smoothstep(-.32,.79,r.y));
    }
    if(diffuser && mat.z>.5){
        // Pigment and light travel through the same continuous shell. Use
        // object-space thickness cues so no UV seam or bulb is visible.
        float height=clamp(.5+uv.y*1.20,0.,1.);
        float core=1.-smoothstep(.12,.39,length(uv.xz));
        float inside=core*smoothstep(.33,.74,height)*(1.-.84*smoothstep(.77,.98,height));
        float rim=pow(1.-clamp(abs(dot(n,ray)),0.,1.),2.);
        float facing=dot(n,normalize(vec3(.72,.40,.6)));
        vec3 apricot=vec3(.977,.553,.265)
            +vec3(.047,.088,.054)*(height*.65+facing*.35)
            +vec3(.065,.144,.085)*inside-vec3(.058,.097,.045)*rim;
        if(coating.a>.5) apricot=mix(apricot,coating.rgb*.86+vec3(.12),.82);
        rgb=apricot*(1.-.17*climate.x)+rgb*(.045+.18*climate.x);
    }
    if(d<20.){
        for(int i=0;i<lampCount;++i){
            vec3 delta=lampPos[i]-pos;
            float d2=dot(delta,delta);
            if(d2>10.)continue;
            vec3 l=delta*inversesqrt(max(.00001,d2));
            float intensity=(1.-smoothstep(3.,10.,d2))/(.52+d2*1.21);
            intensity*=(1.-.82*climate.x)*(1.-smoothstep(14.,20.,d));
            float highlight=pow(max(0.,dot(l,reflect(ray,n))),28.);
            vec3 tint=lampRGB[i];
            if(diffuser && mat.z>.5) intensity*=.065;
            if(dot(lampDir[i],lampDir[i])>.5){
                float forward=dot(-l,lampDir[i]);
                tint*=3.3*smoothstep(-.42,.49,forward);
            }
            rgb+=tint*intensity*(albedo*(.14+max(0.,dot(n,l)))+.162*highlight);
        }
    }
    // The reflector projects a tight warm core through a colder spill.
    // Offset the lens to the right of the eye, converging at about 6 m.
    if(thirdPerson!=0){
        vec3 feet=pos-localFoot;
        rgb*=1.-.38*exp(-9.*dot(feet.xz,feet.xz)-16.*feet.y*feet.y);
    }
    if(flashlight!=0 && length(v+cameraOffset)<38.){
        vec3 offset=.145*rightDir-.144*upDir;
        vec3 delta=v+cameraOffset-offset-front*.08;
        float z=dot(delta,front);
        if(z>.025){
            vec3 beam=delta+offset*(z/6.);
            vec2 p=vec2(dot(beam,rightDir),dot(beam,upDir))/(.48*z+.036);
            float r=length(p);
            float a=atan(p.y,p.x+.00001);
            float ripple=noise(p*15.)-.5;
            float rim=r*(1.+.003*sin(7.*a)+.005*ripple);
            float hot=(1.-smoothstep(.092,.255,r))*.84+.18*exp(-31.*r*r);
            float corona=.22*exp(-6.8*r*r)+.058*exp(-480.*(r-.245)*(r-.245));
            float spill=(.162+.022*cos(19.*rim)+.015*ripple)*(1.-smoothstep(.865,.982,rim));
            float lip=.064*exp(-1440.*(rim-.888)*(rim-.888))+.035*exp(-3200.*(rim-.952)*(rim-.952));
            vec3 profile=vec3(1.,.961,.862)*hot+vec3(1.,.814,.564)*corona+
                vec3(.82,.905,1.)*spill+vec3(.99,.841,.582)*lip;
            vec3 l=-normalize(delta);
            float range=length(delta);
            float lightFalloff=3.5*(1.-smoothstep(27.,38.,range))/(1.+.039*range*range);
            float gloss=pow(max(0.,dot(reflect(ray,n),l)),32.);
            rgb+=profile*lightFalloff*(albedo*(.16+.84*max(0.,dot(n,l)))+.035*gloss);
        }
    }
    rgb+=emission;
    float facing=clamp(dot(ray,sun),0.,1.);
    vec3 air=mix(vec3(.687,.515,.625),vec3(1.,.657,.394),pow(facing,4.));
    air=mix(air,vec3(.77,.856,.94),climate.y);
    air=mix(vec3(.097,.139,.225),air,climate.x);
    // A valley often sits in much more haze than the adjoining ridges.
    // Integrate a low mist layer at three points on the view ray. Anchor
    // its wisps to the landscape, not to screen coordinates.
    float fog=1.-exp(-d*(.000875-.00023*smoothstep(12.,176.,pos.y)));
    if(alpineAir>.001 && d>60.) {
        float farHeight=eyeHeight+pos.y-eye.y+.5*dot(v.xz,v.xz)/max(1.,radius);
        float bank=0.;
        vec2 drift=phase*vec2(.00157,-.00059);
        for(int k=0;k<3;k++) {
            float a=.18+.32*float(k);
            vec2 p=eye.xz+a*v.xz;
            float local=mix(eyeHeight,farHeight,a);
            vec2 f=p*vec2(.00235,.0031)+drift;
            float wisps=noise(f)*.68+noise(f*2.26+drift)*.32;
            float band=(local-83.-126.*wisps)/39.;
            bank+=exp(-band*band)*smoothstep(.29,.66,wisps);
        }
        vec3 polar=mix(vec3(.518,.461,.55),vec3(.579,.698,.82),climate.y);
        polar+=vec3(.204,.184,.137)*pow(facing,3.);
        polar=mix(vec3(.073,.111,.18),polar,climate.x);
        float heightHaze=1.-exp(-d*(.000642+.00022*bank));
        float w=alpineAir*smoothstep(60.,360.,d);
        fog=mix(fog,heightHaze,w);
        air=mix(air,polar,w*(1.-smoothstep(2000.,3650.,d)));
        vec3 mist=mix(polar,vec3(.848,.872,.915),.47*climate.x);
        rgb=mix(rgb,mist,min(.46,.235*bank)*w*climate.x);
    }
    rgb=mix(rgb,air,fog);
    rgb+=climate.x*vec3(.24,.142,.067)*pow(facing,10.)*(.05+.95*smoothstep(9.,400.,d));
    rgb+=climate.x*vec3(.21,.136,.073)*pow(facing,115.)*smoothstep(7.,190.,d);
    rgb=mix(rgb,air,smoothstep(2200.,3600.,d));

    rgb+=.006*(texture(grain,gl_FragCoord.xy/256.).r-.5);

    // Restrict the projected grid to the actual surface under the cursor.
    // A radial falloff and a separate temporal envelope avoid any terrain overlay
    // when the user just equips the tool or points into the sky.
    if(!vegetation&&gridAlpha>.001&&(mat.x<.5||mat.x>2.5)){
        vec3 offset=(pos-gridOrigin)/cell;
        vec3 q=vec3(dot(offset,gridX),dot(offset,gridY),dot(offset,gridZ));
        vec3 line=abs(fract(q)-.5)/max(fwidth(q),vec3(.0001));
        if(mat.x<.5)line.y=100.;
        else {
            vec3 axis=abs(vec3(dot(n,gridX),dot(n,gridY),dot(n,gridZ)));
            line+=100.*step(vec3(.77),axis);
        }
        float thin=1.-smoothstep(.15,1.12,min(line.x,min(line.y,line.z)));
        float radius=length(pos-hitPoint)/cell;
        float fade=1.-smoothstep(.35,2.8,radius);
        rgb=mix(rgb,vec3(1.),thin*fade*gridAlpha*.64);
    }
    color=vec4(rgb,1.);
}
void main(){
    shadeScene();
    if(propAlpha!=0.){
        float edge=pow(1.-abs(dot(normalize(norm),normalize(pos-eye))),3.);
        vec3 tint=propAlpha<0. ? vec3(1.,.24,.12) : vec3(.68,.98,.96);
        color.rgb=mix(color.rgb,tint,(propAlpha<0. ? .47 : .11)+.29*edge);
        color.a=abs(propAlpha);
    }
}
