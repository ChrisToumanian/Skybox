#include "plants.hpp"
#include "ground_cover.hpp"
#include "scenery.hpp"
#include <array>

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
    float snow = -1.f;
};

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
void erode(const Point* grid, int stride, int size, float step, Inside inside, Runoff* flows) {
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
    }
    // Downhill transport through the drainage graph is bounded. Separate
    // passes prevent the result depending on row direction or worker order.
    for (int pass=0;pass<7;++pass) {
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
    if (s.latitude >= 0.) {
        const auto cover = groundCover::surfaceAt(s);
        point.pigment = cover.color;
        point.snow = float(cover.snow);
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
                float amount = float(strength * (1. - smooth(.04, 1., d)));
                v.material.x = std::min(v.material.x, -amount);
            }
    }
}
// Query only on a build click. The regular landscape pass never stores pick
// triangles. The same scatter code can reconstruct one cell for the server.
struct PlantQuery {
    Vec origin, direction, eye;
    double limit = 0;
    uint64_t requested = 0;
    WildHit hit{};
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
            if ((point-eye).length2()>49.) continue;
            // Match the alpha cutouts in scene.frag. A transparent corner
            // of a grass card must not intercept a click on the next plant.
            int kind=int(a.material.x);
            if ((kind>=10 && kind<18) || kind==26) {
                const auto& atlas=plants::foliageAtlas();
                Vec uv=Vec(a.uv)*(1.-x-y)+Vec(b.uv)*x+Vec(c.uv)*y;
                int tile=kind==26 ? 4 : kind-10;
                int col=256*(tile%4)+std::clamp(int(uv.x*256),0,255);
                int row=512*(tile/4)+std::clamp(int(uv.y*512),0,511);
                if (atlas[2*(row*plants::textureSize+col)] < (kind==12?110:kind==16?50:83)) continue;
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
        if (custom && kind>=plants::Spruce && kind<plants::Blade)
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

void scatter(Mesh& m, const Planet& p, const Chart& chart, Vec center, double grid, double range,
             int type, const ClearedPlants& cleared, PlantQuery* query=nullptr,
             std::vector<PlantRange>* ranges=nullptr, PerchSearch* perch=nullptr) {
    const double searchRange = perch ? perch->distance : query ? (type==3 ? 14. : 10.) : range;
    scenery::scatterCells(
        p, unit(chart.toWorld(center)), grid, searchRange, type,
        [&](Vec n, double d, double patch, double r, scenery::Random rng) {
            if (perch && (d > perch->distance || cleared.count(rng.cell))) return;
            if (query && query->requested && (query->requested & ~uint64_t(15)) != rng.cell) return;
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
                if ((!cleared.empty() && cleared.count(key)) ||
                    (query && query->requested && key!=query->requested)) return;
                if (query) {
                    if ((root-query->eye).length2()>100.) return;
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
                emit();
                if (query) query->inspect(m,key,root);
                else if (ranges && m.indices.size()>start)
                    ranges->push_back({key,start,uint32_t(m.indices.size()-start)});
            };
            Vec pt = n * p.radius;
            auto s = sample(p, n);
            if (s.dune >= .5) return; // open sand, also clear in the collision model
            Vec at = chart.toLocal(n * (p.radius + s.height));
            // The new habitats already account for latitude, snow line and
            // elevation. Applying the old altitude cap would strip the
            // cloud forest and erase even the small polar cushion flowers.
            const auto habitat=type>=2 && s.height>=0. ? habitatOf(s) : Habitat::Coast;
            const bool regional=s.latitude>=0. && habitat!=Habitat::Alpine && habitat!=Habitat::Snow;
            // Wind packs snow into the spaces between the larger rocks.
            // Only tiny decoration is hidden. Boulder contacts remain intact.
            if (s.heat < .35 && s.height > 38.+143.*s.heat) {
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
                // A ragged belt of wind-stunted conifers can reach above
                // the melt line. Use world-space shelter rather than a hard
                // cut across every valley at a single elevation.
                bool cold=s.heat<.375;
                double above=s.height-(42.+169.*s.heat);
                if (s.height < (habitat==Habitat::Mangrove?.16:.66) || fade < .08 ||
                    (!regional && ((s.heat<.16 && above< -13.) || (cold ? above>65. : s.height>110.))))
                    return;
                double h = (6.1 + 7 * r) * smooth(.0, .37, fade);
                double grove = noise(pt / 39, p.seed + 361);
                double cover=habitat==Habitat::Taiga ? groundCover::snow(s) : 0.;
                if (!regional && cold && (above>-15. || s.height>62.)) {
                    double shelter=.58*patch+.42*grove;
                    double exposure=smooth(8.,53.,above-24.*shelter);
                    if (s.rock>.48 || hash32(rng.n^0xfa422b77u)/4294967296.
                        >=(1.-exposure)*smooth(-.49,.11,shelter)) return;
                    h*=1.-.59*exposure;
                    cover=smooth(-13.,28.,above)*(1.-smooth(.302,.414,s.heat));
                }
                using plants::TreeForm;
                auto rule=speciesAt(p,habitat,n,true,grid,.58*patch+.42*grove,rng.n);
                if (!rule && !p.foliageRules.empty()) return;
                auto form = rule ? plants::treeFromPack(rule->species) : plants::chooseTree(s, patch, grove, r, rng.n);
                if (form == TreeForm::Empty) return;
                if (!regional && s.heat<.16 && above<=0. && form!=TreeForm::Conifer &&
                    form!=TreeForm::WeepingCedar && form!=TreeForm::ScotsPine) return;
                if (rule) h*=rule->size;
                if (perch) {
                    *perch={{rng.cell,at},d,h,rng.n,form,noise(pt / 72, p.seed + 586)};
                    return;
                }
                if (form == TreeForm::Joshua || form == TreeForm::Mesquite || form == TreeForm::UmbrellaThorn) {
                    if (d >= 202.) return;
                    if (!rule && d < 38.) {
                        auto straw = rng;
                        for (int k=0;k<5;k++) {
                            double bearing=k*2.4+patch;
                            Vec root=at+Vec{.35*cos(bearing),-.035,.35*sin(bearing)};
                            double size=(.31+.19*straw.get())*(1.-smooth(28.,38.,d));
                            plant(5+k,root,[&]{ plants::grass(m,root,size,straw.n,d,patch,s.moisture,false); });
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
                    // Stagger the transition across a grove. Keep the same
                    // stem position, final height and autumn palette.
                    double lod=82.+35.*(hash32(rng.n^0xa1605adbu)/4294967296.);
                    auto first=m.vertices.size();
                    if (d>lod) plants::treeCards(m,at,h,rng.n,form,season,rule ? rule->card : -1);
                    else plants::growTree(m,at,h,rng.n,d,form,season);
                    // A terrain chart can inherit a vehicle's heading. Keep
                    // branches in the same compass frame as the server perch,
                    // even for two players arriving from opposite directions.
                    auto compass = northFrame(n);
                    if ((compass.x-chart.axes.x).length2() + (n-chart.axes.y).length2() > 1.e-6) {
                        Frame basis{chart.axes.local(compass.x),chart.axes.local(n),chart.axes.local(compass.z)};
                        for (size_t i=first;i<m.vertices.size();++i) {
                            auto& v=m.vertices[i];
                            v.pos=at+basis.world(Vec(v.pos)-at);
                            v.normal=basis.world(v.normal);
                        }
                    }
                    if (rule) finishLeaves(m,first,*rule,d>lod);
                    plants::settleSnow(m,first,cover);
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
                        double height = sample(p, dir).height;
                        if (height < .47 || fabs(height - s.height) > .63 * radius) continue;
                        Vec foot = chart.toLocal(dir * (p.radius + height));
                        plant(1+k,foot,[&]{
                            if (k == 0) {
                                double sapling = (1.03 + 4.21 * size * size) * (1. - smooth(84., 114., d));
                                auto first=m.vertices.size();
                                if (rule) sapling*=rule->size;
                                TreeForm young=rule ? form : TreeForm::Conifer;
                                if (d>67.) plants::treeCards(m,foot,sapling,shoots.n,young,0.,rule ? rule->card : -1);
                                else plants::growTree(m,foot,sapling,shoots.n,d,young,0.);
                                if (rule) finishLeaves(m,first,*rule,d>67.);
                                plants::settleSnow(m,first,cover);
                                if (!query && d < 31.) contact(m, center, foot, .53 + .178 * sapling, .319);
                            } else {
                                double bracken = (.417 + size * .713) * (1. - smooth(66., 89., d));
                                plants::shrub(m, foot, bracken, shoots.n, d, .76);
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
                    if (s.height < -.75 && s.height > -20 && field > -.032 && d<55. && rng.get() < .42) {
                        // The three components in swell.glsl can drop the sea
                        // .185 m. Reserve another .095 m for curvature and
                        // refraction, and budget a full blade length of lateral
                        // travel (curl plus sway) projected onto the local up.
                        double depth=-s.height;
                        Vec radial=chart.axes.local(n);
                        double tilt=sqrt(radial.x*radial.x+radial.z*radial.z);
                        double room=(depth-.28)/(1.+tilt);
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
                    double tuft=(.406+.175*r)*(.79+.41*smooth(-.52,.42,field));
                    auto rule=speciesAt(p,habitat,n,false,grid,field,rng.n);
                    if (rule) {
                        if (rule->species==34) tuft=.242+.205*r;
                        tuft*=rule->size*smooth(bank,bank+1.4,s.height);
                    } else if (!p.foliageRules.empty()) return;
                    else if (s.heat>.4 && s.moisture<.28 && s.height>2 && s.height<95 &&
                             field>.05 && s.rock<.36 && r<.236) {
                        tuft=.242+.205*rng.get();
                    } else {
                        double cover=smooth(s.heat>.71 ? .332 : .371,.535,s.moisture)*smooth(1.5,3.3,s.height);
                        if (s.moisture<=.37 || rng.get()>=cover || (field<=-.43 && rng.get()>=.58)) return;
                    }
                    if (tuft*fade<.012) return;
                    auto first=m.vertices.size();
                    plants::grass(m,at,tuft*fade,rng.n,d,field,s.moisture,false,
                                  rule ? rule->species : -1,rule ? rule->card : 3);
                    if (rule) {
                        double lod=plants::grassLod(rng.n);
                        finishLeaves(m,first,*rule,d>lod);
                    }
                    if (d>=35.) return;
                    // Seat the wide bases along the local slope instead of
                    // leaving the downslope edge suspended in the air.
                    auto slope = [&](Vec axis) {
                        return std::clamp((sample(p,unit(pt+axis*.45)).height-s.height)/.45,-.57,.57);
                    };
                    double dx=slope(chart.axes.x), dz=slope(chart.axes.z);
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
                    bool island = s.heat > .71 && s.moisture > .32 && s.height > 1.7 && s.height < 22;
                    // Low alpine scrub follows the moraine below the snowline.
                    bool alpine = s.heat < .33 && s.height < 42.;
                    if (patch + .3 * s.wash < (alpine             ? -.17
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
                        return plants::shrub(m,at,size,rng.n,d,.31,32);
                    if (habitat==Habitat::Savanna || habitat==Habitat::Mediterranean)
                        return plants::shrub(m,at,size,rng.n,d,.4,r<.28 ? 33 : 32);
                    if (habitat==Habitat::CloudForest || habitat==Habitat::Rainforest || habitat==Habitat::Mangrove) {
                        if (plants::groundPlant(m,at,size*1.35,rng.n,d,s,patch)) return;
                        return plants::shrub(m,at,size*1.73,rng.n,d,.85);
                    }
                    if (plants::groundPlant(m,at,size,rng.n,d,s,patch)) return;
                    if (s.heat<.33)
                        plants::shrub(m,at,size*(alpine ? 1.13 : .82),rng.n,d,.72);
                    else if (island && r < .82)
                        plants::shrub(m, at, size * 1.68, rng.n, d, .78);
                    else
                        plants::shrub(m, at, size, rng.n, d, s.moisture);
                });
            } else {
                double w = type == 0 ? .021 + .115 * r * r : scenery::boulderWidth(r);
                if (type == 1 && d < 31.)
                    contact(m, center, at, w * 1.46 + .14, .387);
                Frame axes = northFrame(n);
                double mineral = std::max(s.moisture,1.-smooth(.29,.394,s.heat));
                double snow = s.latitude>=0. ? groundCover::snow(s) :
                    (1.-smooth(.30,.39,s.heat))*smooth(47.,94.,s.height-155.*s.heat);
                auto stone = [&](Vec center, double radius) {
                    if (radius<1.e-5) return;
                    // The contact mesh keeps its split planes. A worn normal
                    // rounds the shoulders, with more erosion on cobbles
                    // and granite than on freshly fractured rock.
                    int kind=scenery::rockType(rng);
                    double profile=kind ? scenery::outcrops[kind-1].height : .52;
                    double wear=kind==2 || kind==7 ? .79 : kind==6 || kind==10 ? .61 : .42;
                    double roundness=mix(.69,wear,smooth(.09,.24,radius));
                    double height=std::max(.14,profile)*radius;
                    scenery::stone({},radius,rng,mineral,[&](Vec a,Vec b,Vec c,Vec mat) {
                        Vec plane=unit(cross(b-a,c-a));
                        auto first=uint32_t(m.vertices.size());
                        for (Vec v:{a,b,c}) {
                            double level=v.y/height;
                            Vec radial=unit({v.x,radius*(level-.17)*1.8,v.z});
                            Vec normal=unit(plane*(1.-roundness)+radial*roundness);
                            m.vertices.push_back({center+chart.axes.local(axes.world(v)),
                                chart.axes.local(axes.world(normal)),mat,{snow,level,radius}});
                        }
                        m.indices.insert(m.indices.end(),{first,first+1,first+2});
                    });
                };
                stone(at,w*fade);
                // Small chips accumulate around the parent stone. Sample
                // their own surface to keep them seated on the downhill side.
                if (type==1 && d<26. && w>.35) {
                    for (int j=0;j<8;++j) {
                        double angle=rng.get()*6.283185;
                        double extent=w*(.72+.87*rng.get());
                        Vec axis=unit(pt+(axes.x*cos(angle)+axes.z*sin(angle))*extent);
                        Vec base=chart.toLocal(surface(p,axis));
                        double size=(.024+.087*rng.get())*(1.-smooth(18.,26.,d));
                        stone(base,size);
                    }
                }
            }
        });
}
void groundRings(Mesh& mesh,const Planet& p,const Chart& chart,Vec center,double first,double last) {
    // Each ring is twice as coarse as its predecessor. The fine outer edge
    // shares the coarse edge's linear interpolation, eliminating T-junction gaps.
    // Spend the extra samples on middle-distance ridges. The three
    // contact-shadow rings stay at their original resolution.
    constexpr int ridgeN = 108, side = ridgeN * 2 + 3;
    auto runoff = std::make_unique<Runoff[]>(side * side);
    int previousN = first == 8. ? ridgeN : N;
    auto tile = std::make_unique<Point[]>(side * side);
    auto point = [&](int i, int j) -> Point& { return tile[(j + ridgeN + 1) * side + i + ridgeN + 1]; };
    double prevX = round(center.x/first)*first, prevZ = round(center.z/first)*first;
    for (double step = first; step <= last; step *= 2) {
        const int extent = step >= 2 && step <= 16 ? ridgeN : N;
        const int size = 2 * extent + 1;
        double cx = round(center.x / (2 * step)) * (2 * step),
               cz = round(center.z / (2 * step)) * (2 * step);
        int dx = int((prevX - cx) / step), dz = int((prevZ - cz) / step);
        auto hole = [&](int i, int j, int margin) {
            return step > fineStep && std::abs(2 * (i - dx) + 1) < previousN - margin &&
                   std::abs(2 * (j - dz) + 1) < previousN - margin;
        };
        for (int j = -extent - 1; j <= extent + 1; ++j)
            for (int i = -extent - 1; i <= extent + 1; ++i)
                if (!hole(i, j, 6))
                    point(i, j) = ground(p, chart, cx + i * step, cz + j * step);
        bool weathered = step >= .5 && step <= 16;
        if (weathered)
            erode(&point(-extent,-extent),side,size,float(step),[&](int i,int j) {
                return !hole(i-extent,j-extent,2);
            },runoff.get());
        uint32_t base = uint32_t(mesh.vertices.size());
        for (int j = -extent; j <= extent; ++j)
            for (int i = -extent; i <= extent; ++i) {
                if (hole(i,j,4)) {
                    mesh.vertices.emplace_back();
                    continue;
                }
                auto v = point(i, j);
                if (std::abs(i) == extent && j % 2)
                    stitch(v,point(i,j-1),point(i,j+1));
                if (std::abs(j) == extent && i % 2)
                    stitch(v,point(i-1,j),point(i+1,j));
                // Use both pairs of diagonals for a filtered normal. This avoids
                // pinching at the crests of closely spaced sandstone shelves.
                Vec z = point(i, j + 1).pos - point(i, j - 1).pos,
                    x = point(i + 1, j).pos - point(i - 1, j).pos;
                Vec along = point(i + 1, j + 1).pos - point(i - 1, j - 1).pos;
                Vec across = point(i + 1, j - 1).pos - point(i - 1, j + 1).pos;
                Vec n = unit(cross(z * 2 + along - across, x * 2 + along + across));
                // Wash lies in [0,1]. Put the river byte above it in the
                // same float and decode in scene.vert before interpolation.
                double channels=v.wash+2.*int(v.river*255.+.5);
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
                if (i < extent && j < extent && !hole(i, j, 0)) {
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
        previousN = extent;
        prevX = cx;
        prevZ = cz;
    }
}
} // namespace

WildHit wildPlant(const Planet& planet, const Chart& chart, Vec eye, Vec origin, Vec ray,
                  double limit, const ClearedPlants& cleared, uint64_t requested) {
    PlantQuery query{chart.toLocal(origin),chart.axes.local(ray),chart.toLocal(eye),limit,requested};
    Mesh scratch;
    auto center=chart.toLocal(eye);
    scatter(scratch,planet,chart,center,3.7,108.,2,cleared,&query);
    if (planet.ocean) {
        scatter(scratch,planet,chart,center,8.5,treeRange,3,cleared,&query);
        scatter(scratch,planet,chart,center,.66,grassRange,4,cleared,&query);
    }
    if (query.hit.id) query.hit.point=chart.toWorld(query.hit.point);
    return query.hit;
}

WildHit treePerch(const Planet& p, Vec ground, const ClearedPlants& cleared) {
    if (!p.ocean) return {};
    Chart chart{northFrame(unit(ground)),ground};
    PerchSearch perch;
    Mesh scratch;
    scatter(scratch,p,chart,{},8.5,treeRange,3,cleared,nullptr,nullptr,&perch);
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
        if (at.y<.51*perch.height || v.normal.y<(crown?.46:.12)) continue;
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
    return {perch.root.id,root + northFrame(unit(root)).world(tip)};
}

void RiverMask::build(const Planet& p, const Chart& chart, Vec center) {
    auto snap=[](double v) { return (floor(v/spacing)+.5)*spacing; };
    region={snap(center.x),snap(center.z),1./(size*spacing)};
    if (!p.ocean || !p.continents) {
        values.fill(0);
        return;
    }
    for (int j=0; j<size; ++j) for (int i=0; i<size; ++i) {
        Vec point{region.x+(i+.5-size*.5)*spacing,0.,region.y+(j+.5-size*.5)*spacing};
        auto s=sample(p,unit(chart.toWorld(point)));
        values[j*size+i]=uint8_t(255.*s.river+.5);
    }
}

Landscape buildLandscape(Planet p, Chart chart, Vec center, const ClearedPlants& cleared) {
    Landscape result{chart, center, {}, {}};
    Mesh& mesh = result.terrain;
    auto climate = sample(p, unit(chart.toWorld(center)));
    mesh.vertices.reserve(p.ocean && climate.moisture > .37 ? 1340000 : 480000);
    mesh.indices.reserve(p.ocean && climate.moisture > .37 ? 3130000 : 1570000);
    // Each task owns its rings, including its drainage and boundary halo.
    auto rings=[p,chart,center](double first,double last,unsigned count) {
        Mesh part;
        part.vertices.reserve(count);
        part.indices.reserve(count*5);
        groundRings(part,p,chart,center,first,last);
        return part;
    };
    auto distantRings=std::async(std::launch::async,rings,8.,64.,129000);
    auto middleRings=std::async(std::launch::async,rings,2.,4.,95000);
    result.rivers.build(p,chart,center);
    groundRings(mesh,p,chart,center,fineStep,1.);
    scatter(mesh, p, chart, center, 1.05, 35, 0, cleared);
    scatter(mesh, p, chart, center, scenery::boulderGrid, 171, scenery::boulderLayer, cleared);
    scatter(mesh, p, chart, center, 3.7, 108, 2, cleared, nullptr, &result.plants);
    if (p.ocean) {
        scatter(mesh, p, chart, center, 8.5, treeRange, 3, cleared, nullptr, &result.plants);
        scatter(mesh, p, chart, center, .66, grassRange, 4, cleared, nullptr, &result.plants);
    }
    for (auto* task : {&middleRings, &distantRings}) {
        auto part=task->get();
        uint32_t offset=uint32_t(mesh.vertices.size());
        mesh.vertices.insert(mesh.vertices.end(),part.vertices.begin(),part.vertices.end());
        for(auto i:part.indices) mesh.indices.push_back(offset+i);
    }
    return result;
}

// Chamfer the six faces with a narrow rounded edge so backlight catches the lip.
void addBlock(Mesh& m, const Chart& chart, const Block& b, bool ghost) {
    Vec pos = chart.toLocal(b.center);
    Vec a[] = {chart.axes.local(b.axes.x), chart.axes.local(b.axes.y), chart.axes.local(b.axes.z)};
    Vec r=b.halfExtents();
    const double extent[]={r.x,r.y,r.z};
    int finish=b.finish, slot=b.finish/2;
    if (slot>litTable && building(slot)) finish=12+2*(assets[slot].kind-3)+(finish&1);
    // Fired and split stone have a worn arris, while millwork and thin
    // sheet metal retain a tighter edge. Keep small pieces in proportion.
    constexpr double radii[]={.015,.018,.008,.013,.013,.007,
                             .011,.024,.018,.009,.009,.006,.009,.009,.012,.005};
    const auto material=unsigned(finish/2);
    const double radius=material<std::size(radii)?radii[material]:.013;
    double bevel=ghost ? 0. : std::min({radius*b.size,.34*r.x,.34*r.y,.34*r.z});
    Vec mat = {ghost ? 4. : 3., double(finish), b.size};
    for (int axis = 0; axis < 3; ++axis)
        for (int sign : {-1, 1}) {
            Vec n = a[axis] * sign, right = a[(axis + 1) % 3], up = a[(axis + 2) % 3] * sign;
            uint32_t start = uint32_t(m.vertices.size());
            const double h=extent[axis], w=extent[(axis+1)%3], l=extent[(axis+2)%3];
            for (double v : {-l, -l+bevel, l-bevel, l})
                for (double u : {-w, -w+bevel, w-bevel, w}) {
                    Vec core = n*(h-bevel) + right*std::clamp(u, -w+bevel, w-bevel)
                               + up*std::clamp(v, -l+bevel, l-bevel);
                    Vec normal = ghost ? n : unit(n * h + right * u + up * v - core);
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
