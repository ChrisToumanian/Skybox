// The original Motor Pool models predate moving steering columns. Separate
// the three stock wheels once at load time so existing worlds and installed
// packs work unchanged. Never remove triangles from an unrecognized model.
size_t prepareSteering(Mesh& model,int slot) {
    auto& asset=assets[slot];
    if (asset.name!="Trail 4x4" && asset.name!="Yellow Cab" &&
        asset.name!="Midnight Sedan" && asset.name!="Midnight SUV") return 0;
    const auto hub=steeringColumn(slot).hub-Vec{0.,asset.half.y,0.};
    auto onWheel=[&](uint32_t index) {
        const auto& v=model.vertices[index];
        Vec d=Vec(v.pos)-hub;
        return (v.material.y==7 || v.material.y==62 || v.material.y==69) &&
               fabs(d.x)<.204 && fabs(d.y)<.21 && fabs(d.z)<.091;
    };
    std::vector<uint32_t> stationary,turning;
    stationary.reserve(model.indices.size());
    for (size_t i=0;i<model.indices.size();i+=3) {
        auto tri=model.indices.data()+i;
        auto& list=onWheel(tri[0]) && onWheel(tri[1]) && onWheel(tri[2])?turning:stationary;
        list.insert(list.end(),tri,tri+3);
    }
    const size_t expected=openCar(slot)?304:asset.color==0x20232B?40:46;
    if (turning.size()!=expected*3) return 0;
    for (auto k:turning) model.vertices[k].uv.x=45.f;
    stationary.insert(stationary.end(),turning.begin(),turning.end());
    model.indices.swap(stationary);
    return turning.size();
}

