// Original explorer portrait. Build the fixed surfaces once in head space.
// Profiles, lid landmarks and lip contours below are authored in millimetres.
struct HeadProfile {
    bool male;
    struct Section {
        double level, width, front, rear, temple, bridge, bridgeWidth;
    };
    // Adapted proportions from orthographic studies of Blender Studio's
    // CC0 female base meshes. The jaw, eye sockets and nasal tip are modeled
    // as one continuous field. Height zero is just above the pupils.
    static constexpr Section contours[] = {
        {-101,.25,70.4,-69.9,70.15, 0, 8},
        { -99, 13,82.8, -46,   64,  0, 8},
        { -96, 21,89.3, -20,   53,  0, 8},
        { -92, 28,91.7,   4,   40,  0, 8},
        { -86, 35,92.5,  25,   31,  0, 8},
        { -78,43.1,92.9, 45,   23,  0, 8},
        { -73,47.6,93.6, 55,   20,  0, 8},
        { -69,50.7,94.4, 62,   18,  0, 8},
        { -65,53.6,95.5, 68,   16,  0, 8},
        { -61,56.1,96.6, 72,   14,  0, 8},
        { -57,58.4,97.3, 76,   13,  0, 8},
        { -53,60.5,97.1, 79,   12,  0, 8},
        { -49,62.5,96.6, 81,   11, .4, 7},
        { -46,63.9,96.1, 83,   10,2.7, 6},
        { -43,65.1,95.6, 84,    9,7.3,6.6},
        { -40,66.3,95.1, 86,    9,12.9,8.8},
        { -37,67.6,94.6, 87,    9,16.3,10.3},
        { -34,68.8,94.3, 89,    9,17.3,10.6},
        { -31, 70,94.2,  91,    9,16.8,10.4},
        { -27, 71,94.1,  93,    9,15.3,10.4},
        { -22, 72,94.1,  94,    8,14.4,9.7},
        { -17, 73,93.8,  96,    7,11.6,9.2},
        { -12, 73,93.4,  97,    6, 9.0,9.1},
        {  -7, 73,93.4,  98,    6, 6.9,9.2},
        {  -2, 73,93.7,  99,    6, 5.2,9.6},
        {   4, 73,94.7, 100,    5, 3.6,10},
        {  10, 74,96.1, 101,    4, 2.1,11},
        {  17, 75,97.2, 101,    3, .75,12},
        {  25, 75,97.6, 102,    1,   0,12},
        {  39, 76,96.4, 101,    0,   0,12},
        {  56, 75,92.6,  99,   -2,   0,12},
        {  73, 70,84.3,  91,   -4,   0,12},
        {  87, 61,70.7,  80,   -4,   0,12},
        {  99, 46,52.4,  62,   -5,   0,12},
        { 108, 26,29.5,  38,   -5,   0,12},
        { 112, .3,-4.7, 5.3,   -5,   0,12}
    };
    static constexpr int last=int(std::size(contours))-1;
    static double bell(double x) { return exp(-x*x); }
    Section section(double h) const {
        int i=1;
        while(i<last && contours[i].level<h) ++i;
        auto& a=contours[i-1];
        auto& b=contours[i];
        auto& left=contours[std::max(0,i-2)];
        auto& right=contours[std::min(last,i+1)];
        double span=b.level-a.level;
        double t=std::clamp((h-a.level)/span,0.,1.);
        auto cubic=[&](double Section::*prop) {
            double m=(b.*prop-left.*prop)*span/(b.level-left.level);
            double n=(right.*prop-a.*prop)*span/(right.level-a.level);
            return mix(a.*prop,b.*prop,t*t*(3.-2.*t))+
                   t*(1.-t)*(m*(1.-t)-n*t);
        };
        Section s{h,cubic(&Section::width),cubic(&Section::front),
                  cubic(&Section::rear),cubic(&Section::temple),
                  cubic(&Section::bridge),cubic(&Section::bridgeWidth)};
        if (male) {
            // Carry the jaw angle down below the mouth. Project the chin
            // and the bridge while keeping the same eye and hat anchors.
            double jaw=smooth(-101.,-86.,h)*(1.-smooth(-78.,-19.,h));
            s.width+=1.8*smooth(-101.,-89.,h)*(1.-smooth(12.,81.,h))+4.1*jaw;
            s.front+=2.9*bell((h+87.)/18.)+.78*bell((h+53.)/25.);
            s.rear+=7.*jaw;
            s.bridge*=.86+.21*bell((h+35.)/12.);
            s.bridgeWidth*=.95+.08*bell((h+34.)/9.);
        } else {
            // Taper below the cheekbones, keeping the chin small in front
            // view. Recede at the labiomental fold and lift the nasal tip.
            s.width*=1.-.111*bell((h+80.)/34.);
            s.front-=3.1*bell((h+76.)/13.)+1.9*bell((h+8.)/16.);
            s.bridge*=.69+.292*bell((h+35.)/10.);
            s.bridgeWidth*=.84+.18*bell((h+34.)/7.);
        }
        return s;
    }
};

struct Portrait {
    Mesh mesh;
    // At the feathered brow edge one sample contains both skin and hair.
    struct Brow { size_t index; double weight; };
    std::vector<Brow> brows;
};
constexpr Vec browDye{.292,.177,.125};
// Scale the aperture, lashes and iris together around the same eye centre.
constexpr double femaleEyeScale=.91;

