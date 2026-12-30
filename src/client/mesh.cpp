#include "plants.hpp"
#include "ground_cover.hpp"
#include "basin.hpp"
#include "scenery.hpp"
#include "arenite.hpp"
#include "ocean.hpp"
#include <array>
#include <cstring>

namespace skybox {
void Mesh::triangle(Vec a, Vec b, Vec c, Vec mat) {
    uint32_t start = uint32_t(vertices.size());
    Vec normal = unit(cross(b - a, c - a));
    for (Vec v : {a, b, c}) {
        vertices.push_back({v, normal, mat, {}});
        indices.push_back(start++);
    }
}
namespace {
struct Point {
    Vec pos;
    double wash, rock, height, heat, moisture, dune, river;
    Float3 pigment{};
    float snow = -1.f, maritime=0.f;
};

// Cache raw samples only. Contact shadows, erosion, stitching and normal
// filtering all depend on this frame's visible ring and its halo.
struct SampleTile {
    int side=0, dx=0, dz=0;
    double x=0., z=0.;
    size_t hits=0, misses=0;
    std::vector<Point> data;
};
} // namespace

struct LandscapeStream {
    Planet source;
    Chart chart;
    std::array<SampleTile,15> tiles; // 1/8 m to 2048 m, owned by disjoint ring workers
    void prepare(const Planet& p,const Chart& c) {
        auto same=[](Vec a,Vec b) {return a.x==b.x && a.y==b.y && a.z==b.z;};
        if (!sameElevation(source.terrain,p.terrain) || source.seed!=p.seed || source.radius!=p.radius ||
            source.lunar!=p.lunar || source.biomeMask!=p.biomeMask ||
            source.ocean!=p.ocean || source.continents!=p.continents || source.climate!=p.climate ||
            source.basin!=p.basin || source.regional!=p.regional || source.study!=p.study ||
            source.earlyRelief!=p.earlyRelief || source.weathered!=p.weathered ||
            source.groupedRanges()!=p.groupedRanges() || source.basinRanges()!=p.basinRanges() ||
            !same(source.tile,p.tile) ||
            !same(chart.origin,c.origin) || !same(chart.axes.x,c.axes.x) ||
            !same(chart.axes.y,c.axes.y) || !same(chart.axes.z,c.axes.z)) {
            for (auto& tile:tiles) tile.side=0;
            source=p;
            chart=c;
        }
    }
};
std::shared_ptr<LandscapeStream> makeLandscapeStream() {return std::make_shared<LandscapeStream>();}

namespace {
// Drain a whole continuous patch before emitting its triangles. At each
// resolution D8 flow picks the steepest neighbor. Water concentrates in
// branching channels, while loose rock stops below its angle of repose.
// Bake the two coverages into the unused ground color bytes. No per-frame
// simulation, additional textures or displacement of the collision surface.
struct Runoff {
    float water = 0, debris = 0, catchment = 0, deposit = 0, grade = 0;
    int receiver = -1;
};
template<class Inside>
void erode(const Point* grid, int stride, int size, float step, Inside inside, Runoff* flows,
           bool relief) {
    const int area=size*size;
    std::fill_n(flows,area,Runoff{});
    for (int j=1;j<size-1;++j) for (int i=1;i<size-1;++i) {
        if (!inside(i,j)) continue;
        int index=j*size+i;
        auto& cell=flows[index];
        auto p=grid+j*stride+i;
        if (p->height<.3) continue;
        for (int v=-1;v<=1;++v) for (int u=-1;u<=1;++u) {
            float drop=float(p->height-p[v*stride+u].height)*(u && v ? .7071f : 1.f);
            if (drop>cell.grade) {
                cell.grade=drop;
                cell.receiver=index+v*size+u;
            }
        }
        cell.grade/=step;
        cell.water=1;
        cell.debris=std::clamp(cell.grade-.71f,0.f,1.6f);
        if (relief) {
            // Wet uplands collect rain and snowmelt. Porous dunes lose
            // most runoff, while washes and river beds supply loose fines.
            float wet=float(smooth(.13,.73,p->moisture));
            float upland=float(smooth(48.,184.,p->height));
            float bed=float(std::max(p->river,.58*p->wash));
            cell.water=(.32f+.89f*wet+.22f*upland+.35f*bed)*(1.f-.88f*float(p->dune));
            float scour=cell.water*std::min(.72f,cell.grade);
            cell.debris+=scour*(.34f+.48f*bed);
        }
    }
    constexpr int reach=7;
    if (relief) {
        // Trace each source through the existing D8 links. Only the
        // incoming totals change, so a confluence never gets routed twice.
        // Sediment settles as the stream slows at a break in slope.
        auto carried=[](float grade) { return std::min(.92f,1.78f*grade); };
        for (int i=0;i<area;++i) {
            auto* cell=flows+i;
            float water=cell->water, load=cell->debris;
            for (int k=0;k<reach && cell->receiver>=0;++k) {
                water*=.82f;
                load*=carried(cell->grade);
                cell=flows+cell->receiver;
                cell->catchment+=water;
                cell->deposit+=load;
            }
        }
        for (int i=0;i<area;++i) {
            auto& cell=flows[i];
            cell.water+=cell.catchment;
            cell.debris=(cell.debris+cell.deposit)*(1.f-carried(cell.grade));
        }
        return;
    }
    // Downhill transport through the drainage graph is bounded. Separate
    // passes prevent the result depending on row direction or worker order.
    for (int pass=0;pass<reach;++pass) {
        for (int i=0;i<area;i++) {
            auto& from=flows[i];
            if (from.receiver<0) continue;
            auto& to=flows[from.receiver];
            to.catchment+=from.water*.82f;
            to.deposit+=from.debris*std::min(1.f,from.grade*1.46f);
        }
        for (int i=0;i<area;i++) {
            auto& c=flows[i];
            c.water=c.catchment;
            c.debris=c.deposit*.84f;
            c.catchment=c.deposit=0;
            c.water+=1.f;
            c.debris+=std::clamp(c.grade-.71f,0.f,1.6f);
        }
    }
}

Point ground(const Planet& p, const Chart& chart, double x, double z) {
    Vec n = unit(chart.toWorld({x, 0, z}));
    Sample s = sample(p, n);
    Point point{chart.toLocal(n * (p.radius + s.height)), s.wash, s.rock, s.height, s.heat, s.moisture,
                s.dune, s.river};
    if (p.lunar) {
        point.pigment=groundCover::lunarTint(s)/255.;
        point.snow=0.f;
    } else if (s.latitude >= 0.) {
        const auto cover = groundCover::surfaceAt(s);
        point.pigment = cover.color;
        point.snow = float(cover.snow);
        point.maritime = float(s.maritime);
    }
    return point;
}

// Each integer through 2^24 is exactly representable in a vertex float.
// Decode at the vertex stage so the GPU interpolates the pigments, never
// the IDs. Negative U marks the new format. The erosion bytes stay intact.
Float3 groundCoords(const Point& p) {
    if (p.snow < 0.f) return {p.height, p.heat, p.moisture};
    auto pack = [](Vec v) {
        auto byte = [](double x) { return int(std::clamp(x,0.,1.)*255.+.5); };
        return byte(v.x) | (byte(v.y)<<8) | (byte(v.z)<<16);
    };
    return {p.height, -1.-pack(p.pigment), double(pack({p.heat,p.moisture,p.snow}))};
}

// At each transition borrow the coarser ring's material as well as
// height. Otherwise a thin seam appears crossing the snow line at speed.
void stitch(Point& v, const Point& a, const Point& b) {
    v.pos = (a.pos+b.pos)*.5;
    v.height = (a.height+b.height)*.5;
    v.river = (a.river+b.river)*.5;
    if (v.snow < 0.f) return;
    v.pigment = (Vec(a.pigment)+Vec(b.pigment))*.5;
    v.snow = (a.snow+b.snow)*.5f;
    v.wash = (a.wash+b.wash)*.5;
    v.rock = (a.rock+b.rock)*.5;
    v.heat = (a.heat+b.heat)*.5;
    v.moisture = (a.moisture+b.moisture)*.5;
    v.dune = (a.dune+b.dune)*.5;
}

constexpr int N = 64;
constexpr double fineStep = .125;
// Paint contact shading on the three high-resolution rings, including the
// shared edge so a boulder's shadow follows it through the transition.
void contact(Mesh& m, Vec center, Vec root, double span, double strength) {
    constexpr int end = 2 * N + 1;
    double distance = std::max(fabs(root.x - center.x), fabs(root.z - center.z));
    if (distance >= 30.)
        return;
    strength *= 1. - smooth(22., 30., distance);
    for (int layer = 0; layer < 3; ++layer) {
        double step = fineStep * (1 << layer);
        auto index = [&](double pos, double origin) {
            return N + int(round(pos / step - 2 * round(origin / (2 * step))));
        };
        int ix = index(root.x, center.x), iz = index(root.z, center.z);
        int radius = int(ceil(span / step));
        for (int j = std::max(0, iz - radius); j <= std::min(end - 1, iz + radius); ++j)
            for (int i = std::max(0, ix - radius); i <= std::min(end - 1, ix + radius); ++i) {
                auto& v = m.vertices[(layer * end + j) * end + i];
                double d = (Vec(v.pos) - root).length2() / (span * span);
                if (d >= 1.) continue;
                // The first channel identifies terrain and carries the dune
                // weight. A negative ID would switch off snow and terrain
                // shadow filtering for every triangle touching this vertex.
                // Pack the strongest contact above the [0,1] rock fraction,
                // just as the neighbouring channel holds wash and river.
                int amount = int(255. * strength * (1. - smooth(.04, 1., d)) + .5);
                int previous = int(.5f * v.material.z);
                if (amount > previous) v.material.z += 2.f * (amount - previous);
            }
    }
}
// Reproduce legacy click payloads in compatibility tests. The live client
// and server have no per-root selection or removal path.
struct PlantQuery {
    Vec origin, direction, eye;
    double limit = 0;
    uint64_t requested = 0;
    WildHit hit{};
    // Search a corridor around the cursor, not the full landscape. A server
    // request has only the clicked point and ID, so its corridor is a disk.
    Vec worldOrigin, worldRay;
    const std::vector<FoliageRule>& rules;
    void window(const Planet& p, double reach, double margin, Vec& focus, double& radius) const {
        const double travel=std::min(limit,reach+margin+(origin-eye).length());
        const Vec start=unit(worldOrigin), end=unit(worldOrigin+worldRay*travel);
        focus=unit(start+end);
        radius=(focus-start).length()*p.radius+margin;
    }
    bool nearColumn(Vec up, double margin) const {
        // The root elevation isn't known until we sample the terrain.
        // Test against the radial line through the cell before doing so.
        Vec offset=cross(worldOrigin,up), slope=cross(worldRay,up);
        double t=std::clamp(-dot(offset,slope)/std::max(1.e-12,slope.length2()),0.,limit);
        return (offset+slope*t).length2()<=margin*margin;
    }
    void inspect(const Mesh& m, uint64_t key, Vec root) {
        if (requested) {
            // Account for differences between near and distant crowns by
            // bounding the requested contact around its root.
            auto delta = origin-root;
            double radial = delta.x*delta.x + delta.z*delta.z;
            double maxR = 0., top = 0., low = 0.;
            for (const auto& vertex : m.vertices) {
                Vec d = Vec(vertex.pos) - root;
                maxR = std::max(maxR,d.x*d.x+d.z*d.z);
                top = std::max(top,d.y);
                low = std::min(low,d.y);
            }
            if (!m.indices.empty() && delta.y<=top+.15 && delta.y>=low-.15 &&
                radial<=maxR+.35*sqrt(maxR)+.04) hit={key,origin};
            return;
        }
        for (size_t j=0; j<m.indices.size(); j+=3) {
            const auto& a=m.vertices[m.indices[j]];
            const auto& b=m.vertices[m.indices[j+1]];
            const auto& c=m.vertices[m.indices[j+2]];
            Vec u=Vec(b.pos)-a.pos, v=Vec(c.pos)-a.pos;
            Vec h=cross(direction,v);
            double det=dot(u,h);
            if (fabs(det)<1.e-11) continue;
            Vec offset=origin-a.pos;
            double x=dot(offset,h)/det;
            if (x<0. || x>1.) continue;
            Vec q=cross(offset,u);
            double y=dot(direction,q)/det;
            if (y<0. || x+y>1.) continue;
            double t=dot(v,q)/det;
            if (t<=.055 || t>=limit) continue;
            Vec point=origin+direction*t;
            if ((point-eye).length2()>editReach*editReach) continue;
            // Match the alpha cutouts in scene.frag. A transparent corner
            // of a grass card must not intercept a click on the next plant.
            int kind=int(a.material.x);
            if ((kind>=10 && kind<18) || kind==26) {
                Vec uv=Vec(a.uv)*(1.-x-y)+Vec(b.uv)*x+Vec(c.uv)*y;
                if (kind<18 && uv.x>1.5) {
                    // Use the same openings between sprays as the GPU cutout.
                    size_t layer=size_t(floor((uv.x+.5)*.5))-1;
                    if (layer>=rules.size() || !plants::cardHit(rules[layer],uv.x-2.*(layer+1),uv.y)) continue;
                } else {
                    const auto& atlas=plants::foliageAtlas();
                    int tile=kind==26 ? 4 : kind-10;
                    int col=256*(tile%4)+std::clamp(int(uv.x*256),0,255);
                    int row=512*(tile/4)+std::clamp(int(uv.y*512),0,511);
                    if (atlas[2*(row*plants::textureSize+col)] < (kind==12?110:kind==16?50:83)) continue;
                }
            }
            limit=t;
            hit={key,point};
        }
    }
};
constexpr double grassRange=104.;

// Select once per planet-fixed cell, before deciding which mesh will draw it.
// Use independent rolls for occupancy, species and size. Overfull habitats
// saturate at one plant per cell without starving the later packs.
const FoliageRule* speciesAt(const Planet& p,Habitat site,Vec n,bool trees,
                            double grid,double patch,uint32_t seed) {
    if (p.foliageRules.empty()) return nullptr;
    int habitat=1<<int(site);
    auto matches=[&](const FoliageRule& rule) {
        return (rule.biomes&habitat) && rule.spawnrate>0. &&
               (trees ? plants::treeFromPack(rule.species)!=plants::TreeForm::Empty
                      : plants::grassPack(rule.species));
    };
    double rate=0.;
    for (const auto& rule:p.foliageRules) if (matches(rule)) rate+=rule.spawnrate;
    // scatterCells keeps 72% of the projected grid on the dominant cube face.
    double density=720.*std::max({fabs(n.x),fabs(n.y),fabs(n.z)})/(grid*grid);
    scenery::Random dice{hash32(seed^0x65e64a57u)};
    if (dice.get()*density>=rate*std::clamp(1.+patch*1.35,.08,1.8)) return nullptr;
    double choice=dice.get()*rate;
    for (const auto& rule:p.foliageRules)
        if (matches(rule) && (choice-=rule.spawnrate)<0.) return &rule;
    return nullptr;
}

// A pack tint changes the leaves at every detail level without painting
// bark or flowers. Keep the generator's light variation along the blade.
void finishLeaves(Mesh& m,size_t first,const FoliageRule& rule,bool distant) {
    bool custom=distant && plants::hasCard(rule);
    unsigned color=rule.color;
    if (!color && !custom) return;
    Vec rgb=Vec{double(color>>16),double((color>>8)&255),double(color&255)}/255.;
    for (size_t i=first;i<m.vertices.size();++i) {
        auto& mat=m.vertices[i].material;
        int kind=int(mat.x);
        // Reserve [0,1] for native cards. Every extra layer has its own
        // non-overlapping U interval, leaving V and wind bend untouched.
        if (custom && kind>=plants::Spruce && kind<plants::Blade && m.vertices[i].uv.x<1.5f)
            m.vertices[i].uv.x+=float(2*(rule.layer+1));
        if (!color || kind==plants::Bark || kind==plants::PalmTrunk || kind==plants::Bloom ||
            kind>=plants::SmoothBark) continue;
        double light=std::clamp((mat.x-kind)*.65+mat.y*1.52+mat.z*.25,.44,1.22);
        mat={kind+std::clamp(rgb.x*light,.001,.998),rgb.y*light,rgb.z*light};
    }
}

// Collect a single tree recipe during a small, planet-fixed search. Generate
// its limbs only after the nearest live tree has been selected.
struct PerchSearch {
    WildHit root{};
    double distance = 12., height = 0.;
    uint32_t seed = 0;
    plants::TreeForm form = plants::TreeForm::Empty;
    double season = 0.;
};

// Trees borrow a little reflected colour from the soil under the root.
// Store RGB565 in the two unused middle bytes. The low byte is snow
// on exposed leaves, and the high byte must stay clear of paint opacity.
uint32_t rootPigment(Vec color) {
    auto bits=[](double c,double scale){return uint32_t(std::clamp(c,0.,1.)*scale+.5);};
    return (bits(color.x,31.)<<8) | (bits(color.y,63.)<<13) | (bits(color.z,31.)<<19);
}
void treeSurface(Mesh& m,size_t first,double snow,Vec color) {
    plants::settleSnow(m,first,snow);
    const auto tint=rootPigment(color);
    for(size_t i=first;i<m.vertices.size();++i) m.vertices[i].paint|=tint;
}

// Vary the detail radius of each stem without advancing its growth RNG.
// Uniform squared radii preserve the mean area of each detail tier. Use the
// real distance for placement, root height, and ownership of the outer rings.
double detailDistance(double metres,uint32_t seed) {
    const double rank=hash32(seed^0xbccf0ebbu)/4294967296.;
    return metres/sqrt(.60+.80*rank);
}

// A chart can inherit a vehicle's heading. Keep the stem, branches and
// projected crowns in the same compass frame as the server's bird perches.
void emitTree(Mesh& m,const Chart& chart,Vec n,Vec at,double h,uint32_t seed,double d,
              plants::TreeForm form,double season,double cover,Vec pigment,const FoliageRule* rule=nullptr,
              Vec skylineSide={}) {
    // The forks and negative space under an umbrella remain visible much
    // longer than a dense crown. Stagger the last 3D tier across a stand.
    using Form=plants::TreeForm;
    const double variation=hash32(seed^0xa1605adbu)/4294967296.;
    double lod=82.+35.*variation;
    if (form==Form::Acacia) lod=270.+55.*variation;
    else if (form==Form::UmbrellaThorn) lod=188.+44.*variation;
    else if (form==Form::Olive || form==Form::Mangrove || form==Form::Kapok)
        lod=160.+51.*variation;
    auto first=m.vertices.size();
    auto compass=northFrame(n);
    if (d>lod) plants::treeCards(m,at,h,seed,form,season,rule ? rule->card : -1,
                                 compass.local(chart.axes.world(skylineSide)),
                                 rule && plants::hasCard(*rule) ? rule->layer : -1);
    else plants::growTree(m,at,h,seed,detailDistance(d,seed),form,season);
    if ((compass.x-chart.axes.x).length2() + (n-chart.axes.y).length2() > 1.e-6) {
        Frame basis{chart.axes.local(compass.x),chart.axes.local(n),chart.axes.local(compass.z)};
        for (size_t i=first;i<m.vertices.size();++i) {
            auto& v=m.vertices[i];
            v.pos=at+basis.world(Vec(v.pos)-at);
            v.normal=basis.world(v.normal);
        }
    }
    if (rule) finishLeaves(m,first,*rule,d>lod);
    treeSurface(m,first,cover,pigment);
}

// The broad canopy boundary follows drainage. A smaller disturbance field
// frays the edge into saplings, scrub and openings instead of a hard wall.
// Query the same fields for trees, ground cover, picking and bird perches.
double standEdge(const Planet& p,Vec pt,const Sample& s,double patch) {
    double bank=noise(pt/103.,p.seed+873u);
    return .59*bank+.41*patch+.36*s.wash+.31*s.river-.32*s.rock;
}
bool woodlandSite(Habitat h) {
    using H=Habitat;
    return h==H::Forest || h==H::Taiga || h==H::CloudForest || h==H::Rainforest || h==H::Jungle ||
           h==H::Meadow || h==H::Mediterranean || h==H::Savanna || h==H::Island || h==H::Mangrove;
}
struct WoodlandTree {
    plants::TreeForm form=plants::TreeForm::Empty;
    const FoliageRule* rule=nullptr;
    double height=0.;
};
WoodlandTree woodlandTree(const Planet& p,Vec n,const Sample& s,Habitat site,
                          double patch,double r,uint32_t seed) {
    using F=plants::TreeForm;
    using H=Habitat;
    if (s.largeWorld && hash32(seed+11309u)/4294967296.>=s.canopy()) return {};
    Vec pt=n*p.radius;
    double grove=noise(pt/39.,p.seed+361u);
    double edge=.72*standEdge(p,pt,s,patch)+.28*grove;
    bool open=site==H::Meadow || site==H::Mediterranean || site==H::Savanna;
    // On open plains occasional mature trees survive away from the denser
    // bands. In woods only the most exposed patches become clearings.
    double shelter=smooth(open ? -.04 : -.42,open ? .38 : .065,edge);
    if (hash32(seed^0x40c6d957u)/4294967296. > (open ? .19+.81*shelter : .13+.87*shelter))
        return {};
    auto rule=speciesAt(p,site,n,true,8.5,edge,seed);
    if (!rule && !p.foliageRules.empty()) return {};
    auto form=rule ? plants::treeFromPack(rule->species) : plants::chooseTree(s,patch,grove,r,seed);
    // Standalone worlds have no growth packs. Use their native biome forms
    // rather than letting the classic climate thresholds erase whole belts.
    if (!rule) {
        double pick=hash32(seed^0xdc448eb5u)/4294967296.;
        if (site==H::Rainforest || site==H::Jungle || site==H::CloudForest)
            form=pick<(site==H::CloudForest ? .52 : .23) ? F::TreeFern : F::Kapok;
        else if (site==H::Mangrove) form=F::Mangrove;
        else if (site==H::Taiga && pick<.54) form=F::BlackSpruce;
        else if (site==H::Savanna) form=pick<.36 ? F::Acacia : F::Empty;
        else if (site==H::Mediterranean && pick<.45) form=F::Olive;
        else if (site==H::Forest && form==F::Empty && pick<.58) form=F::Oak;
    }
    if (form==F::Empty) return {};
    // Older stands grow above the broken margin. Keep individual young
    // trees mixed into the high canopy and let a few rise above it.
    double size=.73+.26*shelter+.105*grove+.14*r*r;
    double height=(6.1+7.*r)*size*(rule ? rule->size : 1.);
    return {form,rule,height};
}

// Collapse exactly representable sprays before merging the ring workers.
// Curved blades, trunks and irregular geometry stay in the indexed mesh.
using Cards=std::vector<PlantCard>;
bool instance(Mesh& m,size_t first,uint32_t start,Cards* cards) {
    if (!cards || first>=m.vertices.size()) return false;
    size_t count=m.vertices.size()-first;
    if (count>16 || count%4 || m.indices.size()-start!=count/4*6) return false;
    auto equal=[](Float3 a,Float3 b) {return a.x==b.x && a.y==b.y && a.z==b.z;};
    const Vertex* source=&m.vertices[first];
    for (size_t i=0;i<count;i+=4) {
        auto v=source+i;
        auto k=&m.indices[start+i/4*6];
        if (k[0]!=first+i || k[1]!=k[0]+1 || k[2]!=k[0]+2 ||
            !((k[3]==k[2] && k[4]==k[0]+1 && k[5]==k[0]+3) || (k[5]==k[2] && k[3]==k[0]+1 && k[4]==k[0]+3)))
            return false;
        if (v[0].uv.y!=0 || v[0].uv.z!=0 || v[1].uv.x!=v[0].uv.x+1 || v[1].uv.y!=0 ||
            v[1].uv.z!=0 || v[2].uv.x!=v[0].uv.x || v[2].uv.y!=1 || v[3].uv.y!=1 ||
            v[3].uv.x!=v[1].uv.x || v[3].uv.z!=v[2].uv.z ||
            !equal(v[0].material,v[1].material) || !equal(v[2].material,v[3].material) ||
            v[0].paint!=v[1].paint || v[0].paint!=v[2].paint || v[0].paint!=v[3].paint ||
            (Vec(v[0].pos)-v[1].pos+v[3].pos-v[2].pos).length2()>1.e-6) return false;
    }
    auto packed=[](Float3 n) {
        auto snorm=[](float x){return uint32_t(int(std::round(std::clamp(x,-1.f,1.f)*127.f)))&255u;};
        return snorm(n.x)|(snorm(n.y)<<8)|(snorm(n.z)<<16);
    };
    for (size_t i=0;i<count;i+=4) {
        auto v=source+i;
        cards->push_back({v[0].pos,Vec(v[1].pos)-v[0].pos,Vec(v[2].pos)-v[0].pos,
            v[0].material,v[2].material,{v[0].uv.x,0.,v[2].uv.z},v[0].paint,
            {packed(v[0].normal),packed(v[1].normal),packed(v[2].normal),packed(v[3].normal)}});
    }
    m.indices.resize(start);
    m.vertices.resize(first);
    return true;
}

void scatter(Mesh& m, const Planet& p, const Chart& chart, Vec center, double grid, double range,
             int type, const ClearedPlants& cleared, PlantQuery* query=nullptr,
             std::vector<PlantRange>* ranges=nullptr, PerchSearch* perch=nullptr,
             VegetationSettings settings={},Cards* cards=nullptr) {
    if (query && query->requested && int(query->requested>>scenery::layerShift(p))/6!=type) return;
    const Vec focus=unit(chart.toWorld(center));
    Vec search=focus;
    double searchRange=perch ? perch->distance : range;
    const double margin=type==3 ? 16. : 4.;
    if (query) query->window(p,range,margin,search,searchRange);
    // Legacy ID lookups reconstruct the largest possible tuft.
    const unsigned density=query && query->requested ? VegetationSettings::maximum :
        std::clamp(settings.groundDensity,0,VegetationSettings::maximum);
    scenery::scatterCells(
        p, search, grid, searchRange, type,
        [&](Vec n, double d, double patch, double r, scenery::Random rng) {
            if (perch && (d > perch->distance || cleared.count(rng.cell) || sceneryCleared(p,n))) return;
            if (query && query->requested && (query->requested & ~uint64_t(15)) != rng.cell) return;
            if (query) {
                if (!query->requested && !query->nearColumn(n,margin)) return;
                d=(n-focus).length()*p.radius;
                if (d>range) return;
            }
            // Only a sparse, stable subset of the tufts reaches the outer
            // rings. Cull before doing another terrain evaluation.
            double reach=range;
            if (type==4) {
                double longevity=hash32(rng.n^0x2d618fc9u)/4294967296.;
                reach=52.+(range-52.)*longevity*longevity*longevity*longevity;
                if (d>=reach) return;
            }
            auto plant = [&](unsigned sibling, Vec root, auto emit, double pickRadius=1.6) {
                uint64_t key=rng.cell+sibling;
                if (!settings.cabins.empty() && (type==2 || type==4 || (type==3 && sibling>1)) &&
                    settings.sheltered(chart.toWorld(root))) return;
                if ((p.terrain && sceneryCleared(p,unit(chart.toWorld(root)))) ||
                    (!cleared.empty() && cleared.count(key)) ||
                    (query && query->requested && key!=query->requested)) return;
                if (query) {
                    // Reject off-ray clumps before building individual leaves.
                    if (!query->requested && type!=3) {
                        Vec rel=root-query->origin;
                        Vec gap=rel-query->direction*std::clamp(dot(rel,query->direction),0.,query->limit);
                        if (gap.length2()>(type==4 ? pickRadius*pickRadius : 12.25)) return;
                    }
                    m.vertices.clear();
                    m.indices.clear();
                }
                auto start = uint32_t(m.indices.size());
                auto first=m.vertices.size();
                emit();
                if (instance(m,first,start,cards)) return;
                if (query) query->inspect(m,key,root);
                else if (ranges && m.indices.size()>start)
                    ranges->push_back({key,start,uint32_t(m.indices.size()-start)});
            };
            Vec pt = n * p.radius;
            auto s = sample(p, n);
            // The alpine pack includes flowering ground cover. Taper it
            // out above the last meadows, leaving the summit scree intact.
            if ((type==2 || type==4) && s.largeWorld && s.height>850.) {
                // Follow the local tree line, allowing low scrub and flowers
                // a little higher than trees in each climate.
                double start=850.+3050.*std::min(1.,s.heat+.000091*(s.height-100.));
                if (hash32(rng.n+47171u)/4294967296.<smooth(start,start+1000.,s.height)) return;
            }
            if (s.dune >= .5) return; // open sand, also clear in the collision model
            Vec at = chart.toLocal(n * (p.radius + s.height));
            // Extra shoots belong to the same root, so clearing a clump
            // works across detail settings. Never advance the cell's RNG.
            auto grass=[&](Vec base,double height,uint32_t seed,double field,const FoliageRule* rule) {
                unsigned roll=hash32(seed^0x539be4f1u)%100;
                if (roll>=density) return;
                auto tuft=[&](Vec root,double size,uint32_t id,double distance,bool companion=false) {
                    // Keep blades, blossoms and cutout UVs in the same tier.
                    // Converge to one silhouette by the edge of the card band.
                    double lod=mix(detailDistance(distance,id),distance,smooth(42.,74.,distance));
                    auto first=m.vertices.size();
                    plants::grass(m,root,size,id,lod,field,s.moisture,false,
                                  rule ? rule->species : -1,rule ? rule->card : type==4 ? 3 : -1,companion);
                    if (rule) finishLeaves(m,first,*rule,lod>plants::grassLod(id));
                };
                tuft(base,height,seed,d);
                if (roll+100>=density || d>=72.) return;
                const uint32_t firstExtra=hash32(seed^0xb845d6e3u);
                double angle=6.28318530718*firstExtra/4294967296.;
                double spread=.72*std::min(.65,height)*(1.-.66*smooth(24.,35.,d));
                auto compass=northFrame(n);
                // The extra sprays once started at the 30 m tier even underfoot.
                // Grow the detailed band with the slider, keeping the outer
                // ring at the original one-card cost per surviving spray.
                double detail=(.55+.45*smooth(100.,VegetationSettings::maximum,density))*(1.-smooth(13.,32.,d));
                // Up to five sprays per root. Keep the first companion's
                // bearing stable, then fill the gaps at the golden angle.
                // The smaller shoots go to cards early and end at staggered
                // distances, leaving one silhouette per clump in the far ring.
                for (unsigned i=1;roll+100*i<density;++i,angle+=2.39996323) {
                    uint32_t extra=i==1 ? firstExtra : hash32(firstExtra+i*0x9e3779b9u);
                    double variation=hash32(extra+131u)/4294967296.;
                    double end=38.+34.*variation;
                    double size=(i==1 ? .85 : .61+.28*variation)*(1.-smooth(.65*end,end,d));
                    if (size<.05) continue;
                    Vec offset=chart.axes.local(compass.x*cos(angle)+compass.z*sin(angle))*spread;
                    double distance=d*mix(i==1 ? 2.2 : 2.3+.4*i,1.52+.10*i,detail);
                    tuft(base+offset,height*size,extra,distance,i>1);
                }
            };
            // The new habitats already account for latitude, snow line and
            // elevation. Applying the old altitude cap would strip the
            // cloud forest and erase even the small polar cushion flowers.
            const auto habitat=type>=2 && s.height>=0. ? habitatOf(s) : Habitat::Coast;
            const bool regional=s.latitude>=0. && habitat!=Habitat::Alpine && habitat!=Habitat::Snow;
            const bool relief=p.basin && !p.regional && s.latitude>=0.;
            const bool woodland=relief && woodlandSite(habitat);
            // Grass and scrub share the same broad colonies. Local wind
            // exposure breaks them into hummocks. Leave loose slip faces bare.
            const bool dry=p.basin && (type==2 || type==4) && (habitat==Habitat::Desert ||
                habitat==Habitat::ColdDesert || (habitat==Habitat::Steppe && s.moisture<.31));
            double colony=0.;
            if (dry) {
                double shelter=.58*patch+.42*noise(pt/6.1,p.seed+862u);
                colony=smooth(-.49,.57,shelter+.38*s.wash+.29*s.moisture);
                double stable=(1.-smooth(.08,.48,s.dune))*(1.-smooth(.28,.78,s.rock));
                double chance=(type==2 ? .057+.41*colony*colony : .13+.87*colony);
                if (hash32(rng.n^0xcf947d3du)/4294967296.>=chance*stable) return;
            }
            // Wind packs snow into the spaces between the larger rocks.
            // Only tiny decoration is hidden. Boulder contacts remain intact.
            if (s.heat < .35 && s.coverHeight() > 38.+143.*s.heat) {
                if (!regional && (type==2 || type==4)) return;
                if (type==0 && r<.957) return;
            }
            // Objects on a steep slope can float above the coarser rings
            // even when the precise contact point is on the ground. Limit
            // distant scatter to surfaces which support its footprint.
            if (d > 15. && (s.height > 42. || s.rock > .27)) {
                double span = std::min(3.,d*.041);
                auto steep = [&](Vec axis) {
                    return fabs(sample(p,unit(pt+axis*span)).height-s.height) > .7*span;
                };
                if (steep(chart.axes.x) || steep(chart.axes.z)) return;
            }
            // Feather the edge of the high-resolution detail band.
            double fade = 1. - smooth(reach * .64, reach, d);
            if (type == 3) {
                if (!woodland && s.largeWorld && hash32(rng.n+11309u)/4294967296.>=s.canopy()) return;
                // Deep roots survive on stable fans and along washes.
                // Thin the canopy well before open dunes displace it.
                if (p.basin && !woodland && s.heat>.44 && s.moisture<.32) {
                    double available=smooth(.025,.32,s.moisture+.35*s.wash);
                    if (hash32(rng.n+8728u)/4294967296. >=
                        (.033+.84*available)*(1.-smooth(.025,.37,s.dune))) return;
                }
                // A ragged belt of wind-stunted conifers can reach above
                // the melt line. Use world-space shelter rather than a hard
                // cut across every valley at a single elevation.
                bool cold=s.heat<.375;
                double above=s.coverHeight()-(42.+169.*s.heat);
                if (s.height < (habitat==Habitat::Mangrove?.16:.66) || (!woodland && fade < .08) ||
                    (!regional && ((s.heat<.16 && above< -13.) || (cold ? above>65. : s.height>110.))))
                    return;
                double h = (6.1 + 7 * r) * smooth(.0, .37, fade);
                double grove = woodland ? 0. : noise(pt / 39, p.seed + 361);
                // Snow reaches across habitat boundaries. Use the ground
                // under the tree for both branch geometry and skyline cards.
                const auto ground=groundCover::surfaceAt(s);
                double cover=s.latitude>=0. ? ground.snow : 0.;
                if (!regional && cold && (above>-15. || s.height>62.)) {
                    double shelter=.58*patch+.42*grove;
                    double exposure=smooth(8.,53.,above-24.*shelter);
                    if (s.rock>.48 || hash32(rng.n^0xfa422b77u)/4294967296.
                        >=(1.-exposure)*smooth(-.49,.11,shelter)) return;
                    h*=1.-.59*exposure;
                    cover=smooth(-13.,28.,above)*(1.-smooth(.302,.414,s.heat));
                }
                using plants::TreeForm;
                auto tree=woodland ? woodlandTree(p,n,s,habitat,patch,r,rng.n) : WoodlandTree{};
                auto rule=woodland ? tree.rule : speciesAt(p,habitat,n,true,grid,.58*patch+.42*grove,rng.n);
                if (!rule && !p.foliageRules.empty()) return;
                auto form = woodland ? tree.form :
                            rule ? plants::treeFromPack(rule->species) : plants::chooseTree(s, patch, grove, r, rng.n);
                if (form == TreeForm::Empty) return;
                if (!regional && s.heat<.16 && above<=0. && form!=TreeForm::Conifer &&
                    form!=TreeForm::WeepingCedar && form!=TreeForm::ScotsPine) return;
                if (woodland) h=tree.height;
                else if (rule) h*=rule->size;
                if (perch) {
                    *perch={{rng.cell,at},d,h,rng.n,form,noise(pt / 72, p.seed + 586)};
                    return;
                }
                if (!woodland && (form==TreeForm::Joshua || form==TreeForm::Mesquite || form==TreeForm::UmbrellaThorn)) {
                    if (d >= 202.) return;
                    if (!rule && d < 38.) {
                        auto straw = rng;
                        for (int k=0;k<5;k++) {
                            double bearing=k*2.4+patch;
                            Vec root=at+Vec{.35*cos(bearing),-.035,.35*sin(bearing)};
                            double size=(.31+.19*straw.get())*(1.-smooth(28.,38.,d));
                            plant(5+k,root,[&]{ grass(root,size,straw.n,patch,nullptr); });
                        }
                    }
                    h *= 1. - smooth(158., 210., d);
                }
                bool wooded = form == TreeForm::Conifer || form == TreeForm::WeepingCedar ||
                              form == TreeForm::ScotsPine || form == TreeForm::Larch ||
                              form == TreeForm::Birch || form == TreeForm::Aspen ||
                              form == TreeForm::BlackSpruce;
                plant(0,at,[&]{
                    double season=noise(pt / 72, p.seed + 586);
                    Vec side{};
                    if (woodland && d>204.+115.*hash32(rng.n+3917u)/4294967296.)
                        side=unit(cross(chart.axes.local(n),at-center));
                    emitTree(m,chart,n,at,h,rng.n,d,form,season,cover,ground.color,rule,side);
                    if (!query && d < 31.) {
                        if (wooded) contact(m, center, at, .61 + .196 * h, .267);
                        contact(m, center, at, .46 + .081 * h, wooded ? .454 : .366);
                    }
                });
                // Understory comes in small families around a parent tree.
                // Anchor every root to its own sample on a fixed tangent
                // frame, so a new chart cannot rotate a clump or lift it.
                if (wooded && d < 113.) {
                    auto axes = northFrame(n);
                    scenery::Random shoots{hash32(rng.n ^ 0x37b1cd8u)};
                    double bearing = shoots.get() * 6.28318530718;
                    int count = 2 + int(3. * shoots.get());
                    for (int k = 0; k < count; ++k) {
                        double a = bearing + k * 2.4 + .37 * shoots.get();
                        double size = shoots.get();
                        double radius = k == 0 ? 2.31 + 2.49 * shoots.get() : .68 + 1.91 * shoots.get();
                        if (k == 0 && size < .34) continue;
                        if (k > 0 && (d >= 88. || cover>.15)) break;
                        Vec dir = unit(pt + (axes.x * cos(a) + axes.z * sin(a)) * radius);
                        const auto soil=sample(p,dir);
                        double height = soil.height;
                        if (height < .47 || fabs(height - s.height) > .63 * radius) continue;
                        Vec foot = chart.toLocal(dir * (p.radius + height));
                        plant(1+k,foot,[&]{
                            double detail=detailDistance(d,shoots.n);
                            if (k == 0) {
                                double sapling = (1.03 + 4.21 * size * size) * (1. - smooth(84., 114., d));
                                auto first=m.vertices.size();
                                if (rule) sapling*=rule->size;
                                TreeForm young=rule ? form : TreeForm::Conifer;
                                if (detail>67.) plants::treeCards(m,foot,sapling,shoots.n,young,0.,rule ? rule->card : -1);
                                else plants::growTree(m,foot,sapling,shoots.n,detail,young,0.);
                                if (rule) finishLeaves(m,first,*rule,detail>67.);
                                treeSurface(m,first,cover,groundCover::surfaceAt(soil).color);
                                if (!query && d < 31.) contact(m, center, foot, .53 + .178 * sapling, .319);
                            } else {
                                double bracken = (.417 + size * .713) * (1. - smooth(66., 89., d));
                                plants::shrub(m, foot, bracken, shoots.n, detail, .76);
                                if (!query && d < 31.) contact(m, center, foot, .43 + .48 * bracken, .276);
                            }
                        });
                    }
                }
            } else if (type == 4) {
                plant(0,at,[&]{
                    if (fade < .04)
                        return;
                    double field = .64 * patch + .36 * noise(pt / 4.7, p.seed + 126);
                    bool margin=woodland || (relief && (habitat==Habitat::Tundra || habitat==Habitat::Steppe));
                    if (margin && !dry)
                        field=.66*field+.34*standEdge(p,pt,s,patch);
                    if (s.height < -.75 && s.height > -20 && field > -.032 && d<55. && rng.get() < .42) {
                        // Budget the lowest trough on this shelf, refraction
                        // and blade travel projected onto the local up.
                        double depth=-s.height;
                        Vec radial=chart.axes.local(n);
                        double tilt=sqrt(radial.x*radial.x+radial.z*radial.z);
                        double room=(depth-.10-ocean::amplitude(ocean::exposure(s),1.))/(1.+tilt);
                        // Dense kelp stands on the shelf, fine seagrass in
                        // shallow water, with younger plants in between.
                        bool kelp=rng.get()<smooth(.85,2.9,depth)*(.32+.45*smooth(.04,.49,field));
                        double mature=kelp ? 1.15+1.55*r : .34+.57*r;
                        double h=std::min(mature,room*(.79+.21*r))*(1.-smooth(35.84,56.,d));
                        if (h>.04)
                            plants::grass(m,at,h,rng.n,d,field,s.moisture,true,kelp ? 42 : 43);
                        return;
                    }
                    const double bank=habitat==Habitat::Mangrove?.24:1.5;
                    if (s.height<=bank || (!regional && (s.height>=108. || s.heat<=.18))) return;
                    // Understory is a distinct population, even when no
                    // tall grass pack wins the cell. Use this same root's
                    // removal mask, but a separate RNG for fine detail.
                    if (density && d<52. && s.dune<.13 && habitat!=Habitat::Snow &&
                        habitat!=Habitat::Polar && s.moisture>.215 && s.rock<.72) {
                        uint32_t seed=hash32(rng.n^0x90876a47u);
                        double local=.37*field+.63*noise(pt/1.95,p.seed+51371u);
                        double vigor=smooth(-.54,.37,local+.085)*smooth(.19,.46,s.moisture);
                        double chance=(.83+.17*vigor)*(1.-smooth(.28,.72,s.rock));
                        if(dry) chance*=.26*colony;
                        if (hash32(seed+37u)/4294967296.<chance && (seed%100)<density) {
                            auto slope=[&](Vec axis) {
                                return (sample(p,unit(pt+axis*.41)).height-s.height)/.41;
                            };
                            Vec normal=unit({-slope(chart.axes.x),1.,-slope(chart.axes.z)});
                            if(normal.y>.87)
                                plants::turf(m,at,normal,chart.axes.local(northFrame(n).x),seed,
                                             d,vigor,s.moisture,woodland ? 1. : .25,density);
                        }
                    }
                    double tuft=(.406+.175*r)*(.79+.41*smooth(-.52,.42,field));
                    auto rule=speciesAt(p,habitat,n,false,grid,field,rng.n);
                    if (rule) {
                        if (rule->species==34) tuft=.242+.205*r;
                        tuft*=rule->size*smooth(bank,bank+1.4,s.height);
                    } else if (!p.foliageRules.empty()) return;
                    else if (dry) {
                        if (rng.get()>.28) return;
                        tuft=.225+.219*r;
                    }
                    else if (s.heat>.4 && s.moisture<.28 && s.height>2 && s.height<95 &&
                             field>.05 && s.rock<.36 && r<.236) {
                        tuft=.242+.205*rng.get();
                    } else {
                        double cover=smooth(s.heat>.71 ? .332 : .371,.535,s.moisture)*smooth(1.5,3.3,s.height);
                        if (s.moisture<=.37 || rng.get()>=cover || (field<=-.43 && rng.get()>=.58)) return;
                    }
                    if (dry) tuft*=.56+.48*colony;
                    else if (margin) tuft*=.68+.51*smooth(-.34,.34,field);
                    if (tuft*fade<.012) return;
                    auto first=m.vertices.size();
                    grass(at,tuft*fade,rng.n,field,rule);
                    const double conform=1.-smooth(26.,38.,d);
                    if (conform<=0. || first==m.vertices.size()) return;
                    // Seat the wide bases along the local slope instead of
                    // leaving the downslope edge suspended in the air.
                    auto slope = [&](Vec axis) {
                        return std::clamp((sample(p,unit(pt+axis*.45)).height-s.height)/.45,-.57,.57);
                    };
                    double dx=conform*slope(chart.axes.x), dz=conform*slope(chart.axes.z);
                    for (size_t k=first; k<m.vertices.size(); ++k) {
                        auto& blade=m.vertices[k];
                        Vec delta=Vec(blade.pos)-at;
                        // Whole cushions follow the tangent so their small
                        // flowers stay seated on the domed surface.
                        if (rule && rule->species==plants::mossCampion)
                            blade.pos.y+=float(dx*delta.x+dz*delta.z);
                        else if (blade.material.x<18 || blade.material.x>=plants::SedgeBlade)
                            blade.pos.y+=float((dx*delta.x+dz*delta.z)*(1.-blade.uv.y));
                    }
                }, s.height<0. ? 3.2 : 1.6);
            } else if (type == 2) {
                plant(0,at,[&]{
                    if (habitat==Habitat::Polar || (p.ocean && (s.height < .55 || (!regional && s.height > 94))))
                        return;
                    const double detail=detailDistance(d,rng.n);
                    if (dry) {
                        if (fade<.08) return;
                        // Cold flats are predominantly silver sage. On
                        // warmer fans yucca, pear and agave favor dry sites.
                        double hot=smooth(.52,.81,s.heat);
                        double kind=hash32(rng.n^0xf7986afdu)/4294967296.;
                        double h=(.29+.58*r*r)*(.71+.39*colony)*fade;
                        if (!query && d<31.) contact(m,center,at,.18+.63*h,.29);
                        if (s.heat>.72 && plants::groundPlant(m,at,h,rng.n,detail,s,patch)) return;
                        int species=kind<.13*hot ? 29 : kind<.08+.31*hot ? 28 :
                                    kind<.13+.48*hot ? 27 : 32;
                        plants::shrub(m,at,h,rng.n,detail,s.moisture,species);
                        return;
                    }
                    bool island = s.heat > .71 && s.moisture > .32 && s.height > 1.7 && s.height < 22;
                    // Low alpine scrub follows the moraine below the snowline.
                    bool alpine = s.heat < .33 && s.height < 42.;
                    double thicket=patch+.3*s.wash;
                    if (woodland || (relief && (habitat==Habitat::Steppe || habitat==Habitat::Tundra)))
                        thicket=.49*thicket+.51*standEdge(p,pt,s,patch);
                    if (thicket < (alpine             ? -.17
                                               : island             ? -.19
                                               : s.moisture > .62 ? -.09
                                                                  : .096) ||
                        (!alpine && s.rock > .48) || fade < .04)
                        return;
                    double size = (.32 + .76 * r * r) * fade;
                    if (habitat==Habitat::Tundra || habitat==Habitat::ColdDesert) size*=.52;
                    if (!query && d < 31.)
                        contact(m, center, at, .32 + .61 * size, .243);
                    if (habitat==Habitat::Steppe || habitat==Habitat::ColdDesert || habitat==Habitat::Tundra)
                        return plants::shrub(m,at,size,rng.n,detail,.31,32);
                    if (habitat==Habitat::Savanna || habitat==Habitat::Mediterranean)
                        return plants::shrub(m,at,size,rng.n,detail,.4,r<.28 ? 33 : 32);
                    if (habitat==Habitat::CloudForest || habitat==Habitat::Rainforest || habitat==Habitat::Mangrove) {
                        if (plants::groundPlant(m,at,size*1.35,rng.n,detail,s,patch)) return;
                        return plants::shrub(m,at,size*1.73,rng.n,detail,.85);
                    }
                    if (plants::groundPlant(m,at,size,rng.n,detail,s,patch)) return;
                    if (s.heat<.33)
                        plants::shrub(m,at,size*(alpine ? 1.13 : .82),rng.n,detail,.72);
                    else if (island && r < .82)
                        plants::shrub(m, at, size * 1.68, rng.n, detail, .78);
                    else
                        plants::shrub(m, at, size, rng.n, detail, s.moisture);
                });
            } else {
                double w = type == 0 ? .021 + .115 * r * r : scenery::boulderWidth(r);
                if (type == 1 && d < 31.)
                    contact(m, center, at, w * 1.46 + .14, .387);
                Frame axes = northFrame(n);
                double mineral = std::max(s.moisture,1.-smooth(.29,.394,s.heat));
                double snow = s.latitude>=0. ? groundCover::snow(s) :
                    (1.-smooth(.30,.39,s.heat))*smooth(47.,94.,s.height-155.*s.heat);
                auto stone = [&](Vec root, double radius, bool loose) {
                    if (radius<1.e-5) return;
                    int kind=scenery::rockType(rng);
                    double profile=kind ? scenery::outcrops[kind-1].height : .52;
                    double wear=kind==2 || kind==7 ? .79 : kind==6 || kind==10 ? .61 : .42;
                    double roundness=mix(.69,wear,smooth(.09,.24,radius));
                    double height=std::max(.14,profile)*radius;
                    // Only gravel and shed chips get a worn silhouette. Keep
                    // the exact support triangles on every climbable stone.
                    double detail=0., fine=0.;
                    if (loose) {
                        const double distance=(root-center).length();
                        const double reach=2.+72.*radius;
                        detail=1.-smooth(.49*reach,reach,distance);
                        fine=1.-smooth(.22*reach,.48*reach,distance);
                        if (detail>0.) {
                            contact(m,center,root,.055+1.65*radius,detail*(.14+2.4*radius));
                            roundness=mix(roundness,.72+.19*wear,detail);
                        }
                    }
                    auto radial=[&](Vec v) {
                        return unit({v.x,radius*(v.y/height-.17)*1.8,v.z});
                    };
                    auto face=[&](Vec a,Vec b,Vec c,Vec mat) {
                        Vec plane=unit(cross(b-a,c-a));
                        auto first=uint32_t(m.vertices.size());
                        for (Vec v:{a,b,c}) {
                            double level=v.y/height;
                            Vec normal=unit(plane*(1.-roundness)+radial(v)*roundness);
                            // Extend the buried skirt through the fine soil relief.
                            if (detail && v.y<0.) v.y-=.014*detail*smooth(0.,-.45*radius,v.y);
                            m.vertices.push_back({root+chart.axes.local(axes.world(v)),
                                chart.axes.local(axes.world(normal)),mat,{snow,level,radius}});
                        }
                        m.indices.insert(m.indices.end(),{first,first+1,first+2});
                    };
                    // Project each midpoint toward its two tangent planes.
                    // Adjacent faces share the same seed and endpoints, so a
                    // nick in a shoulder follows the seam without a crack.
                    auto split=[&](Vec a,Vec b,Vec c,Vec mat,double amount,auto emit) {
                        if (!amount) return emit(a,b,c,mat);
                        auto edge=[&](Vec x,Vec y) {
                            Vec mid=(x+y)*.5, u=radial(x), v=radial(y);
                            Vec bulge=(u*dot(x-mid,u)+v*dot(y-mid,v))*(.18+.25*wear);
                            double nick=noise(mid*(3.2/radius),rng.n)*.035*(x-y).length();
                            return mid+(bulge+radial(mid)*nick)*amount;
                        };
                        Vec ab=edge(a,b), bc=edge(b,c), ca=edge(c,a);
                        emit(a,ab,ca,mat); emit(ab,b,bc,mat);
                        emit(ca,bc,c,mat); emit(ab,bc,ca,mat);
                    };
                    scenery::stone({},radius,rng,mineral,[&](Vec a,Vec b,Vec c,Vec mat) {
                        if (!detail) return face(a,b,c,mat);
                        split(a,b,c,mat,detail,[&](Vec i,Vec j,Vec k,Vec clay) {
                            split(i,j,k,clay,fine,face);
                        });
                    });
                };
                stone(at,w*fade,type==0);
                // Fans of shed gravel, including on bare ground between
                // grass patches. Each fragment follows the surface, with
                // the same world-space clearing mask as the parent stone.
                if (type==0 && d<16. && snow<.45 && s.dune<.08 && s.height>.3 &&
                    hash32(rng.n^0x97bd828u)%100 < 42) {
                    const double run=rng.get()*6.283185;
                    int pieces=3+int(rng.get()*7.);
                    for (int j=0;j<pieces;++j) {
                        double angle=run+1.55*(rng.get()-rng.get());
                        double extent=w+.52*rng.get();
                        Vec axis=unit(pt+(axes.x*cos(angle)+axes.z*sin(angle))*extent);
                        double size=(.014+.039*rng.get())*(1.-smooth(8.,16.,d));
                        if (!p.terrain || !sceneryCleared(p,axis))
                            stone(chart.toLocal(surface(p,axis)),size,true);
                    }
                }
                // Small chips accumulate around the parent stone. Sample
                // their own surface to keep them seated on the downhill side.
                if (type==1 && d<26. && w>.35) {
                    for (int j=0;j<8;++j) {
                        double angle=rng.get()*6.283185;
                        double extent=w*(.72+.87*rng.get());
                        Vec axis=unit(pt+(axes.x*cos(angle)+axes.z*sin(angle))*extent);
                        Vec base=chart.toLocal(surface(p,axis));
                        double size=(.024+.087*rng.get())*(1.-smooth(18.,26.,d));
                        if (!p.terrain || !sceneryCleared(p,axis)) stone(base,size,true);
                    }
                }
            }
        });
}
// Signed inset of a terrain sample from the edge of the fixed basin grid.
// Measure it on the same tangent plane even after changing local charts.
double basinInset(double x,double depth) {
    return std::min({depth-128.,2416.-depth,.215*depth+64.-fabs(x)});
}

constexpr int alpinePines=5, basinPines=6;
constexpr double alpineGrid=19.;

// Each fixed parent cell seeds a small family of individually addressable
// stems. Keep the original ID for the parent and use the sibling bits for
// its neighbours. Both the moving terrain rings and picking walk this grid.
template<class Accept,class Visit>
void pineCells(const Planet& p,Vec focus,double grid,double range,int layer,double inner,Accept accept,Visit visit,
               double full=0.) {
    if(layer==basinPines) {
        scenery::scatterCells(p,focus,grid,range,layer,visit);
        return;
    }
    constexpr double spread=15.;
    scenery::scatterCells(p,focus,grid,range+spread,layer,
        [&](Vec n,double d,double patch,double r,scenery::Random rng) {
            if(!accept(n)) return;
            Vec pt=n*p.radius;
            double shelter=noise(pt/113.,p.seed+361u)+.44*patch;
            if(shelter<=-.44) return;
            if(d<=range && d>=inner) visit(n,d,shelter,r,rng);
            // Vary density over whole spurs. Keep large gaps between
            // stands and a few scattered survivors on the margins.
            scenery::Random family{hash32(rng.n^0x7d491bd9u)};
            int count=int(smooth(-.41,.18,shelter)*(5.+4.*family.get()));
            if(!count) return;
            auto compass=northFrame(n);
            double angle=6.28318530718*family.get();
            for(int j=1;j<=count;++j) {
                scenery::Random stem{hash32(rng.n+j*0x9e3779b9u),rng.cell+uint64_t(j)};
                // Thin the smaller understory at long range before doing
                // any projection work. The dominant trees persist to haze.
                if(j>3 && d-spread>1860.+660.*stem.get()) continue;
                double a=angle+2.4*j+.61*(stem.get()-.5);
                double arm=3.8*sqrt(double(j))+3.9*stem.get();
                Vec dir=unit(pt+(compass.x*cos(a)+compass.z*sin(a))*arm);
                double radius=(dir-focus).length()*p.radius;
                if(radius<inner || radius>range) continue;
                double size=stem.get()*(j>3 ? .72 : 1.);
                visit(dir,radius,shelter,size,stem);
            }
        },{inner-spread,full});
}

// Stagger both handoffs across a grove. The same stem has exactly one
// representation at a time, including during a change of terrain chart.
double crownRange(uint32_t seed) {
    return 240.+88.*(hash32(seed^0x074ba1c3u)/4294967296.);
}
void firSilhouette(Mesh& mesh,const Chart& chart,Vec n,Vec at,double h,uint32_t seed,double snow,
                   Vec pigment,bool basin,const Vec* farFocus=nullptr) {
    auto compass=northFrame(n);
    double angle=6.28318530718*hash32(seed+13713u)/4294967296.;
    Vec radial=chart.axes.local(compass.x*cos(angle)+compass.z*sin(angle));
    Vec up=chart.axes.local(n),tip=at+up*h;
    // Use the leader and spread from compactFir. The taper and irregular
    // whorls are already present in the whole-tree projection.
    if(!basin) tip=tip+radial*(h*.055*hash32(seed+27426u)/4294967296.);
    double breadth=mix(.176,.252,hash32(seed+41139u)/4294967296.)*(h<5.9 ? 1.22 : 1.);
    // The outer ring needs one radial projection. Closer trees keep
    // their crossed views for parallax when walking between the stands.
    Vec width=(farFocus ? unit(cross(up,at-*farFocus)) : radial)*(h*breadth);
    Vec tint{basin ? -2. : -4.,hash32(seed+4)/4294967296.,snow};
    const auto paint=rootPigment(pigment);
    for (int j=0;j<(farFocus ? 1 : 2);++j) {
        int slot=plants::alpineCrowns+int((hash32(seed+3)+j)%plants::alpineVariants);
        plants::crownQuad(mesh,at,tip,width,up,tint,slot,paint,0.);
        width=cross(up,width);
    }
}
double alpineHeight(Sample s,double facing,double shelter,double size,scenery::Random rng) {
    if (s.largeWorld && hash32(rng.n+11309u)/4294967296.>=s.canopy()) return 0.;
    s.height=s.coverHeight();
    if(s.height<=43. || s.height>=344. || s.dune>.12 || s.river>.24 || facing<=.45) return 0.;
    // Basin rainfall is a poor predictor of available water on a mountain.
    // Seasonal melt and protected slopes support evergreens even above a
    // hot, rain-starved valley. Exposed high points lose the tallest stems.
    double mountain=smooth(40.,164.,s.height+49.*shelter);
    // Broad, hot tablelands cannot collect the runoff of a sloping catchment.
    double mesa=smooth(.84,.966,facing)*smooth(.21,.042,s.moisture)*smooth(.57,.727,s.heat);
    double water=s.moisture+mountain*(.32+.095*shelter)*(1.-mesa);
    double summer=s.heat-.265*mountain;
    double climate=smooth(.075,.34,water)*smooth(.765,.49,summer)*smooth(.025,.136,s.heat);
    double belt=smooth(43.,86.,s.height)*smooth(.45,.81,facing);
    double line=smooth(305.,193.,s.height-31.*shelter+43.*smooth(.36,.12,s.heat));
    // The ordinary canopy already fills rain-fed lowlands. Restrict this
    // second layer to upland slopes and let dry, sheltered gullies support
    // lower stands. In humid tropical ranges the cloud forest takes over.
    double tropical=smooth(.51,.67,s.heat)*smooth(.31,.57,s.moisture);
    double ridge=smooth(87.,158.,s.height+21.*shelter);
    double grade=smooth(.965,.774,facing);
    double upland=ridge*(.13+.87*grade);
    double melt=smooth(.29,.12,s.moisture)*mountain*grade;
    double density=climate*belt*line*smooth(-.44,.16,shelter)*(1.-mesa)
                   *(1.-tropical)*std::max(melt,upland);
    double height=(5.32+6.16*size)*(.54+.46*line)*(.71+.29*climate);
    if((rng.cell&15)>3) height*=.83;
    return rng.get()<density ? height : 0.;
}

void scatterTrees(Mesh& m,const Planet& p,const Chart& chart,Vec center,const ClearedPlants& cleared,
                  PlantQuery* query=nullptr,std::vector<PlantRange>* ranges=nullptr,PerchSearch* perch=nullptr,
                  VegetationSettings settings={},Cards* cards=nullptr) {
    scatter(m,p,chart,center,8.5,treeRange,3,cleared,query,ranges,perch,settings,cards);
    if (!p.basin) return;
    const Vec focus=unit(chart.toWorld(center));
    const auto site=basin::region(p,chart.origin);
    auto stand=[&](int layer,Vec origin,double grid,double radius) {
        if(query && query->requested && int(query->requested>>scenery::layerShift(p))/6!=layer) return;
        const bool sheltered=layer==basinPines;
        if(perch) {origin=focus; radius=14.;}
        if(query) query->window(p,treeRange,8.,origin,radius);
        pineCells(p,origin,grid,radius,layer,0.,[](Vec){return true;},
            [&](Vec n,double,double patch,double r,scenery::Random rng) {
                const double d=(n-focus).length()*p.radius;
                const uint32_t seed=rng.n;
                if((perch && d>perch->distance) || cleared.count(rng.cell) || sceneryCleared(p,n) ||
                    (query && query->requested && query->requested!=rng.cell)) return;
                if(query && !query->requested && !query->nearColumn(n,8.)) return;
                Vec local{};
                if (site) {
                    auto v=site->local(n);
                    double scale=(p.radius+basin::datum)/v.y;
                    local={v.x*scale,0.,-v.z*scale};
                    if((basinInset(local.x,local.z)>0.)!=sheltered) return;
                }
                // The sheltered stands once lived entirely on the fixed
                // triangle fan. Use planet cells so they remain attached to
                // the same ground at every LOD, on either side of the network.
                double roll=hash32(seed+1)/4294967296.;
                if(sheltered) {
                    if(local.z<1160. || local.z>1880. || roll>=.57) return;
                    patch=noise(local/39.,p.seed+311u)+.61*noise(local/12.,p.seed+701u)
                          +.33*noise(local/4.8,p.seed+702u);
                    if(roll>=.57*smooth(-.49,.41,patch)) return;
                }
                auto s=sample(p,n);
                Vec root=n*(p.radius+s.height);
                auto facing=[&] {
                    auto frame=northFrame(n);
                    auto rise=[&](Vec a) {return sample(p,unit(n*p.radius+a)).height-s.height;};
                    double x=rise(frame.x),z=rise(frame.z);
                    return 1./sqrt(1.+x*x+z*z);
                };
                double h,snow;
                if(sheltered) {
                    double level=dot(root,site->y)-p.radius-basin::datum;
                    if(level<=59. || level>187.) return;
                    double shelter=noise(local/66.,p.seed+370u);
                    snow=smooth(112.,166.,level-13.*shelter);
                    double cover=smooth(59.,84.,level)*smooth(172.,135.,level-15.*shelter)
                                *smooth(1160.,1240.,local.z)*smooth(1880.,1810.,local.z)*smooth(.61,.89,facing());
                    if(roll>=cover*smooth(-.49+.36*snow,.41+.20*snow,patch)*(.57-.13*snow)) return;
                    h=(2.45+3.3*r)*(.67+.33*cover)*(1.-.15*snow);
                    if(!query && !perch && d>treeRange) {
                        double reach=alpineReach*settings.treeScale();
                        if(d>=reach) return;
                        h*=1.-smooth(std::max(treeRange,.84*reach),reach,d);
                        if(h<.15) return;
                    }
                } else {
                    if(s.coverHeight()<=43. || s.coverHeight()>=344. || s.dune>.12) return;
                    h=alpineHeight(s,facing(),patch,r,rng);
                    if(!h) return;
                    snow=groundCover::snow(s);
                }
                Vec at=chart.toLocal(root);
                constexpr auto form=plants::TreeForm::Conifer;
                if(perch) {
                    *perch={{rng.cell,at},d,h,seed,form,0.};
                    return;
                }
                if(query) {
                    m.vertices.clear();
                    m.indices.clear();
                }
                auto start=uint32_t(m.indices.size());
                const auto first=m.vertices.size();
                const Vec pigment=groundCover::surfaceAt(s).color;
                if(d>crownRange(seed)) firSilhouette(m,chart,n,at,h,seed,snow,pigment,sheltered);
                else {
                    emitTree(m,chart,n,at,h,seed,d,form,0.,snow,pigment);
                    if(!query && d<31.) contact(m,center,at,.46+.11*h,.39);
                }
                if (instance(m,first,start,cards)) return;
                if(query) query->inspect(m,rng.cell,at);
                else if(ranges) ranges->push_back({rng.cell,start,uint32_t(m.indices.size()-start)});
            });
    };
    stand(alpinePines,focus,alpineGrid,treeRange);
    // Cover the full high-resolution belt at the lookout, but restrict
    // picking and perch checks to just the cells around the player.
    if(site) stand(basinPines,basin::axis(*site,p.radius,0.,1520.),3.1,620.);
}
void groundRings(Mesh& mesh,const Planet& p,const Chart& chart,Vec center,double first,double last,
                 const ClearedPlants& cleared,std::vector<PlantRange>& plants,VegetationSettings settings,
                 LandscapeStream* stream,Cards* cards) {
    // Each ring is twice as coarse as its predecessor. The fine outer edge
    // shares the coarse edge's linear interpolation, eliminating T-junction gaps.
    // Spend the extra samples on middle-distance ridges. The three
    // contact-shadow rings stay at their original resolution.
    auto reach=[&](double step) {
        // Keep only broad silhouettes beyond the last forest. At 2048 m
        // spacing the square extends 98 km to each edge, beyond the haze.
        if (step>64.) return 48;
        if(p.basin && !p.regional) {
            if(step==1.) return 120;
            if(step>=2 && step<=8) return 186;
        }
        if(step>=2 && step<=16) return p.basin ? 152 : 108;
        return step==32 && p.basin ? 96 : N;
    };
    const int maxSide=reach(4.)*2+3;
    auto runoff = std::make_unique<Runoff[]>(maxSide * maxSide);
    int previousN = reach(first*.5);
    const auto site=basin::region(p,chart.origin);
    const bool replace=site.has_value();
    auto lowerEdge=[&](Vec pos,bool& covered,double step) {
        Vec world=chart.toWorld(pos);
        Vec local=site->local(world);
        if (local.y<=0.) return pos;
        double scale=(p.radius+basin::datum)/local.y;
        double depth=-local.z*scale;
        double inset=basinInset(local.x*scale,depth);
        // Discard only cells entirely inside the denser patch, allowing
        // for chart rotation. Both LODs share the same displacement.
        covered=inset>9.+2.*step;
        double lower=smooth(1.,12.+.008*depth,inset)*(.025+(.35+.0024*depth)*smooth(146.,210.,depth));
        return pos-chart.axes.local(unit(world))*lower;
    };
    SampleTile scratch;
    double prevX = round(center.x/first)*first, prevZ = round(center.z/first)*first;
    for (double step = first; step <= last; step *= 2) {
        const int extent=reach(step);
        const int size = 2 * extent + 1;
        double cx = round(center.x / (2 * step)) * (2 * step),
               cz = round(center.z / (2 * step)) * (2 * step);
        int dx = int((prevX - cx) / step), dz = int((prevZ - cz) / step);
        auto hole = [&](int i, int j, int margin) {
            return step > fineStep && std::abs(2 * (i - dx) + 1) < previousN - margin &&
                   std::abs(2 * (j - dz) + 1) < previousN - margin;
        };
        auto& tile=stream ? stream->tiles[std::ilogb(step)+3] : scratch;
        // Give distant relief a fixed footprint in metres across LOD changes.
        // Adjacent rings must sample the same taps at their shared vertices.
        const int taps=!p.lunar && p.weathered && !replace && step>=2. && step<=16. ? int(16./step) : 0;
        const int edge=extent+1+taps, side=edge*2+1;
        const int halo=6+2*taps;
        const bool compatible=stream && tile.side==side &&
            fabs(cx-tile.x)<side*step && fabs(cz-tile.z)<side*step;
        const int sx=compatible ? int((cx-tile.x)/step) : 0;
        const int sz=compatible ? int((cz-tile.z)/step) : 0;
        tile.data.resize(side*side);
        Point* grid=tile.data.data();
        // Slide overlapping rows in one move. Wrapped columns and samples
        // emerging from the previous inner hole are always overwritten.
        const int shift=sx+sz*side;
        if (shift) std::memmove(grid+std::max(0,-shift),grid+std::max(0,shift),
                                sizeof(Point)*(side*side-std::abs(shift)));
        auto point=[&](int i,int j)->Point& {return grid[(j+edge)*side+i+edge];};
        tile.hits=tile.misses=0;
        for (int j=-edge;j<=edge;++j) for (int i=-edge;i<=edge;++i) {
            if (hole(i,j,halo)) continue;
            const int u=i+sx, v=j+sz;
            if (compatible && abs(u)<=edge && abs(v)<=edge &&
                !hole(u+dx-tile.dx,v+dz-tile.dz,halo)) {
                ++tile.hits;
                continue;
            }
            point(i,j)=ground(p,chart,cx+i*step,cz+j*step);
            ++tile.misses;
        }
        tile.x=cx; tile.z=cz; tile.dx=dx; tile.dz=dz; tile.side=side;
        // A shallow, world-anchored displacement field for footsteps and
        // grazing light. Preserve the shared edge, waterline and collision
        // heights. Evaluate normals from the actual displaced triangles.
        std::vector<float> relief;
        if (!p.lunar && step==fineStep && !replace) {
            relief.resize(side*side);
            for (int j=-extent;j<=extent;++j) for (int i=-extent;i<=extent;++i) {
                auto& v=point(i,j);
                double mask=smooth(0.,18.,extent-std::max(abs(i),abs(j)))*smooth(.07,.52,v.height)
                    *(1.-.83*v.dune)*(1.-.76*std::max(0.f,v.snow))*(1.-.65*v.river);
                if (mask<=0.) continue;
                Vec q=chart.toWorld(v.pos);
                double grains=noise(q*3.35,p.seed+4731u);
                double strata=noise(q*1.42,p.seed+8093u);
                double depth=.008*strata+(.004+.007*v.rock)*grains;
                relief[(j+edge)*side+i+edge]=float(mask*depth);
            }
        }
        if (taps) {
            // The sandstone stair steps can all converge on one sample.
            // Filter only unresolved convex ridges, not an entire cliff.
            // Work on the display mesh, leaving saved ground and contacts
            // unchanged. The fade starts beyond the longest build ray.
            relief.resize(side*side);
            for(int j=-extent-1;j<=extent+1;++j) for(int i=-extent-1;i<=extent+1;++i) {
                if(hole(i,j,6)) continue;
                const auto& v=point(i,j);
                if(v.height<22. || v.dune>.4 || v.moisture>.56) continue;
                double dist=std::max(fabs(cx+i*step-center.x),fabs(cz+j*step-center.z));
                double fade=smooth(166.,346.,dist)*(1.-smooth(1810.,2290.,dist));
                if(fade<=0.) continue;
                auto fall=[&](int x,int z) {
                    return v.height-point(i+x,j+z).height;
                };
                // A broad butte has support in at least half the directions.
                // A blade has a large drop on both sides of its crest.
                auto pairDrop=[&](int x,int z) {
                    return std::min(fall(x,z),fall(-x,-z));
                };
                double width=std::max({pairDrop(taps,0),pairDrop(0,taps),
                                      pairDrop(taps,taps)*.78,pairDrop(taps,-taps)*.78});
                if(width<=3.) continue;
                auto ring=[&](int r) {
                    double axes=fall(r,0)+fall(-r,0)+fall(0,r)+fall(0,-r);
                    double diag=fall(r,r)+fall(r,-r)+fall(-r,r)+fall(-r,-r);
                    return (2.*axes+diag)/12.;
                };
                double cut=ring(taps);
                if(taps>=2) cut=mix(cut,ring(taps/2),.48*(1.-smooth(915.,1350.,dist)));
                double mask=fade*smooth(22.,54.,v.height)*(1.-smooth(.30,.56,v.moisture))
                           *(1.-smooth(0.,.4,v.dune))*smooth(3.,20.,width);
                relief[(j+edge)*side+i+edge]=-float(.82*mask*std::max(0.,cut));
            }
        }
        auto position=[&](int i,int j) {
            auto at=point(i,j).pos;
            if (!relief.empty()) at.y+=relief[(j+edge)*side+i+edge];
            return at;
        };
        bool weathered = !p.lunar && step >= .5 && step <= 16;
        if (weathered)
            erode(&point(-extent,-extent),side,size,float(step),[&](int i,int j) {
                return !hole(i-extent,j-extent,2);
            },runoff.get(),p.basin);
        uint32_t base = uint32_t(mesh.vertices.size());
        for (int j = -extent; j <= extent; ++j)
            for (int i = -extent; i <= extent; ++i) {
                if (hole(i,j,4)) {
                    mesh.vertices.emplace_back();
                    continue;
                }
                auto v = point(i, j);
                v.pos=position(i,j);
                if(taps) v.height+=relief[(j+edge)*side+i+edge];
                auto edgePoint=[&](int u,int w) {
                    auto sample=point(u,w);
                    sample.pos=position(u,w);
                    if(taps) sample.height+=relief[(w+edge)*side+u+edge];
                    return sample;
                };
                if (std::abs(i) == extent && j % 2)
                    stitch(v,edgePoint(i,j-1),edgePoint(i,j+1));
                if (std::abs(j) == extent && i % 2)
                    stitch(v,edgePoint(i-1,j),edgePoint(i+1,j));
                // Use both pairs of diagonals for a filtered normal. This avoids
                // pinching at the crests of closely spaced sandstone shelves.
                Vec z = position(i, j + 1) - position(i, j - 1),
                    x = position(i + 1, j) - position(i - 1, j);
                Vec along = position(i + 1, j + 1) - position(i - 1, j - 1);
                Vec across = position(i + 1, j - 1) - position(i - 1, j + 1);
                Vec n = unit(cross(z * 2 + along - across, x * 2 + along + across));
                // Wash lies in [0,1]. Put the river byte above it in the
                // same float and decode in scene.vert before interpolation.
                double channels=v.wash+2.*int(v.river*255.+.5);
                bool covered=false;
                if (replace) {
                    v.pos=lowerEdge(v.pos,covered,step);
                    // At a shared edge interpolate the lowered endpoints
                    // again, so the taper does not introduce T-junctions.
                    auto lowered=[&](int u,int w) {
                        bool unused=false;
                        return lowerEdge(point(u,w).pos,unused,step);
                    };
                    if (std::abs(i)==extent && j%2)
                        v.pos=(lowered(i,j-1)+lowered(i,j+1))*.5;
                    if (std::abs(j)==extent && i%2)
                        v.pos=(lowered(i-1,j)+lowered(i+1,j))*.5;
                }
                mesh.vertices.push_back({v.pos, n, {.25*v.dune, channels, v.rock}, groundCoords(v)});
                if (weathered) {
                    auto& c = runoff[(j+extent)*size+i+extent];
                    double border = std::min(extent-std::max(abs(i),abs(j)),
                        std::max(abs(i-dx),abs(j-dz))-previousN/2);
                    double fade = smooth(0.,5.,border);
                    double cut = smooth(3.7,15.,c.water)*smooth(.025,.26,c.grade);
                    double scree = smooth(.08,1.4,c.debris)*(1.-smooth(.42,1.14,c.grade));
                    // Sky occlusion in ravines and at the foot of cliffs.
                    // Summing opposite slopes cancels a planar incline.
                    double hollow = (point(i+1,j).height+point(i-1,j).height+
                                     point(i,j+1).height+point(i,j-1).height-4.*v.height) / step;
                    double cavity = smooth(.11,1.66,hollow);
                    mesh.vertices.back().paint = uint32_t(255*cut*fade) | (uint32_t(255*scree*fade)<<8)
                        | (uint32_t(255*cavity*fade)<<16);
                }
                // Sand can see the opposite bank even in cast shadow. Fold
                // the visible horizon into the spare byte on terrain only.
                // Sample the existing height grid, never extra world queries.
                if (p.basin && v.dune>.05 && step<=16.) {
                    int reachCells=std::min(12,int(1.+18./step));
                    double horizon=0.,bx=0.,bz=0.;
                    for(int y=-1;y<=1;++y) for(int dxCell=-1;dxCell<=1;++dxCell) {
                        if (!dxCell && !y) continue;
                        double length=dxCell&&y ? 1.41421356237 : 1.;
                        double wall=0.;
                        for(int a=1;a<=reachCells;a*=2) {
                            int u=i+a*dxCell,w=j+a*y;
                            if (abs(u)>extent || abs(w)>extent || hole(u,w,0)) break;
                            double rise=(point(u,w).height-v.height)/(length*a*step);
                            wall=std::max(wall,(n.x*dxCell+n.z*y)/length+n.y*rise);
                        }
                        double angle=wall/(1.+wall);
                        horizon+=angle;
                        bx-=dxCell*angle/length;
                        bz-=y*angle/length;
                    }
                    unsigned occlusion=unsigned(.5+31.*std::min(1.,horizon*.36));
                    unsigned facing=unsigned(int(round(atan2(bz,bx)*4./3.14159265359)))&7u;
                    mesh.vertices.back().paint|=(occlusion|(facing<<5))<<24;
                }
                if (!covered && i < extent && j < extent && !hole(i, j, 0)) {
                    uint32_t k = base + (j + extent) * (2 * extent + 1) + i + extent, l = k + 2 * extent + 1;
                    // Favor the diagonal that follows the contour across this
                    // cell, so long ridges don't break into a row of spikes.
                    if (fabs(point(i, j).height - point(i + 1, j + 1).height) <
                        fabs(point(i + 1, j).height - point(i, j + 1).height))
                        mesh.indices.insert(mesh.indices.end(), {k, l, l + 1, k, l + 1, k + 1});
                    else
                        mesh.indices.insert(mesh.indices.end(), {k, l, k + 1, k + 1, l, l + 1});
                }
            }
        // Project far groves onto the triangles in this ring. Interpolate
        // the existing samples to avoid square patches on the snowline and
        // avoid evaluating the terrain again for every distant tree.
        if (!p.lunar && p.basin && p.ocean && step>=2. && step<=64. && settings.treeScale()>0.) {
            const double scale=settings.treeScale(),woods=woodlandReach*scale;
            const double range=std::min(alpineReach*scale,step*(extent+3)*1.5);
            const double inner=std::max(treeRange,step*(previousN*.46-3.));
            // Reject whole families before generating their offsets. The
            // halo allows any sibling to straddle an adjacent ring.
            auto intersects=[&](Vec n) {
                Vec a=chart.axes.local(n);
                if(a.y<=0.) return false;
                Vec uv=a*(chart.origin.length()/a.y);
                double x=(uv.x-cx)/step,z=(uv.z-cz)/step;
                double margin=1.+24./step;
                return std::max(fabs(x),fabs(z))<extent+margin &&
                       std::max(fabs(x-dx),fabs(z-dz))>previousN*.5-margin;
            };
            auto project=[&](bool alpine,Vec dir,double d,double patch,double r,scenery::Random rng) {
                    if(d<=treeRange || cleared.count(rng.cell) || sceneryCleared(p,dir)) return;
                    Vec axis=chart.axes.local(dir);
                    if(axis.y<=0.) return;
                    Vec uv=axis*(chart.origin.length()/axis.y);
                    double u=(uv.x-cx)/step,v=(uv.z-cz)/step;
                    int i=int(floor(u)),j=int(floor(v));
                    if(i< -extent || j< -extent || i>=extent || j>=extent || hole(i,j,0)) return;
                    const auto& source=point(i,j);
                    const auto& right=point(i+1,j);
                    const auto& below=point(i,j+1);
                    const auto& corner=point(i+1,j+1);
                    if(std::max({source.height,right.height,below.height,corner.height})<=(alpine ? 43. : .16)) return;
                    if(site) {
                        auto local=site->local(dir);
                        double projection=(p.radius+basin::datum)/local.y;
                        if(basinInset(local.x*projection,-local.z*projection)>0.) return;
                    }
                    const auto k=base+(j+extent)*size+i+extent;
                    u-=i; v-=j;
                    double w=fabs(source.height-corner.height)<fabs(right.height-below.height) ?
                             std::min(u,v) : std::max(0.,u+v-1.);
                    auto field=[&](auto channel) {
                        return source.*channel*(1.-u-v+w)+right.*channel*(u-w)+
                               below.*channel*(v-w)+corner.*channel*w;
                    };
                    auto vector=[&](Float3 Vertex::*channel) {
                        return Vec(mesh.vertices[k].*channel)*(1.-u-v+w)+Vec(mesh.vertices[k+1].*channel)*(u-w)
                             + Vec(mesh.vertices[k+size].*channel)*(v-w)+Vec(mesh.vertices[k+size+1].*channel)*w;
                    };
                    Sample s{field(&Point::height),0.,0.,field(&Point::heat),field(&Point::moisture),
                             field(&Point::river),field(&Point::dune)};
                    s.largeWorld=p.largeWorld();
                    s.biomeMask=p.biomeMask;
                    auto pigment=[&]() {
                        // The same triangle interpolation as the ground
                        // vertex shader. No extra procedural height samples.
                        if(source.snow<0.f) return groundCover::surfaceAt(s).color;
                        return Vec(source.pigment)*(1.-u-v+w)+Vec(right.pigment)*(u-w)
                             +Vec(below.pigment)*(v-w)+Vec(corner.pigment)*w;
                    };
                    double slope=dot(axis,vector(&Vertex::normal));
                    uint32_t start=uint32_t(mesh.indices.size());
                    const auto firstVertex=mesh.vertices.size();
                    // Long settings can reach the end of the last terrain
                    // ring. Feather both kinds of tree before that seam.
                    double rim=step==64. ? 1.-smooth(extent-8.,extent,std::max(fabs(i+u),fabs(j+v))) : 1.;
                    if (alpine) {
                        double h=alpineHeight(s,slope,patch,r,rng)*smooth(alpineReach*scale,2940.*scale,d)*rim;
                        if (h<.15) return;
                        firSilhouette(mesh,chart,dir,vector(&Vertex::pos),h,rng.n,field(&Point::snow),
                                      pigment(),false,&center);
                    } else {
                        if (s.height<.16 || s.dune>=.5 || slope<.80) return;
                        s.latitude=fabs(dir.y);
                        s.maritime=field(&Point::maritime);
                        auto habitat=habitatOf(s);
                        if (!woodlandSite(habitat) || (s.height<.66 && habitat!=Habitat::Mangrove)) return;
                        s.rock=field(&Point::rock);
                        s.wash=field(&Point::wash);
                        auto tree=woodlandTree(p,dir,s,habitat,patch,r,rng.n);
                        if (!tree.height) return;
                        // Short trees disappear first. Vary the reach within
                        // a stand to avoid a visible circular forest boundary.
                        double reach=scale*(woodlandReach-286.*(1.-r)-163.*hash32(rng.n+2391u)/4294967296.);
                        if (d>=reach) return;
                        double h=tree.height*(1.-smooth(std::max(treeRange,.78*reach),reach,d))*rim;
                        if (h<.38) return;
                        Vec at=vector(&Vertex::pos);
                        double cover=field(&Point::snow);
                        emitTree(mesh,chart,dir,at,h,rng.n,d,tree.form,noise(dir*(p.radius/72.),p.seed+586),
                                 cover,pigment(),tree.rule,unit(cross(axis,at-center)));
                    }
                    if (instance(mesh,firstVertex,start,cards)) return;
                    plants.push_back({rng.cell,start,uint32_t(mesh.indices.size()-start)});
            };
            Vec focus=unit(chart.toWorld(center));
            // Distance can grow fivefold. Increase the full-density disk
            // more slowly so distant canopy cards do not cost 25x as much.
            const double detail=sqrt(.6+.4*scale);
            if (inner<range)
                pineCells(p,focus,alpineGrid,range,alpinePines,inner,intersects,
                    [&](Vec dir,double d,double patch,double r,scenery::Random rng) {
                        project(true,dir,d,patch,r,rng);
                    },2250.*detail);
            if (!p.regional && p.climate && inner<woods)
                scenery::scatterCells(p,focus,8.5,std::min(range,woods),3,
                    [&](Vec dir,double d,double patch,double r,scenery::Random rng) {
                        project(false,dir,d,patch,r,rng);
                    },{inner,840.*detail});
        }
        previousN = extent;
        prevX = cx;
        prevZ = cz;
    }
}
} // namespace

#include "basin_mesh.inl"
#include "arenite_mesh.inl"

WildHit wildPlant(const Planet& planet, const Chart& chart, Vec eye, Vec origin, Vec ray,
                  double limit, const ClearedPlants& cleared, uint64_t requested, VegetationSettings settings) {
    if (planet.lunar) return {};
    if (requested && !((origin-eye).length2()<=editReach*editReach)) return {};
    if (!requested && (!(limit>0.) || !(ray.length2()>1.e-12))) return {};
    ray=unit(ray);
    PlantQuery query{chart.toLocal(origin),chart.axes.local(ray),chart.toLocal(eye),
                     requested ? 0. : limit,requested,{},origin,ray,planet.foliageRules};
    Mesh scratch;
    auto center=chart.toLocal(eye);
    scatter(scratch,planet,chart,center,3.7,108.,2,cleared,&query);
    if (planet.ocean) {
        scatterTrees(scratch,planet,chart,center,cleared,&query,nullptr,nullptr,settings);
        scatter(scratch,planet,chart,center,.66,grassRange,4,cleared,&query,nullptr,nullptr,settings);
    }
    if (query.hit.id) query.hit.point=chart.toWorld(query.hit.point);
    return query.hit;
}

WildHit treePerch(const Planet& p, Vec ground, const ClearedPlants& cleared, Vec* rootDirection) {
    if (p.lunar || !p.ocean) return {};
    Chart chart{northFrame(unit(ground)),ground};
    PerchSearch perch;
    Mesh scratch;
    scatterTrees(scratch,p,chart,{},cleared,nullptr,nullptr,&perch);
    if (!perch.root.id) return {};

    plants::growTree(scratch,{},perch.height,perch.seed,0.,perch.form,perch.season);
    perch.height=plants::treeHeight(perch.form,perch.height);
    // Favor an exposed upper bough. Broadleaf limbs often end inside dense
    // foliage, so allow the solid crown surface too. Never stand on the
    // transparent corners of a wind-animated leaf card.
    double best = 0.;
    Vec tip{};
    for (const auto& v : scratch.vertices) {
        int kind = int(v.material.x);
        bool crown = kind == plants::Crown;
        if (!crown && kind != plants::Bark && kind != plants::PalmTrunk &&
            kind != plants::SmoothBark && kind != plants::AspenBark && kind != plants::JoshuaBark) continue;
        Vec at = v.pos;
        // Compact mountain firs have an uncapped, nearly vertical leader.
        // Its final bark ring supports a bird even with radial normals.
        bool leader=perch.form==plants::TreeForm::Conifer && kind==plants::Bark && at.y>.995*perch.height;
        if (at.y<.51*perch.height || (!leader && v.normal.y<(crown?.46:.12))) continue;
        double reach=sqrt(at.x*at.x+at.z*at.z);
        double branch=(!crown && reach>.085*perch.height) ? .24*perch.height : 0.;
        double score=at.y+.48*reach+.042*perch.height*v.normal.y+branch;
        if (score > best) {
            tip = at;
            best = score;
        }
    }
    if (best == 0.) return {};
    Vec root = chart.toWorld(perch.root.point);
    if (rootDirection) *rootDirection=unit(root);
    return {perch.root.id,root + northFrame(unit(root)).world(tip)};
}

void RiverMask::build(const Planet& p, const Chart& chart, Vec center) {
    auto snap=[](double v) { return (floor(v/spacing)+.5)*spacing; };
    region={snap(center.x),snap(center.z),1./(size*spacing)};
    if (p.lunar || !p.ocean) {
        values.fill(0);
        shelf.fill(0);
        return;
    }
    for (int j=0; j<size; ++j) for (int i=0; i<size; ++i) {
        Vec point{region.x+(i+.5-size*.5)*spacing,0.,region.y+(j+.5-size*.5)*spacing};
        point.y=sqrt(std::max(0.,p.radius*p.radius-point.length2()));
        auto s=sample(p,unit(chart.axes.world(point)));
        values[j*size+i]=uint8_t(255.*s.river+.5);
        shelf[j*size+i]=uint8_t(255.*ocean::exposure(s)+.5);
    }
}

// Check actual windward relief at sparse planet-fixed sites. This runs
// on the terrain worker and is independent of view angle, zoom and time.
static void ridgeWeather(const Planet& p, Vec focus, std::vector<RidgeSite>& sites) {
    if(p.lunar || !p.ocean) return;
    scenery::scatterCells(p,focus,237.,3460.,12,
        [&](Vec up,double,double,double r,scenery::Random) {
            const auto s=sample(p,up);
            if(s.height<82. || s.dune>.22) return;
            const Vec point=up*p.radius;
            auto axes=northFrame(up);
            const Vec wind=axes.x*.922+axes.z*.387;
            auto drop=[&](Vec delta){return s.height-sample(p,unit(point+delta)).height;};
            const double rise=drop(wind*172.);
            if(rise<12.) return;
            // The crest may sit just upwind of the summit. Let a plume
            // wrap around a shoulder but reject the floor of a gorge.
            double prominence=rise+drop(wind*(-121.));
            double lift=smooth(12.,76.,rise)*smooth(-16.,68.,prominence)*smooth(82.,160.,s.height);
            if(lift<.04) return;
            double melt=smooth(115.,228.,s.height)*(1.-smooth(.39,.68,s.heat));
            sites.push_back({point+up*s.height,lift,std::max(s.moisture,.57*melt),r});
        });
}

// Scatter visits rows of planet cells, which can span the entire view.
// Bucket just their indices into local squares on the terrain worker.
// Squares double in size with distance so even the longest tree setting
// needs only a small number of bounds tests per camera or shadow pass.
static void groupCards(Landscape& scene) {
    if (scene.cards.empty()) return;
    constexpr int half=4, side=half*2;
    std::array<PlantPatch,side*side*10> bins{};
    std::vector<uint16_t> slots;
    slots.reserve(scene.cards.size());
    for (auto& card:scene.cards) {
        Vec at=Vec(card.base)-scene.center;
        int level=0;
        while (level<9 && std::max(fabs(at.x),fabs(at.z))>=(32<<level)) ++level;
        auto cell=[&](double x){return std::clamp(int(floor(x/(8<<level)))+half,0,side-1);};
        int slot=(level*side+cell(at.z))*side+cell(at.x);
        slots.push_back(uint16_t(slot));
        auto& b=bins[slot];
        ++b.count;
        Vec c=Vec(card.base)+(Vec(card.width)+card.rise)*.5;
        double pad=.025+1.5*fabs(card.uv.z);
        auto axis=[&](double p,float u,float v,float& lo,float& hi) {
            double e=.5*(fabs(u)+fabs(v))+pad;
            lo=std::min(lo,float(p-e)); hi=std::max(hi,float(p+e));
        };
        axis(c.x,card.width.x,card.rise.x,b.lo.x,b.hi.x);
        axis(c.y,card.width.y,card.rise.y,b.lo.y,b.hi.y);
        axis(c.z,card.width.z,card.rise.z,b.lo.z,b.hi.z);
    }
    uint32_t cursor=0;
    for (auto& b:bins) if (b.count) {
        b.first=cursor;
        scene.cardPatches.push_back(b);
        cursor+=b.count;
    }
    Cards sorted(scene.cards.size());
    for (size_t i=0;i<slots.size();++i) sorted[bins[slots[i]].first++]=scene.cards[i];
    scene.cards.swap(sorted);
}
static void groupPlants(Landscape& scene) {
    auto& mesh=scene.terrain;
    auto& plants=scene.plants;
    if (plants.empty()) return;
    constexpr int half=8, side=2*half, levels=12;
    std::vector<PlantPatch> bins(side*side*levels);
    std::vector<int> slots(plants.size());
    std::vector<uint32_t> packed;
    for (size_t begin=0;begin<plants.size();) {
        // Each ring can have ground triangles before or after its trees.
        // Never move indices across one of these gaps.
        std::fill(bins.begin(),bins.end(),PlantPatch{});
        const auto start=plants[begin].first;
        auto next=start;
        size_t end=begin;
        while (end<plants.size() && plants[end].first==next) {
            const auto& plant=plants[end];
            Vec at=Vec(mesh.vertices[mesh.indices[next]].pos)-scene.center;
            double reach=std::max(fabs(at.x),fabs(at.z));
            int level=0;
            while (level+1<levels && reach>=(half<<level)) ++level;
            auto cell=[&](double x) {return std::clamp(int(floor(x/(1<<level)))+half,0,side-1);};
            int slot=(level*side+cell(at.z))*side+cell(at.x);
            slots[end++]=slot;
            auto& bin=bins[slot];
            bin.count+=plant.count;
            // The first vertex only chooses a bucket. Bound every actual
            // triangle, including leaning trunks, roots and the maximum
            // gust plus sandstorm lean in vegetation.glsl.
            for (uint32_t i=0;i<plant.count;++i) {
                const auto& v=mesh.vertices[mesh.indices[next++]];
                float pad=.02f+(v.material.x>=10.f ? 1.5f*std::abs(v.uv.z) : 0.f);
                bin.lo.x=std::min(bin.lo.x,v.pos.x-pad);
                bin.lo.y=std::min(bin.lo.y,v.pos.y-pad);
                bin.lo.z=std::min(bin.lo.z,v.pos.z-pad);
                bin.hi.x=std::max(bin.hi.x,v.pos.x+pad);
                bin.hi.y=std::max(bin.hi.y,v.pos.y+pad);
                bin.hi.z=std::max(bin.hi.z,v.pos.z+pad);
            }
        }
        packed.resize(next-start);
        uint32_t cursor=start;
        for (auto& bin:bins) if (bin.count) {
            bin.first=cursor;
            scene.plantPatches.push_back(bin);
            cursor+=bin.count;
        }
        // Preserve source order within each patch for deterministic gallery and test meshes.
        for (size_t i=begin;i<end;++i) {
            auto& plant=plants[i];
            auto& offset=bins[slots[i]].first;
            std::copy_n(mesh.indices.data()+plant.first,plant.count,packed.data()+(offset-start));
            plant.first=offset;
            offset+=plant.count;
        }
        std::copy(packed.begin(),packed.end(),mesh.indices.begin()+start);
        begin=end;
    }
}

Landscape buildLandscape(Planet p, Chart chart, Vec center, const ClearedPlants& cleared,VegetationSettings settings,
                         LandscapeStream* stream) {
    if (stream) stream->prepare(p,chart);
    // The extended terrain rings never increase the tree budget. Even
    // silhouettes stop at 1.25 km for woods and 3.52 km for alpine pines.
    if(p.largeWorld()) settings.treeVisibility=std::min(settings.treeVisibility,100);
    Landscape result{chart, center, {}, {}};
    Mesh& mesh = result.terrain;
    auto climate = sample(p, unit(chart.toWorld(center)));
    mesh.vertices.reserve(p.ocean && climate.moisture > .37 ? 1340000 : 480000);
    mesh.indices.reserve(p.ocean && climate.moisture > .37 ? 3130000 : 1570000);
    // Each task owns its rings, including its drainage and boundary halo.
    auto rings=[p,chart,center,&cleared,settings,stream](double first,double last,unsigned count) {
        struct Portion { Mesh mesh; std::vector<PlantRange> ranges; Cards cards; } result;
        auto& part=result.mesh;
        part.vertices.reserve(count);
        part.indices.reserve(count*5);
        groundRings(part,p,chart,center,first,last,cleared,result.ranges,settings,stream,stream ? &result.cards : nullptr);
        return result;
    };
    auto distantRings=std::async(std::launch::async,rings,8.,p.largeWorld() ? 2048. : 64.,p.largeWorld() ? 179000 : 129000);
    auto middleRings=std::async(std::launch::async,rings,2.,4.,95000);
    result.rivers.build(p,chart,center);
    ridgeWeather(p,unit(chart.toWorld(center)),result.ridges);
    auto cards=stream ? &result.cards : nullptr;
    groundRings(mesh,p,chart,center,fineStep,1.,cleared,result.plants,settings,stream,cards);
    if (!p.lunar) {
        weatheredRock(mesh, p, chart, center);
        scatter(mesh, p, chart, center, 1.05, 35, 0, cleared);
        scatter(mesh, p, chart, center, scenery::boulderGrid, 171, scenery::boulderLayer, cleared);
        scatter(mesh, p, chart, center, 3.7, 108, 2, cleared, nullptr, &result.plants,nullptr,settings);
    }
    if (!p.lunar && p.ocean) {
        scatterTrees(mesh,p,chart,center,cleared,nullptr,&result.plants,nullptr,settings,cards);
        scatter(mesh, p, chart, center, .66, grassRange, 4, cleared, nullptr, &result.plants,nullptr,settings,cards);
    }
    for (auto* task : {&middleRings, &distantRings}) {
        auto [part,ranges,outer]=task->get();
        result.cards.insert(result.cards.end(),outer.begin(),outer.end());
        uint32_t offset=uint32_t(mesh.vertices.size());
        uint32_t indexOffset=uint32_t(mesh.indices.size());
        mesh.vertices.insert(mesh.vertices.end(),part.vertices.begin(),part.vertices.end());
        for(auto i:part.indices) mesh.indices.push_back(offset+i);
        for(auto range:ranges) result.plants.push_back({range.id,indexOffset+range.first,range.count});
    }
    groupPlants(result);
    groupCards(result);
    if (stream) {
        // Only the offline catalog/probes need stable per-root triangle ranges.
        std::vector<PlantRange>().swap(result.plants);
        for (auto& tile:stream->tiles) {
            result.samplesBuilt+=tile.misses;
            result.samplesReused+=tile.hits;
        }
    }
    return result;
}

// Cast concrete runs flush to its neighbours. Other materials retain
// their individual profiles so backlight still catches each worn lip.
void addBlock(Mesh& m, const Chart& chart, const Block& b, bool ghost) {
    Vec pos = chart.toLocal(b.center);
    Vec a[] = {chart.axes.local(b.axes.x), chart.axes.local(b.axes.y), chart.axes.local(b.axes.z)};
    Vec r=b.halfExtents();
    const double extent[]={r.x,r.y,r.z};
    int finish=b.finish, slot=b.finish/2;
    if (slot>litTable && building(slot)) finish=12+2*(assets[slot].kind-3)+(finish&1);
    // Fired and split stone have a worn arris, while millwork and thin
    // sheet metal retain a tighter edge. Keep small pieces in proportion.
    constexpr double radii[]={0.,.018,.008,.013,.013,.007,
                             .011,.024,.018,.009,.009,.006,.009,.009,.012,.005};
    const auto material=unsigned(finish/2);
    const double radius=material<std::size(radii)?radii[material]:.013;
    double bevel=ghost ? 0. : std::min({radius*b.size,.34*r.x,.34*r.y,.34*r.z});
    Vec mat = {ghost ? 4. : 3., double(finish), b.size};
    // Keep the aggregate fixed to the planet but within a short float
    // range. Wrap only the origin of a piece, never individual corners.
    Vec aggregate{};
    if (!ghost && material==0)
        aggregate={std::remainder(b.center.x,256.),std::remainder(b.center.y,256.),std::remainder(b.center.z,256.)};
    for (int axis = 0; axis < 3; ++axis)
        for (int sign : {-1, 1}) {
            Vec n = a[axis] * sign, right = a[(axis + 1) % 3], up = a[(axis + 2) % 3] * sign;
            uint32_t start = uint32_t(m.vertices.size());
            const double h=extent[axis], w=extent[(axis+1)%3], l=extent[(axis+2)%3];
            if (bevel==0.) {
                for (double v : {-l,l}) for (double u : {-w,w}) {
                    Vec offset=n*h+right*u+up*v;
                    // Preview wireframes still need the box's own UVs.
                    Vec uv=ghost ? Vec{2.*(u+w)/b.size-1.,2.*((axis==2?v*sign:v)+l)/b.size-1.,double(axis)}
                                 : aggregate+chart.axes.world(offset);
                    m.vertices.push_back({pos+offset,n,mat,uv});
                }
                m.indices.insert(m.indices.end(),{start,start+1,start+2,start+1,start+3,start+2});
                continue;
            }
            for (double v : {-l, -l+bevel, l-bevel, l})
                for (double u : {-w, -w+bevel, w-bevel, w}) {
                    Vec core = n*(h-bevel) + right*std::clamp(u, -w+bevel, w-bevel)
                               + up*std::clamp(v, -l+bevel, l-bevel);
                    Vec normal = unit(n * h + right * u + up * v - core);
                    Vec pt = pos + core + normal * bevel;
                    // Texel density follows the original cell. No re-normalization
                    // against the resized bounds, even on a rotated wall.
                    Vec uv{2.*(u+w)/b.size-1.,2.*((axis==2?v*sign:v)+l)/b.size-1.,double(axis)};
                    // A plank is cut along the grain, including the narrow edge.
                    if ((finish==4 || finish==5) && w>l) std::swap(uv.x,uv.y);
                    m.vertices.push_back({pt, normal, mat, uv});
                }
            for (int i = 0; i < 3; ++i)
                for (int j = 0; j < 3; ++j) {
                    uint32_t t = start + i * 4 + j;
                    m.indices.insert(m.indices.end(), {t, t + 1, t + 4, t + 1, t + 5, t + 4});
                }
        }
}
} // namespace skybox