// Build the close-up controls once in their own planes. Here +X is left,
// +Y is up the raked column and -Z faces the driver.
namespace cabin {
constexpr Vec hide{.117,.104,.106}, charcoal{.076,.078,.091}, alloy{.435,.46,.49};
constexpr Vec ice{.746,.896,.927}, orange{.99,.356,.095}, phosphor{.51,.86,.92};
constexpr double circle=6.283185307179586;
Vec radial(double a) { return {cos(a),sin(a),0.}; }
struct Trim {
    Mesh mesh;
    void vertex(Vec p,Vec n,Vec tone,double mat) {
        mesh.vertices.push_back({p,n,{5.+tone.x,tone.y,tone.z},{p.x,p.y,mat}});
    }
    void quad(Vec a,Vec b,Vec c,Vec d,Vec tone,double mat=3.) {
        auto first=uint32_t(mesh.vertices.size());
        Vec n=unit(cross(b-a,c-a));
        if (n.z>0.) n=n*(-1.);
        for (Vec p:{a,b,c,d}) vertex(p,n,tone,mat);
        mesh.indices.insert(mesh.indices.end(),{first,first+1,first+2,first,first+2,first+3});
    }
    void band(double inner,double outer,double z0,double z1,Vec tint,double mat=3.,int sides=40) {
        auto first=uint32_t(mesh.vertices.size());
        for (int i=0;i<sides;++i) {
            Vec u=radial(circle*i/sides);
            Vec n=unit(u*(z1-z0)+Vec{0.,0.,inner-outer});
            vertex(u*inner+Vec{0.,0.,z0},n,tint,mat);
            vertex(u*outer+Vec{0.,0.,z1},n,tint,mat);
            auto a=first+2*i,b=first+2*((i+1)%sides);
            mesh.indices.insert(mesh.indices.end(),{a,b,a+1,a+1,b,b+1});
        }
    }
};

Mesh rim() {
    Trim part;
    constexpr int sides=72, section=12;
    for (int i=0;i<sides;++i) {
        Vec r=radial(circle*i/sides);
        double thickness=.018+.004*smooth(.69,.94,fabs(r.x));
        for (int j=0;j<section;++j) {
            Vec t=radial(circle*j/section);
            Vec n=r*t.x+Vec{0.,0.,t.y};
            Vec tint=hide*(.94+.26*fabs(r.x));
            if (i==18) tint=orange;
            else if (j==7 && i%3) tint={.34,.217,.148};
            part.vertex(r*.175+n*thickness,n,tint,3.);
            auto a=uint32_t(i*section+j),b=uint32_t(i*section+(j+1)%section);
            auto c=(a+section)%(sides*section),d=(b+section)%(sides*section);
            part.mesh.indices.insert(part.mesh.indices.end(),{a,c,b,b,c,d});
        }
    }
    for (double a:{-.115,circle*.5+.115,circle*.75}) {
        Vec x=radial(a),y=radial(a+circle*.25);
        auto at=[&](double r,double v,double z){return x*r+y*v+Vec{0.,0.,z};};
        for (double side:{-1.,1.}) {
            auto p=at(.044,.038*side,-.015),q=at(.166,.018*side,-.008);
            part.quad(p,q,q+Vec{0,0,.018},p+Vec{0,0,.022},charcoal);
            part.quad(p,q,at(.166,.014*side,-.014),at(.044,.032*side,-.021),alloy,6.);
        }
        part.quad(at(.041,-.032,-.021),at(.041,.032,-.021),
                  at(.166,.014,-.014),at(.166,-.014,-.014),hide);
        if (a<circle*.7) for (double t:{.084,.112}) {
            part.quad(at(t,-.011,-.023),at(t,.011,-.023),
                      at(t+.022,.011,-.022),at(t+.022,-.011,-.022),charcoal);
            part.quad(at(t+.004,-.001,-.024),at(t+.004,.001,-.024),
                      at(t+.016,.001,-.024),at(t+.016,-.001,-.024),ice);
        }
    }
    part.band(.0,.056,-.043,-.038,hide);
    part.band(.056,.071,-.038,-.024,hide*.84);
    part.band(.071,.073,-.024,-.019,alloy,6.);
    part.band(.073,.076,-.019,.016,charcoal);
    part.band(.016,.019,-.045,-.044,alloy,6.);
    part.quad({-.009,0.,-.046},{0.,.012,-.046},{.009,0.,-.046},{0.,-.005,-.046},alloy,6.);
    return std::move(part.mesh);
}

Mesh dial() {
    Trim part;
    part.band(.0,.053,0.,0.,{.048,.059,.081});
    part.band(.053,.055,0.,-.008,charcoal);
    part.band(.055,.057,-.008,-.008,alloy,6.);
    part.band(.057,.06,-.008,-.003,alloy*.7,6.);
    part.band(.06,.064,-.003,.008,charcoal);
    part.band(.064,.064,.008,.06,hide);
    part.band(.064,.051,.06,.079,charcoal);
    part.band(.051,.0,.079,.079,charcoal);
    for (int i=0;i<=32;++i) {
        double angle=circle*(i/48.-1./12.);
        Vec u=radial(angle),v=radial(angle+circle*.25)*(i%4?.00064:.0012);
        Vec a=u*(i%4?.044:.037)+Vec{0,0,-.001},b=u*.049+Vec{0,0,-.001};
        part.quad(a+v,a-v,b-v,b+v,i>26?orange:phosphor,i>26?0.:8.);
    }
    return std::move(part.mesh);
}
// Backlit strip speedometer on the center display. Precalculate the
// seven-segment meshes once, just as we do for the moving dial needles.
Mesh digit(int value) {
    constexpr int masks[]={63,6,91,79,102,109,125,7,127,111};
    Trim part;
    auto line=[&](int bit,Vec p,Vec q) {
        Vec n=unit(cross(q-p,{0,0,1}))*.00167;
        const bool on=masks[value] & (1<<bit);
        part.quad(p-n,p+n,q+n,q-n,on?phosphor:hide,on?8.:0.);
    };
    for(int i=0;i<3;++i) {
        double y=.02*(1-i);
        line(i==0?0:i==1?6:3,{-.008,y,0.},{.008,y,0.});
    }
    for(int i:{-1,1}) {
        double x=.01*i;
        line(i<0?1:5,{x,.018,0.},{x,.002,0.});
        line(i<0?2:4,{x,-.002,0.},{x,-.018,0.});
    }
    return std::move(part.mesh);
}
Mesh display() {
    Trim part;
    auto bar=[&](double x,double y,double w,double h,double z,Vec color,int mat=0) {
        part.quad({x-w,y+h,z},{x+w,y+h,z},{x+w,y-h,z},{x-w,y-h,z},color,mat);
    };
    bar(0.,0.,.124,.066,.0,{.036,.073,.094});
    bar(.047,.046,.066,.0009,-.001,{.176,.39,.49});
    bar(.047,-.046,.066,.0009,-.001,{.176,.39,.49});
    for (int k=0;k<5;++k) {
        const double y=.036-.018*k;
        bar(-.052,y,.008,.005,-.002,k==1?orange:alloy);
        bar(-.086,y,.021,.0015,-.002,k==1?ice:alloy);
        bar(-.078,y-.005,.013,.0007,-.002,alloy*.63);
    }
    return std::move(part.mesh);
}
} // namespace cabin

