// Original explorer portrait. Build the fixed surfaces once in head space.
// Profiles, lid landmarks and lip contours below are authored in millimetres.
Mesh sculptPortrait(bool detailed,bool shut=false) {
    struct Section {
        double level, width, front, rear, temple, bridge, bridgeWidth;
    };
    static constexpr Section contours[] = {
        {-104,.28,66.5,  -66,66.25, 0,  8},
        {-102, 12,  80,  -42,  63,  0,  8},
        { -99, 20,  85,  -17,  52,  0,  8},
        { -95, 28,  88,    6,  40,  0,  8},
        { -90, 36,89.5,   29,  29,  0,  8},
        { -84, 44,89.5,   45,  22,  0,  8},
        { -79, 49,89.7,   55,  18,  0,  8},
        { -74, 53,91.4,   63,  15,  0,  8},
        { -68, 56,  94,   68,  13,  0,  8},
        { -62, 59,95.5,   74,  11,  0,  8},
        { -55, 62,  95,   78,  10,  0,  8},
        { -50, 64,  94,   81,   9, .4,  6},
        { -47, 65,93.5,   82,   9,2.8,5.5},
        { -44, 66,  93,   83,   9,8.8,6.9},
        { -41, 67,  93,   85,   9, 15,8.5},
        { -39, 68,  93,   86,   9, 17,9.6},
        { -37, 69,  93,   87,   9,17.6,9.8},
        { -35, 70,  93,   89,   9,17.2,9.5},
        { -31, 71,93.5,   91,   9, 15,8.8},
        { -26, 73,  94,   93,   9, 13,8.2},
        { -21, 74,  94,   95,   9, 10,7.8},
        { -16, 73,  94,   96,   8,8.7,  8},
        { -12, 73,93.4,   97,   8,7.1,8.3},
        {  -8, 73,  93,   98,   7,5.9,8.6},
        {  -4, 73,  93,   98,   7,4.8,  9},
        {   1, 73,  94,   99,   6,  4, 10},
        {   7, 73,  96,  100,   5,  3, 11},
        {  14, 74,  97,  101,   3,  1, 12},
        {  24, 75,  98,  102,   1,  0, 12},
        {  42, 76,  97,  101,   0,  0, 12},
        {  61, 74,  91,   98,  -3,  0, 12},
        {  79, 67,  79,   88,  -4,  0, 12},
        {  96, 50,  58,   68,  -5,  0, 12},
        { 107, 30,  34,   43,  -5,  0, 12},
        { 112,  2,  -2,    8,  -5,  0, 12}
    };
    constexpr int last = int(std::size(contours)) - 1;
    auto bell=[](double x) { return exp(-x*x); };
    auto blend=[](Vec a,Vec b,double t) { return a+(b-a)*t; };
    auto relief=[&](const Section& s,double px) {
        double a=fabs(px), h=s.level;
        double socket=bell((a-31)/22)*bell((h+4)/13);
        double cheek=bell((a-43)/22)*bell((h+26-.32*(a-41))/17);
        double brow=bell((a-30)/21)*bell((h-10-.13*(a-29))/8);
        double nose=s.bridge*bell(a/s.bridgeWidth)+5.63*bell((a-10.6)/5.5)*bell((h+40.1)/5.3)
                    -1.28*bell((a-8.4)/3.4)*bell((h+44.1)/2.3);
        double mouth=.58*bell((a-4.6)/3.4)*bell((h+53)/7.5)
                    -1.76*bell((a-24)/5.7)*bell((h+62-.09*px)/5.4);
        double jaw=2.95*bell((a-34)/18)*bell((h+79)/22);
        double fold=bell((a-18+.39*(h+46))/3.85)*bell((h+53)/12.5);
        double temple=bell((a-63)/9)*bell((h-5)/18);
        return nose + 4.53*cheek + 2.12*brow - 4.39*socket + mouth - jaw - .38*fold - 1.79*temple;
    };
    // Use the same surface under every inlaid feature. This keeps the lids
    // and lips attached to the cheek planes, even in a three-quarter view.
    auto front=[&](double px,double h) {
        int i=1;
        while (i<last && contours[i].level<h) ++i;
        auto depth=[&](Section s) {
            double a=px/s.width;
            return s.temple + (s.front-s.temple)*sqrt(std::max(0.,1.-a*a))*(1.+.257*a*a)
                   + relief(s,px);
        };
        auto a=contours[i-1], b=contours[i];
        return mix(depth(a),depth(b),(h-a.level)/(b.level-a.level));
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
        double nostril=bell((k-8)/5.2)*bell((h+44)/3.3);
        Vec tint=blend(explorerSkin,{.636,.447,.351},rim*.37);
        tint=blend(tint,{.397,.23,.157},nostril*.38);
        tint=blend(tint,{.988,.818,.715},.31*bell(k/4)*bell((h+35.8)/3.2));
        double trough=bell((h+18.-.011*(k-30)*(k-30))/3.9)*bell((k-25)/13);
        double hollow=bell((h+48.-.4*(k-49))/16.)*bell((k-53)/19.);
        tint=tint*(1.-.037*trough-.037*hollow-.07*smooth(23.,48.,h));
        return tint*(1.+.027*bell((k-38)/17)*bell((h+20)/7)-
            .047*bell((k-13)/5)*bell((h+31)/15)-.052*bell(k/19)*bell((h+74)/4));
    };
    patch(detailed?92:20,detailed?last:last/2,1,[&](double a,double b) {
        auto s=contours[int(round(b*last))];
        double t=2*a-1, angle=t*(.51+.49*t*t)*tau*.5;
        double dx=sin(angle), dz=cos(angle);
        double px=dx*s.width, h=s.level;
        double pz=s.temple+(dz<0 ? s.rear+s.temple : (s.front-s.temple)*(1.+.257*dx*dx))*dz;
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
            if (seed%13!=0) continue;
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
            return SamplePoint{{px*side,y,front(px,y)+rise},tint};
        };
        // Each eye is a shallow convex lens trimmed to an almond opening.
        // The iris gradient, limbal ring and small corneal highlight are
        // baked into this one patch, so there are no overlapping eyeballs.
        auto eye=[&](double a,double b,bool lid) {
            double px=14.8+32.7*a, shape=pow(std::max(.006,sin(a*tau*.5)),.79);
            double mid=-7.07+3.19*a+.26*side;
            double y=mid + shape*mix(-3.63-.79*a,7.18-2.01*a+.16*side,b);
            if (shut) y=mid+shape*(-3.45+.04*b);
            double x0=px-30.82, y0=y+4.12-.26*side;
            double r=sqrt(x0*x0+y0*y0);
            // A warm inner ring gives way to hazel, with light pooling
            // below the pupil and a pair of sky reflections on the cornea.
            Vec iris=blend({.601,.397,.201},{.345,.409,.278},smooth(2.8,5.08,r));
            iris=iris*(.77+.48*smooth(-2.,4.5,-y0)+.084*sin(atan2(y0,x0)*23.+r*.67));
            iris=blend(iris,{.108,.089,.065},smooth(5.19,6.56,r));
            iris=blend({.05,.035,.029},iris,smooth(2.64,3.37,r));
            Vec tint=blend(iris,{.947,.911,.861},smooth(6.42,7.49,r));
            tint=blend({.791,.527,.463},tint,smooth(.02,.51,shape));
            tint=tint*(1.-.38*smooth(.46,1.,b)-.07*bell(b/.19));
            double shine=bell((x0+side*2.37)/1.42)*bell((y0-1.32)/1.19);
            shine+=.64*bell((x0-side*3.32)/.98)*bell((y0+3.33)/.88);
            tint=blend(tint,{.993,.993,1.},smooth(.12,.78,shine));
            double d=(2*b-1);
            if (shut && !lid) return local(px,y,-.1,{.145,.069,.05});
            return local(px,y,(lid?1.23:.94)+shape*(5.3-2.55*d*d),tint);
        };
        patch(detailed?42:12,detailed?18:6,side,[&](double a,double b){return eye(a,b,false);},7);
        for (bool upper : {false,true}) {
            patch(detailed?24:10,detailed?8:3,upper?side:-side,[&](double a,double b) {
                auto edge=eye(a,upper?1.:0.,true);
                double px=fabs(edge.pos.x), shape=sin(a*tau*.5);
                double h=edge.pos.y+(upper?1.:-1.)*(.45+shape*(upper?7.37:4.3))*b;
                if (shut) h+=b*shape*(upper ? 10.59-2.01*a+.16*side : -.18-.79*a);
                double depth=mix(edge.pos.z-front(px,edge.pos.y),-.56,b)+.93*shape*sin(b*tau*.5);
                if (upper) depth-=.48*shape*bell((b-.72)/.13);
                Vec tint=upper ? blend({.648,.428,.314},{.869,.618,.471},sin(b*tau*.5)) :
                                 blend({.837,.589,.466},complexion(px,h),b);
                if (upper) {
                    double lash=shut ? smooth(0.,.137,b) : smooth(.03,.204,b);
                    tint=blend({.172,.093,.065},tint,lash);
                    if (shut) tint=blend(tint,complexion(px,h),.37*lash);
                    tint=tint*(1.-.098*bell((b-.7)/.115));
                } else if (!shut) {
                    tint=blend(tint,{.468,.275,.171},smooth(.38,.91,a)*bell(b/.17));
                }
                tint=blend(tint,complexion(px,h),smooth(.71,.97,b));
                return local(px,h,depth,tint);
            },4,true);
        }
        // Shape the lash line in profile too. The edge sweeps up from the
        // upper lid and folds down with the blink rather than floating.
        patch(detailed?30:12,3,side,[&](double a,double b) {
            auto base=eye(a,1.,true);
            double taper=.015+pow(std::max(0.,sin(a*tau*.5)),.65)*smooth(.04,.52,a);
            double flare=smooth(.64,1.,a)*(1.-smooth(.83,1.,a));
            double px=fabs(base.pos.x)+b*flare*2.81;
            double h=base.pos.y+b*((shut?.37:.64)*taper+1.32*flare);
            double d=base.pos.z-front(fabs(base.pos.x),base.pos.y)+.09+b*(1.87*taper+.24*flare);
            return local(px,h,d,{.136,.075,.052});
        });
        patch(detailed?26:8,detailed?6:3,side,[&](double a,double b) {
            double px=11.7+45.9*a+2.53*b, outer=smooth(.57,1.,a);
            double h=11.28+4.58*sin(a*2.53)-6.6*outer+.82*side+.78*a;
            double thick=(2.98+.26*sin(a*8))*(1.-.964*outer)*(.48+.52*smooth(0.,.18,a));
            h+=(2*b-1)*thick+.145*sin(a*58.+side+b*1.4);
            double fade=.47*smooth(.51,1.,fabs(2.*b-1.))+.37*bell(a/.125);
            auto hair=Vec{.231,.122,.076}*(1.+.58*b+.155*sin(a*97.-b*1.4));
            return local(px,h,.6+sin(b*tau*.5)*.65,blend(hair,complexion(px,h),fade));
        });
        if (detailed) {
            patch(8,3,side,[&](double a,double b) {
                double px=5.35+6.8*a;
                double arch=sin(a*tau*.5);
                double y=-44.9+1.45*a+.67*arch+(2*b-1)*(.08+arch*1.04);
                Vec tint=blend(complexion(px,y),{.27,.097,.078},arch*sin(b*tau*.5));
                return local(px,y,.45,tint);
            });
        }
    }
    patch(detailed?36:14,detailed?14:6,1,[&](double a,double b) {
        double t=a*2-1, side=fabs(t), full=1.-.976*side*side, v=2*b-1;
        double mid=-64.95+1.32*side*side-.58*bell((side-.39)/.25)+.63*t;
        double h=mid+v*full*(v<0?7.73:5.3+1.72*bell((side-.27)/.23));
        double px=t*23.21;
        Vec tint=v>0 ? Vec{.777,.46,.382} : Vec{.902,.552,.462};
        tint=blend({.381,.204,.163},tint,smooth(.0,.195,fabs(v)));
        tint=blend(tint,{.983,.761,.642},.39*bell((v+.54)/.17)*bell((t-.18)/.31));
        tint=blend(tint,complexion(px,h),std::max(smooth(.43,.99,fabs(v)),.58*smooth(.76,1.,side)));
        double depth=.18+full*(1.-v*v)*(1.52+.92*bell((fabs(v)-.43)/.34));
        return SamplePoint{{px,h,front(px,h)+depth},tint};
    },4,false,true);
    return mesh;
}

