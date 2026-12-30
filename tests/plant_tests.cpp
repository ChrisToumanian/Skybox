#include "client/plants.hpp"
#include "client/ground_cover.hpp"
#include "scenery.hpp"
#include "ocean.hpp"
#include <array>
#include <chrono>
#include <cstring>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>
using namespace skybox;

static void require(bool condition, const char* problem) {
    if (!condition)
        throw std::runtime_error(problem);
}

static void plantPatchCheck(const Landscape& scene) {
    const auto& mesh=scene.terrain;
    const auto& patches=scene.plantPatches;
    auto plants=scene.plants;
    std::sort(plants.begin(),plants.end(),[](const auto& a,const auto& b){return a.first<b.first;});
    size_t end=0,plant=0;
    require(patches.size()>1 && patches.size()<plants.size(),"expected grouped plant ranges");
    for (const auto& patch:patches) {
        require(patch.first>=end && patch.count && !(patch.count%3),"overlapping or partial plant patch");
        end=patch.first;
        while (end<patch.first+patch.count) {
            require(plant<plants.size() && plants[plant].first==end,"plant patch included non-plant geometry");
            end+=plants[plant++].count;
        }
        require(end==patch.first+patch.count,"plant split between patches");
        for (size_t i=patch.first;i<end;++i) {
            const auto& v=mesh.vertices.at(mesh.indices.at(i));
            double wind=v.material.x>=10.f ? 1.4*fabs(v.uv.z) : 0.;
            require(v.pos.x-wind>=patch.lo.x && v.pos.x+wind<=patch.hi.x &&
                    v.pos.y-wind>=patch.lo.y && v.pos.y+wind<=patch.hi.y &&
                    v.pos.z-wind>=patch.lo.z && v.pos.z+wind<=patch.hi.z,
                    "wind or crown exceeds plant patch bounds");
        }
    }
    require(plant==plants.size(),"missing plant from patch index");
    // With every patch visible the GPU should get one contiguous span.
    // With a half-space clip, each gap must be exactly the hidden plants.
    for (bool all:{true,false}) {
        auto visible=[&](const PlantPatch& patch){return all || patch.lo.z<=0.;};
        size_t drawn=0,hidden=0,spans=0;
        for (const auto& patch:patches) if (!visible(patch)) hidden+=patch.count;
        landscapeRanges(patches,uint32_t(mesh.indices.size()),visible,[&](uint32_t first,uint32_t count){
            require(count && !(count%3) && first+count<=mesh.indices.size(),"invalid landscape draw span");
            for (const auto& patch:patches)
                if (patch.first<first+count && patch.first+patch.count>first)
                    require(visible(patch),"hidden patch still submitted");
            drawn+=count;
            ++spans;
        });
        require(drawn+hidden==mesh.indices.size() && (all ? spans==1 : hidden>0 && spans>1),
                "visibility lost ground indices or failed to merge spans");
    }
}

static void riverMaskCheck() {
    Planet p;
    p.radius=12750.;
    Vec n=unit({-.40039106487028,.41851455549657,-.81518866651197});
    Chart chart{northFrame(n),surface(p,n)};
    auto landscape=buildLandscape(p,chart,{});
    const auto& a=landscape.rivers;
    constexpr int side=RiverMask::size;
    auto site=sample(p,n);
    // Sample at the origin using the same texel-centre convention as GL.
    int x=int((.5-a.region.x*a.region.z)*side);
    int z=int((.5-a.region.y*a.region.z)*side);
    require(x>=0 && x<side && z>=0 && z<side,"river region does not cover origin");
    const auto center=a.values[z*side+x];
    require(site.river>.1 && std::abs(center/255.-site.river)<.002,
            "river texture missed the bank at the chart origin");
    bool found=false;
    for (const auto& v:landscape.terrain.vertices) {
        if (v.material.x>=.5 || Vec(v.normal).length2()<.9 ||
            v.pos.x*v.pos.x+v.pos.z*v.pos.z>1.e-8) continue;
        require(fabs(v.pos.y)<.021,"fine terrain relief displaced the river surface too far");
        double code=std::floor(.5*v.material.y);
        require(code==center && std::abs(v.material.y-2.*code-site.wash)<.00002,
                "water and bank channels disagree or changed the wash");
        found=true;
        break;
    }
    require(found,"no terrain at the river sample");
    RiverMask b;
    b.build(p,chart,{RiverMask::spacing+.5,0.,-.5});
    for (int j=0; j<side-1; ++j) for (int i=1; i<side; ++i)
        require(a.values[j*side+i]==b.values[(j+1)*side+i-1] &&
                a.shelf[j*side+i]==b.shelf[(j+1)*side+i-1],"water mask moved with camera");
    p.ocean=false;
    b.build(p,chart,{});
    for (auto v:b.values) require(!v,"stale river texture on dry planet");
    for (auto v:b.shelf) require(!v,"stale wave exposure on dry planet");
}

static void swellCheck() {
    Planet p;
    Sample oceanBed{-20.,0.,0.}, shore{-.42,0.,0.};
    Sample inland=oceanBed;
    inland.river=1.;
    require(ocean::exposure(oceanBed)>.99 && ocean::exposure(shore)<.01 &&
            ocean::exposure(inland)<.04, "shelf and river must shelter waves");
    for(double radius:{500.,45000.,6371000.}) {
        p.radius=radius;
        Vec n{0.,1.,0.};
        const double bedLimit=radius<4000. ? -3. : -12.;
        for(int i=0;i<250 && sample(p,n).height>bedLimit;++i) {
            double y=.996-.008*i,r=sqrt(1.-y*y);
            n={r*cos(2.4*i),y,r*sin(2.4*i)};
        }
        const auto seaFloor=sample(p,n);
        require(seaFloor.height<bedLimit, "missing open water for wave checks");
        const Vec at=n*p.radius, feet=at-n*1.28;
        const Block boat{7,at+n*canoeFreeboard,northFrame(n),1.,0};
        double low=1.,high=0.,last=0.;
        for(int frame=0;frame<14400;++frame) {
            const ocean::Sea sea(p,frame/60.);
            double h=sea.height(at,seaFloor);
            low=std::min(low,sea.energy);
            high=std::max(high,sea.energy);
            require(std::abs(h)<=ocean::crestLimit && (!frame || std::abs(h-last)<.06),
                    "unbounded water or discontinuous swell");
            last=h;
            if (frame%31) continue;
            auto hull=sea.floatHull(boat,p);
            require(std::abs((hull.center.length()-radius)-canoeFreeboard-h)<1.e-7 &&
                    std::abs(sea.swimmer(feet,p)-h)<1.e-7,"hull and swimmer lost the waterline");
            require(dot(hull.axes.y,n)>.93 && std::abs(dot(hull.axes.x,hull.axes.y))<1.e-8,
                    "unstable deck orientation");
            // Reconstruct phase exactly as the GPU does from an offset chart.
            Frame chart=northFrame(unit(at+boat.axes.x*31.+boat.axes.z*12.));
            Vec local=chart.local(at);
            double r2=local.x*local.x+local.z*local.z;
            double sag=-r2/(radius+sqrt(radius*radius-r2));
            auto phase=[&](ocean::Wave wave) {
                Vec parts=wave.local(chart,chart.y*radius);
                return sin(dot(parts,{local.x,local.z,1.})+sag*dot(wave.k,chart.y));
            };
            double w=.55*phase(sea.a)+.29*phase(sea.b)+.16*phase(sea.c);
            require(std::abs(sea.wave(at)-w)<1.e-8, "swell restarted on chart rebase");
        }
        require(low<.1 && high>.85,"sea never changes state");
    }
}

