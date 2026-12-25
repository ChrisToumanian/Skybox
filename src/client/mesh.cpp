#include "plants.hpp"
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
    double wash, rock, height, heat, moisture;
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
    // passes prevents the result depending on row direction or worker order.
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
    return {chart.toLocal(n * (p.radius + s.height)), s.wash, s.rock, s.height, s.heat, s.moisture};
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
void scatter(Mesh& m, const Planet& p, const Chart& chart, Vec center, double grid, double range,
             int type) {
    scenery::scatterCells(
        p, unit(chart.toWorld(center)), grid, range, type,
        [&](Vec n, double d, double patch, double r, scenery::Random rng) {
            Vec pt = n * p.radius;
            auto s = sample(p, n);
            Vec at = chart.toLocal(n * (p.radius + s.height));
            // Feather the edge of the high-resolution detail band.
            double fade = 1. - smooth(range * .64, range, d);
            if (type == 3) {
                if (s.height < .66 || s.height > 110 || fade < .08 || s.heat < .16)
                    return;
                double h = (6.1 + 7 * r) * smooth(.0, .37, fade);
                auto before = m.vertices.size();
                double grove = noise(pt / 39, p.seed + 361);
                double season = noise(pt / 72, p.seed + 586);
                using plants::TreeForm;
                if (s.moisture <= .28 && s.heat > .43 && s.height > 3.1 && s.height < 85. &&
                    s.rock < .46 && patch + .49 * grove > .07 && r > .54 && d < 107.) {
                    if (d < 38.) {
                        auto straw = rng;
                        for (int k=0;k<5;k++) {
                            double bearing=k*2.4+patch;
                            Vec root=at+Vec{.35*cos(bearing),-.035,.35*sin(bearing)};
                            double size=(.31+.19*straw.get())*(1.-smooth(28.,38.,d));
                            plants::grass(m,root,size,straw.n,d,patch,s.moisture,false);
                        }
                    }
                    plants::joshua(m, at, h * .365 * (1. - smooth(89., 110., d)), rng.n, d);
                } else if (s.heat > .68 && s.height < 15 && s.moisture > .28 && patch > -.34) {
                    if (r > .38 || s.height < 2.7)
                        plants::tree(m, at, h * .67, rng.n, d, true);
                    else if (r > .085)
                        plants::broadleaf(m, at, h * .65, rng.n, d, TreeForm::Coastal, 0.);
                } else if (s.heat < .69 && s.moisture > .604 && patch > -.31) {
                    if (s.heat > .298 && (grove + patch * .4 > .17 || r < .18))
                        plants::broadleaf(m, at, h * 1.06, rng.n, d, TreeForm::Aspen, .39 + .38 * season);
                    else
                        plants::tree(m, at, h, rng.n, d, false);
                } else if (s.heat > .46 && s.heat < .705 && s.height > 3. && s.moisture > .435 &&
                           grove * .49 + patch * .51 + .38 * r > .271) {
                    plants::broadleaf(m, at, h * .84, rng.n, d, TreeForm::Oak, .65 + .61 * season);
                }
                if (m.vertices.size() != before && d < 31.)
                    contact(m, center, at, .46 + .081 * h, .366);
            } else if (type == 4) {
                if (fade < .04)
                    return;
                double field = .64 * patch + .36 * noise(pt / 4.7, p.seed + 126);
                if (s.height < -.75 && s.height > -20 && field > -.032 && rng.get() < .42)
                    plants::grass(m, at, (.21 + .58 * r) * fade, rng.n, d, field, s.moisture, true);
                if (s.heat > .4 && s.moisture < .28 && s.height > 2 && s.height < 95 &&
                    d < 40 && field > .10 && s.rock < .36 && r < .16) {
                    double h = (.215+.18*rng.get())*(1.-smooth(28.,40.,d));
                    plants::grass(m, at, h, rng.n, d, field, s.moisture, false);
                }
                if (s.height > 1.5 && s.height < 108 && s.heat > .18 && s.moisture > .37) {
                    double cover =
                        smooth(s.heat > .71 ? .332 : .371, .535, s.moisture) * smooth(1.5, 3.3, s.height);
                    double tuft = (.406 + .175 * r) * (.79 + .41 * smooth(-.52, .42, field));
                    if (rng.get() < cover && (field > -.43 || rng.get() < .58)) {
                        auto first = m.vertices.size();
                        plants::grass(m, at, tuft * fade, rng.n, d, field, s.moisture, false);
                        if (d < 35.) {
                            // Seat the wide bases along the local slope rather than leaving the
                            // downslope edge of the grass suspended in the air.
                            auto slope = [&](Vec axis) {
                                return std::clamp((sample(p, unit(pt + axis * .45)).height - s.height) /
                                                      .45,
                                                  -.57, .57);
                            };
                            double dx = slope(chart.axes.x), dz = slope(chart.axes.z);
                            for (size_t k = first; k < m.vertices.size(); ++k) {
                                auto& blade = m.vertices[k];
                                Vec delta = Vec(blade.pos) - at;
                                if (blade.material.x < 18 || blade.material.x >= plants::SedgeBlade)
                                    blade.pos.y +=
                                        float((dx * delta.x + dz * delta.z) * (1. - blade.uv.y));
                            }
                        }
                    }
                }
            } else if (type == 2) {
                if (p.ocean && (s.height < .55 || s.height > 94))
                    return;
                bool island = s.heat > .71 && s.moisture > .32 && s.height > 1.7 && s.height < 22;
                if (patch + .3 * s.wash < (island             ? -.19
                                           : s.moisture > .62 ? -.09
                                                              : .096) ||
                    s.rock > .48 || fade < .04)
                    return;
                double size = (.32 + .76 * r * r) * fade;
                if (d < 31.)
                    contact(m, center, at, .32 + .61 * size, .243);
                if (s.heat<.27)
                    plants::shrub(m,at,size*.83,rng.n,d,.72);
                else if (island && r < .82)
                    plants::shrub(m, at, size * 1.68, rng.n, d, .78);
                else
                    plants::shrub(m, at, size, rng.n, d, s.moisture);
            } else {
                double w = type == 0 ? .021 + .115 * r * r : scenery::boulderWidth(r);
                if (type == 1 && d < 31.)
                    contact(m, center, at, w * 1.46 + .14, .387);
                Frame axes = northFrame(n);
                auto point = [&](Vec v) { return at + chart.axes.local(axes.world(v)); };
                double mineral = std::max(s.moisture,1.-smooth(.15,.38,s.heat));
                scenery::stone({}, w * fade, rng, mineral, [&](Vec a, Vec b, Vec c, Vec mat) {
                    m.triangle(point(a), point(b), point(c), mat);
                });
                // Small chips accumulate around the parent stone. Sample
                // their own surface to keep them seated on the downhill side.
                if (type==1 && d<26. && w>.35) {
                    for (int j=0;j<8;++j) {
                        double angle=rng.get()*6.283185;
                        double extent=w*(.72+.87*rng.get());
                        Vec axis=unit(pt+(axes.x*cos(angle)+axes.z*sin(angle))*extent);
                        Vec base=chart.toLocal(surface(p,axis));
                        double size=(.024+.087*rng.get())*(1.-smooth(18.,26.,d));
                        scenery::stone({},size,rng,mineral,[&](Vec a,Vec b,Vec c,Vec mat) {
                            m.triangle(base+a,base+b,base+c,mat);
                        });
                    }
                }
            }
        });
}
// Break up sheer, distant walls with projecting buttresses. Their roots
// are actual mesh vertices and their bed heights follow the same strata as
// the wall. The close, traversable surface always uses the shared heightfield.
struct Spur {
    Point root;
    Vec normal;
    double width;
    uint32_t seed;
};
void buttress(Mesh& mesh,const Spur& spur) {
    auto& p=spur.root;
    scenery::Random rng{spur.seed};
    Vec up{0,1,0}, across=unit(cross(up,spur.normal)), out=cross(across,up);
    const double w=spur.width, h=w*(2.1+1.65*rng.get());
    // A wide foot narrows into a split shoulder with a tilted cap.
    double skew=(rng.get()-.5)*.51;
    auto vertex=[&](Vec v,Vec n) {
        mesh.vertices.push_back({p.pos+v,n,{-.07,p.wash,p.rock},{p.height+v.y,p.heat,p.moisture}});
    };
    auto facet=[&](Vec a,Vec b,Vec c) {
        auto index=uint32_t(mesh.vertices.size());
        auto normal=unit(cross(b-a,c-a));
        if(dot(normal,a)<0.)normal=normal * -1.;
        normal=unit(normal+spur.normal*.32);
        vertex(a,normal); vertex(b,normal); vertex(c,normal);
        mesh.indices.insert(mesh.indices.end(),{index,index+1,index+2});
    };
    Vec a{},b{},c{};
    Vec cap=up*(.34*h)+across*(skew*w)-out*(.84*w);
    Vec toe=out*(-.48*w)-up*h;
    uint32_t state=rng.n;
    for(int i=0;i<=6;++i) {
        if(i==6) rng.n=state;
        double phi=(i%6+.17)*1.04719755;
        Vec edge=(across*cos(phi)+out*(sin(phi)*.78))*(w*(.74+.32*rng.get()));
        Vec foot=edge*1.19-up*(h*(.56+.23*rng.get()))-out*(w*.46);
        Vec ledge=edge+up*(h*(.01+.09*rng.get()))-out*(w*.11);
        Vec lip=cap+edge*.85-up*(w*rng.get()*.18);
        if(i) {
            facet(a,foot,toe); facet(a,b,foot); facet(foot,b,ledge);
            facet(b,c,ledge); facet(ledge,c,lip); facet(lip,c,cap);
        }
        a=foot;b=ledge;c=lip;
    }
}
void groundRings(Mesh& mesh,const Planet& p,const Chart& chart,Vec center,double first,double last) {
    std::vector<Spur> spurs;
    // Each ring is twice as coarse as its predecessor. The fine outer edge
    // shares the coarse edge's linear interpolation, eliminating T-junction gaps.
    // Spend the extra samples on middle-distance ridges. The three
    // contact-shadow rings stay at their original resolution.
    constexpr int ridgeN = 80, side = ridgeN * 2 + 3;
    auto runoff = std::make_unique<Runoff[]>(side * side);
    int previousN = N;
    auto tile = std::make_unique<Point[]>(side * side);
    auto point = [&](int i, int j) -> Point& { return tile[(j + ridgeN + 1) * side + i + ridgeN + 1]; };
    double prevX = round(center.x/first)*first, prevZ = round(center.z/first)*first;
    for (double step = first; step <= last; step *= 2) {
        const int extent = step >= 4 && step <= 16 ? ridgeN : N;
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
                    v.pos = (point(i, j - 1).pos + point(i, j + 1).pos) * .5;
                if (std::abs(j) == extent && i % 2)
                    v.pos = (point(i - 1, j).pos + point(i + 1, j).pos) * .5;
                // The outer edge borrows the coarse mesh's height too, so
                // bedding meets across changes in resolution.
                if (std::abs(i) == extent && j % 2)
                    v.height = (point(i, j - 1).height + point(i, j + 1).height) * .5;
                if (std::abs(j) == extent && i % 2)
                    v.height = (point(i - 1, j).height + point(i + 1, j).height) * .5;
                // Use both pairs of diagonals for a filtered normal. This avoids
                // pinching at the crests of closely spaced sandstone shelves.
                Vec z = point(i, j + 1).pos - point(i, j - 1).pos,
                    x = point(i + 1, j).pos - point(i - 1, j).pos;
                Vec along = point(i + 1, j + 1).pos - point(i - 1, j - 1).pos;
                Vec across = point(i + 1, j - 1).pos - point(i - 1, j + 1).pos;
                Vec n = unit(cross(z * 2 + along - across, x * 2 + along + across));
                mesh.vertices.push_back({v.pos, n, {0, v.wash, v.rock}, {v.height, v.heat, v.moisture}});
                if (weathered && step>=1. && step<=8. && n.y<.58 && n.y>.04 &&
                    v.height>17. && (v.heat<.35 || (v.rock>.24 && v.moisture<.47))) {
                    double d=(v.pos-center).length();
                    double weight=smooth(18.,49.,d)*(1.-smooth(310.,510.,d));
                    uint32_t id=hash32(uint32_t(int(round(v.pos.x)))*0x9e3779b1u+
                                       uint32_t(int(round(v.pos.z)))*0x7f4a7c15u+p.seed);
                    if (weight>.04 && id%100<41 && !hole(i,j,0)) {
                        double width=std::min(4.8,step*(.67+.84*((id>>9)%1024)/1024.));
                        spurs.push_back({v,n,width*weight,id});
                    }
                }
                if (weathered) {
                    auto& c = runoff[(j+extent)*size+i+extent];
                    double border = std::min(extent-std::max(abs(i),abs(j)),
                        std::max(abs(i-dx),abs(j-dz))-previousN/2);
                    double fade = smooth(0.,5.,border);
                    double cut = smooth(3.7,15.,c.water)*smooth(.025,.26,c.grade);
                    double scree = smooth(.08,1.4,c.debris)*(1.-smooth(.42,1.14,c.grade));
                    mesh.vertices.back().paint = uint32_t(255*cut*fade) | (uint32_t(255*scree*fade)<<8);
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
    for (const auto& spur:spurs) buttress(mesh,spur);
}
} // namespace

Landscape buildLandscape(Planet p, Chart chart, Vec center) {
    Landscape result{chart, center, {}};
    Mesh& mesh = result.terrain;
    auto climate = sample(p, unit(chart.toWorld(center)));
    mesh.vertices.reserve(p.ocean && climate.moisture > .37 ? 1260000 : 390000);
    mesh.indices.reserve(p.ocean && climate.moisture > .37 ? 2730000 : 1050000);
    // Split the long-range rings from the near terrain and vegetation.
    // Both jobs use immutable planet data. Only the renderer uploads them.
    auto distantRings=std::async(std::launch::async,[p,chart,center] {
        Mesh distant;
        distant.vertices.reserve(140000);
        distant.indices.reserve(650000);
        groundRings(distant,p,chart,center,2.,64.);
        return distant;
    });
    groundRings(mesh,p,chart,center,fineStep,1.);
    scatter(mesh, p, chart, center, 1.05, 35, 0);
    scatter(mesh, p, chart, center, scenery::boulderGrid, 171, scenery::boulderLayer);
    scatter(mesh, p, chart, center, 3.7, 108, 2);
    if (p.ocean) {
        scatter(mesh, p, chart, center, 8.5, 166, 3);
        scatter(mesh, p, chart, center, .66, 56, 4);
    }
    auto distant=distantRings.get();
    uint32_t offset=uint32_t(mesh.vertices.size());
    mesh.vertices.insert(mesh.vertices.end(),distant.vertices.begin(),distant.vertices.end());
    for(auto i:distant.indices) mesh.indices.push_back(offset+i);
    return result;
}

// Chamfer the six faces with a narrow rounded edge so backlight catches the lip.
void addBlock(Mesh& m, const Chart& chart, const Block& b, bool ghost) {
    Vec pos = chart.toLocal(b.center);
    Vec a[] = {chart.axes.local(b.axes.x), chart.axes.local(b.axes.y), chart.axes.local(b.axes.z)};
    double h = b.size * .5, k = h * (ghost ? 1 : .974);
    Vec mat = {ghost ? 4. : 3., double(b.finish), b.size};
    for (int axis = 0; axis < 3; ++axis)
        for (int sign : {-1, 1}) {
            Vec n = a[axis] * sign, right = a[(axis + 1) % 3], up = a[(axis + 2) % 3] * sign;
            uint32_t start = uint32_t(m.vertices.size());
            for (double v : {-h, -k, k, h})
                for (double u : {-h, -k, k, h}) {
                    Vec core = n * k + right * std::clamp(u, -k, k) + up * std::clamp(v, -k, k);
                    Vec normal = ghost ? n : unit(n * h + right * u + up * v - core);
                    Vec pt = pos + core + normal * (h - k);
                    m.vertices.push_back({pt, normal, mat, {u / h, v / h, 0}});
                }
            for (int i = 0; i < 3; ++i)
                for (int j = 0; j < 3; ++j) {
                    uint32_t t = start + i * 4 + j;
                    m.indices.insert(m.indices.end(), {t, t + 1, t + 4, t + 1, t + 5, t + 4});
                }
        }
}
} // namespace skybox
