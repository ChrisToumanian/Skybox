// Vehicles with a tone baked into every vertex. The word after each OWM1
// vertex holds the finish in its low byte and an RGB tone above it. Ambient
// occlusion and road dust are part of the tone, so a dense model needs no
// texture unit. Enamel stores shade and dust there instead, which keeps the
// player's paint colour. Moving parts are tagged in U, V holds the axle:
//   below -20 wheel, 20..44 door, 45 steering wheel, 60..61 axle to spring top.
namespace coach {
constexpr Vec factory{.31,.45,.285}, dust{.55,.47,.37};
constexpr int enamel=70;

inline uint32_t tone(Vec c,int alpha) {
    auto byte=[](double v){return uint32_t(std::clamp(v,0.,1.)*255.+.5);};
    return uint32_t(alpha)<<24 | byte(c.x)<<16 | byte(c.y)<<8 | byte(c.z);
}
void unpack(Vertex& v,uint32_t word) {
    // Finishes 72 to 78 share one shader path. Alpha selects the sheen and
    // never reaches 255, which marks paint chosen by a player.
    constexpr int sheen[]={8,46,96,120,205,170,97};
    const int finish=word&255;
    const bool trim=finish>=72 && finish<=78;
    v.material={4.6,double(trim?(finish==78?68:67):finish),0.};
    v.paint=word>>8 | uint32_t(trim?sheen[finish-72]:1)<<24;
    v.uv.z=0.f;
}
bool baked(const Mesh& mesh) {
    return std::any_of(mesh.vertices.begin(),mesh.vertices.end(),[](const Vertex& v){return v.paint!=0;});
}
// Steering triangles go last, so that the close-up cockpit can replace them.
size_t steering(Mesh& mesh) {
    std::vector<uint32_t> fixed,turning;
    fixed.reserve(mesh.indices.size());
    for (size_t i=0;i<mesh.indices.size();i+=3) {
        auto* t=mesh.indices.data()+i;
        auto& list=mesh.vertices[t[0]].uv.x==45.f ? turning : fixed;
        list.insert(list.end(),t,t+3);
    }
    fixed.insert(fixed.end(),turning.begin(),turning.end());
    mesh.indices.swap(fixed);
    return turning.size();
}

struct Pose {
    Vec x{1,0,0},y{0,1,0},z{0,0,1},at{};
    Vec turn(Vec p) const { return x*p.x+y*p.y+z*p.z; }
};
template <class Turn>
Pose about(Vec pivot,Turn turn) {
    Pose p{turn(Vec{1,0,0}),turn(Vec{0,1,0}),turn(Vec{0,0,1})};
    p.at=pivot-p.turn(pivot);
    return p;
}

// Resolve each moving part to one rigid pose. A driven car rebuilds this mesh
// every frame, so the loop over the vertices has no trigonometry.
template <class Rim>
void add(Mesh& into,const Chart& chart,const Block& b,const Mesh& model,double roll,double lock,
         const std::array<double,4>* doors,const std::array<double,4>* travel,Rim turnRim,
         Vec column,bool cockpit) {
    const Vec half=assets[b.finish/2].half;
    const Vec scale=b.stretch*b.size;
    const double salt=((b.id*2654435761u)>>16)/65536.;
    const Vec paint=b.paint ? Vec{double((paints[b.paint]>>16)&255),double((paints[b.paint]>>8)&255),
                                  double(paints[b.paint]&255)}/255. : factory;
    std::array<Pose,4> wheels{}, leaves{};
    std::array<bool,4> known{};
    for (int i=0;i<4;++i) if (doors) {
        const double a=(i%2?-1.:1.)*(*doors)[i], c=cos(a), s=sin(a);
        leaves[i]=about({},[&](Vec p){return Vec{p.x*c-p.z*s,p.y,p.z*c+p.x*s};});
    }
    const Pose rim=about(column,turnRim);
    const Vec X=chart.axes.local(b.axes.x),Y=chart.axes.local(b.axes.y),Z=chart.axes.local(b.axes.z);
    const Vec origin=chart.toLocal(b.center);
    into.vertices.reserve(into.vertices.size()+model.vertices.size());
    for (const Vertex& source : model.vertices) {
        Vertex v=source;
        const float tag=v.uv.x, axle=v.uv.y;
        const int part=int(v.material.y);
        Vec p=v.pos,n=v.normal;
        v.material.z=part==0 && cockpit ? 11.f : float(2.+salt);
        // Bind-pose coordinates keep every procedural finish fixed to the body.
        v.uv={p.x,p.y+half.y,p.z};
        if (tag<-20.f) {
            const double radius=std::clamp(-20.-tag,.05,2.);
            v.material.z=float(8.+radius);
            v.uv.z-=axle;
            const int i=(axle>0.f?2:0)+(p.x>0.?1:0);
            if (!known[i]) {
                const Vec hub{copysign(half.x-.19,p.x),radius-half.y,axle};
                const double angle=roll/(radius*b.size), steer=axle>0.f ? lock : 0.;
                wheels[i]=about(hub,[&](Vec q){return tyreRotation(q,angle,steer);});
                if (travel) wheels[i].at.y+=(*travel)[i];
                known[i]=true;
            }
            p=wheels[i].at+wheels[i].turn(p);
            n=wheels[i].turn(n);
        } else if (tag>=60.f && tag<=61.f) {
            // A live axle tilts with its two wheels. Coils and dampers
            // stretch between it and the body.
            if (travel) {
                const int i=axle>0.f ? 2 : 0;
                const double side=std::clamp(.5+.5*p.x/(half.x-.19),0.,1.);
                p.y+=((*travel)[i]*(1.-side)+(*travel)[i+1]*side)*(61.-tag);
            }
        } else if (tag==45.f) {
            if (lock) { p=rim.at+rim.turn(p); n=rim.turn(n); }
        } else if (tag>20.f && tag<44.f && doors) {
            const int seat=int((double(tag)-20.)/6.);
            const Vec hinge{(seat%2?-1.:1.)*(tag-20.-6.*seat),0.,axle};
            p=hinge+leaves[seat].turn(p-hinge);
            n=leaves[seat].turn(n);
        }
        if (part==enamel) {
            const double shade=((source.paint>>16)&255)/255., soil=((source.paint>>8)&255)/255.;
            v.paint=tone((paint*(1.-soil)+dust*soil)*shade,b.paint?255:250);
        } else if (part!=67 && part!=68) v.paint=0;
        if (part==7) v.material.y=71;
        v.pos=origin+X*(p.x*scale.x)+Y*(p.y*scale.y)+Z*(p.z*scale.z);
        v.normal=unit(X*(n.x/scale.x)+Y*(n.y/scale.y)+Z*(n.z/scale.z));
        into.vertices.push_back(v);
    }
}
} // namespace coach