// Exercise the near/far split off the chart origin and both sides of a
// change in ring width. A triangle must never reference the hollow part
// of a coarser ring or an empty vertex after the worker results are joined.
static void landscapeCheck() {
    Planet p;
    p.seed=973121;
    Vec n=unit({.65404329659,-.33190102731,.6797566287});
    Chart chart{northFrame(n),surface(p,n)};
    auto landscape=buildLandscape(p,chart,{17.5,0,-23.125});
    auto& mesh=landscape.terrain;
    int runoff=0, debris=0, hollows=0;
    for (auto index:mesh.indices) {
        require(index<mesh.vertices.size(),"invalid terrain index");
        const auto& v=mesh.vertices[index];
        if (v.material.x>.5f) continue;
        require(v.material.x>=0.f,"contact shading changed a terrain material");
        require(Vec(v.normal).length2()>.92 && Vec(v.pos).length()<12000,"invalid ground vertex");
        runoff+=bool(v.paint&255);
        debris+=bool(v.paint&65280);
        hollows+=bool(v.paint&0xff0000);
        require(!(v.paint&0xff000000),"terrain markings changed the paint opacity");
    }
    require(runoff>100 && debris>100,"missing drainage or talus");
    require(hollows>100,"missing terrain occlusion");
}

// A partially snowy shelf with rock contacts. Negative material IDs used
// to disable the snow mask and terrain shadow filter on entire triangles.
static void snowContactCheck() {
    Planet p;
    p.climate=p.basin=p.weathered=true;
    Vec n=unit({-.343917,.634761,-.691954});
    Chart chart{northFrame(n),surface(p,n)};
    auto scene=buildLandscape(p,chart,{});
    int contacts=0;
    for (const auto& v:scene.terrain.vertices) {
        if (v.material.x>=.5 || v.material.x< -1. || v.uv.y>=-.5) continue;
        require(v.material.x>=0.,"ground contact bypasses the winter material");
        // Inside the finest ring the vertices are direct terrain samples.
        double code=std::floor(.5*v.material.z);
        if (!code || fabs(v.pos.x)>7. || fabs(v.pos.z)>7.) continue;
        auto site=sample(p,unit(chart.toWorld(v.pos)));
        double snow=(uint32_t(v.uv.z)>>16)/255.;
        require(std::abs(v.material.z-2.*code-site.rock)<.0001 &&
                std::abs(v.material.x-.25*site.dune)<.0001 &&
                std::abs(snow-groundCover::snow(site))<.0021,
                "contact changed the underlying rock, sand or snow");
        if (snow>.05 && snow<.95) ++contacts;
    }
    require(contacts>0,"no contacts on partially snow-covered terrain");
}

static void groundFloraCheck() {
    using plants::GroundKind;
    struct Habitat {
        Sample site;
        GroundKind first, second;
    };
    constexpr Habitat habitats[] = {
        {{27.,.15,.08,.78,.14}, GroundKind::BarrelCactus, GroundKind::Ocotillo},
        {{28.,.09,.14,.22,.73}, GroundKind::Gentian, GroundKind::Paintbrush},
        {{33.,.15,.02,.56,.5}, GroundKind::Lupine, GroundKind::BlackEyedSusan},
        {{28.,.09,.08,.54,.69}, GroundKind::LilyOfTheValley, GroundKind::RedTrillium},
        {{11.,.07,.05,.76,.52}, GroundKind::Heliconia, GroundKind::SpiderLily}
    };
    for (const auto& habitat : habitats) {
        int found[3]{};
        for (uint32_t seed=1; seed<=384; ++seed) {
            auto kind=plants::groundKind(habitat.site,seed,.19);
            require(kind==GroundKind::Original || kind==habitat.first || kind==habitat.second,
                    "ground plant outside its habitat");
            int slot=kind==GroundKind::Original?0:kind==habitat.first?1:2;
            if (found[slot]++) continue;
            auto render=[&](double distance) {
                Mesh mesh;
                auto placed=plants::groundPlant(mesh,{1.,0.,-2.},.8,seed,distance,habitat.site,.19);
                require(placed==(slot!=0) && placed==!mesh.indices.empty(), "ground plant fallback");
                for (auto index : mesh.indices)
                    require(index<mesh.vertices.size(), "ground plant index");
                for (auto& v : mesh.vertices) {
                    require(Vec(v.pos).length()<6 && Vec(v.normal).length2()>.98,
                            "ground plant bounds or normal");
                    require(v.uv.z>=0 && v.uv.z<.25 && v.material.x>=plants::Blade &&
                            v.material.x<plants::SedgeBlade, "ground plant wind or material");
                }
                return mesh;
            };
            auto close=render(5.), repeat=render(5.), mid=render(32.), farPlant=render(87.);
            require(close.indices==repeat.indices && close.vertices.size()==repeat.vertices.size(),
                    "non-repeatable ground plant topology");
            for (size_t i=0; i<close.vertices.size(); ++i)
                require((Vec(close.vertices[i].pos)-Vec(repeat.vertices[i].pos)).length2()<1.e-10,
                        "non-repeatable ground plant geometry");
            if (slot)
                require(close.vertices.size()>mid.vertices.size() && mid.vertices.size()>farPlant.vertices.size()
                        && farPlant.vertices.size()<100, "ground plant LOD");
        }
        require(found[0]>192 && found[1]>0 && found[2]>0, "ground plant spawn distribution");
    }
}

static void climateFloraCheck() {
    using namespace plants;
    constexpr const char* available[]={
        "black-spruce","saxaul","olive-tree","umbrella-acacia","kapok",
        "red-mangrove","tree-fern","cotton-grass","feather-grass","moss-campion"
    };
    for (int id=0;id<=mossCampion;++id) {
        require((treeFromPack(id)!=TreeForm::Empty)==(id<16 || (id>=44 && id<=50)),
                "plant ID collides with another tree");
        require(grassPack(id)==((id>=34 && id<=41) || id>=51),"grass pack ID collision");
    }
    for (const auto* name:available) {
        Mesh close,distant;
        require(specimen(close,name,1.,0.) && specimen(distant,name,1.,90.),"missing climate plant");
        require(distant.vertices.size()*2<close.vertices.size(),"missing specimen LOD");
        double high=-1.;
        for (auto index:close.indices) {
            require(index<close.vertices.size(),"climate plant index");
            const auto& v=close.vertices[index];
            require(Vec(v.normal).length2()>.98 && Vec(v.pos).length()<4.,"bad plant normal or bounds");
            high=std::max(high,double(v.pos.y));
        }
        require(fabs(high-.5)<.00001,"inventory height changed");
    }
    for (int id=cottonGrass;id<=mossCampion;++id) {
        for (uint32_t seed=0;seed<24;++seed) {
            auto grow=[&](double d){
                Mesh out;
                grass(out,{},.41,seed,d,.17,.68,false,id,3);
                return out;
            };
            auto near=grow(3.), medium=grow(grassLod(seed)-.01), far=grow(grassLod(seed)+.01);
            require(near.vertices.size()>medium.vertices.size() && medium.vertices.size()>4,
                    "ground cover thinned too early");
            require(far.indices.size()==6 && int(far.vertices.front().material.x)==Meadow,
                    "ground cover did not resolve to one pack card");
        }
    }
}

static void seaweedCheck() {
    for (auto species:{"kelp","seagrass"}) {
        Mesh nearPlant, farPlant;
        require(plants::specimen(nearPlant,species,.86,0.) &&
                plants::specimen(farPlant,species,.86,80.),"missing aquatic specimen");
        require(farPlant.vertices.size()<=40 && nearPlant.vertices.size()<=480,
                "aquatic mesh too dense");
        for (const auto* mesh:{&nearPlant,&farPlant}) {
            double top=0.;
            for (auto index:mesh->indices) {
                require(index<mesh->vertices.size(),"bad aquatic mesh index");
                const auto& v=mesh->vertices[index];
                require(int(v.material.x)==plants::Kelp && Vec(v.normal).length2()>.99,
                        "bad ribbon normal or current material");
                require(v.uv.z>=0. && (v.uv.y>0. || v.uv.z==0.),"moving seaweed root");
                top=std::max(top,double(v.pos.y));
            }
            require(fabs(top-.43)<1.e-5,"aquatic pack height changed with detail level");
        }
    }

    Planet p;
    Body b=destination(p,Region::Coast);
    // A player some distance from a chart rebase sees tilted local water.
    // Test the entire sideways sway envelope against the deepest trough.
    Chart chart{orient(unit(b.axes.y+b.axes.x*.048),b.axes.x),b.foot};
    auto scene=buildLandscape(p,chart,{0.,0.,-28.});
    Vec origin=chart.toLocal({});
    bool shallow=false, tall=false;
    for (const auto& v:scene.terrain.vertices) {
        if (int(v.material.x)!=plants::Kelp) continue;
        Vec d=Vec(v.pos)-origin;
        double drift=.87*v.uv.z; // vegetation.glsl. Vertical sway is always down.
        Vec bound{fabs(d.x)+drift,d.y,fabs(d.z)+.35*drift};
        require(bound.length()<p.radius-.185,"wild seaweed breaches a wave trough");
        if (v.uv.y==0. && p.radius-d.length()<1.2) shallow=true;
        if (v.uv.z>.33) tall=true;
    }
    require(shallow && tall,"missing shallow grass or long kelp on the shelf");
}

