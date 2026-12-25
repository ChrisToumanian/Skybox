// Use server-decoded models, normal player transforms and the same lighting as
// the gallery's unfurnished buildings. Never read the player's asset registry.
struct Placement { std::string group; int slot; Vec p; double yaw, scale; };
std::vector<Placement> props;
std::vector<std::pair<int,std::string>> products;
bool catalogShots=false;
auto dress=[&](std::string group, Frame site, Vec origin) {
    for (const auto& item:props) {
        if (item.group!=group) continue;
        auto axes=orient(site.y,site.world({cos(item.yaw),0,-sin(item.yaw)}));
        Vec center=origin+site.world(item.p);
        const double k=item.scale;
        Block b{uint32_t(blocks.size()+1),center,axes,1.,item.slot*2};
        if (b.prop()) b.size=k;
        else b.stretch={k,k,k};
        if (group=="cabin" && item.p.y<-.7) {
            // Path sign is planted in sloping terrain, independent of the deck.
            center=surface(planet,unit(center));
            b.center=center+site.y*(b.halfExtents().y-.08);
        }
        blocks.push_back(b);
    }
};
auto lodgings=[&]() {
    auto skyView=[&](Vec target) {
        auto q=view.body.axes.local(target);
        view.yaw=atan2(q.x,-q.z);
        view.pitch=asin(q.y);
    };
#include "outposts.inl"
#include "villa.inl"
};
if (std::ifstream plan{folder/"starters.plan"}; plan) {
    int count=0;
    if (!(plan>>count>>catalogShots) || count<18 || count>materialCount-6)
        throw std::runtime_error("Invalid starter collection");
    for (int i=0;i<count;++i) {
        int slot;
        std::string name;
        if (!(plan>>slot) || slot!=i+6) throw std::runtime_error("Invalid starter slot");
        auto& a=assets[slot];
        if (!(plan>>a.kind>>a.half>>a.color>>name) || a.kind<1 || a.kind>23 ||
            !(a.half.x>0 && a.half.y>0 && a.half.z>0 && a.half.length()<15) ||
            name.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789._-")!=std::string::npos)
            throw std::runtime_error("Invalid starter model");
        std::ifstream file(folder/(std::to_string(slot)+".visual"),std::ios::binary);
        a.ready=renderer->furniture.load(slot,std::string(std::istreambuf_iterator<char>(file),{}));
        if (!a.ready) throw std::runtime_error("Cannot load "+name);
        if (name!="base") products.emplace_back(slot,name);
    }
    Placement item;
    while (plan>>item.group) {
        if (!(plan>>item.slot>>item.p>>item.yaw>>item.scale) || item.slot<24 ||
            item.slot>=6+count || !(item.scale>=.25 && item.scale<=4.) ||
            !(item.p.length()<100 && fabs(item.yaw)<100) || props.size()>=4096)
            throw std::runtime_error("Invalid starter placement");
        props.push_back(item);
    }
    view.self={};
    view.seconds=0;
    ui.aa=2;
    lodgings();
    if (!catalogShots) return;
    // Individually frame each item, first isolated and then grounded on a
    // deck at the pack's actual location. Use measured projected extents.
    for (const auto& [slot,name]:products) {
        const bool cabin=name.rfind("cabin.",0)==0, villa=name.rfind("villa.",0)==0;
        planet=Planet{};
        planet.seed=(cabin||villa)?3081991:973121;
        planet.weather=1;
        planet.dayMinutes=0;
        const auto island=destination(planet,Region::Island,1).axes;
        const Vec n=villa?island.y:cabin?destination(planet,Region::Meadow).axes.y:
                    unit({.6540433,-.3319010,.6797566});
        auto site=villa?Frame{island.x*-1.,island.y,island.z*-1.}:
                       orient(n,cross(northFrame(n).forward(-1.49),n));
        Vec stage=villa?n*(planet.radius+2.2)+site.z*25.:surface(planet,n)+n*(cabin?4.7:3.);
        if (cabin) {
            Vec sun=sunlight(14.35+atan2(n.z,n.x)/solarRad);
            Vec key=unit(sun-n*dot(sun,n));
            site=orient(n,cross(n,key)*.8+key*.6);
        }
        const auto r=assets[slot].half;
        const bool floor=r.y<.07;
        const double spin=floor?-.35:r.z<.23?-.23:-.55;
        const double width=fabs(cos(spin))*r.x+fabs(sin(spin))*r.z;
        const double depth=fabs(sin(spin))*r.x+fabs(cos(spin))*r.z;
        const auto axes=orient(n,site.world({cos(spin),0,-sin(spin)}));
        const auto center=stage+n*r.y;
        for (bool studio:{true,false}) {
            win.w=studio?960:1440; win.h=studio?960:810;
            view.studio=studio;
            blocks={{1,center,axes,1.,slot*2}};
            if (!studio) blocks.push_back({2,stage-n*.12,site,1.,villa?22:cabin?4:20,
                                          cabin?woodPaint(3):0u,{14.,.24,10.}});
            double tilt=floor?.88:r.y<.34?.37:.207;
            double fit=std::max(width*win.h/win.w,r.y*cos(tilt)+depth*sin(tilt));
            view.lens=studio?.265:.453;
            double d=fit*(studio?7.31:4.46)+depth*.32;
            view.body={site,center+site.world({0,d*sin(tilt)-1.68,d*cos(tilt)})};
            view.yaw=0.; view.pitch=-tilt;
            localSky(villa?16.24:14.35);
            renderer->reset(planet,view.body,blocks);
            capture((studio?"model-":"preview-")+name);
        }
    }
    return;
}
