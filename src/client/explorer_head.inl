// Original explorer portrait. Build the fixed surfaces once in head space.
// Profiles, lid landmarks and lip contours below are authored in millimetres.
Mesh sculptPortrait(bool detailed,bool shut=false) {
    struct Section {
        double level, width, front, rear, temple, bridge, bridgeWidth;
    };
    // Adapted proportions from orthographic studies of Blender Studio's
    // CC0 female base meshes. The jaw, eye sockets and nasal tip are modeled
    // as one continuous field. Height zero is just above the pupils.
    static constexpr Section contours[] = {
        {-101,.25,69.5, -69,69.25,  0, 8},
        { -99, 11,  83, -44,   64,  0, 8},
        { -96, 20,  91, -17,   52,  0, 8},
        { -92, 28,94.2,   6,   41,  0, 8},
        { -86, 36.1,95.1,  25,   32,  0, 8},
        { -78, 45.2,94.7,  45,   24,  0, 8},
        { -73, 49.8,96.3,  55,   21,  0, 8},
        { -69, 53.0,98.2,  62,   18,  0, 8},
        { -64, 56.5,99.4,  69,   16,  0, 8},
        { -59, 59.4,99.8,  74,   14,  0, 8},
        { -54, 61.7,99.1,  78,   12,  0, 8},
        { -49, 64,97.8,  81,   11, .4, 7},
        { -46, 65,96.8,  83,   10,2.6, 6},
        { -43, 66,95.9,  84,    9,6.8,6.4},
        { -40, 67,95.1,  86,    9,11.8,8.4},
        { -37, 68,94.6,  87,    9,15.2,10.1},
        { -34, 69,94.3,  89,    9,16.7,10.9},
        { -31, 70,94.2,  91,    9,16.5,10.7},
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
    constexpr int last=int(std::size(contours))-1;
    auto bell=[](double x) { return exp(-x*x); };
    auto blend=[](Vec a,Vec b,double t) { return a+(b-a)*t; };
    auto section=[&](double h) {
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
        return Section{h,cubic(&Section::width),cubic(&Section::front),
                       cubic(&Section::rear),cubic(&Section::temple),
                       cubic(&Section::bridge),cubic(&Section::bridgeWidth)};
    };
    auto relief=[&](const Section& s,double px) {
        double a=fabs(px), h=s.level;
        double socket=bell((a-31.8)/19.8)*bell((h+4.6-.09*(a-31))/12.7);
        double cheek=bell((a-42)/23)*bell((h+27-.27*(a-40))/21);
        double brow=bell((a-32)/23)*bell((h-11-.11*(a-31))/10);
        double nose=s.bridge*bell(a/s.bridgeWidth);
        // Rounded alar wings wrap into the cheek. A shallow notch creates
        // the side of the nostril before it joins the septum below.
        nose+=4.75*bell((a-11.13)/5.12)*bell((h+39.22-.14*(a-11))/6.11);
        nose-=1.41*bell((a-8.4)/3.25)*bell((h+42.47-.21*(a-8))/2.59);
        nose+=.86*bell(a/7.1)*bell((h+34.77)/4.48);
        double muzzle=1.35*bell(a/24)*bell((h+60)/14);
        double philtrum=.73*bell((a-4.2)/3.4)*bell((h+50.3)/6.7);
        double corner=1.84*bell((a-24)/5.81)*bell((h+60-.045*px)/5.88);
        double jaw=1.89*bell((a-36)/20)*bell((h+76)/23);
        double fold=bell((a-18+.39*(h+46))/4.64)*bell((h+49)/12.8);
        double temple=bell((a-64)/9.7)*bell((h-6)/19);
        return nose+5.26*cheek+2.16*brow-5.21*socket+muzzle+philtrum-
               corner-jaw-.64*fold-1.79*temple;
    };
    auto front=[&](double px,double h) {
        Section s=section(h);
        double a=px/s.width;
        return s.temple+(s.front-s.temple)*sqrt(std::max(0.,1.-a*a))*(1.+.29*a*a)
               +relief(s,px);
    };

    Mesh mesh;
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
        double rim=bell((k-31)/18)*bell((h+4)/11);
        double nostril=bell((k-8)/5.2)*bell((h+42.5)/3.3);
        Vec tint=blend(explorerSkin,{.621,.434,.345},rim*.45);
        tint=blend(tint,{.489,.295,.229},nostril*.24);
        tint=blend(tint,{.988,.818,.715},.37*bell(k/4.1)*bell((h+34.7)/3.2));
        double trough=bell((h+18.-.011*(k-30)*(k-30))/3.9)*bell((k-25)/13);
        double hollow=bell((h+48.-.4*(k-49))/16.)*bell((k-53)/19.);
        tint=tint*(1.-.037*trough-.037*hollow-.07*smooth(23.,48.,h));
        return tint*(1.+.027*bell((k-38)/17)*bell((h+20)/7)-
            .047*bell((k-13)/5)*bell((h+31)/15)-.062*bell(k/16)*bell((h+73)/4));
    };
    patch(detailed?110:28,detailed?2*last:last,1,[&](double a,double b) {
        double q=b*last;
        int lo=std::min(last-1,int(q));
        auto s=section(mix(contours[lo].level,contours[lo+1].level,q-lo));
        double t=2*a-1, angle=t*(.51+.49*t*t)*tau*.5;
        double dx=sin(angle), dz=cos(angle);
        double px=dx*s.width, h=s.level;
        double pz=s.temple+(dz<0 ? s.rear+s.temple : (s.front-s.temple)*(1.+.29*dx*dx))*dz;
        if (dz>0) pz+=relief(s,px);
        Vec tint=complexion(px,h);
        tint=tint*(.75+.25*smooth(.05,.83,dz));
        tint=tint*(.67+.33*smooth(-109.,-92.,h));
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
            v.material=blend(dye,pigment({.563,.353,.206}),.23+.29*(seed%29)/28.);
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
            double px=15.19+32.85*u;
            double shape=wave*(.643+.357*wave);
            double mid=-6.62+2.39*u+.29*side-.54*bell((u-.096)/.141);
            double top=(8.02-1.72*u+.23*side)*shape;
            double base=(-4.77-1.09*u)*shape;
            double h=mid+(shut ? shape*(-3.84+.014*b) : mix(base,top,b));
            double dx=px-31.35, dy=h+4.33-.31*side;
            double globe=93.8-.153*dx-.027*dx*dx-.027*dy*dy;
            double z=std::max(front(px*side,h)+.41,globe);
            double white=.74+.26*smooth(.0,.72,shape);
            Vec dye=blend({.715,.471,.372},{.984,.948,.894},smooth(.04,.4,shape));
            dye=dye*(white-.48*smooth(.3,.95,b)-.135*bell(b/.164));
            return SamplePoint{{px*side,h,z},dye};
        };
        patch(detailed?28:12,detailed?10:4,side,eye,7);
        for(bool upper:{false,true}) {
            patch(detailed?28:12,detailed?16:6,upper?side:-side,[&](double a,double b) {
                auto rim=eye(a,upper?1.:0.).pos;
                double shape=sin(a*tau*.5);
                double falloff=smooth(.0,.44,shape);
                double span=upper ? (shut?18.8:9.1) : (shut?6.65:6.39);
                double h=rim.y+(upper?1.:-1.)*b*(.31+span*shape);
                double px=rim.x+side*(a-.5)*b*(2.2+2.4*shape);
                double rise=rim.z-front(rim.x,rim.y);
                double lip=falloff*(.96*bell((b-.27)/.238)+.89*bell((b-.087)/.067));
                double d=mix(rise,-.37,smooth(.09,1.,b))+lip;
                if(upper) d-=.64*shape*bell((b-.67)/.148);
                Vec tint=complexion(px,h);
                if(upper) {
                    double crease=bell((b-.712)/.136);
                    tint=blend(tint,{.523,.292,.223},.48*crease*shape);
                    double lash=(1.-smooth(.043,shut?.101:.192,b))*(.32+.68*smooth(.07,.43,a));
                    tint=blend(tint,{.171,.096,.08},lash);
                } else {
                    tint=blend(tint,{.367,.216,.177},.84*bell(b/.118));
                    tint=blend(tint,{.997,.831,.713},.55*bell((b-.177)/.071));
                    tint=blend(tint,{.553,.361,.303},.23*shape*bell((b-.36)/.14));
                }
                tint=blend(tint,complexion(px,h),smooth(.74,1.,b));
                return SamplePoint{{px,h,front(px,h)+d},tint};
            },4,true);
        }
        patch(detailed?28:12,3,side,[&](double a,double b) {
            auto base=eye(a,1.).pos;
            double blade=.006+pow(std::max(0.,sin(a*tau*.5)),.73)*smooth(.12,.57,a);
            double flare=smooth(.52,.85,a)*(1.-smooth(.82,1.,a));
            double h=base.y+b*((shut?.37:1.29)*blade+1.36*flare);
            double px=base.x+side*b*(1.21*blade+2.96*flare);
            double d=base.z+.24+b*(2.94*blade+.63*flare);
            Vec lash=blend({.121,.075,.059},{.281,.169,.103},smooth(.58,1.,b));
            return SamplePoint{{px,h,d},lash};
        });
        // A short, softly angled brow. The two arches have subtly different
        // heights, leaving a little expression even when the head is still.
        patch(detailed?30:10,detailed?6:3,side,[&](double a,double b) {
            double px=11.3+44.21*a+1.9*b, outer=smooth(.59,1.,a);
            double h=10.54+5.01*sin(2.48*a)-5.16*outer+.81*a+side*(.62+1.07*a);
            double thick=(2.63+.29*sin(a*7.7))*(1.-.98*outer)*(.46+.54*smooth(.0,.15,a));
            h+=(2*b-1)*thick+.085*sin(55.*a+side+b*.95);
            double fade=.42*smooth(.52,1.,fabs(2.*b-1.))+.46*bell(a/.106);
            Vec brow=Vec{.249,.144,.106}*(1.+.45*b+.136*sin(a*91.-b*1.9));
            return local(px,h,.52+.52*sin(b*tau*.5),blend(brow,complexion(px,h),fade));
        });
        if(detailed) {
            patch(10,4,side,[&](double a,double b) {
                double px=5.44+7.31*a;
                double arch=sin(a*tau*.5);
                double h=-43.46+1.42*a+.88*arch+(2*b-1)*(.12+1.04*arch);
                return local(px,h,.41,blend(complexion(px,h),{.441,.237,.19},arch*sin(b*tau*.5)));
            });
        }
    }
    patch(detailed?40:16,detailed?16:6,1,[&](double a,double b) {
        double t=a*2-1, side=fabs(t), full=1.-.985*side*side, v=2*b-1;
        double mid=-62.77+3.44*side*side-.31*bell(side/.175)+.31*bell((side-.23)/.184)
                  -.71*bell((side-.53)/.275)+1.44*t;
        double h=mid+v*full*(v<0?8.35:5.21+1.56*bell((side-.29)/.258));
        double px=t*23.64;
        Vec tint=v>0 ? Vec{.769,.462,.376} : Vec{.933,.536,.451};
        tint=blend({.448,.245,.191},tint,smooth(.0,.157+.042*bell(t/.36),fabs(v)));
        tint=blend(tint,{.985,.777,.652},.4*bell((v+.51)/.155)*bell((t-.136)/.26));
        double fade=std::max(smooth(.48,.97,fabs(v)),.87*smooth(.59,1.,side));
        tint=blend(tint,complexion(px,h),fade);
        double depth=.226+full*(1.-v*v)*(1.85+1.11*bell((fabs(v)-.47)/.29));
        return SamplePoint{{px,h,front(px,h)+depth},tint};
    },4,false,true);
    // Store the shared cheek and brow weights in otherwise unused skin
    // coordinates. They deform tissue and inlaid details together at run time.
    for(auto& v:mesh.vertices) {
        if(v.uv.z!=4.f) continue;
        double x=v.pos.x*1000., y=v.pos.y*1000.;
        v.uv.x=float(bell((fabs(x)-22.)/12.)*bell((y+61.)/10.)*(x>0.?1.:.47));
        v.uv.y=float(bell((fabs(x)-32.)/19.)*bell((y-14.)/8.)*(x>0.?1.:.53));
    }
    return mesh;
}