static Mesh garden(double distance) {
    Mesh m;
    for (uint32_t i = 1; i <= 24; ++i) {
        Vec base = {double(i), 0., 1.};
        plants::joshua(m, base, 4.2, i, distance);
        plants::tree(m, base, 8., i, distance, i % 2 != 0);
        auto form = i % 3 == 0   ? plants::TreeForm::Aspen
                    : i % 3 == 1 ? plants::TreeForm::Coastal
                                 : plants::TreeForm::Oak;
        plants::broadleaf(m, base, 9., i, distance, form, i % 3 == 1 ? 0. : .78);
        plants::shrub(m, base, .91, i, distance, i % 3 == 0 ? .84 : .158);
        plants::grass(m, base, .46, i, distance, .28, .56, i % 2 == 0);
    }
    return m;
}

// Sample actual chart cells around the globe. Restrict this to 15 metres,
// where the distant slope rejection and outer fade do not apply.
static void groveCheck() {
    using plants::TreeForm;
    Planet p;
    p.seed = 973121;
    std::array<int, size_t(TreeForm::Empty)> seen{};
    constexpr int samples = 2500;
    for (int i = 0; i < samples; ++i) {
        double y = (i + .5) * 2. / samples - 1., radius = sqrt(1. - y * y), a = 2.399963 * i;
        Vec at{radius * cos(a), y, radius * sin(a)};
        scenery::scatterCells(p, at, 8.5, 15., 3,
            [&](Vec n, double, double patch, double roll, scenery::Random rng) {
                auto s = sample(p, n);
                if (s.height < .66 || s.height > 110 || s.heat < .16 ||
                    (s.heat < .33 && s.height > 62.) || (s.heat < .35 && s.height > 38. + 143. * s.heat))
                    return;
                double grove = noise(n * p.radius / 39., p.seed + 361);
                auto form = plants::chooseTree(s, patch, grove, roll, rng.n);
                if (form != TreeForm::Empty)
                    ++seen[size_t(form)];
            });
    }
    for (size_t i = 0; i < seen.size(); ++i) {
        if (i<size_t(TreeForm::BlackSpruce)) require(seen[i] > 0, "unreachable tree species");
        else require(plants::treeFromPack(int(i)+28)==TreeForm(i), "unreachable climate tree");
        auto form = TreeForm(i);
        Mesh cards;
        plants::treeCards(cards,{},9.,231,form,.23,4);
        require(cards.vertices.size()<=36 && !cards.indices.empty(),"tree cards exceeded skyline budget");
        bool buried=false, canopy=false;
        for (auto index:cards.indices) {
            require(index<cards.vertices.size(),"bad tree card index");
            const auto& v=cards.vertices[index];
            require(Vec(v.normal).length()>.98 && Vec(v.pos).length()<17.,"invalid tree card");
            buried |= v.pos.y<-.1;
            canopy |= int(v.material.x)==plants::Brush && v.pos.y>1.5;
        }
        require(buried && canopy,"missing tree root or configured canopy card");
        if (form < TreeForm::Conifer)
            continue;
        Mesh a, b, farTree;
        double height = form == TreeForm::Conifer ? 4.27 : 9.;
        plants::growTree(a, {}, height, 231, 5., form, .23);
        plants::growTree(b, {}, height, 231, 5., form, .23);
        plants::growTree(farTree, {}, height, 231, 96., form, .23);
        require(a.vertices.size() == b.vertices.size() && a.indices == b.indices, "unstable tree");
        require(!farTree.indices.empty() && farTree.vertices.size() * 2 < a.vertices.size(),
                "invalid tree LOD");
        require((Vec(a.vertices.front().pos) - Vec(farTree.vertices.front().pos)).length() < 1.e-6,
                "tree moved between detail levels");
        for (size_t j = 0; j < a.vertices.size(); ++j)
            require((Vec(a.vertices[j].pos) - Vec(b.vertices[j].pos)).length2() < 1.e-10,
                    "unrepeatable tree geometry");
        for (const auto* mesh : {&a, &farTree}) {
            double bottom = 0., top = 0.;
            for (auto index : mesh->indices)
                require(index < mesh->vertices.size(), "bad tree index");
            for (const auto& v : mesh->vertices) {
                require(Vec(v.pos).length() < 16. && Vec(v.normal).length() > .98, "bad tree vertex");
                require(v.material.x >= plants::Spruce && v.material.x < plants::JoshuaBark + 1,
                        "bad tree material");
                bottom = std::min(bottom, double(v.pos.y));
                top = std::max(top, double(v.pos.y));
            }
            require(bottom < -.1 && top > 1.5, "missing tree root or canopy");
        }
    }
    Mesh mature, distant;
    plants::growTree(mature, {}, 11., 55291, 5., TreeForm::Conifer, .12);
    plants::growTree(distant, {}, 11., 55291, 96., TreeForm::Conifer, .12);
    require(distant.vertices.size() < 260 && distant.vertices.size() * 5 < mature.vertices.size(),
            "distant fir too dense");
    auto tip = [](const Mesh& tree) {
        Vec top{};
        for (const auto& v : tree.vertices)
            if (int(v.material.x) == plants::Bark && v.pos.y > top.y)
                top = v.pos;
        return top;
    };
    require(tip(distant).y > 10.9 && (tip(distant) - tip(mature)).length() < .05,
            "fir canopy shifted between detail levels");

    Mesh skyline;
    plants::treeCards(skyline,{},11.,55291,TreeForm::Conifer,.12,0);
    int leaders=0;
    for (size_t i=1;i<skyline.vertices.size();++i) {
        const auto& v=skyline.vertices[i];
        if (v.uv.y!=1 || v.uv.x!=1 || int(v.material.x)!=plants::Spruce) continue;
        auto center=(Vec(v.pos)+skyline.vertices[i-1].pos)*.5;
        require((center-tip(distant)).length()<.05,"far cutout shifted the leader");
        ++leaders;
    }
    require(leaders==3, "missing crossed conifer cutout");
    // The long, low branches should read separately well past the first
    // tree LOD, then resolve into one modest, shaded silhouette.
    Mesh midAcacia,farAcacia;
    plants::growTree(midAcacia,{},10.,231,216.,TreeForm::Acacia,0.);
    plants::treeCards(farAcacia,{},10.,231,TreeForm::Acacia,0.,4,{1.,0.,0.});
    int wood=0,pads=0,sprays=0;
    for (const auto& v:midAcacia.vertices) {
        wood+=int(v.material.x)==plants::Bark;
        pads+=int(v.material.x)==plants::Crown;
        sprays+=int(v.material.x)==plants::Spray;
    }
    require(wood>40 && pads>=35 && sprays>=24 && midAcacia.vertices.size()<220,
            "missing acacia forks, layered canopy or excessive mid-distance detail");
    const double acaciaHeight=plants::treeHeight(TreeForm::Acacia,10.);
    require(farAcacia.vertices.size()==4 &&
            (Vec(farAcacia.vertices[0].pos)-farAcacia.vertices[1].pos).length()<1.78*acaciaHeight,
            "oversized acacia silhouette");
    for (const auto& v:farAcacia.vertices)
        require(v.pos.y<.93*acaciaHeight && v.material.y<.46,"oversized or overlit acacia card");
    for (auto* lod : {&mature,&distant,&skyline}) {
        auto count=lod->vertices.size();
        plants::settleSnow(*lod,0,.5);
        require(lod->vertices.size()==count,"snow added another mesh layer");
        bool loaded=false;
        for(const auto& v:lod->vertices) {
            bool needle=int(v.material.x)==plants::Fir || int(v.material.x)==plants::Spruce;
            require(v.paint==(needle ? 128u : 0u),"snow entered the trunk or paint opacity");
            loaded|=needle;
        }
        require(loaded,"no snow on the evergreen boughs");
    }
}