Portrait sculptPortrait(bool detailed,bool shut,bool male) {
    const HeadProfile skull{male};
    using Section=HeadProfile::Section;
    auto section=[&](double h){ return skull.section(h); };
    auto bell=HeadProfile::bell;
    auto blend=[](Vec a,Vec b,double t) { return a+(b-a)*t; };
    auto relief=[&](const Section& s,double px) {
        double a=fabs(px), h=s.level;
        double socket=bell((a-31.8)/20.6)*bell((h+4.6-.09*(a-31))/13.1);
        // A full high cheekbone rolls gently into the jaw behind the mouth.
        double cheek=bell((a-45)/25)*bell((h+24-.24*(a-40))/21.1);
        // Carry the ridge of the brow into the bridge and turn the outside
        // corner down into the temple. Keep the lower cheeks and mouth soft.
        double brow=bell((a-31)/22)*bell((h-11-.16*(a-31))/9.5);
        double orbit=bell((a-46)/10.7)*bell((h+9-.32*(a-44))/12.7);
        double root=bell(a/8.8)*bell((h-6)/12.);
        double nose=s.bridge*bell(a/s.bridgeWidth);
        // Rounded alar wings wrap into the cheek. A shallow notch creates
        // the side of the nostril before it joins the septum below.
        nose+=5.12*bell((a-11.54)/5.02)*bell((h+39.13-.13*(a-11))/5.68);
        nose-=1.29*bell((a-8.4)/3.25)*bell((h+42.47-.21*(a-8))/2.59);
        nose+=.71*bell(a/6.8)*bell((h+35.8)/5.31);
        double philtrum=(.61*bell((a-4.1)/3.45)-.26*bell(a/2.8))*bell((h+50.5)/6.1);
        double jaw=1.53*bell((a-36)/20)*bell((h+76)/23);
        double fold=bell((a-17+.44*(h+46))/5.3)*bell((h+49)/11.2);
        double temple=bell((a-64)/9.7)*bell((h-6)/19);
        double chin=1.29*bell(a/15)*bell((h+85)/7.8)-.71*bell(a/12)*bell((h+71)/4.4);
        if (male)
            return nose+3.72*cheek+3.69*brow+1.34*orbit+.84*root-5.25*socket+philtrum+
                   1.21*chin-.56*jaw-.44*fold-1.96*temple;
        double bulb=bell((h+35.)/5.)*bell(a/6.1);
        double wing=bell((h+39.)/6.)*bell((a-13.)/5.);
        return nose+.71*bulb-1.59*wing+3.82*cheek+2.02*brow+1.62*orbit-4.68*socket+
               .8*philtrum+chin-.68*jaw-.18*fold-1.48*temple;
    };
    // The lower face has a tighter arc than the brow. Use the same arc
    // for all the inlaid details so the lips wrap around in profile.
    auto facialPlane=[&](const Section& s,double x,double z) {
        double arc=.29-.088*bell((s.level+35)/24.);
        if (male) arc+=.039*bell((s.level+63.)/38.);
        double taper=1.-smooth(.72,1.,fabs(x));
        return s.temple+(s.front-s.temple)*(1.+arc*x*x)*z+taper*relief(s,x*s.width);
    };
    auto front=[&](double px,double h) {
        Section s=section(h);
        double a=px/s.width;
        return facialPlane(s,a,sqrt(std::max(0.,1.-a*a)));
    };

    Portrait portrait;
    auto& mesh=portrait.mesh;
    struct SamplePoint { Vec pos, color; };
    // Use a shared indexed lattice for each surface. The character's
    // front is -Z in world space, so reverse the winding on transfer.
    auto patch=[&](int cols,int rows,int sign,auto point,int material=4,bool eyelid=false,bool lip=false) {
        auto first=uint32_t(mesh.vertices.size());
        int pitch=cols+1;
        for (int j=0;j<=rows;++j)
            for (int i=0;i<=cols;++i) {
                double a=double(i)/cols, b=double(j)/rows;
                auto q=point(a,b);
                mesh.vertices.push_back({q.pos*.001,{},pigment(q.color),{a,b,double(material)}});
            }
        auto at=[&](int i,int j) { return Vec(mesh.vertices[first+j*pitch+i].pos); };
        for (int j=0;j<=rows;++j)
            for (int i=0;i<=cols;++i) {
                auto k=first+j*pitch+i;
                Vec across=at(std::min(i+1,cols),j)-at(std::max(0,i-1),j);
                Vec along=at(i,std::min(j+1,rows))-at(i,std::max(0,j-1));
                Vec n=unit(cross(across,along)*sign);
                if (first==0 && j>3 && j<rows-3) {
                    // Smooth the light across the broad planes of the cheeks.
                    // Keep the finer normals on the eyelids, nose and mouth.
                    Vec p=at(i,j);
                    double cheek=smooth(.019,.046,fabs(p.x))*smooth(.010,.023,-p.y)
                                 *(1.-smooth(.062,.087,-p.y));
                    int spread=detailed?4:2;
                    Vec tangent=at(i,j+spread)-at(i,j-spread);
                    n=unit(blend(n,unit(cross(across,tangent)*sign),.86*cheek));
                }
                if (eyelid || lip) {
                    // Match the underlying skin at the edge of each patch.
                    // The mouth has two outer edges and a central crease.
                    Vec p=at(i,j)*1000.;
                    Vec socket{front(p.x-.5,p.y)-front(p.x+.5,p.y),
                               front(p.x,p.y-.5)-front(p.x,p.y+.5),1.};
                    double t=double(j)/rows;
                    double edge=lip ? std::max(fabs(2.*t-1.),fabs(2.*i/cols-1.)) : t;
                    double weight=lip ? .23+.77*smooth(.33,.93,edge) : .21+.76*smooth(.045,.85,edge);
                    n=unit(blend(n,unit(socket),weight));
                }
                mesh.vertices[k].normal=n;
                if (i==cols || j==rows) continue;
                uint32_t next=k+1, above=k+pitch;
                if (sign<0) std::swap(next,above);
                mesh.indices.insert(mesh.indices.end(),{k,above,next,next,above,k+pitch+1});
            }
    };
    auto complexion=[&](double px,double h) {
        double k=fabs(px);
        double rim=bell((k-31)/19)*bell((h+1.5-.13*(k-31))/10.2);
        double nostril=bell((k-8)/5.7)*bell((h+42.5)/3.1);
        Vec tint=blend(explorerSkin,{.592,.415,.364},rim*.45);
        tint=blend(tint,{.489,.295,.229},nostril*.28);
        tint=blend(tint,{.988,.818,.715},.4*bell(k/4.6)*bell((h+34.7)/3.2));
        double trough=bell((h+16.-.011*(k-30)*(k-30))/4.6)*bell((k-25)/13);
        double hollow=bell((h+47.-.37*(k-49))/16.)*bell((k-48)/17.);
        double plane=bell((k-40.)/16.)*bell((h+19.-.31*(k-40.))/5.8);
        // A soft contact shadow follows the side part over the forehead.
        double fringe=male ? smooth(34.,62.,h+.12*k) : smooth(17.,46.,h-.16*px)*smooth(11.,42.,h);
        // Keep the lid and nose shading distinct from the cheek tint.
        double flush=bell((k-49.)/21.)*bell((h+26.-.32*(k-42.))/18.);
        double socket=bell((k-40.)/20.)*bell((h+5.-.15*(k-32.))/12.);
        double tip=bell(k/14.)*bell((h+39.)/7.);
        tint=blend(tint,{.963,.71,.586},.52);
        tint=blend(tint,{.987,.422,.435},(male?.215:.035)*flush+(male?.32:.12)*tip);
        const double lid=male ? .35 : mix(.11,.56,smooth(-18.,-6.,h));
        tint=blend(tint,{.706,.245,.236},lid*socket+.34*nostril);
        tint=blend(tint,{.997,.84,.789},.46*bell(k/4.6)*bell((h+33.)/3.9));
        tint=tint*(1.-.073*bell(k/10.)*bell((h+44.)/2.9));
        tint=tint*(1.-.038*trough-.043*hollow-.125*fringe+.015*plane);
        return tint*(1.+.021*bell((k-37)/16)*bell((h+21.)/7.)+
            .017*bell(k/4.)*bell((h+23)/11.)-.053*bell((k-13)/5)*bell((h+31)/15)-
            .052*bell(k/13.)*bell((h+69.8)/3.6));
    };
    constexpr int last=HeadProfile::last;
    const auto& contours=HeadProfile::contours;
    patch(detailed?126:32,detailed?2*last:last,1,[&](double a,double b) {
        double q=b*last;
        int lo=std::min(last-1,int(q));
        auto s=section(mix(contours[lo].level,contours[lo+1].level,q-lo));
        double t=2*a-1, angle=t*(.51+.49*t*t)*tau*.5;
        double dx=sin(angle), dz=cos(angle);
        double px=dx*s.width, h=s.level;
        double pz=dz>0 ? facialPlane(s,dx,dz) : s.temple+(s.rear+s.temple)*dz;
        Vec tint=complexion(px,h);
        double underJaw=smooth(68.,96.,-h)*(1.-smooth(41.,84.,pz));
        // Round under the chin into the neck instead of ending in a flat
        // plane. Keep the jaw in the same diffuse shadow as the throat.
        h+=smooth(57.,101.,-h)*((male?.4:2.7)+9.*(1.-smooth(4.,79.,pz)));
        tint=tint*(.78+.22*smooth(-.08,.9,dz));
        tint=blend(tint*(1.-.157*smooth(86.,102.,-h)),explorerSkin*.782,underJaw);
        return SamplePoint{{px,h,pz},tint};
    });
    // Small sun freckles on the bridge and cheekbones. A ring of untinted
    // samples inside the parent triangle keeps each stain round, even on
    // long thin faces above the nose. All samples lie in the same plane.
    if (detailed) {
        auto stop=mesh.indices.size();
        for (size_t i=0;i<stop;i+=3) {
            uint32_t seed=hash32(uint32_t(i)+711);
            if (seed%51!=0) continue;
            auto a=mesh.indices[i], b=mesh.indices[i+1], c=mesh.indices[i+2];
            Vertex v=mesh.vertices[a], w=mesh.vertices[b], z=mesh.vertices[c];
            v.pos=(Vec(v.pos)+Vec(w.pos)+Vec(z.pos))/3.;
            double cheek=fabs(v.pos.x);
            if (v.pos.z<.065 || cheek>.056 || v.pos.y>-.016 ||
                v.pos.y<-.026-.01*bell((cheek-.039)/.013)) continue;
            v.normal=unit(Vec(v.normal)+Vec(w.normal)+Vec(z.normal));
            Vec dye=(Vec(v.material)+Vec(w.material)+Vec(z.material))/3.;
            v.material=blend(dye,pigment({.563,.353,.206}),.054+.067*(seed%29)/28.);
            auto k=uint32_t(mesh.vertices.size());
            mesh.vertices.push_back(v);
            uint32_t corners[]={a,b,c};
            double radius=.00085+.00042*(seed%17)/16.;
            for(int j=0;j<6;++j) {
                auto p=mesh.vertices[corners[j/2]], q=mesh.vertices[corners[((j+1)/2)%3]];
                Vec target=(Vec(p.pos)+Vec(q.pos))*.5;
                double t=std::min(.91,radius/(target-v.pos).length());
                Vertex ring=v;
                ring.pos=blend(v.pos,target,t);
                ring.normal=unit(blend(v.normal,(Vec(p.normal)+Vec(q.normal))*.5,t));
                ring.material=blend(dye,(Vec(p.material)+Vec(q.material))*.5,t);
                mesh.vertices.push_back(ring);
            }
            mesh.indices[i+2]=k+2;
            mesh.indices.insert(mesh.indices.end(),{b,c,k+4,c,a,k+6});
            for(uint32_t j=0;j<6;++j) {
                auto p=k+1+j, q=k+1+(j+1)%6;
                mesh.indices.insert(mesh.indices.end(),{k,p,q,corners[((j+1)/2)%3],q,p});
            }
        }
    }
    for (int side : {-1,1}) {
        auto local=[&](double px,double y,double rise,Vec tint) {
            return SamplePoint{{px*side,y,front(px*side,y)+rise},tint};
        };
        // The same eyelid curves cut out the cornea, shape the wet rims
        // and anchor the lashes. Their ends meet at the tear ducts, leaving
        // no floating discs when the head turns or the traveler blinks.
        auto eye=[&](double a,double b) {
            // Densely space the ends of the iris aperture to round both
            // canthi. Pass the same perimeter through every lid patch.
            double wave=std::max(.0003,sin(a*tau*.5)), u=.5-.5*cos(a*tau*.5);
            double px=33.55+(male?33.2:35.8*femaleEyeScale)*(u-.5);
            double shape=wave*(.72+.28*wave);
            double mid=-8.07+4.93*u+.22*side-.68*bell((u-.07)/.113);
            double top=(8.88-2.03*u+.15*side)*shape;
            double base=(-4.06-2.76*u)*shape;
            if (male) {
                mid=-6.6+3.37*u+.19*side-.6*bell((u-.093)/.124);
                top=(6.77-1.39*u+.12*side)*shape;
                base=(-3.92-1.91*u)*shape;
            }
            double h=mid+(shut ? shape*((male?-3.84:-4.62)+.014*b) : mix(base,top,b));
            if (!male) h=mix(-4.27,h,femaleEyeScale);
            double dx=px-33.55, dy=h+4.33-.31*side;
            double globe=(male?93.08:91.65)-.299*dx-.025*dx*dx-.023*dy*dy;
            double z=std::max(front(px*side,h)+.41,globe);
            double white=.74+.26*smooth(.0,.72,shape);
            Vec dye=blend({.84,.424,.377},{.995,.953,.929},smooth(.13,.56,shape));
            dye=dye*(white-.36*smooth(.54,.98,b)-.075*bell(b/.128));
            return SamplePoint{{px*side,h,z},dye};
        };
        patch(detailed?28:12,detailed?10:4,side,eye,7);
        for(bool upper:{false,true}) {
            patch(detailed?28:12,detailed?16:6,upper?side:-side,[&](double a,double b) {
                auto rim=eye(a,upper?1.:0.).pos;
                double shape=sin(a*tau*.5);
                double falloff=smooth(.0,.44,shape);
                double span=upper ? (shut?18.8:9.58) : (shut?6.65:6.61);
                double h=rim.y+(upper?1.:-1.)*b*(.31+span*shape);
                double px=rim.x+side*(a-.5)*b*(2.2+2.4*shape);
                double rise=rim.z-front(rim.x,rim.y);
                double lip=falloff*(upper?.91:.5)*(.78*bell((b-.27)/.238)+.68*bell((b-.087)/.067));
                double d=mix(rise,-.37,smooth(.09,1.,b))+lip;
                if(upper) d-=.51*shape*bell((b-.61+.13*a)/.148);
                Vec tint=complexion(px,h);
                if (!male) {
                    double outer=smooth(.38,.85,a);
                    double red=upper ? .48*bell((b-.27)/.33) : .49*bell((b-.24)/.24);
                    tint=blend(tint,{.78,.202,.181},red*(.47+.53*outer));
                    if (upper) {
                        double crease=bell((b-.67+.13*a)/.102);
                        tint=blend(tint,{.542,.233,.198},.49*crease*shape);
                        double lash=1.-smooth(shut?.028:.073,shut?.1:.23,b);
                        tint=blend(tint,{.102,.041,.057},lash*(.46+.54*smooth(.0,.29,a)));
                    } else {
                        tint=blend(tint,{.28,.073,.083},(.36+.62*outer)*bell(b/.102));
                        tint=blend(tint,{.999,.833,.76},.51*bell((b-.132)/.072));
                    }
                } else if(upper) {
                    double crease=bell((b-.65+.13*a)/.123);
                    tint=blend(tint,{.489,.314,.258},.32*crease*shape);
                    double lash=(1.-smooth(.038,shut?.095:.144,b))*(.21+.79*smooth(.07,.43,a));
                    tint=blend(tint,{.171,.096,.08},lash);
                } else {
                    tint=blend(tint,{.367,.216,.177},(.36+.52*smooth(.46,.81,a))*bell(b/.108));
                    tint=blend(tint,{.997,.831,.713},.33*bell((b-.164)/.076));
                    tint=blend(tint,{.553,.381,.323},.12*shape*bell((b-.36)/.14));
                }
                tint=blend(tint,complexion(px,h),smooth(.74,1.,b));
                return SamplePoint{{px,h,front(px,h)+d},tint};
            },4,true);
        }
        // Taper the outer lashes in small clusters. Root and tip follow
        // the same lid in both poses so the silhouette survives a blink.
        patch(detailed?58:12,3,side,[&](double a,double b) {
            auto base=eye(a,1.).pos;
            double blade=.006+pow(std::max(0.,sin(a*tau*.5)),.73)*smooth(.12,.57,a);
            double flare=smooth(.52,.85,a)*(1.-smooth(.82,1.,a));
            double tuft=detailed ? .36+.64*pow(.5+.5*sin(111.*a+sin(31.*a)),2) : .66;
            double length=b*(.66+.59*tuft)*(male?.82:1.07*femaleEyeScale);
            double h=base.y+length*((shut?-.29:.9)*blade+1.03*flare);
            double px=base.x+side*length*(.91*blade+1.76*flare);
            double d=base.z+.19+length*(2.44*blade+.61*flare);
            Vec lash=blend({.179,.102,.086},{.374,.226,.169},smooth(.36,1.,b));
            if (!male) {
                // Sweep the liner past the outer corner in two tapered
                // flicks. Keep the roots on the moving lid through a blink.
                double wing=smooth(.56,.86,a)*(1.-smooth(.86,1.,a));
                double spike=bell((a-.776)/.023)+.79*bell((a-.893)/.022);
                h+=b*femaleEyeScale*(shut?-.48:1.)*(.58*blade+2.53*spike+1.24*wing);
                px+=side*b*femaleEyeScale*(3.91*wing+3.04*spike);
                d-=b*2.4*wing;
                lash=blend({.082,.027,.045},{.239,.075,.078},b*b);
            }
            return SamplePoint{{px,h,d},lash};
        });
        // A short, softly angled brow. The two arches have subtly different
        // heights, leaving a little expression even when the head is still.
        patch(detailed?46:10,detailed?6:3,side,[&](double a,double b) {
            double px=12.26+41.8*a+(.93+1.48*a)*b, outer=smooth(.61,1.12,a);
            double h=10.76+4.11*sin(2.03*a)-6.1*outer+.36*a+side*(.33+.82*a);
            double thick=(2.33+.2*sin(a*8.1))*(1.-.97*smooth(.5,1.,a))*(.34+.66*smooth(.0,.16,a));
            if (male) {
                px-=2.1-3.3*a;
                h=6.04+6.98*a+2.4*sin(3.19*a)-4.16*outer+.46*side;
                thick*=1.39+.17*a;
            } else {
                h=7.8+5.36*sin(2.42*a)-1.9*outer+.49*side;
                thick*=.82;
            }
            double fiber=sin(119.*a+side+sin(52.*a)-b*2.24);
            h+=(2*b-1)*thick+.088*fiber;
            double fade=.54*smooth(.56,1.,fabs(2.*b-1.));
            fade=mix(fade,.93,bell(a/.105));
            double shade=(1.+.31*b+.112*fiber)*(male?.83:1.05);
            Vec brow=browDye*shade;
            portrait.brows.push_back({mesh.vertices.size(),shade*(1.-fade)});
            return local(px,h,.32+.25*sin(b*tau*.5)*thick,blend(brow,complexion(px,h),fade));
        });
        if(detailed) {
            patch(10,4,side,[&](double a,double b) {
                double px=5.39+7.47*a;
                double arch=sin(a*tau*.5);
                double h=-43.25+1.41*a+.91*arch+(2*b-1)*(.09+.87*arch);
                if (!male) {
                    px=4.94+6.02*a;
                    h=-43.2+1.13*a+1.26*arch+(2*b-1)*(.08+1.12*arch);
                }
                return local(px,h,.38,blend(complexion(px,h),{.414,.214,.173},arch*sin(b*tau*.5)));
            });
        }
    }
    // Let the mouth rest almost level, with the corners fading into the skin.
    patch(detailed?40:16,detailed?24:8,1,[&](double a,double b) {
        double t=a*2-1, side=fabs(t), full=1.-.985*side*side, v=2*b-1;
        double mid=-62.77+.86*side*side-.21*bell(side/.175)+.19*bell((side-.23)/.184)
                  -.33*bell((side-.53)/.275)+.16*t;
        if (!male) {
            mid=-62.73-1.32*side*side-.39*bell(t/.19)+.19*bell((side-.31)/.2);
            full*=1.-.45*side*side;
        }
        double h=mid+v*full*(v<0?(male?8.35:9.17):5.21+1.56*bell((side-.29)/.258))*(male?.8:1.);
        double px=t*(male?23.8:20.55);
        Vec tint=v>0 ? Vec{.769,.462,.376} : Vec{.933,.536,.451};
        tint=blend({.448,.245,.191},tint,smooth(.0,.157+.042*bell(t/.36),fabs(v)));
        tint=blend(tint,{.985,.777,.652},.4*bell((v+.51)/.155)*bell((t-.136)/.26));
        double fade=std::max(smooth(.48,.97,fabs(v)),.87*smooth(.59,1.,side));
        if (male) fade+=.12*(1.-fade)*smooth(.0,.34,fabs(v));
        else {
            tint=v>0 ? Vec{.821,.351,.296} : Vec{.988,.473,.41};
            tint=blend({.396,.159,.162},tint,smooth(.018,.183,fabs(v)));
            tint=blend(tint,{.998,.869,.784},.63*bell((v+.43)/.102)*bell((t+.09)/.28));
            fade=std::max(smooth(.38,.975,fabs(v)),.89*smooth(.57,1.,side));
        }
        tint=blend(tint,complexion(px,h),fade);
        double depth=.226+full*(1.-v*v)*(1.85+1.11*bell((fabs(v)-.47)/.29));
        return SamplePoint{{px,h,front(px,h)+depth*(male?.78:1.24)},tint};
    },4,false,true);
    // Store the shared cheek and brow weights in otherwise unused skin
    // coordinates. They deform tissue and inlaid details together at run time.
    for(auto& v:mesh.vertices) {
        if (male && v.pos.y<-.02f) {
            v.pos.y+=(v.pos.y+.02f)*.049f;
            v.normal=unit({v.normal.x,v.normal.y/1.049,v.normal.z});
        }
        if(v.uv.z!=4.f) continue;
        double x=v.pos.x*1000., y=v.pos.y*1000.;
        v.uv.x=float(bell((fabs(x)-22.)/12.)*bell((y+61.)/10.)*(x>0.?1.:.47));
        v.uv.y=float(bell((fabs(x)-32.)/19.)*bell((y-14.)/8.)*(x>0.?1.:.53));
    }
    return portrait;
}

