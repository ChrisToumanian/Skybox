// Original explorer portrait. Build the fixed surfaces once in head space.
// Profiles, lid landmarks and lip contours below are authored in millimetres.
Mesh sculptPortrait(bool detailed) {
    struct Section {
        double level, width, front, rear, temple, bridge, bridgeWidth;
    };
    static constexpr Section contours[] = {
        {-112,.28,67.5,  -67,67.25, 0,  8},
        {-110, 20,  83,  -42,  63,  0,  8},
        {-106, 28,  88,  -17,  52,  0,  8},
        {-101, 36,  90,    6,  40,  0,  8},
        { -95, 42,  91,   29,  29,  0,  8},
        { -88, 48,  90,   45,  22,  0,  8},
        { -83, 51,  90,   55,  18,  0,  8},
        { -77, 54,  93,   63,  15,  0,  8},
        { -71, 57,  94,   68,  13,  0,  8},
        { -65, 60,  95,   74,  11,  0,  8},
        { -58, 62,  95,   78,  10,  0,  8},
        { -53, 64,  94,   81,   9,  3,  6},
        { -49, 65,  93,   83,   9, 13,  8},
        { -45, 67,  93,   85,   9, 21, 10},
        { -41, 68,  93,   87,   9, 23, 10},
        { -37, 69,  93,   89,   9, 22, 10},
        { -30, 71,  94,   92,   9, 18,  9},
        { -23, 72,  94,   94,   9, 14,  9},
        { -16, 72,  93,   96,   8, 11,  9},
        { -11, 72,  93,   97,   8,  9,  9},
        {  -5, 72,  93,   98,   7,  8,  9},
        {   1, 72,  94,   99,   6,  6, 10},
        {   7, 73,  96,  100,   5,  4, 11},
        {  14, 74,  98,  101,   3,  2, 12},
        {  24, 75,  99,  102,   1,  0, 12},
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
        double socket=bell((a-32)/19)*bell((h+4)/12);
        double cheek=bell((a-43)/18)*bell((h+25-.29*(a-43))/16);
        double nose=s.bridge*bell(a/s.bridgeWidth) + 8.4*bell((a-11)/5.7)*bell((h+45)/5.6);
        double mouth=1.4*bell((a-5)/3.6)*bell((h+59)/6.5)
                    - 1.8*bell((a-23)/4)*bell((h+69)/6);
        return nose + 4.7*cheek - 5.15*socket + mouth;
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
    auto patch=[&](int cols,int rows,int sign,auto point) {
        auto first=uint32_t(mesh.vertices.size());
        int pitch=cols+1;
        for (int j=0;j<=rows;++j)
            for (int i=0;i<=cols;++i) {
                double a=double(i)/cols, b=double(j)/rows;
                auto q=point(a,b);
                mesh.vertices.push_back({q.pos*.001,{},pigment(q.color),{a,b,4}});
            }
        auto at=[&](int i,int j) { return Vec(mesh.vertices[first+j*pitch+i].pos); };
        for (int j=0;j<=rows;++j)
            for (int i=0;i<=cols;++i) {
                auto k=first+j*pitch+i;
                Vec across=at(std::min(i+1,cols),j)-at(std::max(0,i-1),j);
                Vec along=at(i,std::min(j+1,rows))-at(i,std::max(0,j-1));
                mesh.vertices[k].normal=unit(cross(across,along)*sign);
                if (i==cols || j==rows) continue;
                uint32_t next=k+1, above=k+pitch;
                if (sign<0) std::swap(next,above);
                mesh.indices.insert(mesh.indices.end(),{k,above,next,next,above,k+pitch+1});
            }
    };
    Vec skin{.90,.58,.405};
    patch(detailed?56:20,detailed?last:last/2,1,[&](double a,double b) {
        auto s=contours[int(round(b*last))];
        double t=2*a-1, angle=t*(.51+.49*t*t)*tau*.5;
        double dx=sin(angle), dz=cos(angle);
        double px=dx*s.width, h=s.level;
        double pz=s.temple+(dz<0 ? s.rear+s.temple : (s.front-s.temple)*(1.+.257*dx*dx))*dz;
        double k=fabs(px);
        if (dz>0) pz+=relief(s,px);
        double flush=bell((k-43)/23)*bell((h+29)/15)+.5*bell(k/16)*bell((h+42)/9);
        double rim=bell((k-31)/18)*bell((h+4)/11);
        double nostril=bell((k-8)/3.7)*bell((h+49)/2.8);
        Vec tint=blend(skin,{.946,.484,.377},flush*.58);
        tint=blend(tint,{.593,.301,.237},rim*.57);
        tint=blend(tint,{.282,.116,.088},nostril*.63);
        tint=tint*(.75+.25*smooth(.05,.83,dz));
        tint=tint*(.67+.33*smooth(-114.,-97.,h));
        return SamplePoint{{px,h,pz},tint};
    });
    for (int side : {-1,1}) {
        auto local=[&](double px,double y,double rise,Vec tint) {
            return SamplePoint{{px*side,y,front(px,y)+rise},tint};
        };
        // Each eye is a shallow convex lens trimmed to an almond opening.
        // The iris gradient, limbal ring and small corneal highlight are
        // baked into this one patch, so there are no overlapping eyeballs.
        auto eye=[&](double a,double b,bool lid) {
            double px=15.+31.*a, shape=pow(std::max(.006,sin(a*tau*.5)),.82);
            double mid=-7.+3.*a, y=mid + shape*mix(-3.95,5.1-.65*a,b);
            double x0=px-30.6, y0=y+4.96;
            double r=sqrt(x0*x0+y0*y0);
            Vec iris=blend({.45,.252,.117},{.245,.304,.205},smooth(2.,5.,r));
            iris=blend(iris,{.104,.066,.058},smooth(4.5,5.55,r));
            iris=blend({.078,.051,.05},iris,smooth(2.2,3.5,r));
            Vec tint=blend(iris,{.911,.819,.738},smooth(5.75,6.62,r));
            tint=tint*(1.-.26*smooth(.52,1.,b));
            double shine=bell((x0+side*1.94)/1.03)*bell((y0-1.72)/1.15);
            tint=blend(tint,{.99,.95,.876},shine);
            double d=(2*b-1);
            return local(px,y,(lid?1.32:.92)+shape*(3.03-1.12*d*d),tint);
        };
        patch(detailed?28:10,detailed?11:4,side,[&](double a,double b){return eye(a,b,false);});
        for (bool upper : {false,true}) {
            patch(detailed?20:10,detailed?4:2,upper?side:-side,[&](double a,double b) {
                auto edge=eye(a,upper?1.:0.,true);
                double px=fabs(edge.pos.x), shape=sin(a*tau*.5);
                double h=edge.pos.y+(upper?1.:-1.)*(.45+shape*(upper?6.3:4.1))*b;
                double depth=mix(edge.pos.z-front(px,edge.pos.y),.4,b)+.9*shape*sin(b*tau*.5);
                Vec tint=upper ? blend({.625,.335,.25},{.773,.427,.325},sin(b*tau*.5)) :
                                 blend({.754,.404,.314},skin,b);
                if (upper) tint=blend({.135,.073,.059},tint,smooth(.2,.52,b));
                return local(px,h,depth,tint);
            });
        }
        patch(detailed?16:8,2,side,[&](double a,double b) {
            double px=13+42*a, outer=smooth(.62,1.,a);
            double h=10.7+10.5*a-17.*std::max(0.,a-.615)-5.2*outer+1.23*side;
            double thick=(2.68+.57*sin(a*8))*(1.-.94*outer)*(.54+.46*smooth(0.,.15,a));
            return local(px,h+(2*b-1)*thick,.89+sin(b*tau*.5)*.72,
                         Vec{.246,.138,.102}*(1.+.58*b+.45*bell(a/.18)));
        });
    }
    patch(detailed?28:14,detailed?10:4,1,[&](double a,double b) {
        double t=a*2-1, side=fabs(t), full=1.-.985*side*side, v=2*b-1;
        double mid=-72.4+3.3*side*side-.56*bell((side-.36)/.21);
        double h=mid+v*full*(v<0?6.9:4.7+2.8*bell((side-.285)/.21));
        double px=t*22.9;
        Vec tint=v>0 ? Vec{.655,.275,.217} : Vec{.816,.388,.303};
        tint=blend({.342,.123,.101},tint,smooth(.01,.23,fabs(v)));
        tint=blend(tint,skin,smooth(.8,1.,fabs(v))*.58);
        double depth=.74+full*(1.-v*v)*(1.65+1.9*bell((fabs(v)-.47)/.29));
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
    auto& mesh=model.mesh;
    const auto& source=model.detail ? face : distant;
    auto offset=uint32_t(mesh.vertices.size());
    for (auto vertex:source.vertices) {
        auto p=vertex.pos, n=vertex.normal;
        vertex.pos=point(p.x,p.y,p.z);
        vertex.normal=right*n.x+vertical*n.y+front*n.z;
        mesh.vertices.push_back(vertex);
    }
    for (auto index:source.indices) mesh.indices.push_back(offset+index);

    const Vec skin{.90,.58,.405}, chestnut{.232,.133,.096};
    const Vec brass{.899,.637,.284};
    if (model.detail) {
        for (double side : {-1.,1.}) {
            const Basis ear=head.shifted(.071*side,-.025,.008);
            model.material=4;
            model.form(ear,skin,{{-.027,.003,.006,.005},{-.019,.008,.011,.003},
                {-.009,.009,.014,-.002,0,.86},{.007,.012,.016,-.003,0,.72},
                {.017,.012,.016,-.004},{.025,.008,.012,-.004},{.029,.002,.004,-.004}},12);
            model.material=3;
            model.form(ear.shifted(.008*side,-.02,.011),brass,
                {{-.004,.001,.001},{0,.004,.004},{.004,.001,.001}},8);
        }
    }
    // The darker underlayer fills the crown and nape. A broken side part
    // and a few fine, swept locks frame the temples beneath the hat.
    model.material=5;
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
            p.y+=lift*(.004-.008*part+.0018*wave-.034*p.x);
            p.z+=.003*wave*lift;
            shade*=.98+.085*wave+.04*b-.22*part;
        });
    if (!hatOn && model.detail) {
        model.cord(chestnut*1.12,vertical,{{point(.019,.064,.097),.001},
            {point(.005,.071,.099),.007,.004},{point(-.021,.073,.096),.012,.005},
            {point(-.046,.067,.084),.013,.005},{point(-.066,.052,.067),.009,.004},
            {point(-.081,.029,.037),.001}},8);
        model.cord(chestnut*.99,vertical,{{point(.015,.079,.091),.001},
            {point(-.011,.089,.09),.006,.003},{point(-.039,.087,.078),.01,.004},
            {point(-.063,.07,.058),.009,.004},{point(-.078,.046,.039),.001}},8);
    }
    for (double side : {-1.,1.}) {
        double raised=.005*side;
        model.cord(chestnut*1.18,vertical,{{point(.018,.073,.087),.009,.006},
            {point(.034*side,.06+raised,.095),.013,.009},
            {point(.055*side,.047+raised,.083),.016,.01},
            {point(.069*side,.033+raised,.064),.015,.009},
            {point(.076*side,.017,.043),.011,.008}},8);
        model.cord(chestnut*1.09,front,{{point(.048*side,.065,.072),.017,.007},
            {point(.067*side,.045,.061),.019,.01},{point(.078*side,.027,.042),.017,.009},
            {point(.082*side,.01,.032),.015,.007},{point(.083*side,-.009,.022),.008,.005},
            {point(.082*side,-.029,.019),.001,.001}},6);
        model.cord(chestnut,front,{{point(.066*side,.045,.063),.012,.009},
            {point(.074*side,.022,.051),.013,.009},{point(.076*side,.003,.042),.009,.006},
            {point(.074*side,-.023,.045),.006,.005},{point(.077*side,-.038,.041),.004,.003},
            {point(.073*side,-.059,.046),.0005,.0005}},6);
        if (model.detail) {
            model.cord(chestnut*1.43,front,{{point(.06*side,.051,.083),.0025,.0015},
                {point(.069*side,.035,.069),.002,.002},
                {point(.069*side,.015,.065),.0018,.0012},
                {point(.067*side,.001,.062),.001,.001},
                {point(.067*side,-.014,.061),.0003,.0003}},4);
        }
    }

    // Overlapping, flat locks flow from the skull onto the hood. The top
    // follows the gaze, the ends follow the shoulders with a small lag.
    int locks=model.detail?18:10;
    for (int j=0;j<locks;++j) {
        double a=-1.79+3.58*j/(locks-1.);
        double sx=sin(a), sz=-cos(a);
        double fall=sin(2.17*j+.3), bend=cos(1.461*j-.24), curl=sin(3.34*j);
        double w=(model.detail?.0165:.025)*(1.+.12*bend);
        double trail=.013*weight+.007*curl+.013*fall;
        Vec guide=unit(right*cos(a)+front*sin(a));
        Vec root=point(.071*sx,.084+.007*fall,.086*sz-.007);
        Vec crown=point(.085*sx,.062+.005*fall,.101*sz-.009)+guide*.005;
        Vec temple=point(.089*sx+.002*curl,.038,.107*sz-.012)+guide*.01;
        Vec ear=point(.091*sx+.005*bend,-.014,.115*sz-.015)+guide*(.016*bend-.005);
        Vec shoulder=body.at(.099*sx+trail,1.497+.011*fall,.139*sz-.018);
        double follow=.38*(1.-smooth(.04,.39,pitch));
        Vec nape=point(.089*sx+.004*curl,-.071,.12*sz-.014)*follow+
                 (ear*.54+shoulder*.46)*(1.-follow);
        Vec collar=body.at(.113*sx+trail+.008*fall,1.462+.012*fall,.179*sz-.019);
        Vec lip=body.at(.129*sx+trail+.009*fall,1.434+.015*fall,.213*sz-.009);
        Vec tip=body.at(.139*sx+.021*weight+.018*fall+.013*bend,1.386+.026*fall+.009*sx,
                        .228*sz-.023+.012*stride);
        Vec flick=(tip+lip)*.5+lateral*(.005*curl)+forward*(.006*bend);
        Vec tone=chestnut*(1.11+.21*fall+.12*curl);
        model.cord(tone,guide,{{root,w*.36,.002,.81},{crown,w*.78,.005,.9},
            {temple,w,.009,.95},
            {ear,w*1.12,.01,1.09},{nape,w*1.3,.011,.88},
            {shoulder,w*1.37,.011,.98},{collar,w*1.57,.01,1.09},
            {lip,w*1.22,.0085,.92},{flick,w*.58,.004,1.07},{tip,.0005,.0005,.94}},8,
            [](Vec&,double& light,int,double a,double) {
                light*=.89+.11*cos(5.*a);
            });
        if (model.detail && j%2==0) {
            Vec rise=right*sx+front*sz;
            model.cord(tone*1.23,guide,{{temple+rise*.007,.002},
                {ear+rise*.01-guide*.004,.005,.002},
                {nape+rise*.012-guide*.006,.007,.003},
                {shoulder+rise*.011-guide*.003,.006,.003},
                {collar+rise*.012+guide*.004,.005,.002},
                {lip+rise*.012+guide*.01,.002},
                {flick+rise*.006+guide*.014,.0004}},6);
        }
    }
    if (!hatOn) return;

    // A gently dished field hat. Its felt rolls under at the bound edge
    // and folds into two softer pinches either side of the front crease.
    const Basis hat{point(0,.065,-.006),right,unit(vertical-front*.047),unit(front+vertical*.047)};
    const Vec felt{.72,.543,.379}, band{.364,.201,.126};
    model.material=1;
    auto brim=[](Vec& p,double& shade,int,double a,double b) {
        double r=smooth(.098,.197,sqrt(p.x*p.x+p.z*p.z));
        p.y+=r*(.018*a*a-.012*b*b+.006*a+.005*b+.005*a*b);
        shade*=.956+.062*a-.026*b+.034*sin(3.*a+1.7*b);
    };
    model.form(hat,felt,{{-.005,.078,.096,0,0,.49},{-.006,.131,.156,0,0,.68},
        {-.005,.178,.199,0,0,.79},{-.004,.182,.202,0,0,.83},
        {-.001,.184,.204,0,0,.96},{.002,.183,.203,0,0,1.1},
        {.003,.179,.2,0,0,.87},{.003,.174,.195,0,0,1.07},
        {.002,.137,.155},{.004,.093,.106,0,0,.86}},48,0.,brim);
    model.form(hat,felt,{{.001,.105,.128,0,0,.83},{.024,.103,.125},
        {.049,.1,.121},{.073,.096,.116,0,0,1.07},{.087,.09,.11},
        {.093,.083,.101,0,0,1.09},{.093,.074,.092},{.089,.063,.081,0,0,.94},
        {.073,.052,.066,0,0,.79},{.069,.037,.05,0,0,.86},{.066,.0001,.0001,0,0,.78}},
        32,.055,[](Vec& p,double& shade,int j,double a,double b) {
            double top=smooth(.025,.082,p.y)*smooth(.005,.048,sqrt(p.x*p.x+p.z*p.z));
            double pinch=smooth(.04,.75,b)*sin(3.4*a);
            p.x-=top*pinch*.013*smooth(.01,.035,fabs(p.x));
            p.y+=top*(.008*a*a+.005*b);
            if (j<9) shade*=1.-top*.19*pinch*pinch;
        });
    model.material=3;
    model.form(hat,band,{{.005,.105,.128,0,0,.81},{.008,.107,.13,0,0,1.24},
        {.011,.107,.13},{.028,.105,.127},{.031,.105,.127,0,0,1.28},
        {.032,.103,.125,0,0,.88}},32,.055);
    if (model.detail) {
        const Basis pin{hat.at(-.107,.02,.01),hat.front,hat.vertical,hat.right};
        model.form(pin,brass,{{-.01,.003,.002},{-.006,.009,.003},{0,.011,.004},
            {.007,.009,.003},{.011,.002,.001}},12);
        model.form(pin.shifted(0,0,-.004),{.185,.476,.455},
            {{-.007,.002,.001},{0,.007,.003},{.007,.002,.001}},8);
    }
}