// Unequal dimensions, a non-unit base cell and two independent rotations
// catch world/local mix-ups and texture coordinates stretched to fit a wall.
static void stretchedBlockCheck() {
    Chart chart{northFrame(unit({.53, .67, -.22})), {121., -370., 43.}};
    Block b;
    b.axes = orient(unit({-.24, .91, .33}), {1., .02, .53});
    b.center = chart.toWorld({2., -1., 5.});
    b.size = 1.64;
    b.stretch = {3.4, 1.73, .084};
    const double scale[] = {b.stretch.x, b.stretch.y, b.stretch.z};
    constexpr int pack = materialCount - 1;
    for (int slot : {0, pack}) for (bool ghost : {false, true}) {
        b.finish = slot * 2 + 1;
        Mesh mesh;
        const int prior = assets[pack].kind;
        assets[pack].kind = 7;
        addBlock(mesh, chart, b, ghost);
        assets[pack].kind = prior;
        std::array<int, 6> faces{};
        for (const auto& v : mesh.vertices) {
            Vec p = b.axes.local(chart.toWorld(v.pos) - b.center);
            Vec n = b.axes.local(chart.axes.world(v.normal));
            double coord[] = {p.x, p.y, p.z}, normal[] = {n.x, n.y, n.z};
            require(fabs(n.length2() - 1.) < 1.e-5 && dot(p, n) > 0., "invalid stretched normal");
            require(v.material.x == (ghost ? 4 : 3) && v.material.y == (slot == pack ? 21 : 1) &&
                    fabs(v.material.z - b.size) < 1.e-5, "wrong building finish or cell size");
            for (int axis = 0; axis < 3; ++axis) {
                double half = .5 * b.size * scale[axis];
                require(fabs(coord[axis]) <= half + 1.e-5, "bevel outside stretched block");
                if (fabs(normal[axis]) < .99999) continue; // rounded edge
                int sign = normal[axis] > 0. ? 1 : -1;
                ++faces[axis * 2 + (sign > 0)];
                require(fabs(coord[axis] - sign * half) < 1.e-5, "stretched face misplaced");
                if (!ghost && slot==0) {
                    // Aggregate stays registered to the planet even when
                    // pieces have different sizes, pivots or rotations.
                    Vec phase=chart.toWorld(v.pos)-Vec(v.uv);
                    for(double c:{phase.x,phase.y,phase.z})
                        require(fabs(std::remainder(c,256.))<2.e-5,"concrete aggregate has a seam");
                    for(int k=0;k<3;++k)
                        require(fabs(fabs(coord[k])-.5*b.size*scale[k])<1.e-5,"concrete lip recessed");
                    continue;
                }
                int u = (axis + 1) % 3, w = (axis + 2) % 3;
                double texU = 2. * coord[u] / b.size + scale[u] - 1.;
                double texV = 2. * coord[w] * (axis == 2 ? 1 : sign) / b.size + scale[w] - 1.;
                require(v.uv.z == axis && fabs(v.uv.x - texU) < 1.e-5 && fabs(v.uv.y - texV) < 1.e-5,
                        "stretched wall lost texel density or flipped its pattern");
            }
        }
        for (int count : faces)
            require(count >= 4, "missing stretched face");
    }
}

static void packAtlasCheck() {
    FoliageRule a{34,511,6.,1.,0,3}, b=a;
    require(plants::packAtlas({a}).empty(),"native cards should not require a pack atlas");
    a.silhouette=b.silhouette=std::string(256,'0');
    a.silhouette.front()='8'; // top left
    b.silhouette.back()='1';  // bottom right, same species in another pack
    require(a.assignLayer(0) && b.assignLayer(191),"valid silhouette rejected");
    const auto atlas=plants::packAtlas({b,a});
    auto pixel=[&](int x,int y) { return 2*(y*plants::textureSize+x); };
    constexpr int side=plants::cardSize, gutter=plants::cardGutter, scale=side/32;
    constexpr int height=plants::atlasHeight-plants::textureSize, width=plants::textureSize;
    require(atlas.size()==size_t(2*width*height),"last layer missing from pack atlas");
    for (int y=0;y<height;++y) for (int x=0;x<width;++x) {
        auto corner=[=](int u,int v) {
            return u>=gutter && u<gutter+scale && v>=gutter+side-scale && v<gutter+side;
        };
        bool filled=corner(x,y) || corner(width-1-x,height-1-y);
        auto i=pixel(x,y);
        require(atlas[i]==(filled ? 255 : 0) && (atlas[i+1]>0)==filled,
                "wrong mask orientation, pack overlap or pigment in transparent pixel");
    }
    b.silhouette[17]='x';
    require(!b.assignLayer(1),"invalid hex in pack silhouette accepted");
    // A broad solid mask should resolve into sprays above continuous wood.
    FoliageRule tree{47,511,1.,1.,0,4};
    tree.silhouette=std::string(256,'f');
    require(tree.assignLayer(0),"invalid umbrella acacia card");
    const auto crown=plants::packAtlas({tree});
    require(crown==plants::packAtlas({tree}),"unstable crown detail");
    int gaps=0, partial=0, samples=0;
    for (int y=scale;y<side-scale;++y) for (int x=scale;x<side-scale;++x) {
        int i=pixel(gutter+x,gutter+y);
        require(crown[i+1]<=crown[i],"unpremultiplied crown pigment");
        require(plants::cardHit(tree,(x+.5)/side,(y+.5)/side)==(crown[i]>=89),
                "tree picking disagrees with the rendered cutout");
        if (y<17*scale) require(crown[i]==255 && crown[i+1]<20,"broken or green trunk");
        if (y>=23*scale) {
            ++samples;
            gaps+=crown[i]<89;
            partial+=crown[i]>0 && crown[i]<255;
        }
    }
    require(gaps>samples/50 && gaps<samples/3 && partial>samples/30,"missing crown sprays or porous tree");
}

static void projectedTreeCheck() {
    using namespace plants;
    auto atlas=crownAtlas();
    require(atlas.size()==size_t(textureSize*textureSize*2) && atlas==crownAtlas(),
            "missing or unstable tree projection atlas");
    auto check=[&](const std::vector<uint8_t>& pixels,int width,int slot) {
        const int left=cardCell*(slot%cardColumns)+(width-textureSize);
        const int bottom=cardCell*(slot/cardColumns);
        int leaves=0, wood=0, gaps=0;
        for(int j=0;j<cardCell;++j) for(int i=0;i<cardCell;++i) {
            int k=2*((bottom+j)*width+left+i);
            int alpha=pixels.at(k), pigment=pixels.at(k+1);
            require(pigment<=alpha,"unpremultiplied tree pigment");
            int u=i-cardGutter,v=j-cardGutter;
            if(u<0 || v<0 || u>=cardSize || v>=cardSize)
                require(!alpha,"tree escaped mip gutter");
            else if(alpha>82) {
                if(pigment*10<alpha) ++wood;
                else ++leaves;
            } else ++gaps;
        }
        require(leaves>75 && wood>12 && gaps>500,"missing branches, trunk or gaps");
    };
    for(int i=0;i<alpineCrowns+alpineVariants;++i) check(atlas,textureSize,i);
    const Vec base={.75,-3.,1.5};
    for(int i=0;i<int(TreeForm::Empty);++i) {
        Mesh tree;
        treeCards(tree,base,9.,341,TreeForm(i),.22,-1,{1.,0.,0.});
        require(tree.vertices.size()==4 && tree.indices.size()==6,"skyline exceeded one quad");
        const auto& v=tree.vertices;
        require((v[0].uv.x==crownU(2*i) || v[0].uv.x==crownU(2*i+1)) &&
                v[1].uv.x==v[0].uv.x+1 && v[2].uv.x==v[0].uv.x && v[3].uv.x==v[1].uv.x,
                "wrong native tree projection");
        Vec root=(Vec(v[0].pos)+v[1].pos)*.5, leader=(Vec(v[2].pos)+v[3].pos)*.5;
        require(((root+leader*.1)/1.1-base).length()<1.e-5,"tree projection moved the stem");
    }
    FoliageRule oak{2,511,1.,1.,0,4,std::string(256,'f')};
    require(oak.assignLayer(191),"last tree layer rejected");
    check(packAtlas({oak},true),atlasWidth,191);
    Mesh tree;
    treeCards(tree,base,9.,341,TreeForm::Oak,.22,oak.card,{1.,0.,0.},oak.layer);
    require(tree.vertices[0].uv.x==crownU(nativeCrowns+191),"pack tree overlaps the native atlas");
}

