#pragma once
#include "rabbit_mesh.hpp"

namespace skybox::critter::fauna {
constexpr Vec ivory{.943,.902,.818}, dark{.068,.052,.047};

// Each vane has a rounded leading side, a flatter outer edge and a raised
// shaft. Root and tip remain on the same articulated wing at any flap angle.
inline void feather(const Sculpt& s,Vec root,Vec tip,Vec normal,double width,
                    Vec base,Vec end,double bar) {
    Vec axis=unit(tip-root),across=unit(cross(normal,axis));
    Vec crest=cross(axis,across);
    constexpr double widths[]={0.,.75,1.,.963,.794,.41,0.};
    constexpr double lengths[]={0.,.23,.472,.714,.886,.972,1.};
    s.loft(8,5,[&](int i,double x,double y) {
        double t=lengths[i],r=width*widths[i];
        double ridge=1.-fabs(x);
        Vec p=dye(root,tip,t)+across*(x*r*(1.-.14*x))
             +crest*(r*(.103*y+.134*ridge)+.009*t*(1.-t));
        Vec color=dye(base,end,smooth(.35,.93,t));
        if (i==4) color=dye(color,ivory,bar);
        return Sample{p,color*(.814+.237*ridge+.035*x+.049*t),-2.25};
    },1.,1.);
}

inline void bird(const Sculpt& s,int kind,Vec coat,double t,double idle,bool distant,double flight,double speed,bool ground) {
    const bool song=kind==9, hawk=kind==10, gull=kind==11, macaw=kind==12;
    const Vec slate{.099,.126,.166}, blue{.066,.264,.593}, sun{.986,.709,.161};
    const Vec primary=macaw ? blue : gull ? slate : coat*.31+slate*.34;
    const Vec mantle=gull ? Vec{.513,.622,.703} : macaw ? coat : coat*.87;
    const bool red=macaw && coat.x>coat.z;
    const Vec belly=gull ? ivory : macaw ? (red ? coat*1.12 : sun) :
                    hawk ? Vec{.843,.718,.539} : dye(coat,ivory,.84);
    const Vec chin=song ? dye(coat,ivory,.56) : belly;
    const Vec bill=macaw ? (red ? ivory : Vec{.17,.15,.18}) : song ? slate : sun;
    const Vec feet=song || macaw ? Vec{.332,.248,.206} : Vec{.951,.558,.165};
    double spread=smooth(.01,.98,flight);
    double beat=idle*(hawk?15.:gull?20.:macaw?25.:51.);
    double coast=smooth(.14,.37,t)*(1.-smooth(.68,.87,t));
    double effort=1.-coast*(gull||hawk ? .98 : song ? .41 : .19);
    double flap=spread*(.16+.675*effort*sin(beat));
    double lift=(gull?.026:0.)+.0025*sin(idle*3.2)+.008*spread*effort*sin(beat-.91);
    // One alternating stride per two footfalls. Ease through the first
    // and last planted poses instead of shuffling on the branch.
    const double walk=ground && speed>0. ? smooth(0.,.13,t)*(1.-smooth(.86,1.,t)) : 0.;
    const double stride=t*6.2831853*(song?4.:2.);
    lift+=walk*(.005-.005*cos(2.*stride));
    const double pause=ground && !speed ? smooth(-.04,.58,sin(.98*idle)) : 0.;
    double peck=pause*smooth(.01,.98,cos(idle*(song?10.4:gull?6.2:7.3)));
    const auto first=s.mesh.vertices.size();
    double width=song?1.06:gull?.79:hawk?.94:1.;
    double headSize=macaw?1.11:song?1.015:hawk?.875:.78;
    double look=.39*(1.-spread)*tanh(3.*sin(2.08*idle))+.047*sin(3.72*idle);
    double nod=(1.-spread)*.009*sin(3.21*idle+1.7)+.005*walk*sin(2.*stride);
    look*=1.-.85*peck;
    Vec front{sin(look),0.,cos(look)},sideAxis{cos(look),0.,-sin(look)};
    const Vec up{0,1,0};
    // Two matching anatomical profiles keep the mantle, throat, breast,
    // nape and skull joined as the perched bird stretches into flight.
    constexpr Profile perch[]={
        {-.157,.082,-.157,.082,0.},{-.14,.099,-.139,.068,.023},
        {-.115,.112,-.117,.062,.031},{-.087,.13,-.094,.054,.043},
        {-.056,.148,-.066,.047,.052},{-.031,.159,-.034,.043,.058},
        {-.009,.166,.002,.042,.062},{.011,.17,.035,.046,.063},
        {.027,.175,.064,.056,.061},{.039,.185,.088,.073,.058},
        {.045,.202,.105,.096,.053},{.05,.22,.117,.124,.048},
        {.062,.235,.123,.148,.046},{.078,.244,.13,.163,.048},
        {.097,.247,.137,.171,.047},{.115,.245,.143,.179,.043},
        {.132,.237,.148,.185,.037},{.144,.226,.153,.189,.028},
        {.152,.217,.156,.194,.019},{.156,.21,.158,.198,.012},
        {.159,.204,.159,.204,0.}};
    constexpr Profile airborne[]={
        {-.168,.119,-.168,.119,0.},{-.148,.133,-.15,.103,.023},
        {-.116,.147,-.128,.09,.031},{-.089,.157,-.101,.077,.043},
        {-.054,.166,-.074,.066,.052},{-.021,.171,-.043,.058,.058},
        {.006,.174,-.009,.055,.062},{.033,.172,.029,.055,.063},
        {.056,.167,.059,.061,.061},{.078,.163,.084,.071,.058},
        {.093,.164,.103,.083,.053},{.104,.171,.12,.092,.048},
        {.118,.181,.136,.096,.046},{.135,.19,.149,.099,.048},
        {.152,.193,.163,.103,.047},{.17,.19,.178,.107,.043},
        {.187,.182,.19,.115,.037},{.198,.173,.2,.12,.028},
        {.206,.161,.208,.125,.019},{.21,.153,.212,.132,.012},
        {.213,.142,.213,.142,0.}};
    auto skin=[&](int k,double x,double y) {
        Vec p=dye(perch[k].at(x,y),airborne[k].at(x,y),spread);
        Vec pivot=dye({0,.199,.101},{0,.145,.155},spread);
        double neck=smooth(9.,14.,k);
        Vec q=(p-pivot)*headSize;
        p.x*=width;
        p=dye(p,pivot+sideAxis*q.x+front*q.z+up*(q.y+nod),neck);
        return p+up*lift;
    };
    s.loft(distant?8:24,distant?9:19,[&](int j,double x,double y) {
        int k=distant?2*j:j;
        Vec plumage=dye(belly,mantle,smooth(-.22,.33,y));
        if (hawk && y<.05 && k<12) {
            double bars=smooth(-.15,.63,cos(k*2.86+fabs(x)*5.));
            plumage=dye(plumage,coat,bars*.64);
        }
        if (song || macaw) plumage=dye(plumage,chin,.62*smooth(7.,12.,k)*smooth(.12,.72,-y));
        double face=smooth(10.,13.,k);
        Vec crown=gull ? ivory : hawk ? dye(coat,ivory,.175) : coat;
        Vec head=dye(chin,crown,smooth(-.72,-.23,y));
        if (macaw) {
            double patch=smooth(.52,.84,fabs(x))*(1.-smooth(.42,.67,y))*smooth(11.,14.,k);
            head=dye(head,ivory,patch);
        }
        double stripe=1.-smooth(.08,.349,fabs(y-.104-.032*(k-15)));
        if (song || hawk) {
            head=dye(head,primary,.97*stripe);
            head=dye(head,ivory,.53*(1.-smooth(.07,.24,fabs(y-.486))));
        }
        if (song) head=dye(head,ivory,.73*smooth(.12,.29,-y)*(1.-smooth(.31,.61,-y)));
        return Sample{skin(k,x,y),dye(plumage,head,face),-2.};
    },.861,1.312);

    Vec center{0.,.114+lift,0.};
    // Flattened rudder, with longer central streamers on the macaw.
    double extent=macaw?.301:gull?.116:.168;
    double tilt=mix(macaw?-.202:-.291,.077,spread)+.063*sin(beat-.9)*spread*effort;
    Vec root=center+Vec{0.,-.033*(1.-spread),-.099};
    if (distant) {
        s.oval(root,root+Vec{0.,extent*tilt,-extent},.044,.009,primary,6,3);
    } else for (int k=-4;k<=4;++k) {
        double offset=k*.25;
        double length=extent*(1.-fabs(offset)*(macaw?.52:hawk?.116:.042));
        const double fan=spread*(.73+.27*effort-.11*flap);
        Vec end=root+Vec{offset*mix(.028,hawk?.097:.057,fan),length*tilt-.008*fabs(offset),-length};
        Vec shade=gull ? ivory : macaw && fabs(offset)<.37 ? coat : dye(mantle,primary,.6);
        feather(s,root+Vec{.011*offset,0.,0.},end,up,mix(.012,.018,spread),
                shade,hawk ? primary : shade,hawk?.366:0.);
    }

    for (double side:{-1.,1.}) {
        // Roll the lifting surface onto the shoulder when folded. Its root
        // starts deep inside the trunk, and the wrist follows the elbow.
        double sweep=mix(1.57,gull?.08:hawk?.004:.107,spread),fold=-1.49*(1.-spread);
        Vec base=center+Vec{side*mix(.013,.004,spread),mix(.017,.001,spread),mix(.092,.009,spread)};
        Vec outward{side*cos(sweep),0.,-sin(sweep)};
        Vec edge{side*sin(sweep),0.,cos(sweep)};
        Vec bone=outward*cos(flap)+up*sin(flap);
        Vec normal=unit(cross(edge,bone))*side;
        Vec chord=edge*cos(fold)+normal*sin(fold);
        Vec upper=normal*cos(fold)-edge*sin(fold);
        double flex=spread*(.09+effort*.46*sin(beat-1.4));
        auto spine=[&](double f) {
            double tip=smooth(.38,1.,f);
            double backsweep=gull?.047*sin(f*4.73)-.067*tip : hawk?.022*sin(f*4.85):-.072*tip;
            return base+bone*(mix(.269,.482,spread)*f)+chord*mix(.058*f,backsweep,spread)
                   +normal*(spread*(.039*sin(f*3.55)+.148*tip*flex))+
                   Vec{side*(1.-spread)*width*(.052*sin(2.88*f+.236)),0.,0.};
        };
        constexpr double chords[]={0.,.069,.08,.085,.089,.088,.085,.08,.074,.065,.052,.03,0.};
        double breadth=mix(.547,hawk?1.086:gull?.72:.94,spread);
        s.loft(distant?6:16,distant?5:11,[&](int j,double x,double y){
            int i=distant?2*j:j;
            double f=i/12.,half=chords[i]*breadth,c=-side*x;
            double thickness=.165+.066*c+.17*(1.-spread)+.181*(1.-smooth(.04,.29,f));
            // The arm ends well inside the longest flight feathers.
            // Tuck the outer skin back at the wrist for a slotted tip.
            double tuck=distant?0.:spread*(hawk?.168:gull?.054:.093);
            Vec p=spine(f*(1.-tuck*smooth(.48,1.,f)))+chord*(half*c)+upper*(half*y*thickness);
            double band=f-.09*c;
            Vec color=dye(mantle,primary,smooth(gull?.62:.34,.926,band));
            if (macaw) color=dye(color,sun,smooth(.175,.35,band)*(1.-smooth(.382,.56,band)));
            if (song || hawk) {
                double bars=smooth(.35,.83,cos(34.*band))*(1.-smooth(.47,.71,band));
                color=dye(color,ivory,bars*(song?.66:.31));
            }
            if (y<0.) color=dye(color,belly,.41*(-y));
            return Sample{p,color*(.91+.112*c+.053*cos(17.*f)),-2.};
        },.694,1.155);
        if (!distant) {
            // Separate primary tips, tightly overlapped coverts and a
            // contrasting wing bar. The outer fingers spread as a hawk banks.
            for (int k=0;k<13;++k) {
                double q=k/12.;
                double a=.089+.603*q,b=.129+.891*q;
                const double outer=smooth(.48,.88,q);
                // The inner vanes overlap, while the fingers of a soaring
                // raptor spread apart. Gulls carry a sharper swept tip.
                double reach=hawk?.115-.166*smooth(.82,1.,q):gull?.088:.052;
                b+=outer*reach;
                double rake=.109*(1.-.33*q-.67*q*q*q)+(hawk?.043:0.)*sin(q*3.142);
                // Stowed primaries point down the back in overlapping
                // ranks. Fan them out along the trailing edge on takeoff.
                Vec start=spine(mix(.167+.32*q,a,spread))
                    +chord*mix(.059*(q-.5),-.009*breadth,spread)+upper*mix(.013,.006,spread);
                Vec tip=spine(mix(.594+.34*q,b,spread))
                    +chord*mix(.061*(q-.5),.004-rake*breadth,spread)+upper*mix(.014,.001,spread);
                tip=tip+upper*(outer*spread*(.012+.015*flex+.003*(k%2)))
                    +chord*(outer*spread*(hawk?.039:gull?-.011:.009)*(q-.82)*5.);
                Vec shade=dye(mantle,primary,smooth(gull?.54:.15,.84,q));
                Vec end=gull&&q<.67?ivory:dye(shade,primary,.78);
                if (macaw) shade=dye(sun,blue,smooth(.05,.72,q));
                feather(s,start,tip,upper,mix(.011,.027,spread)*(1.-.14*q-(hawk?.18:.06)*outer),
                        shade*(.94+.092*cos(k*2.57)),end,gull&&k>9?.92:hawk?.29:0.);
            }
            // A short, staggered rank of greater coverts sits over the
            // roots of the primaries, including when the wing folds.
            for (int k=0;k<8;++k) {
                double q=(k+.5)/8., f=.11+.594*q;
                double c=mix(.062*(q-.5),.05*breadth,spread);
                Vec start=spine(mix(.146+.217*q,f,spread))+chord*c+upper*.008;
                Vec tip=spine(mix(.41+.224*q,f+.124,spread))
                    +chord*mix(.061*(q-.5),-(.054+.009*sin(2.46*k))*breadth,spread)+upper*mix(.022,.009,spread);
                Vec shade=macaw ? dye(coat,sun,smooth(.09,.37,q)) : dye(mantle,primary,.22+.19*q);
                if (macaw) shade=dye(shade,blue,smooth(.55,.91,q));
                Vec end=dye(shade,primary,macaw?.28:.162);
                feather(s,start,tip,upper,mix(.0095,.0185,spread),shade,end,song?.63:gull?.35:.115);
            }
        }

        // A feathered thigh narrows into the hock and a scaly tarsus.
        Vec hip=center+Vec{side*.023,-.034,.014};
        Vec ankle=dye({side*.026,.008,-.006},center+Vec{.021*side,-.039,-.103},spread);
        ankle.z+=side*.039*walk*sin(stride);
        ankle.y+=.022*walk*std::max(0.,side*cos(stride));
        Vec knee=dye(hip,ankle,.56)+Vec{0.,.004,-.015};
        const Joint leg[]={{hip,0,0},{dye(hip,knee,.26),.013,.015},{dye(hip,knee,.68),.01,.012},
            {knee,.0054,.0057},{dye(knee,ankle,.36),.0039,.0039},
            {dye(knee,ankle,.85),.0037,.0037},{ankle,.0046,.0046},{ankle-up*.0046,0.,0.}};
        if (!distant || spread<.5) s.sweep(leg,{1,0,0},belly,feet,distant?4:8,0.);
        if (!distant) for (int toe=-1;toe<=2;toe++) {
            Vec nail=ankle+Vec{toe==2?0.:toe*.017,-.006,mix(toe==2?-.022:.038-.006*fabs(double(toe)),-.028,spread)};
            Vec bend=dye(ankle,nail,.67)+up*(hawk?.003:-.002);
            const Joint claw[]={{ankle,0,0},{dye(ankle,bend,.13),.003,.003},
                                {bend,.0023,.0023},{dye(bend,nail,.74),.0017,.0017},{nail,0,0}};
            s.sweep(claw,{1,0,0},feet,hawk?dark:feet,6,0.);
        }

        Vec at=skin(15,side*.995,.10);
        Vec iris=hawk ? sun : macaw ? ivory : gull ? Vec{.817,.583,.148} : Vec{.235,.147,.109};
        Vec rim=gull ? Vec{.653,.23,.064} : macaw ? slate : primary;
        double aperture=1.-.9*smooth(.996,.9998,cos(2.118*idle));
        eye(s,at,unit(sideAxis*side+front*(hawk?.51:.372)+up*.108),
            (song?.0096:hawk?.009:.0075)*headSize,rim,iris,.92,aperture,distant);
        if (macaw && !red && !distant) {
            // Fine rows of dark cheek feathers on blue-and-gold macaws.
            for (int row=0;row<3;++row) {
                auto cheek=[&](int j) {
                    double y=-.13-.102*row-.134*sin(j*.78);
                    return skin(13+j,side*sqrt(1.-y*y),y);
                };
                const Joint trace[]={{cheek(0),0,0},{cheek(1),.0012,.0011},
                    {cheek(2),.001,.001},{cheek(3),.0008,.0007},{cheek(4),0,0}};
                s.sweep(trace,up,slate,primary,4,0.);
            }
        }
    }
    // Split the mandibles at the gape. Keep the hooked tip and cere
    // continuous, with a deeper curved upper beak on the parrot.
    Vec hinge=skin(20,0.,0.)-front*.022;
    const bool hook=hawk||macaw;
    double length=gull?.082:macaw?.061:hawk?.056:.049;
    double broad=macaw?.023:hawk?.014:gull?.0098:.011;
    for (double upper:{-1.,1.}) {
        double reach=length*(upper>0.?1.:hook?.745:.947);
        s.loft(distant?6:12,distant?3:7,[&](int j,double x,double y) {
            int i=distant?j*2:j;
            constexpr double widths[]={0.,.892,1.,.925,.832,.676,.462,.238,0.};
            double k=i*.125,w=widths[i]*broad;
            double arc=hook && upper>0. ? broad*(.52*sin(k*3.63)-1.37*k*k*k) : -.004*k;
            double depth=y*upper>0. ? (upper>0.?1.:.63) : .08;
            Vec pigment=upper>0.?bill:bill*.72;
            if (hook) pigment=dye(pigment,slate,smooth(.46,.86,k));
            if (gull && upper<0.) pigment=dye(pigment,{.87,.202,.045},smooth(.55,.75,k));
            if (y*upper<-.28) pigment=dark;
            Vec p=hinge+sideAxis*(w*x)+up*(.001*upper+arc+y*w*depth)+front*(reach*k);
            return Sample{p,pigment,0.};
        });
    }
    if (peck>.001) {
        // Lower the breast and bill together, with a flexible transition
        // down the legs. Counterbalance with the tail and leave toes fixed.
        double neckAngle=peck*(gull?.851:hawk?.841:.884);
        double c=cos(.25*peck),b=sin(.25*peck),cn=cos(neckAngle),bn=sin(neckAngle);
        Vec hingeAt=(s.forward*.045+s.up*(.109+lift))*s.size;
        auto pitch=[&](Vec v,double cosine,double sine) {
            double z=dot(v,s.forward),h=dot(v,s.up);
            return v+s.forward*((cosine-1.)*z+sine*h)+s.up*((cosine-1.)*h-sine*z);
        };
        for(size_t i=first;i<s.mesh.vertices.size();++i) {
            auto& v=s.mesh.vertices[i];
            Vec p=Vec(v.pos)-s.origin;
            double weight=smooth(.018,.08,(dot(p,s.up)+std::max(0.,-dot(p,s.forward)-.04*s.size))/s.size);
            // Pivot at the base of the neck so the bill reaches the soil
            // before the breast. Blend across the shoulder.
            double neck=smooth(.048,.15,(dot(p,s.forward)+.42*(dot(p,s.up)-.114*s.size))/s.size);
            Vec q=dye(p,hingeAt+pitch(p-hingeAt,cn,bn),neck);
            Vec n=dye(v.normal,pitch(v.normal,cn,bn),neck);
            v.pos=s.origin+dye(q,pitch(q,c,b),weight);
            v.normal=unit(dye(n,pitch(n,c,b),weight));
        }
    }
}

inline void reptile(const Sculpt& s,bool snake,Vec coat,double idle,double speed,bool distant,double t) {
    double moving=smooth(.012,.37,speed)*smooth(0.,.19,t)*(1.-smooth(.8,1.,t));
    double phase=idle*(snake?6.3:15.4);
    double stillness=1.-moving;
    double alert=stillness*smooth(.55,.939,cos(idle*(snake?.87:1.13)+.6));
    double bask=stillness*smooth(.42,.92,cos(idle*1.13-2.55));
    double glance=alert*sin(idle*(snake?2.47:4.2));
    double tailFlick=stillness*smooth(.84,.984,cos(idle*1.72))*sin(idle*12.);
    double breath=stillness*sin(3.87*idle);
    auto path=[&](double u) {
        double sweep=u*(snake?14.:6.9)+phase;
        double still=snake ? .069*sin(u*13.76)+.01*cos(2.17*idle+u*3.8)*smooth(.6,1.,u)
                          : .046*cos(u*6.+1.15*idle)*(1.-smooth(.08,.71,u));
        double x=mix(still,(snake?.067:.029*(1.15-u))*sin(sweep),moving);
        double y=snake ? .023*smooth(-.04,.26,u)+.035*smooth(.81,1.,u)
                       : .038*smooth(-.04,.69,u)+.011*smooth(.86,1.,u);
        double z=snake ? 1.045*(u-.493) : .389*(u-.668);
        if (snake) {
            // Lift only the last part of the spine to sample the air.
            // Draw the neck back as it rises so the underside stays anchored.
            double neck=smooth(.706,1.,u);
            y+=.085*alert*neck;
            z-=.018*alert*neck;
            x+=.045*glance*smooth(.814,1.086,u)+.023*tailFlick*(1.-smooth(0.,.21,u));
        } else {
            // Bask with the belly low, then push up on planted forefeet.
            // The turn starts ahead of the shoulder so the toes stay put.
            y+=(.013*alert-.008*bask+.0017*breath)*smooth(.54,.934,u);
            x+=.012*glance*smooth(.86,1.066,u)+.021*tailFlick*(1.-smooth(0.,.32,u));
        }
        return Vec{x,y,z};
    };
    Vec stripe=coat*.325+Vec{.036,.027,.024};
    Vec gold=dye(coat,{.98,.781,.393},.674),cream=dye(gold,ivory,.59);
    int segments=snake ? (distant?18:84) : (distant?10:42);
    std::array<Vec,85> points{},axes{},tops{};
    for (int j=0;j<=segments;++j) points[j]=path(double(j)/segments);
    for (int j=0;j<=segments;++j) {
        Vec d=unit(points[std::min(j+1,segments)]-points[std::max(0,j-1)]);
        axes[j]=unit({d.z,0.,-d.x});
        tops[j]=cross(d,axes[j]);
    }
    Vec neck=points[segments],right=axes[segments],up=tops[segments],front=cross(right,up);
    // Continue the last spinal frame through the jaw. Flare the temporal
    // region behind the orbit, with a flatter upper skull and rounded snout.
    constexpr double skull[]={.015,.016,.018,.022,.026,.029,.031,.031,.029,.026,.024,.023,
                              .021,.019,.016,.011,0.};
    auto head=[&](int i,double x,double y) {
        double f=i/16.,w=skull[i]*(snake?1.:.95);
        double brow=smooth(.31,.51,f)*(1.-smooth(.64,.78,f));
        double h=w*(snake?.58:.747);
        double cheek=w*x*(1.-.076*y+.062*brow);
        double dome=h*y*(1.+.149*x*x)+.0055*brow-.005*f*f;
        if (!snake) dome-=.0028*(.5+.5*breath)*smooth(.18,.74,-y)*(1.-smooth(.27,.78,f));
        return neck+right*cheek+up*dome+front*((snake?.095:.08)*f);
    };
    int extension=distant?4:16;
    s.loft(distant?6:16,segments+extension-1,[&](int j,double x,double y) {
        if (j>segments) {
            int i=(j-segments)*(distant?4:1);
            double f=i/16.;
            double band=1.-smooth(.05,.285,fabs(y-.18*f));
            Vec pigment=dye(coat,stripe,band*(1.-smooth(.6,.83,f)));
            pigment=dye(pigment,gold,.78*(1.-smooth(.11,.28,fabs(y-.53))));
            pigment=dye(pigment,cream,smooth(.18,.62,-y));
            return Sample{head(i,x,y),pigment,-3.};
        }
        double u=double(j)/segments;
        double w=snake ? .026*(.056+.944*smooth(-.03,.29,u))-.011*smooth(.69,.993,u)
                       : .003+.029*smooth(.18,.671,u)-.017*smooth(.765,.994,u);
        if (!j) w=0.;
        // Round the flanks but flatten the contact patch of the belly.
        // The lizard's rib cage widens visibly with each breath.
        const double chest=smooth(.5,.67,u)*(1.-smooth(.77,.917,u));
        if (!snake) w*=1.+chest*(.12+.045*breath);
        double h=w*(snake?.84:.764);
        double saddle=cos(u*(snake?72.:51.)+fabs(x)*3.17);
        double bar=smooth(-.13,.59,saddle);
        Vec pigment=dye(coat,stripe,.83*bar);
        pigment=dye(pigment,gold,.66*(1.-smooth(.08,.45,fabs(saddle-.073))));
        if (snake) {
            double diamond=.66*cos(71.*u)+.34*cos(5.1*x);
            double back=smooth(-.012,.44,y);
            pigment=dye(pigment,stripe,.93*back*smooth(.08,.38,diamond));
            pigment=dye(pigment,cream,.68*back*(1.-smooth(.056,.337,fabs(diamond-.129))));
        } else {
            double line=smooth(.19,.84,u)*(1.-smooth(.85,1.,u));
            pigment=dye(pigment,gold,line*(1.-smooth(.05,.19,fabs(y-.424))));
            pigment=dye(pigment,stripe,line*smooth(.61,.93,cos(87.*u+4.*y)));
        }
        pigment=dye(pigment,cream,smooth(.25,.78,-y));
        double ridge=smooth(.54,.99,y)*(.057+(snake?.019:.117*chest));
        Vec p=points[j]+axes[j]*(w*x*(1.-.124*y))+tops[j]*(h*(y*(1.+.21*x*x)+ridge+.083*smooth(.79,1.,-y)));
        return Sample{p,pigment,-3.};
    },snake?.191:.252,snake?1.64:.977);

    for (double side:{-1.,1.}) {
        auto at=head(9,side*.967,.256);
        double blink=snake?1.:1.-.86*smooth(.987,.9998,cos(idle*1.84));
        eye(s,at,unit(right*side+up*.39+front*.319),snake?.0064:.0072,stripe,gold,snake?.267:.873,blink,distant);
        if (!distant) {
            Vec nose=head(14,side*.91,.414);
            // Arched supraocular scales frame the eye without blocking
            // a blink. A warm lip separates the dark mask from the cheek.
            const Joint brow[]={{head(5,side*.73,.62),0,0},
                {head(7,side*.84,.56),.0027,.0022},{head(9,side*.89,.53),.003,.0027},
                {head(11,side*.86,.48),.0021,.0016},{head(14,side*.78,.59),0,0}};
            s.sweep(brow,up,dye(coat,stripe,.25),gold,6,-3.,.025,.081);
            Vec normal=unit(right*side+front*.71+up*.48);
            s.oval(nose-normal*.001,nose+normal*.0012,.0016,.0018,stripe,6,2,0.);
            const Joint mouth[]={{head(6,side*.944,-.33),0,0},
                {head(8,side*.957,-.29),.0012,.0012},{head(11,side*.971,-.24),.001,.001},
                {head(14,side*.97,-.245),.0009,.0009},{head(16,0,0),0,0}};
            s.sweep(mouth,up,dark,stripe,6,0.);
        }
        if (snake) continue;
        for (int fore=0;fore<2;++fore) {
            double u=fore?.857:.587,step=(fore?side:-side)*moving;
            Vec hip=path(u)+axes[int(u*segments+.5)]*(.014*side);
            Vec knee=hip+Vec{side*.033,-.011,(fore?-.02:.019)+.013*sin(phase)*step};
            Vec palm=hip+Vec{side*.042,0.,.036*sin(phase)*step};
            palm.y=.005+.011*std::max(0.,cos(phase)*step);
            Vec out{side,0.,0.};
            const Joint leg[]={{hip,0,0},{dye(hip,knee,.228),.014,.014},
                {dye(hip,knee,.634),.012,.013},{knee,.009,.01,.84},
                {dye(knee,palm,.42)+out*.004,.0065,.008},
                {dye(knee,palm,.79),.005,.006,.91},{palm,.006,.005},{palm+out*.006,0,0}};
            s.sweep(leg,{0,1,0},coat,dye(coat,gold,.37),distant?4:12,-3.,.094,.201);
            if (distant) continue;
            for (int k=-2;k<=2;++k) {
                double angle=.61+.478*k;
                Vec bearing{side*sin(angle),0,cos(angle)};
                Vec toe=palm+bearing*(.027-.003*fabs(double(k)))+Vec{0,-.0037,0.};
                const Joint digit[]={{palm,0,0},{dye(palm,toe,.19),.0021,.0021},
                    {dye(palm,toe,.56)+Vec{0,.001,0},.0017,.0017},
                    {dye(palm,toe,.83),.0014,.0014},{toe,0.,0.}};
                s.sweep(digit,{0,1,0},dye(coat,gold,.37),stripe,4,0.);
            }
        }
    }
    if (snake && !distant) {
        double flick=smooth(.68,.92,sin(idle*3.43));
        if (flick>.002) {
            Vec root=head(16,0,0),tip=root+(up*(.008*cos(idle*36.))+front*.035)*flick;
            s.oval(root-front*.004,tip+front*.001,.0016,.0016,{.47,.083,.141},6,3,0.);
            for (double side:{-1.,1.})
                s.oval(tip-front*.001,tip+(right*(side*.006)+front*.016)*flick,
                       .00085,.00085,{.635,.137,.21},4,2,0.);
        }
    }
}
} // namespace skybox::critter::fauna

namespace skybox {
inline void drawFauna(Mesh& mesh,int kind,Vec foot,Vec forward,Vec up,Vec coat,
                      double t,double speed,double idle,bool distant,double size,double flight,bool ground=false) {
    const double span=kind==9?.36:kind==10?1.43:kind==11?1.21:kind==12?.97:1.;
    critter::Sculpt s{mesh,foot,unit(cross(forward,up)),up,forward,size*span};
    if (kind<9) critter::fauna::reptile(s,kind==7,coat,idle,speed,distant,t);
    else critter::fauna::bird(s,kind,coat,t,idle,distant,std::clamp(flight,0.,1.),speed,ground);
}
} // namespace skybox
