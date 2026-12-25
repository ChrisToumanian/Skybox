#include "client/plants.hpp"
#include "scenery.hpp"
#include <array>
#include <chrono>
#include <iomanip>
#include <iostream>
#include <stdexcept>
using namespace skybox;

static void require(bool condition, const char* problem) {
    if (!condition)
        throw std::runtime_error(problem);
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
        require(Vec(v.normal).length2()>.92 && Vec(v.pos).length()<12000,"invalid ground vertex");
        runoff+=bool(v.paint&255);
        debris+=bool(v.paint&65280);
        hollows+=bool(v.paint&0xff0000);
        require(!(v.paint&0xff000000),"terrain markings changed the paint opacity");
    }
    require(runoff>100 && debris>100,"missing drainage or talus");
    require(hollows>100,"missing terrain occlusion");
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
        require(seen[i] > 0, "unreachable tree species");
        auto form = TreeForm(i);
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

static void clearingCheck(bool report) {
    using namespace std::chrono;
    const Planet p;
    const Body b=destination(p,Region::Meadow);
    Chart chart{b.axes,b.foot};
    ClearedPlants removed;
    for (int i=0; i<36 && removed.size()<4; ++i) {
        Vec ray=b.axes.forward(i*.4,-.67);
        auto ground=aim(b,i*.4,-.67,p,{},1.,7.);
        double range=ground.valid ? (ground.point-b.eye()).length() : 7.;
        auto picked=wildPlant(p,chart,b.eye(),b.eye(),ray,range,removed);
        if (!picked.id) continue;
        require(wildPlant(p,chart,b.eye(),picked.point,{},0.,removed,picked.id).id==picked.id,
                "server could not reproduce clicked plant");
        require(!wildPlant(p,chart,b.eye(),b.eye(),ray,(picked.point-b.eye()).length()-.01,removed).id,
                "picked through an obstacle");
        removed.insert(picked.id);
        require(!wildPlant(p,chart,b.eye(),picked.point,{},0.,removed,picked.id).id,"removed root returned");
        if (report) std::cout<<std::setprecision(17)<<"UPROOT "<<picked.id<<' '<<picked.point.x<<' '
                             <<picked.point.y<<' '<<picked.point.z<<'\n';
    }
    require(removed.size()>=2,"no distinct meadow plants picked");
    if (!report) return;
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
int main(int argc, char** argv) {
    try {
        if (argc==2 && std::string(argv[1])=="--clearing") {
            clearingCheck(true);
            return 0;
        }
        clearingCheck(false);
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
        landscapeCheck();
        groundFloraCheck();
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