static void perchCheck(const Planet& p, const Landscape& scene) {
    // Use an actual rendered parent, not its understory siblings.
    const PlantRange* parent=nullptr;
    Vec root{};
    scenery::scatterCells(p,unit(scene.chart.origin),8.5,30.,3,
        [&](Vec n,double,double,double,scenery::Random rng) {
            if (parent) return;
            for (const auto& range:scene.plants) if (range.id==rng.cell) {
                parent=&range;
                root=surface(p,n);
                break;
            }
        });
    require(parent!=nullptr,"no parent tree near the test chart");
    auto hit=treePerch(p,root,{});
    require(hit.id==parent->id && dot(hit.point-root,unit(root))>1.,"missing elevated perch");
    Vec at=scene.chart.toLocal(hit.point);
    bool attached=false;
    for (size_t i=0;i<parent->count;++i) {
        auto& vertex=scene.terrain.vertices[scene.terrain.indices[parent->first+i]];
        if ((Vec(vertex.pos)-at).length()<.03) attached=true;
    }
    require(attached,"perch is detached from the rendered tree");

    // Isolate this tree near the lookup boundary. The search radius must
    // not act as a draw distance and shrink its canopy.
    Vec edge=surface(p,unit(root+northFrame(unit(root)).x*11.75));
    ClearedPlants cleared;
    scenery::scatterCells(p,unit(edge),8.5,12.,3,
        [&](Vec,double,double,double,scenery::Random rng) {
            if (rng.cell!=hit.id) cleared.insert(rng.cell);
        });
    auto repeat=treePerch(p,edge,cleared);
    require(repeat.id==hit.id && (repeat.point-hit.point).length()<.001,"perch changed with search distance");
    cleared.insert(hit.id);
    require(!treePerch(p,edge,cleared).id,"cleared parent still offers a perch");
}

// Pick a generated crown rather than hard-coding a hillside coordinate.
// Only two landscape builds are required, one at the lookout and another
// at a tree. Adjacent stems in the second view also exercise the card LOD.
static void mountainPineCheck() {
    Planet p;
    p.regional=p.climate=p.basin=true;
    const auto lookout=basin::lookout(p);
    uint64_t id=0;
    Vec root{};
    std::unordered_set<uint64_t> distant;
    {
        auto scene=buildLandscape(p,{lookout.axes,lookout.foot},{});
        const auto& mesh=scene.terrain;
        for(const auto& plant:scene.plants) {
            if(int(plant.id>>46)/6!=6) continue;
            require(distant.insert(plant.id).second,"duplicate distant pine");
            if(id) continue;
            const auto& a=mesh.vertices[mesh.indices[plant.first]];
            const auto& b=mesh.vertices[mesh.indices[plant.first+1]];
            require(a.material.x==-2. && b.material.x==-2.,"missing distant pine crown");
            require((a.paint&0xffff00u) && a.paint==b.paint && !(a.paint&0xff0000ffu),
                    "regional pine root colour escaped its two reserved bytes");
            Vec base=(Vec(a.pos)+Vec(b.pos))*.5;
            root=surface(p,unit(scene.chart.toWorld(base)));
            id=plant.id;
        }
    }
    require(id!=0,"no generated pines above basin");
    auto perch=treePerch(p,root,{});
    require(perch.id==id && treePerch(p,root,{id}).id!=id,"pine perch or clearing lost the stem ID");
    auto scene=buildLandscape(p,{northFrame(unit(root)),root},{});
    bool found=false,card=false;
    for(const auto& plant:scene.plants) {
        if(!distant.count(plant.id)) continue;
        const auto& mesh=scene.terrain;
        if(plant.id!=id) {
            const auto& v=mesh.vertices[mesh.indices[plant.first]];
            if(int(v.material.x)==plants::Bark && plant.count<100) card=true;
            continue;
        }
        require(!found,"duplicate near pine");
        bool needles=false,trunk=false;
        for(unsigned i=0;i<plant.count;i++) {
            const auto& v=mesh.vertices[mesh.indices[plant.first+i]];
            require(v.material.x>=0.,"pine silhouette remained with the near mesh");
            needles|=int(v.material.x)==plants::Fir;
            trunk|=int(v.material.x)==plants::Bark && Vec(v.pos).length()<1.;
        }
        require(needles && trunk && plant.count>100,"distant pine did not become a rooted 3D tree");
        found=true;
    }
    require(found && card,"basin trees disappeared between detail levels");
}

// A dry Windward slope 170 m right and 1380 m ahead of the original
// lookout. Use its planet coordinates so camera selection is independent.
static void highlandGroveCheck() {
    Planet p;
    p.seed=3081991;
    p.climate=p.basin=true;
    const Vec n=unit({-.549936731076,.348983020164,-.758801979077});
    const auto s=sample(p,n);
    require(s.height>120. && s.heat>.61 && s.moisture<.12 && !basin::region(p,n),
            "expected a naturally dry highland slope");
    const Vec at=surface(p,n);
    // Check visibility from the valley, not just which trees can be
    // selected when standing among the trunks.
    {
        const Body origin=basin::lookout(p);
        auto scene=buildLandscape(p,{origin.axes,origin.foot},{},{},{100,100});
        std::unordered_set<uint64_t> ids;
        int visible=0;
        for(const auto& tree:scene.plants) {
            if((tree.id>>46)/6!=5) continue;
            require(ids.insert(tree.id).second && tree.count>=6 &&
                    size_t(tree.first)+tree.count<=scene.terrain.indices.size(),"invalid alpine range");
            const auto& v=scene.terrain.vertices.at(scene.terrain.indices.at(tree.first));
            require((v.paint&0xffff00u) && !(v.paint&0xff000000u),
                    "alpine tree lost root colour or changed paint opacity");
            if(v.pos.z< -800 && v.pos.z> -2140 && fabs(v.pos.x)<-.27*v.pos.z && v.material.x==-4.) {
                require(tree.count==6 && v.uv.x>=plants::crownU(plants::alpineCrowns) &&
                        v.uv.x<plants::crownU(plants::alpineCrowns+plants::alpineVariants),
                        "alpine skyline lost its single projected fir");
                ++visible;
            }
        }
        require(visible>100,"missing distant firs in the highland viewing corridor");
        scene={};
        // Changing a viewing distance should only add or remove the outer
        // portion of a stand. The same surviving stems retain their IDs.
        for(int visibility : {0,50,250,500}) {
            auto view=buildLandscape(p,{origin.axes,origin.foot},{},{},{100,visibility});
            if (visibility==500) plantPatchCheck(view);
            size_t kept=0,total=0;
            for(const auto& tree:view.plants) if((tree.id>>46)/6==5) {
                kept+=ids.count(tree.id);
                ++total;
                if (!visibility) {
                    const auto& root=view.terrain.vertices.at(view.terrain.indices.at(tree.first));
                    require(hypot(root.pos.x,root.pos.z)<treeRange+16.,"zero tree visibility retained a far pine");
                }
            }
            if(visibility<100)
                require((!visibility || total>0) && total<ids.size() && total==kept,"shorter view changed surviving firs");
            else
                require(total>ids.size() && kept==ids.size(),"farther view failed to extend the fir belt");
        }
    }
    // Perch queries only inspect stems within 12 m. Remove them one at
    // a time to expose other members of the same parent cell.
    ClearedPlants removed;
    std::vector<WildHit> pines;
    for(int i=0;i<16;++i) {
        auto hit=treePerch(p,at,removed);
        if(!hit.id) break;
        require(removed.insert(hit.id).second,"cleared highland stem is still present");
        if((hit.id>>46)/6==5) pines.push_back(hit);
    }
    require(pines.size()>=4,"no highland grove above the dunes");
    Planet old=p;
    old.basin=false;
    require((treePerch(old,surface(old,n),{}).id>>46)/6!=5,"new pines leaked into older terrain");
    for(const auto& a:pines) for(const auto& b:pines) {
        if(a.id==b.id || !(a.id&15) || !(b.id&15) || (a.id>>4)!=(b.id>>4)) continue;
        for(const auto& stem:{a,b}) {
            removed.erase(stem.id);
            auto repeat=treePerch(p,at,removed);
            require(repeat.id==stem.id && (repeat.point-stem.point).length()<.001,
                    "clearing one pine moved or removed a sibling");
            removed.insert(stem.id);
        }
        return;
    }
    require(false,"no separately addressable pine siblings");
}

