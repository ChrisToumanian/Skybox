// Original explorer portrait. Build the fixed surfaces once in head space.
// Profiles, lid landmarks and lip contours below are authored in millimetres.
Mesh sculptPortrait(bool detailed,bool shut=false) {
    struct Section {
        double level, width, front, rear, temple, bridge, bridgeWidth;
    };
    static constexpr Section contours[] = {
        {-109,.28,66.5,  -66,66.25, 0,  8},
        {-107, 15,  80,  -42,  63,  0,  8},
        {-103, 24,  86,  -17,  52,  0,  8},
        { -98, 32,  89,    6,  40,  0,  8},
        { -92, 41,90.5,   29,  29,  0,  8},
        { -85, 48,  90,   45,  22,  0,  8},
        { -80, 52,90.5,   55,  18,  0,  8},
        { -75, 55,  93,   63,  15,  0,  8},
        { -69, 58,  95,   68,  13,  0,  8},
        { -63, 60,  96,   74,  11,  0,  8},
        { -56, 62,  95,   78,  10,  0,  8},
        { -51, 63,  94,   81,   9, .7,  6},
        { -48, 64,93.5,   82,   9,3.8,5.5},
        { -45, 65,  93,   83,   9, 10,6.6},
        { -42, 66,  93,   85,   9, 16,8.6},
        { -39, 67,  93,   87,   9, 19,9.7},
        { -36, 68,  93,   89,   9, 19,9.6},
        { -32, 69,93.5,   91,   9, 17,8.9},
        { -27, 71,  94,   93,   9, 14,8.2},
        { -21, 72,  94,   95,   9, 11,7.8},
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
        double socket=bell((a-31)/20)*bell((h+4)/13);
        double cheek=bell((a-42)/20)*bell((h+26-.32*(a-41))/17);
        double brow=bell((a-30)/21)*bell((h-10-.13*(a-29))/8);
        double nose=s.bridge*bell(a/s.bridgeWidth)+7.35*bell((a-11.2)/5.1)*bell((h+41.4)/5.3)
                    -1.6*bell((a-8.4)/3.4)*bell((h+45.3)/2.3);
        double mouth=.93*bell((a-4.6)/3.4)*bell((h+54)/7.5)
                    -1.44*bell((a-24)/5.7)*bell((h+66)/6.5);
        double jaw=3.65*bell((a-34)/18)*bell((h+79)/22);
        double fold=bell((a-18+.39*(h+46))/3.85)*bell((h+53)/12.5);
        double temple=bell((a-63)/9)*bell((h-5)/18);
        return nose + 5.02*cheek + 1.94*brow - 4.62*socket + mouth - jaw - .76*fold - 1.79*temple;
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
    auto patch=[&](int cols,int rows,int sign,auto point,int material=4,bool eyelid=false) {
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
                if (eyelid) {
                    // Feather the outer lid into the underlying socket to
                    // avoid a hard shadow at the cheek and brow.
                    Vec p=at(i,j)*1000.;
                    Vec socket{front(p.x-.5,p.y)-front(p.x+.5,p.y),
                               front(p.x,p.y-.5)-front(p.x,p.y+.5),1.};
                    n=unit(blend(n,unit(socket),.21+.76*smooth(.045,.85,double(j)/rows)));
                }
                mesh.vertices[k].normal=n;
                if (i==cols || j==rows) continue;
                uint32_t next=k+1, above=k+pitch;
                if (sign<0) std::swap(next,above);
                mesh.indices.insert(mesh.indices.end(),{k,above,next,next,above,k+pitch+1});
            }
    };
    Vec skin{.90,.58,.405};
    auto complexion=[&](double px,double h) {
        double k=fabs(px);
        double flush=bell((k-43)/23)*bell((h+29-.31*(k-41))/16)+.51*bell(k/16)*bell((h+40)/9);
        double rim=bell((k-31)/18)*bell((h+4)/11);
        double nostril=bell((k-8)/5.2)*bell((h+45)/3.3);
        Vec tint=blend(skin,{.942,.448,.372},flush*.48);
        tint=blend(tint,{.564,.282,.228},rim*.53);
        tint=blend(tint,{.39,.187,.118},nostril*.49);
        double trough=bell((h+18.-.011*(k-30)*(k-30))/3.9)*bell((k-25)/13);
        double hollow=bell((h+48.-.4*(k-49))/16.)*bell((k-53)/19.);
        tint=tint*(1.-.073*trough-.067*hollow-.07*smooth(23.,48.,h));
        return tint*(1.+.05*bell((k-34)/17)*bell((h+20)/7)-
            .079*bell((k-13)/5)*bell((h+31)/15)-.07*bell(k/19)*bell((h+80)/4));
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
        tint=tint*(.67+.33*smooth(-114.,-97.,h));
        return SamplePoint{{px,h,pz},tint};
    });
    // A few sun freckles over the bridge and cheekbones. Tint a new
    // interior point in the existing surface, with no floating decals.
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
            v.material=blend(dye,pigment({.48,.245,.144}),.26+.29*(seed%29)/28.);
            auto k=uint32_t(mesh.vertices.size());
            mesh.vertices.push_back(v);
            mesh.indices[i+2]=k;
            mesh.indices.insert(mesh.indices.end(),{b,c,k,c,a,k});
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
            double px=15.3+30.4*a, shape=pow(std::max(.006,sin(a*tau*.5)),.84);
            double mid=-6.7+2.8*a+.28*side;
            double y=mid + shape*mix(-3.2-.79*a,5.71-2.06*a+.10*side,b);
            if (shut) y=mid+shape*(-2.52+.04*b);
            double x0=px-30.7, y0=y+4.39-.28*side;
            double r=sqrt(x0*x0+y0*y0);
            Vec iris=blend({.612,.423,.218},{.334,.406,.275},smooth(2.5,4.9,r));
            iris=blend(iris,{.125,.089,.077},smooth(4.55,5.45,r));
            iris=blend({.076,.049,.047},iris,smooth(2.14,2.96,r));
            Vec tint=blend(iris,{.818,.746,.689},smooth(5.63,6.49,r));
            tint=blend({.635,.327,.282},tint,smooth(.02,.42,shape));
            tint=tint*(1.-.36*smooth(.49,1.,b)-.13*bell(b/.21));
            double shine=bell((x0+side*1.94)/1.06)*bell((y0-1.32)/.84);
            tint=blend(tint,{.99,.95,.876},shine);
            double d=(2*b-1);
            if (shut && !lid) return local(px,y,-.1,{.145,.069,.05});
            return local(px,y,(lid?1.42:1.04)+shape*(3.95-1.35*d*d),tint);
        };
        patch(detailed?30:10,detailed?12:4,side,[&](double a,double b){return eye(a,b,false);},7);
        for (bool upper : {false,true}) {
            patch(detailed?24:10,detailed?8:3,upper?side:-side,[&](double a,double b) {
                auto edge=eye(a,upper?1.:0.,true);
                double px=fabs(edge.pos.x), shape=sin(a*tau*.5);
                double h=edge.pos.y+(upper?1.:-1.)*(.45+shape*(upper?6.3:4.1))*b;
                if (shut) h+=b*shape*(upper ? 8.19-2.06*a+.10*side : -.68-.79*a);
                double depth=mix(edge.pos.z-front(px,edge.pos.y),-.56,b)+.93*shape*sin(b*tau*.5);
                if (upper) depth-=.71*shape*bell((b-.72)/.13);
                Vec tint=upper ? blend({.625,.335,.25},{.773,.427,.325},sin(b*tau*.5)) :
                                 blend({.688,.378,.29},complexion(px,h),b);
                if (upper) {
                    double lash=shut ? smooth(0.,.137,b) : smooth(.14,.32,b);
                    tint=blend({.116,.064,.058},tint,lash);
                    if (shut) tint=blend(tint,complexion(px,h),.37*lash);
                    tint=tint*(1.-.18*bell((b-.7)/.115));
                }
                tint=blend(tint,complexion(px,h),smooth(.71,.97,b));
                return local(px,h,depth,tint);
            },4,true);
        }
        patch(detailed?26:8,detailed?6:3,side,[&](double a,double b) {
            double px=11.4+44.8*a+1.8*b, outer=smooth(.59,1.,a);
            double h=10.7+4.52*sin(a*2.62)-6.76*outer+.93*side+.68*a;
            double thick=(2.73+.31*sin(a*8))*(1.-.88*outer)*(.61+.39*smooth(0.,.16,a));
            h+=(2*b-1)*thick+.27*sin(a*58.+side+b*1.4);
            double fade=.49*smooth(.5,1.,fabs(2.*b-1.))+.28*bell(a/.16);
            auto hair=Vec{.259,.141,.093}*(1.+.41*b+.117*sin(a*97.-b*1.4));
            return local(px,h,.6+sin(b*tau*.5)*.65,blend(hair,complexion(px,h),fade));
        });
        if (detailed) {
            patch(8,3,side,[&](double a,double b) {
                double px=5.35+6.8*a;
                double arch=sin(a*tau*.5);
                double y=-46.2+1.45*a+.67*arch+(2*b-1)*(.08+arch*1.04);
                Vec tint=blend(complexion(px,y),{.27,.097,.078},arch*sin(b*tau*.5));
                return local(px,y,.45,tint);
            });
        }
    }
    patch(detailed?28:14,detailed?10:4,1,[&](double a,double b) {
        double t=a*2-1, side=fabs(t), full=1.-.985*side*side, v=2*b-1;
        double mid=-67.2+1.67*side*side-.79*bell((side-.36)/.21)+.49*t;
        double h=mid+v*full*(v<0?7.53:4.59+2.52*bell((side-.25)/.21));
        double px=t*24.7;
        Vec tint=v>0 ? Vec{.722,.338,.278} : Vec{.864,.437,.375};
        tint=blend({.388,.166,.133},tint,smooth(.01,.22,fabs(v)));
        tint=tint*(1.+.095*bell((v+.57)/.16)*bell((t-.16)/.41));
        tint=blend(tint,complexion(px,h),smooth(.71,1.,fabs(v))*.85);
        double depth=.37+full*(1.-v*v)*(2.66+2.35*bell((fabs(v)-.47)/.29));
        return SamplePoint{{px,h,front(px,h)+depth},tint};
    });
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

    const Vec skin{.90,.58,.405}, chestnut{.268,.154,.105};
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
    model.form(head,chestnut*.88,{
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
            double across=p.x-.012-.087*p.z;
            double part=exp(-across*across*5700.);
            double lift=smooth(.041,.113,p.y);
            double wave=sin(149.*across+53.*p.y-21.*p.z);
            p.y+=lift*(.001-.005*part+.0012*wave-.026*p.x);
            p.z+=.003*wave*lift;
            shade*=.98+.085*wave+.04*b-.22*part;
        });
    // Asymmetric side part. The long, lifted wave on the left sweeps
    // across the forehead. The short side lies flatter against the temple.
    model.cord(chestnut*1.11,vertical,{
        {point(.023,.055,.094),.002,.002,.71},
        {point(.016,.059,.099),.009,.004,.87},
        {point(.004,.061,.102),.014,.005},
        {point(-.014,.06,.101),.017,.006},
        {point(-.033,.054,.096),.017,.006},
        {point(-.052,.044,.086),.015,.005},
        {point(-.068,.03,.071),.011,.005},
        {point(-.076,.019,.052),.007,.003},
        {point(-.082,-.002,.022),.001,.001}},12);
    model.cord(chestnut*1.06,vertical,{
        {point(.017,.055,.092),.005,.003,.71},
        {point(.027,.056,.096),.008,.004,.86},
        {point(.039,.054,.094),.012,.005},
        {point(.051,.048,.087),.014,.006},
        {point(.063,.036,.077),.013,.005},
        {point(.071,.026,.065),.011,.005},
        {point(.079,.017,.045),.008,.004},
        {point(.082,.008,.021),.001,.001}},10);
    if (!hatOn && model.detail) {
        model.cord(chestnut*1.12,vertical,{
            {point(.017,.057,.098),.001,.001,.76},
            {point(.009,.067,.101),.004,.002,.9},
            {point(-.005,.075,.1),.007,.003},
            {point(-.021,.077,.095),.01,.004},
            {point(-.042,.074,.084),.012,.005},
            {point(-.059,.064,.068),.012,.005},
            {point(-.072,.052,.047),.01,.004},
            {point(-.08,.036,.024),.002,.002}},10);
        model.cord(chestnut*1.19,vertical,{
            {point(.021,.057,.095),.001,.001,.73},
            {point(.026,.067,.097),.003,.002},
            {point(.035,.073,.092),.006,.003},
            {point(.048,.072,.082),.009,.004},
            {point(.063,.064,.064),.011,.004},
            {point(.076,.047,.041),.008,.004},
            {point(.083,.032,.013),.002,.001}},10);
        model.cord(chestnut*1.31,vertical,{
            {point(.009,.058,.105),.001},
            {point(-.006,.051,.107),.002,.001},
            {point(-.019,.045,.106),.003,.001},
            {point(-.034,.041,.101),.002,.001},
            {point(-.051,.036,.092),.0014,.001},
            {point(-.066,.03,.076),.0003}},6);
    }
    for (double side : {-1.,1.}) {
        model.cord(chestnut*1.09,front,{{point(.048*side,.065,.072),.017,.007},
            {point(.067*side,.045,.061),.019,.01},{point(.078*side,.027,.042),.017,.009},
            {point(.082*side,.01,.032),.015,.007},{point(.083*side,-.009,.022),.008,.005},
            {point(.082*side,-.029,.019),.001,.001}},6);
        model.cord(chestnut,front,{{point(.066*side,.045,.063),.012,.009},
            {point(.074*side,.022,.051),.013,.009},{point(.076*side,.003,.042),.009,.006},
            {point(.074*side,-.023,.045),.006,.005},{point(.077*side,-.038,.041),.004,.003},
            {point(.073*side,-.059,.046),.0005,.0005}},6);
        if (model.detail) {
            // Looser strands frame the cheek. The long lock separates
            // from the ear, then turns lightly inward at the jaw.
            double bend=.009*side;
            model.cord(chestnut*1.23,front,{{point(.056*side,.047,.084),.003,.003},
                {point(.067*side,.036,.077),.007,.005},
                {point(.073*side,.02,.067),.009,.006},
                {point(.073*side,.002,.061),.008,.005},
                {point(.07*side,-.017,.061),.007,.004},
                {point(.068*side,-.034,.065),.006,.003},
                {point(.069*side,-.05,.064),.005,.003},
                {point(.073*side,-.066+bend,.056),.003,.002},
                {point(.071*side,-.081+bend,.052),.002,.001},
                {point(.065*side,-.092+bend,.054),.0002}},8);
            model.cord(chestnut*1.48,front,{{point(.046*side,.046,.089),.001},
                {point(.057*side,.036,.085),.0015},
                {point(.065*side,.021,.077),.0013},
                {point(.067*side,.008,.071),.0011},
                {point(.065*side,-.009,.071),.0008},
                {point(.063*side,-.022,.072),.0003}},4);
        }
    }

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
        double trim=.009*edge+.012*sway+.009*bend-.007*wave-.015*edge*sx;
        double drop=lift*(1.17+1.33*sin(phase*1.94))-(lift==0 ? .013+.006*edge : 0.);
        Vec ear=point(.091*sx,-.013,.113*sz-.014)+across*(.003*sway-.005*bend-.009+lift*sin(phase));
        Vec shoulder=body.at(.106*sx+lag,1.494+.008*wave,.14*sz-.018)+drift*.44;
        double follow=.41*(1.-smooth(.04,.39,pitch));
        Vec nape=point(.091*sx,-.072,.123*sz-.015)*follow+
                 (ear*.54+shoulder*.46)*(1.-follow)+across*(.009*wave+.004*bend-.008);
        Vec collar=body.at(.103*sx+lag,1.46+.008*wave,.166*sz-.021+.019*edge)+drift*.76;
        Vec nearEnd=body.at(.112*sx+lag+.009*wave,1.434+.56*trim-.52*drop,.184*sz-.024+.026*edge)+drift;
        Vec end=body.at(.104*sx+lag+.014*wave,1.413+.9*trim-drop,.177*sz-.022+.031*edge)+drift*1.22;
        Vec offset=out*lift;
        return Trail{point(.061*sx,.091,.074*sz-.011),
            point(.085*sx,.049,.104*sz-.008)+across*.006+offset*.41,
            ear+offset*.84,nape+offset+across*(lift*.94*bend),
            shoulder+offset*(.94+.32*wave)-across*(lift*.75*bend),
            collar+offset*1.12-across*(lift*bend*.9-.006),
            nearEnd+offset*1.14+across*(lift*bend*.25+.009),
            end+offset*.78+across*(lift*(1.41*bend+.39*wave))};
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
        double width=(model.detail?.014:.024)*(1.+.32*curl);
        auto path=hairPath(a,phase,.009+.003*curl);
        Vec tone=chestnut*(1.14+.13*curl+.09*cos(2.59*j));
        auto layer=[&](int steps,int sides,bool wisp) {
            double w=wisp?.00275:width;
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
                double depth=size*(wisp?.67:.253);
                double sheen=(wisp?1.25:.98)*(.82+.23*smooth(.1,.7,t));
                return [=](double r,double n,double& light,Vec&) {
                    light=sheen*(.94+.116*n-.095*r);
                    return current+tangent*(size*r)+out*(depth*n);
                };
            });
        };
        layer(model.detail?17:9,model.detail?6:4,false);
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
