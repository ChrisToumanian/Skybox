// Use server-decoded models, normal player transforms and the same lighting as
// the gallery's unfurnished buildings. Never read the player's asset registry.
struct Placement { std::string group; int slot; Vec p; double yaw, scale; };
std::vector<Placement> props;
std::vector<std::pair<int,std::string>> products;
bool catalogShots=false;
bool touring=false;
std::ofstream tourLog;
const bool roomsOnly=fs::exists(folder/"interiors.only");
// The local +Z of the glazing reflects the scenery. Set its exterior face
// in the building's frame, including rear walls and both gable returns.
auto window=[&](Frame site,Vec origin,Vec center,double width,double height,Vec exterior) {
    const auto half=assets[17].half;
    const auto axes=orient(site.y,cross(site.y,site.world(exterior)));
    const Vec size{width/(2.*half.x),height/(2.*half.y),1.};
    blocks.push_back({uint32_t(blocks.size()+1),origin+site.world(center),axes,1.,2*17,0,size});
};
// Reuse the actual starter models by name, independent of pack ordering.
// The contact point is at the bottom of the model, just as in the backpack.
auto furnish=[&](Frame site,Vec origin,const char* name,Vec base,double yaw=0.,double scale=1.) {
    auto item=std::find_if(products.begin(),products.end(),[&](const auto& x){return x.second==name;});
    if (item==products.end()) throw std::runtime_error(std::string("Missing furnishing: ")+name);
    int slot=item->first;
    auto axes=orient(site.y,site.world({cos(yaw),0,-sin(yaw)}));
    auto center=origin+site.world(base)+site.y*(assets[slot].half.y*scale);
    Block b{uint32_t(blocks.size()+1),center,axes,1.,slot*2};
    if (b.prop()) b.size=scale;
    else b.stretch={scale,scale,scale};
    blocks.push_back(b);
};
auto checkEntry=[&](const char* name, Frame site, Vec origin, Vec threshold) {
    if (!touring) return;
    auto center=origin+site.world(threshold);
    auto door=std::find_if(blocks.begin(),blocks.end(),[&](const Block& b){
        return assets[b.finish/2].kind==25 && (b.center-center).length()<1.4;
    });
    if (door==blocks.end()) throw std::runtime_error(std::string("Missing entrance: ")+name);
    for (bool open:{false,true}) {
        door->finish=(door->finish&~1)|int(open);
        Vec at=center+site.z*1.15;
        Body walker{orient(unit(at),site.x),at};
        Motion walk;
        walk.forward=1;
        for (int frame=0;frame<32;++frame) move(walker,walk,planet,blocks);
        Vec where=site.local(walker.foot-center);
        if ((open ? where.z>-.84 : where.z<.10) || fabs(where.y)>.22)
            throw std::runtime_error(std::string("Entrance walk failed: ")+name+
                (open ? " open " : " closed ")+std::to_string(where.z));
    }
    door->finish&=~1;
};
// Export local gallery slots here. The authoring tool remaps them using the
// server's actual asset registry before appending to the example city.
auto tourStop=[&](const char* key,Frame site,Vec origin,Vec landing,Vec look,
                  Vec extent,bool grounded) {
    if (!touring) return;
    Vec foot=origin+site.world(landing), up=unit(foot);
    if (grounded) foot=up*walkRadius(planet,up);
    Body arrival{orient(up,cross(origin+site.world(look)-foot,up)),foot};
    for (int tickIndex=0;tickIndex<20;++tickIndex) move(arrival,{},planet,blocks);
    if (arrival.swimming(planet) || (arrival.foot-foot).length()>.08)
        throw std::runtime_error(std::string("Unsupported tour landing: ")+key);
    for (const auto& b:blocks) {
        if (b.overlaps(arrival.foot,.31))
            throw std::runtime_error(std::string("Obstructed tour landing: ")+key);
        if (!validStretch(b.stretch) || !(b.size>=.25 && b.size<=4))
            throw std::runtime_error(std::string("Invalid tour scale: ")+key);
        tourLog<<"B "<<b<<' '<<b.paint<<' '<<b.stretch<<'\n';
    }
    // Only remove actual spawned plant IDs intersecting the footprint or
    // the walk up to it. The same IDs are hidden in the offline photographs.
    auto garden=buildLandscape(planet,{site,origin},{});
    auto& ground=garden.terrain;
    for(const auto& patch:garden.plants) {
        for(uint32_t i=patch.first;i<patch.first+patch.count;i+=3) {
            Vec p=ground.vertices[ground.indices[i]].pos;
            if (p.y<-.25 || p.y>extent.y) continue;
            bool indoors=fabs(p.x)<extent.x && fabs(p.z)<extent.z;
            bool path=p.z>extent.z && p.z<landing.z+1.6 && fabs(p.x-landing.x)<1.7;
            if (indoors || path) {
                if (renderer->removePlant(patch.id,false)) tourLog<<"C "<<patch.id<<'\n';
                break;
            }
        }
    }
    tourLog<<"T "<<key<<' '<<arrival.foot<<' '<<arrival.axes.x<<'\n';
    tourLog.flush();
    if (!tourLog) throw std::runtime_error("Writing tour placements failed");
    if (roomsOnly) return;
    // A player's unobstructed initial line of sight at the city's reference
    // hour, separate from the editorial camera angles below.
    view.body=arrival;
    view.yaw=0.; view.pitch=.08;
    planet.hour=7.8;
    renderer->reset(planet,view.body,blocks);
    capture(std::string("arrival-")+key);
};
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
    int count=0,mode=0;
    if (!(plan>>count>>mode) || count<18 || count>materialCount-6 || mode<0 || mode>2)
        throw std::runtime_error("Invalid starter collection");
    touring=mode==2;
    catalogShots=mode==1;
    if (touring) {
        tourLog.open(folder/"tour.parts");
        tourLog<<std::setprecision(17);
        if (!tourLog) throw std::runtime_error("Cannot create tour placements");
    }
    for (int i=0;i<count;++i) {
        int slot;
        std::string name;
        if (!(plan>>slot) || slot!=i+6) throw std::runtime_error("Invalid starter slot");
        auto& a=assets[slot];
        if (!(plan>>a.kind>>a.half>>a.color>>name) || a.kind<1 || a.kind>25 ||
            !(a.half.x>0 && a.half.y>0 && a.half.z>0 && a.half.length()<15) ||
            name.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789._-")!=std::string::npos)
            throw std::runtime_error("Invalid starter model");
        std::ifstream file(folder/(std::to_string(slot)+".visual"),std::ios::binary);
        a.ready=renderer->furniture.load(slot,std::string(std::istreambuf_iterator<char>(file),{}));
        if (!a.ready) throw std::runtime_error("Cannot load "+name);
        if (name!="base") products.emplace_back(slot,name);
        if (name=="villa.light") a.name="Rattan Pendant";
        if (name=="cabin.pendant") a.name="Copper Pendant";
        if (name=="cabin.beacon") a.name="Path Lantern";
        if (name=="villa.lantern") a.name="Hurricane Lantern";
        if (name=="desert.lamp") a.name="Pierced Lantern";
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