static void desertColoniesCheck() {
    Planet p;
    p.climate=p.basin=true;
    // Find a stable, dry fan without consulting a named landmark.
    for(int i=0;i<4096;++i) {
        double y=.17+.34*(i+.5)/4096., r=sqrt(1.-y*y);
        Vec n{r*cos(i*2.39996),y,r*sin(i*2.39996)};
        auto s=sample(p,n);
        if(habitatOf(s)!=Habitat::Desert || s.height<12. || s.height>70. ||
           s.dune>.08 || s.rock>.16) continue;
        auto scene=buildLandscape(p,{northFrame(n),surface(p,n)},{});
        int tufts=0,scrub=0;
        std::unordered_set<uint64_t> ids;
        for(auto& plant:scene.plants) {
            int type=int(plant.id>>46)/6;
            if (type!=2 && type!=4) continue;
            require(ids.insert(plant.id).second && plant.count>0,"invalid desert colony");
            if(type==4) ++tufts;
            else ++scrub;
        }
        require(tufts>0 && scrub>0,"dry ground lost grass or scrub");
        return;
    }
    require(false,"no stable desert floor");
}

static void growthCheck() {
    require(VegetationSettings{}.groundDensity==250 && VegetationSettings{}.treeScale()==2.5 &&
            VegetationSettings{0,-1}.treeScale()==0. && VegetationSettings{0,600}.treeScale()==5.,
            "vegetation midpoint or tree limits changed");
    Planet p;
    Body b=destination(p,Region::Meadow);
    Chart chart{b.axes,b.foot};
    // Only two species can grow here. Include a disabled species and one
    // restricted to open dunes where terrain scatter is suppressed.
    p.foliageRules={{5,511,6.,1.,0x00FF00,1}, {35,511,735.,1.,0x0000FF,7},
                    {3,511,0.,1.,0,2}, {4,1<<6,100.,1.,0,2}};
    for (int i=0;i<2;++i) {
        p.foliageRules[i].silhouette=std::string(256,i ? 'a' : 'F');
        require(p.foliageRules[i].assignLayer(i),"could not assign pack card");
    }
    auto scene=buildLandscape(p,chart,{},{},{100,100});
    plantPatchCheck(scene);
    perchCheck(p,scene);
    int trees=0, grasses=0;
    for (const auto& range:scene.plants) {
        int type=int(range.id>>46)/6;
        if (type!=3 && type!=4) continue;
        if ((range.id&15)!=0) continue;
        auto& mesh=scene.terrain;
        require(size_t(range.first)+range.count<=mesh.indices.size(),"scatter range outside mesh");
        auto& vertex=mesh.vertices[mesh.indices[range.first]];
        if (type==3) {
            const auto pigment=vertex.paint&0xffff00u;
            const auto& last=mesh.vertices[mesh.indices[range.first+range.count-1]];
            require(pigment && (last.paint&0xffff00u)==pigment && !(vertex.paint&0xff000000u),
                    "tree root colour missing or inconsistent across the crown");
        }
        double distance=hypot(vertex.pos.x,vertex.pos.z);
        if (distance<20. || (type==3 ? distance>184. : distance>77.)) {
            float offset=distance<20. ? 0.f : type==3 ? 2.f : 4.f;
            for (size_t j=0; j<range.count; ++j) {
                const auto& v=mesh.vertices[mesh.indices[range.first+j]];
                if (v.material.x<plants::Spruce || v.material.x>=plants::Blade) continue;
                require(v.uv.x>=offset && v.uv.x<=offset+1.f && v.uv.y>=0 && v.uv.y<=1,
                        "native or distant leaf UV outside its assigned card");
            }
        }
        if (type==3 && distance>184.) {
            bool matched=false;
            for (size_t j=0;j<range.count;++j) {
                auto mat=mesh.vertices[mesh.indices[range.first+j]].material;
                if (int(mat.x)==plants::Fir && mat.y>.3 && mat.z==0.) matched=true;
            }
            require(matched && range.count<=60,"far tree did not use the pack cutout and tint");
            ++trees;
        }
        if (type==4 && distance>77.) {
            require(range.count==6 && int(vertex.material.x)==plants::Sedge &&
                    vertex.material.y==0. && vertex.material.z>.3,"grass did not thin to one tinted card");
            ++grasses;
        }
    }
    require(trees>0 && grasses>0,"missing outer vegetation rings");
    // Isolate a distant pack tree and click the centre of one of its
    // opaque crown triangles. Validate the same ID from a server chart.
    ClearedPlants others;
    for (const auto& plant:scene.plants) others.insert(plant.id);
    bool reached=false;
    for (const auto& plant:scene.plants) {
        if ((plant.id>>46)/6!=3 || (plant.id&15)) continue;
        const auto& mesh=scene.terrain;
        for (size_t i=plant.first;i<plant.first+plant.count;i+=3) {
            const auto& a=mesh.vertices[mesh.indices[i]];
            if (a.uv.x<1.5 || int(a.material.x)!=plants::Fir) continue;
            Vec contact=chart.toWorld((Vec(a.pos)+mesh.vertices[mesh.indices[i+1]].pos+
                                        mesh.vertices[mesh.indices[i+2]].pos)/3.);
            double distance=(contact-b.eye()).length();
            if (distance<90. || distance>148.) continue;
            others.erase(plant.id);
            Vec camera=b.eye()+b.axes.y*2.+b.axes.z*3.;
            auto hit=wildPlant(p,chart,b.eye(),camera,unit(contact-camera),editReach+4.,others);
            require(hit.id==plant.id && (hit.point-b.eye()).length()>70. &&
                    wildPlant(p,chart,b.eye(),hit.point,{},0.,{},hit.id).id==hit.id,
                    "long distance clearing failed");
            Vec tooFar=hit.point+unit(b.eye()-hit.point)*(editReach+.1);
            require(!wildPlant(p,chart,tooFar,hit.point,{},0.,{},hit.id).id,
                    "accepted plant beyond edit reach");
            reached=true;
            break;
        }
        if (reached) break;
    }
    require(reached,"no distant tree to pick");
    // An extra spray of blades is part of the existing root. It must
    // disappear with that root and must not change a tree or shrub.
    std::unordered_set<uint64_t> roots;
    std::vector<std::pair<uint64_t,uint32_t>> woody;
    size_t blades=0;
    for(const auto& plant:scene.plants) {
        if((plant.id>>46)/6==4) {
            roots.insert(plant.id);
            blades+=plant.count;
        } else woody.emplace_back(plant.id,plant.count);
    }
    scene={};
    // A rotated cabin hides a subset of low plants only while it is there.
    // The density passes below must recover every original, uncleared root.
    {
        VegetationSettings settings{100,100};
        const Frame cabin{b.axes.z,b.axes.y,b.axes.x*-1.};
        settings.cabins.push_back({b.foot,{4.,4.2,6.},cabin});
        require(settings.sheltered(b.foot+cabin.world({3.8,0,4.9})) &&
                settings.sheltered(b.foot+cabin.world({1.,0,5.9})) &&
                !settings.sheltered(b.foot+cabin.world({3.8,0,5.9})) &&
                !settings.sheltered(b.foot-cabin.y*4.),"cabin missed deck, steps or open ground");
        auto covered=buildLandscape(p,chart,{},{},settings);
        size_t remaining=0;
        for (const auto& plant:covered.plants)
            if ((plant.id>>46)/6==4) ++remaining;
        require(remaining>0 && remaining<roots.size(),"cabin failed to mask local grass");
    }
    size_t previous=0;
    for(int density:{0,50,200,250,500}) {
        ClearedPlants cleared{*roots.begin()};
        auto view=buildLandscape(p,chart,{},cleared,{density,100});
        size_t shoots=0,clumps=0,index=0;
        for(const auto& plant:view.plants) {
            if((plant.id>>46)/6==4) {
                require(roots.count(plant.id) && !cleared.count(plant.id),"groundcover escaped a root");
                const auto& vertex=view.terrain.vertices[view.terrain.indices[plant.first]];
                if (!density) require(int(vertex.material.x)==plants::Kelp,"zero density kept grass");
                if (hypot(vertex.pos.x,vertex.pos.z)>77.)
                    require(plant.count==6,"extra shoots exceeded the far ring budget");
                shoots+=plant.count;
                ++clumps;
            } else {
                require(index<woody.size() && woody[index++]==std::make_pair(plant.id,plant.count),
                        "changing grass density altered a woody plant");
            }
        }
        require(index==woody.size(),"lost woody plants at a ground density setting");
        if(density==50) require(clumps>0 && clumps+1<roots.size() && shoots<blades,"grass did not thin");
        if(density>100) require(clumps+1==roots.size() && shoots>blades,"missing extra shoots on live roots");
        if(density) require(shoots>previous,"raising grass density failed to add shoots");
        previous=shoots;
    }
}