// The close-cut sides follow the actual skull, dipping below the ears at
// the nape. The top is longer, combed up and over from the right temple.
template<class Lock>
void shortHair(Tailoring& shape,const Basis& scalp,Vec dye,bool covered,Lock& lock) {
    const int rows=shape.detail?30:16;
    const HeadProfile skull{true};
    auto bell=HeadProfile::bell;
    shape.sweep(dye,shape.detail?96:48,rows,.561,[&](int j,double& length) {
        double t=double(j)/(rows-1);
        double rise=t*t*(3.-2.*t);
        length=.19*rise;
        return [=](double a,double b,double& light,Vec&) {
            double nape=-69.+77.*smooth(-.79,-.09,b)+2.1*sin(11.*a);
            double temple=10.+46.*smooth(.31,.71,b)-25.*bell((b-.195)/.097);
            double edge=mix(nape,temple,smooth(-.14,.16,b));
            edge+=smooth(.7,1.,b)*(-5.*bell((a+.1)/.19)+3.*sin(5.*a));
            double h=mix(edge,112.,rise);
            auto s=skull.section(h);
            double x=s.width*a;
            double z=s.temple+b*(b>0. ? (s.front-s.temple)*(1.+.29*a*a) : s.rear+s.temple);
            double crest=smooth(21.,94.,h);
            double part=bell((x-32.-.14*z)/7.4);
            double wave=sin(19.*atan2(a,b)+.035*h+1.8*sin(6.*b+.064*h));
            // Rotate the growth direction up over the curved crown.
            double top=smooth(61.,112.,h);
            double loft=4.8+crest*(8.7-4.2*part-3.3*a+2.1*b);
            double root=smooth(.0,.078,t);
            double depth=mix(-1.7,loft+(1.+crest)*wave,root)*(1.-top);
            double y=h+top*mix(loft+1.4*wave,12.,top);
            light=(.66+.19*root+.06*wave+.08*crest-.26*part*crest);
            return scalp.at((x+a*depth)*.001,y*.001,(z+b*depth)*.001);
        };
    });
    // Very short tapered wisps trace the comb line behind each ear.
    for (double side:{-1.,1.}) {
        lock(dye*1.13,{
            {{.069*side,.041,.041},.006,.003,.69},{{.079*side,.031,.027},.014,.004},
            {{.082*side,.024,.002},.015,.004},{{.079*side,.014,-.031},.011,.003},
            {{.069*side,-.003,-.053},.007,.002},{{.056*side,-.022,-.061},.0002,.0002}});
        if (shape.detail) lock(dye*1.22,{
            {{.066*side,.037,.051},.002,.001},{{.078*side,.025,.036},.006,.002},
            {{.08*side,.011,.026},.007,.002},{{.078*side,-.002,.024},.005,.002},
            {{.075*side,-.014,.025},.0002,.0002}});
    }
    if (covered) return;
    // The leading edge lifts off the forehead and rolls back over the
    // crown, with a narrow break above the part and uneven tapered tips.
    lock(dye*1.17,{
        {{.039,.052,.073},.005,.003,.72},{{.022,.066,.096},.016,.007,.89},
        {{-.002,.086,.097},.021,.009},{{-.027,.098,.08},.024,.01},
        {{-.049,.098,.054},.022,.008},{{-.068,.084,.026},.017,.007},
        {{-.076,.063,-.004},.011,.004},{{-.077,.038,-.032},.0003,.0003}});
    lock(dye*1.09,{
        {{.02,.061,.079},.006,.002,.74},{{-.006,.065,.099},.015,.006},
        {{-.033,.072,.093},.02,.008},{{-.058,.074,.071},.019,.008},
        {{-.075,.062,.042},.017,.006},{{-.082,.044,.012},.011,.005},
        {{-.079,.025,-.017},.0003,.0003}});
    lock(dye*1.12,{
        {{.036,.069,.059},.007,.003,.77},{{.022,.099,.075},.015,.008},
        {{-.001,.114,.057},.024,.009},{{-.026,.119,.027},.026,.008},
        {{-.046,.107,-.008},.02,.007},{{-.056,.088,-.041},.012,.005},
        {{-.056,.068,-.069},.0002,.0002}});
    lock(dye*1.07,{
        {{.039,.054,.074},.005,.003,.71},{{.05,.069,.075},.014,.006},
        {{.067,.078,.049},.017,.007},{{.078,.068,.021},.018,.006},
        {{.082,.049,-.007},.014,.005},{{.079,.023,-.038},.0002,.0002}});
    if (!shape.detail) return;
    // Ease the raised forelock into the shorter hair at the temples.
    for (double side:{-1.,1.}) {
        lock(dye*1.09,{
            {{.051*side,.062,.057},.002,.001,.75},{{.066*side,.06,.061},.01,.004},
            {{.079*side,.05,.041},.012,.005},{{.084*side,.04,.016},.012,.004},
            {{.084*side,.028,-.012},.009,.004},{{.079*side,.014,-.036},.006,.003},
            {{.067*side,-.004,-.048},.0002,.0002}});
    }
    // Comb a few longer, shallower locks back down into the close crop.
    // Stagger their ends so the crown has no horizontal seam in profile.
    for (double side:{-1.,1.}) {
        lock(dye*1.07,{
            {{.008*side,.104,.016},.008,.004,.72},{{.024*side,.121,-.011},.019,.006},
            {{.034*side,.107,-.05},.021,.006},{{.042*side,.088,-.076},.018,.005},
            {{.044*side,.061,-.093},.014,.004},{{.043*side,.029,-.093},.009,.002},
            {{.037*side,.006,-.087},.0002,.0002}});
        lock(dye*1.11,{
            {{.035*side,.08,.013},.006,.002,.7},{{.056*side,.099,-.002},.013,.006},
            {{.068*side,.078,-.039},.018,.005},{{.071*side,.051,-.059},.016,.005},
            {{.067*side,.024,-.068},.012,.003},{{.057*side,-.002,-.073},.005,.002},
            {{.051*side,-.026,-.069},.0002,.0002}});
    }
    lock(dye*1.26,{
        {{.032,.058,.082},.003,.001,.72},{{.017,.065,.098},.006,.003},
        {{-.007,.077,.104},.008,.004},{{-.034,.086,.094},.007,.003},
        {{-.053,.09,.075},.004,.002},{{-.059,.089,.055},.0002,.0002}});
    lock(dye*1.23,{
        {{.012,.057,.089},.002,.001},{{-.011,.059,.101},.006,.003},
        {{-.034,.065,.098},.007,.003},{{-.053,.071,.086},.004,.002},
        {{-.071,.067,.065},.0002,.0002}});
    lock(dye*1.28,{
        {{.024,.071,.092},.001,.001},{{.015,.094,.096},.005,.002},
        {{-.001,.108,.088},.007,.003},{{-.023,.118,.065},.006,.002},
        {{-.041,.117,.044},.003,.001},{{-.055,.106,.025},.0002,.0002}});
    lock(dye*1.19,{
        {{.042,.052,.074},.002,.001},{{.053,.058,.082},.005,.002},
        {{.067,.059,.069},.008,.003},{{.078,.053,.051},.005,.002},
        {{.083,.039,.031},.003,.001},{{.082,.027,.014},.0002,.0002}});
}