void addCockpit(Mesh& mesh,const Chart& chart,const Block& car,SteeringColumn column,
                double angle,double speed) {
    static const Mesh wheel=cabin::rim(),gauge=cabin::dial();
    const int slot=car.finish/2;
    const bool trail=openCar(slot), suv=assets[slot].color==0x20232B;
    const double h=assets[slot].half.y;
    auto part=[&](const Mesh& m,Vec hub,Vec rise,double turn,double scale) {
        auto first=uint32_t(mesh.vertices.size());
        Vec center=chart.toLocal(car.center+car.axes.world(hub-Vec{0,h,0})*car.size);
        Vec x=chart.axes.local(car.axes.x),y=chart.axes.local(car.axes.world(rise));
        Vec r=x*cos(turn)-y*sin(turn),u=x*sin(turn)+y*cos(turn),z=cross(x,y);
        auto rotate=[&](Vec p){return r*p.x+u*p.y+z*p.z;};
        for (auto v:m.vertices) {
            v.pos=center+rotate(v.pos)*(scale*car.size);
            v.normal=rotate(v.normal);
            mesh.vertices.push_back(v);
        }
        for (auto k:m.indices) mesh.indices.push_back(k+first);
    };
    part(wheel,column.hub,column.up,angle,column.radius/.175);
    for (double side:{-1.,1.}) {
        Vec center{column.hub.x+side*.073,trail?1.176:suv?1.107:.95,trail?.641:suv?.642:.681};
        Vec rise=unit({0.,1.,.123});
        part(gauge,center,rise,0.,1.);
        static const Mesh needle=[] {
            cabin::Trim piece;
            piece.quad({-.008,.003,-.003},{.042,.0008,-.003},
                       {.042,-.0008,-.003},{-.008,-.003,-.003},cabin::orange,0.);
            piece.band(.0,.006,-.006,-.005,cabin::alloy,6.,12);
            return std::move(piece.mesh);
        }();
        const double indicator=side>0.?speed/48.:.09+speed/46.;
        part(needle,center,rise,cabin::circle*(1./12.-std::min(1.,indicator)*2./3.),1.);
    }
    static const Mesh display=cabin::display();
    static const auto digits=[] {
        std::array<Mesh,10> models;
        for(int i=0;i<10;++i) models[i]=cabin::digit(i);
        return models;
    }();
    Vec center{0.,trail?.979:suv?1.046:.868,trail?.498:suv?.601:.65};
    part(display,center,{0.,1.,0.},0.,1.);
    auto kph=std::clamp(int(speed*3.6+.5),0,999);
    for(int i=0;i<3;++i) {
        part(digits[kph%10],center+Vec{.014+i*.033,0.,-.002},{0.,1.,0.},0.,1.25);
        if ((kph/=10)==0) break;
    }
}