void explorerHead(Tailoring& model,const Visitor& peer,const Basis& body,Vec u,Vec x,Vec f,
                  Vec lateral,Vec forward,double stride,double weight) {
    const bool hatOn=peer.outfit&1;
    double time=peer.clock+peer.id*.827;
    double ease=(1.-std::clamp(peer.movement,0.,1.))*(1.-peer.swim)*(1.-peer.restAmount);
    double pitch=std::clamp(dot(peer.forward,unit(peer.foot)),-.52,.48)+.009*ease*sin(time*1.59);
    Vec vertical=unit(u-f*pitch+x*(.022+.014*weight+.013*ease*sin(time*.87)));
    Vec front=unit(cross(vertical,x+f*(.022*ease*sin(time*.71))));
    Vec right=cross(front,vertical);
    // Pivot near the top of the neck to keep the jaw clear when looking up.
    const Basis head{body.at(0,1.535,.018)+vertical*.059,right,vertical,front};
    auto point=[&](double a,double b,double c){return head.at(a,b,c);};
    static const Mesh face=sculptPortrait(true), distant=sculptPortrait(false);
    static const Mesh asleep=sculptPortrait(true,true), farAsleep=sculptPortrait(false,true);
    auto& mesh=model.mesh;
    const auto& source=model.detail ? face : distant;
    const auto& closed=model.detail ? asleep : farAsleep;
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
    double gazeY=still*(.054*glance(1.17,.81)-.09*glance(4.14,1.22));
    double expression=.00115*still*sin(time*.82);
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
            vertex.uv={(p.x*1000.-30.33*side)/7.89-gazeX,
                       (p.y*1000.+3.96-.32*side)/7.89-gazeY,7.};
        }
        if(p.z>.06f && vertex.uv.z==4.f) {
            p.y+=float(expression*vertex.uv.x+inquiry*vertex.uv.y);
        }
        if (p.y>.05f) p.y=.05f+(hatOn?.83f:.902f)*(p.y-.05f);
        vertex.pos=point(p.x,p.y,p.z);
        vertex.normal=right*n.x+vertical*n.y+front*n.z;
        mesh.vertices.push_back(vertex);
    }
    for (auto index:source.indices) mesh.indices.push_back(offset+index);

    const Vec skin=explorerSkin, chestnut{.272,.147,.109};
    const Vec brass{.899,.637,.284};
    if (model.detail) {
        for (double side : {-1.,1.}) {
            const Basis ear=head.shifted(.071*side,-.025,.008);
            model.material=4;
            model.form(ear,skin,{{-.027,.001,.003,.005},{-.025,.005,.008,.004},
                {-.02,.008,.011,.003},{-.014,.009,.013,.001,0,.91},
                {-.006,.01,.015,-.002,0,.81},{.005,.011,.016,-.003,0,.79},
                {.014,.012,.016,-.004,0,.92},{.021,.011,.015,-.004},
                {.026,.007,.011,-.004},{.029,.002,.004,-.004}},16,0.,
                [side](Vec& p,double& shade,int,double a,double b) {
                    double u=(p.y-.002)*69.;
                    double concha=exp(-u*u-5.*b*b)*std::max(.0,side*a);
                    p.x-=side*.005*concha;
                    shade*=1.-.31*concha;
                });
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
    auto sculptHair=[](Vec dye,bool detail,bool covered) {
        Mesh result;
        Tailoring shape{result,detail,5};
        const Basis scalp{{},{1,0,0},{0,1,0},{0,0,-1}};
        shape.form(scalp,dye*.88,{
            {-.139,.043,.038,-.063,0,.68},{-.105,.07,.055,-.063},
            {-.065,.082,.065,-.059},{-.014,.089,.078,-.045},
            {.024,.09,.091,-.027},{.052,.088,.105,-.006},
            {.079,.082,.101,-.007},{.102,.065,.083,-.006},
            {.118,.046,.059,-.006},{.125,.018,.031,-.004},{.126,.0002,.0003}},48,0.,
            [](Vec& p,double& shade,int j,double a,double b) {
                if (j==3 || j==4) p.z+=.037*smooth(.52,.76,fabs(a))*smooth(.08,.36,b);
                if (j==4) p.y+=.014*b+.007*a;
                if (j==5) p.y+=.012*a-.005*sin(a*7.);
                // Undulate the whole scalp around a curved part. Keeping the
                // section continuous avoids exposed ends across the crown.
                double across=p.x-.018-.089*p.z;
                double part=exp(-across*across*5700.);
                double lift=smooth(.041,.113,p.y);
                double wave=sin(149.*across+53.*p.y-21.*p.z);
                p.y+=lift*(-.001-.006*part+.0012*wave-.078*p.x);
                p.z+=.003*wave*lift;
                shade*=.98+.085*wave+.04*b-.22*part;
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
                return [=](double r,double z,double& light,Vec&) {
                    double ridge=1.-r*r;
                    double sweep=std::clamp(.5+.5*cos(4.1*r+.33),.0,1.);
                    double vein=exp(-50.*(r-.39)*(r-.39));
                    Vec q=p+across*(r*w)+out*(h*(z+.112*r*ridge+.045*vein));
                    light=fade*(.84+.107*z+.068*r+.139*sweep+.07*vein);
                    return scalp.at(q.x,q.y,q.z);
                };
            });
            // Combed waves read as a continuous surface at the crown. Bend
            // the normals slightly toward the scalp where locks overlap.
            for(size_t i=first;i<result.vertices.size();++i) {
                auto& v=result.vertices[i];
                Vec pos=v.pos, n=v.normal;
                Vec out=unit({pos.x*1.38,pos.y*.95,pos.z-.01});
                double w=.61*smooth(-.018,.068,pos.y)*smooth(-.49,.25,dot(n,out));
                v.normal=unit(n*(1.-w)+out*w);
            }
        };
        // One broad wave folds away from the part over the brow. Keep the
        // opposite temple swept back so the face reads asymmetrically.
        // Sweep through the part itself to avoid exposing the starts of
        // several locks where they converge on the hairline.
        lock(dye*1.12,{
            {{.083,-.017,-.051},.0005,.0005},{{.089,.012,-.028},.009,.004},
            {{.088,.028,.008},.017,.007},{{.082,.035,.04},.021,.008},
            {{.073,.045,.063},.019,.007},{{.059,.058,.079},.018,.006},
            {{.045,.064,.091},.018,.005},{{.029,.058,.096},.012,.004,.83},
            {{.017,.062,.103},.017,.006,.97},{{-.006,.064,.109},.024,.008},
            {{-.037,.056,.102},.024,.008,1.05},{{-.061,.039,.092},.017,.007},
            {{-.078,.018,.078},.013,.006},{{-.079,.002,.065},.009,.005},
            {{-.077,-.028,.045},.0004,.0004}});
        if (!covered) {
            lock(dye*1.02,{
                {{.027,.091,.034},.009,.003,.61},{{.01,.109,.049},.024,.006},
                {{-.025,.112,.043},.034,.006},{{-.056,.099,.038},.036,.008},
                {{-.077,.078,.018},.031,.009},{{-.084,.039,.005},.019,.004},
                {{-.089,.005,-.015},.001,.001}});
            lock(dye*1.13,{
                {{.082,-.01,-.07},.0003,.0003},{{.089,.006,-.056},.009,.003},
                {{.088,.033,-.025},.018,.005},{{.086,.05,-.003},.022,.007},
                {{.079,.063,.028},.027,.007},{{.058,.084,.048},.029,.007},
                {{.036,.091,.066},.023,.007},{{.023,.084,.076},.019,.005,.78},
                {{.012,.086,.085},.025,.007,.96},{{-.018,.092,.082},.032,.008,1.06},
                {{-.051,.089,.067},.031,.008},{{-.073,.075,.053},.032,.01},
                {{-.088,.045,.033},.022,.009},{{-.095,.009,.016},.014,.008},
                {{-.095,-.02,.005},.003,.002}});
            if (shape.detail) {
                lock(dye*1.29,{
                    {{.017,.064,.09},.001,.001},{{.002,.087,.099},.006,.002},
                    {{-.023,.091,.099},.007,.002},{{-.051,.083,.087},.007,.003},
                    {{-.072,.065,.071},.005,.002},{{-.086,.045,.055},.0003,.0003}});
                lock(dye*1.31,{
                    {{.028,.061,.094},.001,.001},{{.017,.051,.106},.006,.002},
                    {{-.003,.042,.113},.009,.003},{{-.031,.036,.109},.009,.003},
                    {{-.052,.027,.102},.007,.002},{{-.064,.009,.09},.003,.0018},
                    {{-.062,-.006,.088},.0002,.0002}});
                lock(dye*1.31,{
                    {{.029,.065,.085},.001,.001},{{.037,.072,.093},.005,.0015},
                    {{.059,.066,.084},.004,.002},{{.079,.051,.058},.003,.002},
                    {{.088,.044,.026},.003,.001},{{.091,.03,.002},.0003,.0003}});
            }
        }
        if(!covered && shape.detail) {
            // Fine wisps escape the swept part, breaking the straight line
            // across the brow. Their tips turn away from the eyelashes.
            lock(dye*1.28,{
                {{.023,.057,.098},.001,.0009},{{.017,.044,.106},.0028,.0013},
                {{.006,.033,.112},.0024,.0013},{{-.011,.029,.113},.002,.001},
                {{-.025,.029,.113},.0012,.0008},{{-.039,.024,.109},.00012,.00012}});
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
            {{-.053,.063,.087},.008,.005},{{-.071,.041,.078},.014,.008},
            {{-.076,.011,.072},.014,.008},{{-.071,-.016,.075},.011,.006},
            {{-.069,-.04,.073},.009,.005},{{-.077,-.064,.062},.009,.005},
            {{-.084,-.082,.054},.007,.003},{{-.082,-.101,.06},.004,.002},
            {{-.07,-.111,.058},.0004,.0004}});
        lock(dye*1.14,{
            {{.053,.051,.08},.008,.005},{{.072,.035,.067},.012,.007},
            {{.079,.012,.054},.012,.007},{{.074,-.014,.058},.009,.005},
            {{.076,-.037,.058},.006,.003},{{.077,-.049,.057},.004,.003},
            {{.072,-.061,.059},.0019,.0012},{{.064,-.069,.062},.0003,.0003}});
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
    static const Mesh full=sculptHair(chestnut,true,false), farFull=sculptHair(chestnut,false,false);
    static const Mesh tucked=sculptHair(chestnut,true,true), farTucked=sculptHair(chestnut,false,true);
    const auto& locks=hatOn ? (model.detail?tucked:farTucked) : (model.detail?full:farFull);
    for (auto vertex:locks.vertices) {
        auto p=vertex.pos, n=vertex.normal;
        vertex.pos=point(p.x,p.y,-p.z);
        vertex.normal=right*n.x+vertical*n.y-front*n.z;
        mesh.vertices.push_back(vertex);
    }
    for (auto index:locks.indices) mesh.indices.push_back(uint32_t(hairStart)+index);

    // A continuous curved underlayer keeps the silhouette full. The outer
    // locks turn back along the hood in loose overlapping waves. Their
    // roots follow the head, the tips follow the shoulders with a small lag.
    using Trail=std::array<Vec,8>;
    const Vec drift=lateral*(.01*weight)+forward*(.009*stride);
    auto hairPath=[&](double a,double phase,double lift) {
        double sx=sin(a), sz=-cos(a);
        Vec across=right*cos(a)+front*sin(a);
        Vec out=right*sx+front*sz;
        double sway=sin(4.1*a+.7), bend=sin(7.6*a+phase), wave=cos(5.3*a-.5);
        double edge=smooth(1.25,1.89,fabs(a));
        double lag=.006*sway;
        double trim=.018*edge+.011*sway+.007*bend-.009*wave-.014*edge*sx;
        double drop=lift*(1.17+1.33*sin(phase*1.94))-(lift==0 ? .013+.006*edge : 0.);
        Vec ear=point(.091*sx,-.013,.113*sz-.014)+across*(.003*sway-.005*bend-.009+lift*sin(phase));
        Vec shoulder=body.at(.114*sx+lag+.006*wave,1.494+.008*wave,.141*sz-.018+.012*edge)+drift*.44;
        double follow=.41*(1.-smooth(.04,.39,pitch));
        Vec nape=point(.091*sx,-.072,.123*sz-.015)*follow+
                 (ear*.54+shoulder*.46)*(1.-follow)+across*(.009*wave+.004*bend-.008);
        Vec collar=body.at(.109*sx+lag-.008*wave,1.46+.008*wave,.166*sz-.021+.027*edge)+drift*.76;
        Vec nearEnd=body.at(.11*sx+lag-.004*wave,1.434+.56*trim-.52*drop,.173*sz-.024+.017*edge)+drift;
        Vec end=body.at(.113*sx+lag+.011*wave,1.413+.9*trim-drop,.181*sz-.022+.009*edge)+drift*1.22;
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
        } else end=end+body.vertical*(.008+.005*wave);
        Vec offset=out*lift;
        return Trail{point(.026*sx+.006,.094,.043*sz-.009),
            point(.075*sx,.065+.007*bend,.098*sz-.01)+across*.004+offset*.36,
            ear+offset*.84,nape+offset+across*(lift*.94*bend),
            shoulder+offset*(.94+.32*wave)-across*(lift*.75*bend),
            collar+offset*1.12-across*(lift*bend*.9-.006),
            nearEnd+offset*1.14+across*(lift*bend*.25+.009),
            end+offset*.78+across*(lift*(1.22*bend+.34*wave))};
    };
    auto samplePath=[](const Trail& path,double v) {
        double t=v*7.;
        int i=std::min(6,int(t));
        t-=i;
        Vec a=path[i], b=path[i+1];
        Vec left=(b-path[std::max(0,i-1)])*.5, rightSlope=(path[std::min(i+2,7)]-a)*.5;
        return a+(b-a)*(t*t*(3.-2.*t))+left*(t*(t-1.)*(t-1.))+rightSlope*(t*t*(t-1.));
    };
    const int cols=model.detail?48:20, rows=model.detail?17:8;
    const auto start=uint32_t(mesh.vertices.size());
    const int span=cols+1;
    mesh.vertices.resize(start+span*(rows+1));
    for (int i=0;i<=cols;++i) {
        double a=3.24*(double(i)/cols-.5);
        auto path=hairPath(a,0,0);
        double shade=.815+.093*cos(a*28.)+.067*sin(a*19.);
        for (int j=0;j<=rows;++j) {
            double t=double(j)/rows;
            Vec color=chestnut*(shade*(.85+.21*t));
            mesh.vertices[start+j*span+i]={samplePath(path,t),{},pigment(color),{a*.101,t*.303,5}};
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
    int count=model.detail?18:9;
    for (int j=0;j<count;++j) {
        double phase=j*2.41+.36, curl=sin(phase);
        double a=-1.88+3.76*j/(count-1.)+.032*curl;
        Vec guide=right*cos(a)+front*sin(a);
        double width=(model.detail?.018:.027)*(1.+.26*curl)*(1.-.28*smooth(1.48,1.91,fabs(a)));
        auto path=hairPath(a,phase,.008+.0028*curl);
        Vec tone=chestnut*(1.14+.13*curl+.09*cos(2.59*j));
        auto layer=[&](int steps,int sides,bool wisp) {
            double w=wisp?.0018:width;
            Vec center=path.front();
            model.sweep(tone,sides,steps,w*4.6,[&](int index,double& length) {
                double t=double(index)/(steps-1);
                Vec current=samplePath(path,t);
                Vec next=samplePath(path,std::min(t+.018,1.));
                Vec dir=unit(next-samplePath(path,std::max(t-.018,0.)));
                Vec out=unit(cross(dir,guide)), tangent=cross(out,dir);
                double tip=smooth(.55+.055*curl,1.,t);
                if (wisp) current=current+(out*(.005+.0025*curl)+
                    tangent*(.0075*sin(t*7.+phase)+tip*.008))*smooth(.075,.29,t);
                length+=(current-center).length();
                center=current;
                double size=w*(.04+1.02*smooth(.01,.265,t))*(1.-.98*tip);
                double depth=size*(wisp?.63:.321);
                double sheen=(wisp?1.28:1.04)*(.84+.24*smooth(.1,.7,t));
                return [=](double r,double n,double& light,Vec&) {
                    light=sheen*(.94+.116*n-.095*r);
                    return current+tangent*(size*r)+out*(depth*n);
                };
            });
        };
        layer(model.detail?24:9,model.detail?8:4,false);
        if (model.detail && j%2==0) layer(16,6,true);
    }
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
    auto brim=[](Vec& p,double& shade,int,double a,double b) {
        double r=smooth(.094,.162,sqrt(p.x*p.x+p.z*p.z));
        p.y+=r*(.011*a*a-.008*b*b+.004*a+.004*b+.004*a*b);
        shade*=.956+.062*a-.026*b+.034*sin(3.*a+1.7*b);
    };
    model.form(hat,felt,{{-.004,.073,.086,0,0,.47},{-.004,.105,.119,0,0,.65},
        {-.004,.145,.164,0,0,.82},{-.003,.15,.169,0,0,.86},
        {-.001,.152,.171,0,0,.97},{.002,.151,.17,0,0,1.12},
        {.002,.148,.167,0,0,.82},{.002,.144,.163,0,0,1.06},
        {.002,.114,.134},{.004,.084,.097,0,0,.85}},48,0.,brim);
    model.form(hat,felt,{{.001,.094,.114,0,0,.78},{.021,.091,.112},
        {.044,.09,.106},{.063,.087,.099,0,0,1.04},{.079,.081,.094},
        {.085,.074,.087,0,0,1.08},{.085,.067,.081},{.081,.06,.076,0,0,.97},
        {.076,.051,.062,0,0,.93},{.074,.036,.047,0,0,.88},{.074,.0001,.0001,0,0,.82}},
        48,.035,[](Vec& p,double& shade,int j,double a,double b) {
            double top=smooth(.021,.068,p.y)*smooth(.005,.048,sqrt(p.x*p.x+p.z*p.z));
            double pinch=smooth(.12,.72,b)*sin(3.22*a);
            p.x-=top*pinch*.013*smooth(.008,.03,fabs(p.x));
            p.y+=top*(.006*a*a+.01*b-.0025*a);
            if (j<9) shade*=1.-top*.23*pinch*pinch;
        });
    model.material=3;
    model.form(hat,band,{{.004,.093,.114,0,0,.81},{.006,.095,.116,0,0,1.24},
        {.009,.095,.116},{.021,.093,.114},{.024,.093,.114,0,0,1.28},
        {.025,.091,.112,0,0,.88}},32,.035);
    if (model.detail) {
        model.material=6;
        const Basis pin{hat.at(-.093,.015,.011),hat.front,hat.vertical,hat.right};
        model.form(pin,brass,{{-.01,.003,.002},{-.006,.009,.003},{0,.011,.004},
            {.007,.009,.003},{.011,.002,.001}},12);
        model.material=3;
        model.form(pin.shifted(0,0,-.004),{.185,.476,.455},
            {{-.007,.002,.001},{0,.007,.003},{.007,.002,.001}},8);
    }
}