void explorerHead(Tailoring& model,const Visitor& peer,const Basis& body,Vec u,Vec x,Vec f,
                  Vec lateral,Vec forward,double stride,double weight) {
    const bool hatOn=peer.outfit&1;
    double pitch=std::clamp(dot(peer.forward,unit(peer.foot)),-.52,.48);
    Vec vertical=unit(u-f*pitch+x*(.027+.014*weight));
    Vec front=unit(cross(vertical,x)), right=cross(front,vertical);
    // Pivot near the top of the neck to keep the jaw clear when looking up.
    const Basis head{body.at(0,1.547,.018)+vertical*.059,right,vertical,front};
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
        if (hatOn && p.y>.05f) p.y=.05f+.83f*(p.y-.05f);
        vertex.pos=point(p.x,p.y,p.z);
        vertex.normal=right*n.x+vertical*n.y+front*n.z;
        mesh.vertices.push_back(vertex);
    }
    for (auto index:source.indices) mesh.indices.push_back(offset+index);

    const Vec skin=explorerSkin, chestnut{.299,.155,.115};
    const Vec brass{.899,.637,.284};
    if (model.detail) {
        for (double side : {-1.,1.}) {
            const Basis ear=head.shifted(.071*side,-.025,.008);
            model.material=4;
            model.form(ear,skin,{{-.027,.003,.006,.005},{-.019,.008,.011,.003},
                {-.009,.009,.014,-.002,0,.86},{.007,.012,.016,-.003,0,.72},
                {.017,.012,.016,-.004},{.025,.008,.012,-.004},{.029,.002,.004,-.004}},12);
            model.material=6;
            model.form(ear.shifted(.008*side,-.02,.011),brass,
                {{-.004,.001,.001},{0,.004,.004},{.004,.001,.001}},8);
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
            int cuts=shape.detail?5:1;
            int last=int(path.size())-1;
            Vec prior=path.begin()->center;
            double girth=0;
            for (auto k:path) girth=std::max(girth,k.width);
            shape.sweep(tone,shape.detail?10:6,last*cuts+1,girth*4.7,[&](int i,double& length) {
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
                    double glimmer=std::max(0.,.82-3.*fabs(r+.56));
                    Vec q=p+across*(r*w)+out*(h*(z+.25*r*ridge+.12*glimmer));
                    light=fade*(.84+.12*z+.081*r+.082*ridge+.171*glimmer);
                    return scalp.at(q.x,q.y,q.z);
                };
            });
        };
        // One broad wave folds away from the part over the brow. Keep the
        // opposite temple swept back so the face reads asymmetrically.
        lock(dye*1.14,{
            {{.032,.054,.086},.007,.002,.66},{{.018,.069,.095},.02,.005,.84},
            {{-.009,.071,.103},.028,.008},{{-.039,.063,.1},.025,.007,1.07},
            {{-.067,.048,.086},.021,.006},{{-.084,.025,.062},.015,.006},
            {{-.088,.009,.038},.009,.005},{{-.082,-.023,.025},.0004,.0004}});
        lock(dye*1.05,{
            {{.022,.053,.081},.009,.003,.78},{{.033,.062,.09},.016,.005},
            {{.059,.058,.079},.018,.006},{{.073,.045,.063},.019,.007},
            {{.082,.035,.04},.021,.008},{{.088,.028,.008},.017,.007},
            {{.089,.012,-.028},.009,.004},{{.083,-.017,-.051},.0005,.0005}});
        if (!covered) {
            lock(dye*1.02,{
                {{.027,.094,.034},.009,.003,.57},{{.01,.112,.049},.023,.007},
                {{-.025,.117,.043},.033,.008},{{-.056,.102,.038},.036,.01},
                {{-.077,.078,.018},.031,.009},{{-.084,.039,.005},.019,.004},
                {{-.089,.005,-.015},.001,.001}});
            lock(dye*1.15,{
                {{.031,.073,.072},.01,.005,.69},{{.012,.088,.085},.025,.008,.96},
                {{-.018,.099,.082},.032,.009,1.06},{{-.051,.093,.067},.031,.009},
                {{-.073,.075,.053},.032,.01},{{-.088,.045,.033},.022,.009},
                {{-.095,.009,.016},.014,.008},{{-.095,-.02,.005},.003,.002}});
            lock(dye*1.12,{
                {{.019,.079,.065},.014,.004,.66},{{.032,.09,.065},.022,.008},
                {{.058,.084,.048},.029,.007},{{.079,.063,.028},.027,.007},
                {{.086,.05,-.003},.022,.007},{{.088,.033,-.025},.018,.005},
                {{.089,.006,-.056},.009,.003},{{.082,-.01,-.07},.0003,.0003}});
            if (shape.detail) {
                lock(dye*1.29,{
                    {{.021,.064,.096},.001,.001},{{.002,.087,.099},.006,.002},
                    {{-.023,.091,.099},.007,.002},{{-.051,.083,.087},.007,.003},
                    {{-.072,.065,.071},.005,.002},{{-.086,.045,.055},.0003,.0003}});
                lock(dye*1.31,{
                    {{.017,.061,.098},.001,.001},{{.001,.054,.111},.003,.001},
                    {{-.023,.043,.113},.004,.0015},{{-.051,.035,.101},.004,.0015},
                    {{-.069,.033,.083},.003,.001},{{-.081,.008,.064},.0003,.0003}});
                lock(dye*1.31,{
                    {{.021,.069,.086},.001,.001},{{.037,.072,.093},.005,.0015},
                    {{.059,.066,.084},.004,.002},{{.079,.051,.058},.003,.002},
                    {{.088,.044,.026},.003,.001},{{.091,.03,.002},.0003,.0003}});
            }
        }
        // A full curl at the jaw on one side, a much shorter return by the
        // earring on the other. Thin flyaways break the outline in rim light.
        lock(dye*1.18,{
            {{-.053,.063,.087},.008,.005},{{-.071,.041,.078},.014,.008},
            {{-.08,.01,.063},.015,.01},{{-.076,-.021,.066},.012,.007},
            {{-.073,-.041,.068},.011,.006},{{-.079,-.065,.053},.008,.005},
            {{-.083,-.082,.042},.006,.003},{{-.078,-.098,.045},.004,.002},
            {{-.064,-.113,.058},.0004,.0004}});
        lock(dye*1.14,{
            {{.053,.051,.08},.008,.005},{{.072,.035,.067},.012,.007},
            {{.079,.012,.049},.013,.008},{{.074,-.014,.049},.009,.005},
            {{.073,-.035,.052},.006,.004},{{.078,-.052,.047},.003,.002},
            {{.079,-.066,.038},.0004,.0004}});
        if (shape.detail) {
            lock(dye*1.45,{
                {{-.053,.049,.094},.001,.0008},{{-.067,.024,.086},.002,.001},
                {{-.069,-.003,.079},.002,.001},{{-.065,-.028,.081},.0015,.001},
                {{-.067,-.047,.079},.001,.0008},{{-.076,-.066,.066},.0003,.0003}});
            lock(dye*1.27,{
                {{.054,.059,.073},.001,.0005},{{.065,.039,.078},.002,.001},
                {{.068,.018,.072},.002,.001},{{.067,-.003,.069},.001,.0007},
                {{.069,-.015,.067},.0002,.0002}});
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
        Vec offset=out*lift;
        return Trail{point(.061*sx,.091,.074*sz-.011),
            point(.085*sx,.049,.104*sz-.008)+across*.006+offset*.41,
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
        double a=3.88*(double(i)/cols-.5);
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
    int count=model.detail?16:9;
    for (int j=0;j<count;++j) {
        double phase=j*2.41+.36, curl=sin(phase);
        double a=-1.88+3.76*j/(count-1.)+.032*curl;
        Vec guide=right*cos(a)+front*sin(a);
        double width=(model.detail?.019:.027)*(1.+.26*curl);
        auto path=hairPath(a,phase,.009+.003*curl);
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
                double tip=smooth(.63+.06*curl,1.,t);
                if (wisp) current=current+out*(.005+.0025*curl)+
                    tangent*(.0075*sin(t*7.+phase)+tip*.008);
                length+=(current-center).length();
                center=current;
                double size=w*(.54+.52*smooth(0.,.28,t))*(1.-.975*tip);
                double depth=size*(wisp?.67:.354);
                double sheen=(wisp?1.33:1.04)*(.8+.29*smooth(.1,.7,t));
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
    const Basis hat{point(.001,.041,-.003),right,unit(vertical-front*.019),unit(front+vertical*.019)};
    const Vec felt{.758,.551,.354}, band{.406,.218,.139};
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