static void clearingCheck(bool report, bool configured=false) {
    using namespace std::chrono;
    Planet p;
    if (configured) {
        FoliageRule r;
        while (std::cin>>r.species>>r.biomes>>r.spawnrate>>r.size>>r.color>>r.card>>r.silhouette) {
            r.layer=-1;
            require(r.assignLayer(p.foliageRules.size()),"invalid plant silhouette");
            p.foliageRules.push_back(r);
        }
        require(std::cin.eof() && !p.foliageRules.empty(),"expected server growth rules");
    }
    const Body b=destination(p,Region::Meadow);
    Chart chart{b.axes,b.foot};
    ClearedPlants removed;
    for (int i=0; i<36 && removed.size()<4; ++i) {
        Vec ray=b.axes.forward(i*.4,-.67);
        auto ground=aim(b,i*.4,-.67,p,{},1.,7.);
        double range=ground.valid ? (ground.point-b.eye()).length() : 7.;
        VegetationSettings settings{report ? 100 : 500,100};
        auto picked=wildPlant(p,chart,b.eye(),b.eye(),ray,range,removed,0,settings);
        if (!picked.id) continue;
        require(wildPlant(p,chart,b.eye(),picked.point,{},0.,removed,picked.id).id==picked.id,
                "server could not reproduce clicked plant");
        require(!wildPlant(p,chart,b.eye(),b.eye(),ray,(picked.point-b.eye()).length()-.01,removed,0,settings).id,
                "picked through an obstacle");
        removed.insert(picked.id);
        require(!wildPlant(p,chart,b.eye(),picked.point,{},0.,removed,picked.id).id,"removed root returned");
        if (report) std::cout<<std::setprecision(17)<<"UPROOT "<<picked.id<<' '<<picked.point.x<<' '
                             <<picked.point.y<<' '<<picked.point.z<<'\n';
    }
    require(removed.size()>=2,"no distinct meadow plants picked");
    if (!report || configured) return;
    auto measure=[&](const ClearedPlants& cleared) {
        auto start=steady_clock::now();
        auto scene=buildLandscape(p,chart,{},cleared);
        std::cout<<"Landscape "<<cleared.size()<<" removals: "
                 <<duration_cast<microseconds>(steady_clock::now()-start).count()/1000.
                 <<" ms, "<<scene.terrain.indices.size()/3<<" triangles\n";
        return scene.terrain.indices.size();
    };
    auto before=measure({});
    require(measure(removed)<before,"no triangles removed");
    for (uint64_t id=1;id<=10000;++id) removed.insert(id);
    for (int i=0;i<4;++i) { measure({}); measure(removed); }
    auto start=steady_clock::now();
    for (int n=0;n<40;++n)
        wildPlant(p,chart,b.eye(),b.eye(),b.axes.forward(n*.18,-.77),7.,removed);
    std::cout<<"Average local pick (ms) "<<duration_cast<microseconds>(steady_clock::now()-start).count()/40000.<<'\n';
}
// Compare the production instance stream against the uncompressed mesh.
// The two are sorted into different spatial bins, so match the first
// corner by position and check the other three before consuming the match.
static void cardStreamCheck(const Landscape& scene,const Landscape& reference) {
    const auto& mesh=reference.terrain;
    require(scene.cards.size()>100 && !scene.cardPatches.empty(),"missing plant instances");
    require(scene.terrain.vertices.size()+4*scene.cards.size()==mesh.vertices.size() &&
            scene.terrain.indices.size()+6*scene.cards.size()==mesh.indices.size(),
            "instancing lost or duplicated geometry");
    std::unordered_multimap<float,const Vertex*> candidates;
    for(const auto& p:reference.plants) {
        if(p.count>24 || p.count%6) continue;
        for(unsigned i=p.first;i<p.first+p.count;i+=6) {
            auto k=mesh.indices.at(i);
            if(k+3<mesh.vertices.size() && mesh.indices[i+1]==k+1 && mesh.indices[i+2]==k+2)
                candidates.emplace(mesh.vertices[k].pos.x,&mesh.vertices[k]);
        }
    }
    size_t cursor=0,crowns=0;
    for(const auto& patch:scene.cardPatches) {
        require(patch.first==cursor && patch.count,"missing or overlapping instance patches");
        for(unsigned j=0;j<patch.count;++j) {
            const auto& card=scene.cards.at(cursor++);
            if(card.uv.x>=plants::crownU(0)) ++crowns;
            auto [it,end]=candidates.equal_range(card.base.x);
            for(;it!=end;++it) {
                auto v=it->second;
                if((Vec(v[0].pos)-card.base).length2()==0 &&
                   (Vec(v[1].pos)-card.base-card.width).length2()<1.e-6 &&
                   (Vec(v[2].pos)-card.base-card.rise).length2()<1.e-6) break;
            }
            require(it!=end,"instance has no matching source quad");
            for(int i=0;i<4;++i) {
                const auto& v=it->second[i];
                Vec point=Vec(card.base)+Vec(card.width)*(i%2)+Vec(card.rise)*(i/2);
                require((point-v.pos).length2()<1.e-6 && v.paint==card.paint &&
                        (Vec(v.material)-(i<2 ? card.bottom : card.top)).length2()==0 &&
                        v.uv.x==card.uv.x+i%2 && v.uv.y==i/2 && v.uv.z==(i<2 ? 0.f : card.uv.z),
                        "instance corner, colour, UV or bend changed");
                auto component=[&](int shift) {
                    int byte=(card.normals[i]>>shift)&255;
                    return (byte>127 ? byte-256 : byte)/127.;
                };
                Vec n{component(0),component(8),component(16)};
                require((n-v.normal).length()<.007,"packed foliage normal changed direction");
                double wind=1.4*fabs(v.uv.z);
                require(point.x-wind>=patch.lo.x && point.x+wind<=patch.hi.x &&
                        point.y-wind>=patch.lo.y && point.y+wind<=patch.hi.y &&
                        point.z-wind>=patch.lo.z && point.z+wind<=patch.hi.z,
                        "animated instance escapes patch bounds");
            }
            candidates.erase(it);
        }
    }
    require(cursor==scene.cards.size() && crowns>100,"incomplete skyline instance stream");
}