void shoulderLocks(Tailoring& model,const Basis& head,const Basis& body,Vec u,Vec lateral,Vec forward,
                   double pitch,double stride,double weight,Vec hair,bool hood) {
    auto& mesh=model.mesh;
    const Vec right=head.right, front=head.front;
    auto point=[&](double a,double b,double c){return head.at(a,b,c);};
    // A continuous curved underlayer keeps the silhouette full. The outer
    // locks turn back along the hood in loose overlapping waves. Their
    // roots follow the head, the tips follow the shoulders with a small lag.
    using Trail=std::array<Vec,8>;
    const Vec drift=lateral*(.01*weight)+forward*(.009*stride);
    const Vec gravity=(body.vertical-u)*.018;
    auto hairPath=[&](double a,double phase,double lift) {
        double sx=sin(a), sz=-cos(a);
        Vec across=right*cos(a)+front*sin(a);
        Vec out=right*sx+front*sz;
        double sway=sin(4.1*a+.7), bend=sin(6.3*a+phase), wave=cos(5.3*a-.5);
        double edge=smooth(1.25,1.89,fabs(a));
        double lag=.006*sway;
        double trim=.018*edge+.011*sway+.009*bend-.009*wave-.014*edge*sx;
        double drop=lift*(1.17+1.33*sin(phase*1.94))-(lift==0 ? .013+.006*edge : 0.);
        Vec ear=point(.091*sx,-.013,.113*sz-.014)+across*(.003*sway-.005*bend-.009+lift*sin(phase));
        Vec shoulder=body.at(.114*sx+lag+.006*wave,1.494+.008*wave,.141*sz-.018+.012*edge)+drift*.44;
        double follow=.41*(1.-smooth(.04,.39,pitch));
        Vec nape=point(.091*sx,-.072,.123*sz-.015)*follow+
                 (ear*.54+shoulder*.46)*(1.-follow)+across*(.009*wave+.004*bend-.008);
        Vec collar=body.at(.119*sx+lag-.008*wave,1.466+.008*wave,.179*sz-.026+.031*edge)+drift*.76+gravity*.35;
        Vec nearEnd=body.at(.122*sx+lag-.004*wave,1.43+.56*trim-.52*drop,.187*sz-.026+.035*edge)+drift+gravity*.73;
        Vec end=body.at(.109*sx+lag+.011*wave,1.404+.9*trim-drop,.172*sz-.021+.028*edge)+drift*1.22+gravity;
        if (!hood) {
            // Without the hood underneath, settle the ends against the
            // shoulders and let the rear curtain fall down the back.
            auto fall=body.front*(-.055*sz)-body.vertical*.036;
            shoulder=shoulder+fall*.21;
            collar=collar+fall*.57;
            nearEnd=nearEnd+fall*.84;
            end=end+fall;
        }
        // The underlayer ends above the layered tips. A few locks curl
        // forward around the shoulder, leaving space below the jaw.
        if(lift>0.) {
            collar=collar+(right*(.006*sx)+front*(.016+.009*bend))*edge;
            nearEnd=nearEnd+(right*(.005*sx)+front*(.021+.011*wave))*edge;
            end=end+(right*(-.008*sx+.009*bend)+front*(.03+.008*wave)
                     +body.vertical*(.007*wave-.006*bend))*edge;
            // Keep both control points below the collar as the layered
            // ends lift. A reversed tangent makes a sharp hook in profile.
            end=end-body.vertical*std::max(0.,dot(end-collar,body.vertical)+.04);
            nearEnd=nearEnd*.38+(collar+end)*.31;
            nearEnd=nearEnd-body.vertical*std::max(0.,dot(nearEnd-collar,body.vertical)+.015);
            end=end-body.vertical*std::max(0.,dot(end-nearEnd,body.vertical)+.017);
        } else end=end+body.vertical*(.016+.008*wave);
        // Set the backing curtain in from the shoulder waves so its
        // lower hem cannot surface through a curl when the head turns.
        Vec offset=out*(lift>0.?lift:-.009);
        // The raised guides lead down the whole curve of the skull.
        // Recess them near the temples to tuck under the swept fringe.
        double rear=1.-smooth(.81,1.72,fabs(a));
        return Trail{point(.018*sx+.009,.103+.006*rear,.028*sz-.002),
            point((.071+.012*rear)*sx,.066+.032*rear+.004*bend,.104*sz-.009)+across*.004+offset*.43,
            ear+offset*.84+across*(.011*sway),nape+offset+across*(lift*.94*bend+.014*sway),
            shoulder+offset*(.94+.32*wave)-across*(lift*.75*bend+.011*sway),
            collar+offset*1.12-across*(lift*bend*.9-.006+.016*sway),
            nearEnd+offset*1.14+across*(lift*bend*.25+.009+.003*sway),
            end+offset*.78+across*(lift*(1.22*bend+.34*wave)+.016*sway)};
    };
    auto samplePath=[](const Trail& path,double v) {
        double t=v*7.;
        int i=std::min(6,int(t));
        t-=i;
        // A cubic B-spline fairing the animated guides avoids a kink as
        // the head turns past the shoulders. Extrapolate at the two ends
        // so each tip keeps its own tapered silhouette.
        Vec a=path[i], b=path[i+1];
        Vec prev=i?path[i-1]:a*2.-b, next=i<6?path[i+2]:b*2.-a;
        double u=1.-t;
        return (prev*(u*u*u)+a*(4.-6.*t*t+3.*t*t*t)+
                b*(4.-6.*u*u+3.*u*u*u)+next*(t*t*t))*(1./6.);
    };
    const int cols=model.detail?48:20, rows=model.detail?17:8;
    const auto start=uint32_t(mesh.vertices.size());
    const int span=cols+1;
    mesh.vertices.resize(start+span*(rows+1));
    for (int i=0;i<=cols;++i) {
        double a=3.24*(double(i)/cols-.5);
        auto path=hairPath(a,0,0);
        double shade=.853+.048*cos(a*28.)+.053*sin(a*19.);
        for (int j=0;j<=rows;++j) {
            double t=double(j)/rows;
            Vec color=hair*(.52+.43*shade);
            mesh.vertices[start+j*span+i]={samplePath(path,t),{},hairPigment(color),{a*.101,t*.303,5}};
        }
    }
    auto pos=[&](int i,int j) { return Vec(mesh.vertices[start+j*span+i].pos); };
    for (int j=0;j<=rows;++j)
        for (int i=0;i<=cols;++i) {
            uint32_t k=start+j*span+i;
            Vec across=pos(std::min(i+1,cols),j)-pos(std::max(0,i-1),j);
            Vec down=pos(i,std::min(j+1,rows))-pos(i,std::max(0,j-1));
            mesh.vertices[k].normal=unit(cross(down,across));
            if (j<rows && i<cols)
                mesh.indices.insert(mesh.indices.end(),{k,k+span,k+1,k+1,k+span,k+span+1});
        }
    int count=model.detail?15:9;
    for (int j=0;j<count;++j) {
        double phase=j*2.41+.36, curl=sin(phase);
        double a=-1.83+3.66*j/(count-1.)+.046*curl;
        Vec guide=right*cos(a)+front*sin(a);
        double width=(model.detail?.023:.029)*(1.+.24*curl)*(1.-.29*smooth(1.48,1.91,fabs(a)));
        auto path=hairPath(a,phase,.008+.003*curl);
        double tone=1.02+.037*curl+.042*cos(2.59*j);
        auto layer=[&](int steps,int sides,bool wisp) {
            double w=wisp?.0027:width;
            Vec center=path.front();
            model.sweep(hair,sides,steps,w*4.6,[&](int index,double& length) {
                double t=double(index)/(steps-1);
                Vec current=samplePath(path,t);
                Vec next=samplePath(path,std::min(t+.018,1.));
                Vec dir=unit(next-samplePath(path,std::max(t-.018,0.)));
                Vec out=unit(cross(dir,guide)), tangent=cross(out,dir);
                double sweep=sin(6.5*t+phase);
                double tip=smooth(.55+.089*curl,1.,t);
                double fold=sin(5.3*t+.64*phase);
                if (!wisp) current=current+tangent*(width*(.065*fold+.217*tip*curl)*smooth(.24,.76,t));
                if (wisp) current=current+(out*(.0056+.002*curl)+
                    tangent*(.011*sweep+tip*.009))*smooth(.075,.32,t);
                length+=(current-center).length();
                center=current;
                double size=w*(.055+smooth(.002,.226,t))*(1.-.986*tip);
                double depth=size*(wisp?.52:.33);
                double sheen=(wisp?1.12:1.03)*(.9+.13*smooth(.08,.49,t));
                Vec dye=hair*tone;
                return [=](double r,double n,double& light,Vec& stain) {
                    double ribbon=std::max(0.,1.-3.4*(r-.3*sweep)*(r-.3*sweep));
                    light=sheen*(.908+.062*n-.033*r+.064*ribbon);
                    stain=dye+Vec{.03,.026,.018}*(ribbon*(.65+.35*sweep));
                    double twist=(.27+.43*tip)*sweep;
                    double crease=.115*cos(8.*r+1.6*fold)*(1.-r*r);
                    return current+tangent*(size*r)+out*(depth*(n*(1.-.32*r*r+crease)+twist*r+.14*r*(1.-r*r)*fold));
                };
            });
        };
        layer(model.detail?29:9,model.detail?16:6,false);
        if (model.detail && (j%3==0 || j==count-1)) layer(19,6,true);
    }
}