static void streamCheck(bool report) {
    using namespace std::chrono;
    Planet p;
    p.climate=p.basin=true;
    Body body=destination(p,Region::Forest);
    Chart chart{body.axes,body.foot};
    auto stream=makeLandscapeStream();
    auto bytes=[](const Landscape& scene) {
        return scene.terrain.vertices.size()*sizeof(Vertex)+scene.terrain.indices.size()*sizeof(uint32_t)
               +scene.cards.size()*sizeof(PlantCard);
    };
    auto build=[&](const char* label,Vec center,LandscapeStream* cache) {
        auto start=steady_clock::now();
        auto scene=buildLandscape(p,chart,center,{},{},cache);
        if(report) {
            std::cout<<label<<"  "<<duration<double,std::milli>(steady_clock::now()-start).count()<<" ms, ";
            if(cache) std::cout<<scene.samplesBuilt<<" new samples, "<<scene.samplesReused<<" reused, ";
            std::cout<<scene.cards.size()<<" instances, "<<bytes(scene)<<" upload bytes\n";
        }
        return scene;
    };
    {
        auto initial=build("Initial",{},stream.get());
        require(initial.samplesBuilt && !initial.samplesReused,"fresh stream reused stale data");
    }
    // Opposite signs, non-integral shifts and different snap widths move
    // the previous hole independently of the outer edge of each ring.
    const Vec at{11.375,0.,-9.625};
    auto warm=build("Moved",at,stream.get());
    require(warm.samplesBuilt && warm.samplesReused>3*warm.samplesBuilt,
            "camera movement did not reuse most terrain samples");
    {
        auto cold=build("Cold",at,makeLandscapeStream().get());
        require(!cold.samplesReused && cold.samplesBuilt==warm.samplesBuilt+warm.samplesReused,
                "cache sample counts disagree");
        // These are the actual packed vertex and instance upload buffers.
        auto same=[](const auto& a,const auto& b) {
            return a.size()==b.size() && (a.empty() || !std::memcmp(a.data(),b.data(),a.size()*sizeof(a[0])));
        };
        require(same(cold.terrain.vertices,warm.terrain.vertices) && cold.terrain.indices==warm.terrain.indices &&
                same(cold.cards,warm.cards) && same(cold.cardPatches,warm.cardPatches) &&
                same(cold.plantPatches,warm.plantPatches),"shifted terrain differs from a fresh build");
    }
    {
        auto full=build("Uncompressed",at,nullptr);
        cardStreamCheck(warm,full);
        require(bytes(warm)<bytes(full),"plant instances did not reduce geometry uploads");
        if(report) std::cout<<"Upload savings  "<<bytes(full)-bytes(warm)<<" bytes\n";
    }
    auto height=[&](const Landscape& scene) {
        for(const auto& v:scene.terrain.vertices)
            if(v.material.x>=0. && v.material.x<.5 && fabs(v.pos.x-at.x)<.05 && fabs(v.pos.z-at.z)<.05)
                return v.pos.y;
        throw std::runtime_error("missing centre terrain sample");
    };
    const auto before=height(warm);
    warm={};
    require(applyTerrain(p,{TerrainTool::Raise,chart.toWorld(at),5.}),"stream edit rejected");
    auto edited=build("Edited",at,stream.get());
    require(edited.samplesBuilt && !edited.samplesReused && fabs(height(edited)-before-.35)<.04,
            "terrain cache survived a height edit");

    // Clear a stand in the projected ring, where the trunk foot extends
    // below the soil. Recover the true stem position along its lean.
    auto root=[&](const PlantCard& card) {
        return unit(chart.toWorld(Vec(card.base)+Vec(card.width)*.5+Vec(card.rise)/11.));
    };
    auto target=std::find_if(edited.cards.begin(),edited.cards.end(),[&](const PlantCard& card) {
        return card.uv.x>=plants::crownU(0) && (Vec(card.base)-at).length()>treeRange+128.;
    });
    require(target!=edited.cards.end(),"no projected tree for clearing brush");
    Vec center=root(*target);
    require(applyTerrain(p,{TerrainTool::Clear,center*p.radius,8.}),"stream clear rejected");
    // A small tolerance accounts for interpolating the visible root on a
    // coarse triangle instead of querying its exact surface point.
    auto nearby=[&](const Landscape& view,bool cleared) {
        std::vector<PlantCard> neighbors;
        for(const auto& card:view.cards) if(card.uv.x>=plants::crownU(0)) {
            double distance=(root(card)-center).length()*p.radius;
            require(!cleared || distance>=7.95,"cleared tree remained in the instance stream");
            if(distance>8.05 && distance<80.) neighbors.push_back(card);
        }
        return neighbors;
    };
    auto neighbors=nearby(edited,false);
    edited={};
    auto cleared=build("Cleared",at,stream.get());
    require(!cleared.samplesBuilt && cleared.samplesReused,"Clear recomputed unmodified elevations");
    auto retained=nearby(cleared,true);
    require(!neighbors.empty() && neighbors.size()==retained.size() &&
            !std::memcmp(neighbors.data(),retained.data(),neighbors.size()*sizeof(PlantCard)),
            "clear brush moved or removed a neighboring tree");
}

int main(int argc, char** argv) {
    try {
        if(argc==2 && std::string(argv[1])=="--stream") {
            streamCheck(true);
            return 0;
        }
        if (argc==2 && (std::string(argv[1])=="--clearing" || std::string(argv[1])=="--growth")) {
            clearingCheck(true,std::string(argv[1])=="--growth");
            return 0;
        }
        clearingCheck(false);
        packAtlasCheck();
        projectedTreeCheck();
        streamCheck(false);
        growthCheck();
        desertColoniesCheck();
        mountainPineCheck();
        highlandGroveCheck();
        stretchedBlockCheck();
        groveCheck();
        auto map = plants::foliageAtlas();
        require(map == plants::foliageAtlas(), "unstable foliage texture");
        std::array<int, 8> samples{};
        for (int y = 0; y < plants::textureSize; ++y) {
            for (int x = 0; x < plants::textureSize; ++x) {
                auto pixel = (y * plants::textureSize + x) * 2;
                if (map[pixel] >= 90)
                    samples[(y / 512) * 4 + x / 256]++;
            }
        }
        for (int n : samples)
            require(n > 500 && n < 120000, "missing foliage cutout");
        riverMaskCheck();
        swellCheck();
        landscapeCheck();
        snowContactCheck();
        groundFloraCheck();
        climateFloraCheck();
        seaweedCheck();
        auto a = garden(4), b = garden(4), farMesh = garden(96);
        require(a.vertices.size() == b.vertices.size() && a.indices == b.indices,
                "non-repeatable plant geometry");
        require(farMesh.vertices.size() * 2 < a.vertices.size(), "distant geometry too dense");
        for (auto form : {plants::TreeForm::Aspen, plants::TreeForm::Coastal, plants::TreeForm::Oak}) {
            Mesh nearTree, distantTree;
            plants::broadleaf(nearTree, {}, 8., 341, 5, form, .54);
            plants::broadleaf(distantTree, {}, 8., 341, 101, form, .54);
            auto has = [](const Mesh& m, plants::Species part) {
                for (const auto& v : m.vertices)
                    if (int(v.material.x) == part)
                        return true;
                return false;
            };
            const auto trunk = form == plants::TreeForm::Aspen ? plants::AspenBark : plants::SmoothBark;
            require(has(nearTree, plants::Spray) && has(nearTree, plants::Crown) && has(nearTree, trunk),
                    "incomplete broadleaf tree");
            require(!has(distantTree, plants::Spray) && has(distantTree, plants::Crown) &&
                        has(distantTree, trunk),
                    "incorrect distant silhouette");
            require(nearTree.vertices.size() > 4 * distantTree.vertices.size(), "distant tree too dense");
            require(
                (Vec(nearTree.vertices.front().pos) - Vec(distantTree.vertices.front().pos)).length() <
                    1.e-6,
                "tree moved between detail levels");
        }
        for (auto i : a.indices)
            require(i < a.vertices.size(), "out-of-range index");
        for (size_t i = 0; i < a.vertices.size(); ++i) {
            const auto& v = a.vertices[i];
            require((Vec(v.pos) - Vec(b.vertices[i].pos)).length2() < 1.e-10, "unstable placement");
            require(Vec(v.pos).length() < 50 && Vec(v.normal).length() > .98, "invalid plant geometry");
            require(v.material.x >= plants::Spruce && v.material.x < plants::JoshuaBark + 1,
                    "unknown plant material");
            require(v.uv.z >= 0 && v.uv.z < 1, "invalid bend");
        }
        std::cout << "Plant tests passed. Near/remote vertices " << a.vertices.size() << " / "
                  << farMesh.vertices.size() << "\n";
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