void explorerHead(Tailoring& model,const Visitor& peer,const Basis& body,Vec u,Vec x,Vec f,
                  Vec lateral,Vec forward,double stride,double weight,BreathSource* exhale) {
    const bool hatOn=peer.outfit&1;
    const bool male=peer.look.bodyType==1;
    const Vec skin=skinOf(peer);
    Vec hair=hairPalette[std::clamp(peer.look.hairColor,0,7)];
    // Soften the gold swatch to ivory. Each style keeps one dye from
    // root to tip, with only the value varying across the painted folds.
    if (peer.look.hairColor==5) hair=hair+Vec{.044,.063,.163};
    double time=peer.clock+peer.id*.827;
    double ease=(1.-std::clamp(peer.movement,0.,1.))*(1.-peer.swim)*(1.-peer.restAmount);
    const bool atWheel=peer.driving && peer.vehicleSeat==0 && peer.bench && peer.posture==1;
    double pitch=atWheel ? 0. : std::clamp(dot(peer.forward,unit(peer.foot)),-.52,.48)+.009*ease*sin(time*1.59);
    Vec vertical=unit(u-f*pitch+x*(.022+.014*weight+.013*ease*sin(time*.87)));
    Vec front=unit(cross(vertical,x+f*(.022*ease*sin(time*.71))));
    Vec right=cross(front,vertical);
    if (peer.tracking.active) {
        vertical=u; front=f; right=x;
    }
    // Pivot near the top of the neck to keep the jaw clear when looking up.
    const Basis head{body.at(0,1.507,.018)+vertical*.059,right,vertical,front};
    if (exhale) *exhale={head.at(0.,male?-.065:-.062,.101),front};
    auto point=[&](double a,double b,double c){return head.at(a,b,c);};
    struct Faces { std::once_flag ready; Portrait open, shut; };
    static Faces faces[2][2];
    auto& pair=faces[male][model.detail];
    std::call_once(pair.ready,[&] {
        pair.open=sculptPortrait(model.detail,false,male);
        pair.shut=sculptPortrait(model.detail,true,male);
    });
    auto& mesh=model.mesh;
    const auto& source=pair.open.mesh;
    const auto& closed=pair.shut.mesh;
    // Apply the swatch to the painted highlights, freckles and shadows
    // without duplicating either blink mesh for every skin/hair pair.
    Vec gain{skin.x/explorerSkin.x,skin.y/explorerSkin.y,skin.z/explorerSkin.z};
    auto recolor=[&](Vec rgb){ return Vec{rgb.x*gain.x,rgb.y*gain.y,rgb.z*gain.z}; };
    // Cross-fade matching lid contours. The lower lid rises a little as
    // the upper one folds down, leaving a narrow dark lash line in sleep.
    double blinkClock=fmod(peer.clock+peer.id*.913,9.17);
    auto blink=[](double t){ return smooth(0.,.067,t)*(1.-smooth(.094,.204,t)); };
    double shut=std::max(blink(blinkClock-2.85),blink(blinkClock-8.03));
    if (peer.posture==2) shut=std::max(shut,smooth(.48,.78,peer.restAmount));
    // Brief changes of fixation keep the irises together and respect sleep.
    double still=(1.-shut)*(1.-std::clamp(peer.movement,0.,1.));
    auto glance=[&](double t,double hold){
        return smooth(t,t+.091,blinkClock)*(1.-smooth(t+hold,t+hold+.13,blinkClock));
    };
    double gazeX=still*(.165*glance(1.17,.81)-.192*glance(4.14,1.22)+.076*glance(7.1,.64));
    double gazeY=atWheel ? 0. : still*(.054*glance(1.17,.81)-.09*glance(4.14,1.22));
    double expression=.00041*still*sin(time*.82);
    double inquiry=.00125*still*glance(1.17,1.1)-.00087*shut;
    auto offset=uint32_t(mesh.vertices.size());
    for (size_t i=0;i<source.vertices.size();++i) {
        auto vertex=source.vertices[i];
        if (shut>0. && std::abs(vertex.pos.y)<.025f) {
            const auto& q=closed.vertices[i];
            vertex.pos=Vec(vertex.pos)*(1.-shut)+Vec(q.pos)*shut;
            vertex.normal=unit(Vec(vertex.normal)*(1.-shut)+Vec(q.normal)*shut);
            vertex.material=Vec(vertex.material)*(1.-shut)+Vec(q.material)*shut;
        }
        auto p=vertex.pos, n=vertex.normal;
        if(vertex.uv.z==7.f) {
            double side=p.x>0 ? 1. : -1.;
            double radius=male?8.05:9.44*femaleEyeScale;
            vertex.uv={(p.x*1000.-33.14*side)/radius-gazeX,
                       (p.y*1000.+4.27-.25*side)/radius-gazeY,7.};
        }
        else if (peer.look.skinTone) {
            vertex.material=pigment(recolor(Vec(vertex.material)-Vec{5.,0.,0.}));
        }
        if(p.z>.06f && vertex.uv.z==4.f) {
            p.y+=float(expression*vertex.uv.x+inquiry*vertex.uv.y);
        }
        if (p.y>.05f) p.y=.05f+(hatOn?.83f:.902f)*(p.y-.05f);
        vertex.pos=point(p.x,p.y,p.z);
        vertex.normal=right*n.x+vertical*n.y+front*n.z;
        mesh.vertices.push_back(vertex);
    }
    if (peer.look.skinTone || peer.look.hairColor) {
        // Brows retain deeper roots on the lightest hair swatches.
        Vec brow=hair*.39+Vec{.142,.071,.064};
        Vec delta=brow-recolor(browDye);
        for (auto b:pair.open.brows) {
            auto& v=mesh.vertices[offset+b.index];
            v.material=pigment(Vec(v.material)-Vec{5.,0.,0.}+delta*b.weight);
        }
    }
    for (auto index:source.indices) mesh.indices.push_back(offset+index);

    const Vec brass{.899,.637,.284};
    if (model.detail || male) {
        for (double side : {-1.,1.}) {
            const Basis ear=head.shifted((male?.075:.071)*side,-.025,.008);
            model.material=4;
            model.form(ear,skin,{{-.027,.001,.003,.005},{-.025,.005,.008,.004},
                {-.02,.008,.011,.003},{-.014,.009,.013,.001,0,.91},
                {-.006,.01,.015,-.002,0,.81},{.005,.011,.016,-.003,0,.79},
                {.014,.012,.016,-.004,0,.92},{.021,.011,.015,-.004},
                {.026,.007,.011,-.004},{.029,.002,.004,-.004}},24,0.,
                [side](Vec& p,double& shade,int,double a,double b) {
                    double u=(p.y-.002)*56.;
                    double radius=u*u+1.62*b*b;
                    double outer=std::max(.0,side*a);
                    double concha=exp(-2.8*radius)*outer;
                    double rim=HeadProfile::bell((radius-.92)/.34)*outer;
                    p.x+=side*(.0023*rim-.0052*concha+.003*b);
                    shade*=1.+.12*rim-.35*concha;
                });
            if (male) continue;
            model.material=6;
            model.form(ear.shifted(.008*side,-.02,.011),brass,
                {{-.004,.001,.001},{-.0025,.0032,.0032},{0,.004,.004},
                 {.0025,.0032,.0032},{.004,.001,.001}},12);
        }
    }
    // The darker underlayer fills the crown and nape. A broken side part
    // and a few fine, swept locks frame the temples beneath the hat.
    model.material=5;
    const auto hairStart=mesh.vertices.size();
    // The crown moves rigidly with the head. Build its ribbons once per
    // detail level and hat state, leaving just the trailing hair to animate.
    auto sculptHair=[](Vec dye,bool detail,bool covered,bool cropped) {
        Mesh result;
        Tailoring shape{result,detail,5};
        const Basis scalp{{},{1,0,0},{0,1,0},{0,0,-1}};
        if (!cropped) shape.form(scalp,dye*.88,{
            {-.139,.043,.038,-.063,0,.68},{-.105,.07,.055,-.063},
            {-.065,.082,.065,-.059},{-.014,.089,.078,-.045},
            {.024,.09,.091,-.027},{.052,.088,.105,-.006},
            {.068,.084,.103,-.006},{.08,.079,.097,-.006},
            {.092,.072,.09,-.006},{.102,.064,.081,-.006},
            {.111,.054,.071,-.006},{.117,.045,.06,-.006},
            {.122,.034,.048,-.006},{.125,.021,.033,-.004},
            {.126,.011,.017,-.004},{.126,.0002,.0003}},48,0.,
            [](Vec& p,double& shade,int j,double a,double b) {
                if (j==3 || j==4) p.z+=.037*smooth(.52,.76,fabs(a))*smooth(.08,.36,b);
                if (j==4) p.y+=.014*b+.007*a;
                if (j==5) p.y+=.012*a-.005*sin(a*7.);
                // Undulate the whole scalp around a curved part. Keeping the
                // section continuous avoids exposed ends across the crown.
                double across=p.x-.018-.089*p.z;
                double part=exp(-across*across*5700.);
                double lift=smooth(.041,.113,p.y);
                double wave=sin(98.*across+35.*p.y-18.*p.z);
                p.y+=lift*(-.0005-.003*part+.0007*wave-.081*p.x);
                p.z+=.0015*wave*lift+.007*smooth(.01,.064,p.z)*smooth(.054,.093,p.y);
                shade*=.98+.054*wave+.04*b-.19*part;
            });
        // Sweep a softly ridged ribbon around the skull. Each key is given in
        // head space, with the wide axis lying against the temple. The outer
        // contour follows a cubic through the keys even at oblique angles.
        auto lock=[&](Vec tone,std::initializer_list<Knot> path) {
            int cuts=shape.detail?6:2;
            int last=int(path.size())-1;
            Vec prior=path.begin()->center;
            double girth=0;
            for (auto k:path) girth=std::max(girth,k.width);
            const auto first=result.vertices.size();
            shape.sweep(tone,shape.detail?(girth>.011?16:8):6,last*cuts+1,girth*4.7,[&](int i,double& length) {
                int j=std::min(i/cuts,last-1);
                double t=double(i-j*cuts)/cuts;
                auto key=path.begin()+j;
                const auto& a=*key;
                const auto& b=key[1];
                Vec m=(b.center-key[j?-1:0].center)*.5;
                Vec n=(key[j+1<last?2:1].center-a.center)*.5;
                Vec chord=b.center-a.center;
                Vec p=a.center+chord*(t*t*(3.-2.*t))+m*(t*(1.-t)*(1.-t))+n*(t*t*(t-1.));
                Vec d=unit(chord*(6.*t*(1.-t))+m*((1.-t)*(1.-3.*t))+n*(t*(3.*t-2.)));
                Vec outward{p.x*1.4,std::max(0.,p.y)*.8,p.z+.025};
                // The head frame has forward along local -Z.
                Vec across=unit(cross(d,outward));
                Vec out=cross(across,d);
                length+=(p-prior).length();
                prior=p;
                // Carry slope through the keys in the cross-section too.
                // Clamp the radius only at the fine, tapering ends.
                auto profile=[&](double Knot::*field) {
                    double l=(b.*field-key[j?-1:0].*field)*.5;
                    double r=(key[j+1<last?2:1].*field-a.*field)*.5;
                    double value=mix(a.*field,b.*field,t*t*(3.-2.*t));
                    return std::max(.0001,value+t*(1.-t)*(l*(1.-t)-r*t));
                };
                double w=profile(&Knot::width), h=profile(&Knot::depth);
                double fade=profile(&Knot::light);
                double flow=sin(24.*length+53.*girth);
                double taper=smooth(.08,.52,w/girth);
                return [=](double r,double z,double& light,Vec& stain) {
                    // Broad folded planes catch a single band of light. A
                    // drifting warm streak splits off toward the narrow tip.
                    double ridge=1.-r*r, vein=r-.29-.2*flow;
                    double ribbon=exp(-23.*vein*vein);
                    double crest=.19*r*ridge+.056*ribbon-.061*exp(-28.*(r+.43)*(r+.43));
                    Vec q=p+across*(r*w)+out*(h*(z*(.71+.29*ridge)+crest*taper));
                    light=fade*(.79+.116*z+.104*ridge+.048*r+.075*ribbon*taper);
                    double gold=ribbon*taper*(.62+.28*flow);
                    stain=stain+Vec{.044,.039,.018}*gold;
                    return scalp.at(q.x,q.y,q.z);
                };
            });
            // Combed waves read as a continuous surface at the crown. Bend
            // the normals slightly toward the scalp where locks overlap.
            for(size_t i=first;i<result.vertices.size();++i) {
                auto& v=result.vertices[i];
                Vec pos=v.pos, n=v.normal;
                Vec out=unit({pos.x*1.38,pos.y*.95,pos.z-.01});
                double w=(.24+.41*smooth(-.044,.068,pos.y))*smooth(-.49,.25,dot(n,out));
                v.normal=unit(n*(1.-w)+out*w);
            }
        };
        if (cropped) {
            shortHair(shape,scalp,dye,covered,lock);
            return result;
        }
        // One broad wave folds away from the part over the brow. Keep the
        // opposite temple swept back so the face reads asymmetrically.
        // Bury the roots separately. The smaller side tucks behind the
        // ear, while the opposite side rolls outward before crossing down.
        lock(dye*1.12,{
            {{.006,.061,.074},.006,.002,.68},{{.022,.064,.091},.013,.005,.87},
            {{.044,.063,.093},.021,.006},{{.068,.052,.073},.023,.007},
            {{.084,.037,.039},.018,.007},{{.09,.027,.006},.014,.006},
            {{.092,.008,-.029},.009,.004},{{.082,-.026,-.053},.0002,.0002}});
        lock(dye*1.17,{
            {{.034,.092,.055},.004,.002,.68},{{.023,.081,.085},.011,.005,.84},
            {{.009,.068,.105},.021,.007},{{-.011,.055,.111},.026,.009,1.04},
            {{-.036,.044,.106},.024,.008},{{-.06,.035,.094},.021,.007},
            {{-.079,.024,.076},.014,.006},{{-.086,.012,.051},.008,.004},
            {{-.082,-.019,.036},.0002,.0002}});
        if (!covered) {
            lock(dye*1.02,{
                {{.027,.091,.034},.009,.003,.61},{{.01,.109,.049},.024,.006},
                {{-.025,.112,.043},.034,.006},{{-.056,.099,.038},.036,.008},
                {{-.077,.078,.018},.031,.009},{{-.084,.039,.005},.019,.004},
                {{-.089,.005,-.015},.001,.001}});
            lock(dye*1.09,{
                {{.011,.091,.043},.011,.003,.68},{{.034,.095,.058},.023,.006,.93},
                {{.059,.084,.049},.032,.008},{{.078,.067,.025},.029,.008},
                {{.089,.05,-.009},.023,.006},{{.089,.026,-.04},.017,.006},
                {{.085,-.006,-.064},.008,.003},{{.072,-.044,-.084},.0003,.0003}});
            lock(dye*1.16,{
                {{.028,.079,.069},.009,.003,.65},{{.017,.089,.082},.022,.006,.89},
                {{-.007,.093,.084},.031,.01,1.03},{{-.034,.09,.078},.033,.01,1.04},
                {{-.058,.079,.07},.032,.009},{{-.08,.057,.052},.027,.009},
                {{-.093,.028,.029},.022,.008},{{-.097,-.002,.012},.014,.006},
                {{-.095,-.033,.008},.004,.002},{{-.088,-.05,.016},.0002,.0002}});
            if (shape.detail) {
                // Carry the short side of the part over the crown into the
                // shoulder locks, crossing the vertical grain of the roots.
                lock(dye*1.13,{
                    {{.022,.107,.039},.004,.002,.78},{{.04,.114,.029},.014,.005,.95},
                    {{.065,.098,.003},.022,.006},{{.077,.077,-.027},.021,.007},
                    {{.084,.048,-.048},.015,.004},{{.085,.013,-.063},.007,.003},
                    {{.081,-.015,-.074},.0002,.0002}});
                // A fine lower lip separates from the broad swept wave
                // and turns back into the long curl on the far temple.
                lock(dye*1.15,{
                    {{.037,.077,.063},.002,.001,.72},{{.029,.063,.089},.009,.004,.86},
                    {{.011,.053,.107},.012,.005},{{-.009,.044,.117},.013,.005},
                    {{-.033,.034,.116},.011,.004},{{-.055,.025,.107},.007,.003},
                    {{-.072,.018,.094},.003,.0016},{{-.081,.013,.077},.0002,.0002}});
                lock(dye*1.29,{
                    {{.017,.064,.09},.001,.001},{{.002,.087,.099},.006,.002},
                    {{-.023,.091,.099},.007,.002},{{-.051,.083,.087},.007,.003},
                    {{-.072,.065,.071},.005,.002},{{-.086,.045,.055},.0003,.0003}});
                lock(dye*1.25,{
                    {{.028,.076,.082},.003,.002,.72},{{.017,.063,.105},.009,.003},
                    {{-.003,.05,.116},.013,.004},{{-.029,.042,.113},.014,.004},
                    {{-.051,.037,.105},.009,.002},{{-.066,.028,.093},.004,.0018},
                    {{-.082,.005,.055},.0002,.0002}});
                lock(dye*1.3,{
                    {{.019,.071,.093},.001,.0006},{{.009,.08,.105},.003,.0013},
                    {{-.011,.079,.11},.004,.0016},{{-.038,.072,.103},.003,.0014},
                    {{-.063,.06,.089},.0015,.001},{{-.08,.04,.066},.00012,.00012}});
                lock(dye*1.31,{
                    {{.029,.065,.085},.001,.001},{{.037,.072,.093},.005,.0015},
                    {{.059,.066,.084},.004,.002},{{.079,.051,.058},.003,.002},
                    {{.088,.044,.026},.003,.001},{{.091,.03,.002},.0003,.0003}});
            }
        }
        if(!covered && shape.detail) {
            lock(dye*1.13,{
                {{.034,.078,.062},.004,.002,.75},{{.025,.069,.094},.007,.003,.89},
                {{.014,.057,.109},.009,.003},{{-.006,.049,.117},.007,.002},
                {{-.029,.046,.115},.004,.0015},{{-.046,.044,.104},.0001,.0001}});
            // Fine wisps escape the swept part, breaking the straight line
            // across the brow. Their tips turn away from the eyelashes.
            lock(dye*1.28,{
                {{.023,.057,.098},.001,.0009},{{.016,.049,.106},.0024,.0012},
                {{.006,.04,.112},.0028,.001},{{-.011,.032,.113},.0023,.0009},
                {{-.035,.024,.112},.0017,.0006},{{-.062,.017,.105},.00012,.00012}});
            lock(dye*1.18,{
                {{.043,.079,.06},.001,.001,.76},{{.032,.066,.093},.004,.002,.94},
                {{.024,.055,.102},.007,.0025},{{.012,.048,.111},.006,.0025},
                {{-.006,.045,.114},.004,.0018},{{-.022,.044,.11},.0002,.0002}});
            lock(dye*1.14,{
                {{.029,.061,.087},.003,.0015},{{.043,.051,.099},.005,.0022},
                {{.061,.043,.092},.004,.0019},{{.072,.03,.082},.003,.0013},
                {{.075,.014,.074},.001,.0008},{{.067,.004,.076},.0002,.0002}});
            lock(dye*1.29,{
                {{.042,.061,.088},.001,.0006},{{.05,.052,.096},.0026,.0014},
                {{.061,.044,.092},.002,.0009},{{.067,.031,.088},.0012,.0008},
                {{.066,.016,.085},.00013,.00013}});
        }
        // A full curl at the jaw on one side, a much shorter return by the
        // earring on the other. Thin flyaways break the outline in rim light.
        lock(dye*1.18,{
            {{-.053,.063,.087},.008,.005},{{-.069,.042,.085},.015,.007},
            {{-.078,.018,.074},.016,.007},{{-.077,-.011,.073},.014,.006},
            {{-.073,-.037,.077},.012,.004},{{-.078,-.061,.073},.009,.0035},
            {{-.084,-.079,.062},.006,.0025},{{-.081,-.093,.059},.003,.0016},
            {{-.067,-.106,.065},.0002,.0002}});
        lock(dye*1.14,{
            {{.053,.051,.08},.008,.005},{{.072,.035,.067},.014,.006},
            {{.079,.012,.054},.012,.005},{{.078,-.009,.051},.01,.004},
            {{.075,-.032,.054},.007,.003},{{.073,-.051,.061},.004,.002},
            {{.076,-.064,.065},.0019,.001},{{.082,-.073,.064},.0002,.0002}});
        if (shape.detail) {
            lock(dye*1.45,{
                {{-.053,.049,.094},.001,.0008},{{-.067,.024,.086},.002,.001},
                {{-.069,-.003,.079},.002,.001},{{-.065,-.028,.081},.0015,.001},
                {{-.067,-.047,.079},.001,.0008},{{-.076,-.066,.066},.0003,.0003}});
            lock(dye*1.27,{
                {{.054,.059,.073},.001,.0005},{{.065,.039,.078},.002,.001},
                {{.068,.018,.072},.002,.001},{{.067,-.003,.069},.001,.0007},
                {{.069,-.015,.067},.0002,.0002}});
            lock(dye*1.24,{
                {{.068,.027,.06},.002,.001},{{.067,.008,.073},.003,.0014},
                {{.064,-.016,.076},.0023,.0011},{{.068,-.035,.071},.001,.0009},
                {{.065,-.045,.07},.00015,.00015}});
        }
        if (!covered) {
            for(auto& v:result.vertices) {
                if (v.pos.y>.05f) v.pos.y=.05f+.889f*(v.pos.y-.05f);
            }
        }
        return result;
    };
    struct Hair { std::once_flag ready; Mesh mesh; };
    static Hair styles[2][2][2];
    auto& style=styles[male][model.detail][hatOn];
    constexpr Vec chestnut=hairPalette[0];
    std::call_once(style.ready,[&]{ style.mesh=sculptHair(chestnut,model.detail,hatOn,male); });
    const auto& locks=style.mesh;
    for (auto vertex:locks.vertices) {
        auto p=vertex.pos, n=vertex.normal;
        double shade=(vertex.material.x-5.)/chestnut.x;
        vertex.material=hairPigment(hair*(.39+.6*shade));
        vertex.pos=point(p.x,p.y,-p.z);
        vertex.normal=right*n.x+vertical*n.y-front*n.z;
        mesh.vertices.push_back(vertex);
    }
    for (auto index:locks.indices) mesh.indices.push_back(uint32_t(hairStart)+index);

    if (!male)
        shoulderLocks(model,head,body,u,lateral,forward,pitch,stride,weight,hair,peer.outfit&4);
    if (!hatOn) return;

    // Tuck the roots inside the hat instead of balancing it on the hair.
    for (auto i=hairStart;i<mesh.vertices.size();++i) {
        Vec p=Vec(mesh.vertices[i].pos)-head.origin;
        double h=dot(p,vertical);
        if (h<.013) continue;
        double tuck=smooth(.013,.049,h);
        mesh.vertices[i].pos=point(dot(p,right)*(1.-.141*tuck),h-.201*(h-.013),
                                   dot(p,front)*(1.-.141*tuck));
    }
    model.section(cloth::Hat);
    const Basis hat{point(.001,.041,-.003),right,unit(vertical-front*.019),unit(front+vertical*.019)};
    const Vec felt=fabric(peer.wardrobe,cloth::Hat,{.758,.551,.354});
    const Vec band=wardrobeIndex(peer.wardrobe,cloth::Hat) ? felt*.48+Vec{.052,.031,.018} : Vec{.406,.218,.139};
    model.material=1;
    auto brim=[&](Vec& p,double& shade,int j,double a,double b,Vec& dye) {
        double r=smooth(.094,.162,sqrt(p.x*p.x+p.z*p.z));
        p.y+=r*(.016*a*a-.011*b*b+.004*a+.004*b+.004*a*b);
        if(j>=3 && j<=6) dye=band*.66+felt*.34;
        shade*=.956+.062*a-.026*b+.034*sin(3.*a+1.7*b);
    };
    // The brim is cut from flat fabric. Project through its thickness
    // to keep the weave continuous as the brim curls at either side.
    const auto brimStart=mesh.vertices.size();
    model.form(hat,felt,{{-.004,.073,.086,0,0,.47},{-.004,.105,.119,0,0,.65},
        {-.004,.145,.164,0,0,.82},{-.003,.15,.169,0,0,.86},
        {-.001,.152,.171,0,0,.97},{.002,.151,.17,0,0,1.12},
        {.002,.148,.167,0,0,.82},{.002,.144,.163,0,0,1.06},
        {.002,.114,.134},{.004,.084,.097,0,0,.85}},48,0.,brim);
    for(auto i=brimStart;i<mesh.vertices.size();++i) {
        auto& vertex=mesh.vertices[i];
        Vec v=Vec(vertex.pos)-hat.origin;
        vertex.uv.x=float(dot(v,hat.right));
        vertex.uv.y=float(dot(v,hat.front));
    }
    const auto crown=mesh.vertices.size();
    model.form(hat,felt,{{.001,.094,.114,0,0,.78},{.021,.091,.112},
        {.044,.09,.106},{.063,.087,.099,0,0,1.04},{.079,.081,.094},
        {.085,.074,.087,0,0,1.08},{.085,.067,.081},{.081,.06,.076,0,0,.97},
        {.076,.051,.062,0,0,.93},{.074,.036,.047,0,0,.88},{.074,.0001,.0001,0,0,.82}},
        48,.035,[](Vec& p,double& shade,int j,double a,double b) {
            double top=smooth(.021,.068,p.y)*smooth(.005,.048,sqrt(p.x*p.x+p.z*p.z));
            double pinch=smooth(.12,.72,b)*sin(3.22*a);
            p.x-=top*pinch*.017*smooth(.008,.03,fabs(p.x));
            p.y+=top*(.006*a*a+.01*b-.0025*a);
            if (j<9) shade*=1.-top*.23*pinch*pinch;
        });
    model.material=3;
    model.form(hat,band,{{.004,.093,.114,0,0,.81},{.006,.095,.116,0,0,1.24},
        {.007,.095,.116,0,0,.77},{.009,.095,.116,0,0,1.16},
        {.021,.093,.114},{.022,.093,.114,0,0,.77},{.024,.093,.114,0,0,1.28},
        {.025,.091,.112,0,0,.88}},32,.035);
    if (model.detail) {
        for(int i:{-2,0,2,22,24,26}) {
            // Small ventilation grommets sit normal to the sloping felt.
            Vec center=model.fabricPoint(crown,48,2,i);
            Vec out=unit(center-hat.at(0,.026,0));
            Basis grommet{center,unit(cross(out,hat.vertical)),out,{}};
            grommet.front=cross(out,grommet.right);
            model.material=6;
            model.form(grommet,brass*.79,{{-.001,.0046,.0046},{.001,.0046,.0046},
                {.0018,.0039,.0039},{.0017,.0026,.0026}},12);
            model.material=3;
            model.form(grommet,band*.34,{{.0016,.003,.003},{.0015,.0001,.0001}},12);
        }
        model.cord(band*1.23,hat.front,{{hat.at(-.092,.004,-.02),.005,.002},
            {hat.at(-.096,.007,-.02),.006,.003},{hat.at(-.094,.023,-.02),.006,.003},
            {hat.at(-.089,.025,-.02),.005,.002}});
        model.material=6;
        const Basis pin{hat.at(-.093,.015,.011),hat.front,hat.vertical,hat.right};
        model.form(pin,brass,{{-.01,.003,.002},{-.006,.009,.003},{0,.011,.004},
            {.007,.009,.003},{.011,.002,.001}},12);
        model.material=3;
        model.form(pin.shifted(0,0,-.004),{.185,.476,.455},
            {{-.007,.002,.001},{0,.007,.003},{.007,.002,.001}},8);
    }
}
