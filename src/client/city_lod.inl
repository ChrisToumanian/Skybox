// Private helpers for Furniture::load. No GL calls, draw-time decimation,
// asset-name lookups or additional network data.
namespace lod {
constexpr double circle = 6.283185307179586;

// Keep the bark and scaffold geometry. Each solid crown has a single
// shader variation seed. Fit two staggered rings to its bounds and the
// support points of each bough, retaining the hand-authored normals and
// skylight exposure. Individual leaf sprays are subpixel at this range.
Mesh parkTree(const Mesh& source) {
    struct Crown {
        std::array<const Vertex*,14> tip{};
        std::array<Vec,14> dir{};
        Vec lo{6,6,6}, hi{-6,-6,-6};
        explicit Crown(double seed) {
            for (int k=0;k<12;++k) {
                double a=circle*(seed+(k+(k<6 ? 0. : .5))/6.);
                double r=k<6 ? .99 : .79;
                dir[k]={r*cos(a),k<6 ? -.23 : .68,r*sin(a)};
            }
            dir[12]={0,1,0};
            dir[13]={0,-1,0};
        }
        void add(const Vertex& point) {
            Vec p=point.pos;
            lo={std::min(lo.x,p.x),std::min(lo.y,p.y),std::min(lo.z,p.z)};
            hi={std::max(hi.x,p.x),std::max(hi.y,p.y),std::max(hi.z,p.z)};
            for (size_t k=0;k<tip.size();++k)
                if (!tip[k] || dot(dir[k],p)>dot(dir[k],tip[k]->pos)) tip[k]=&point;
        }
        void emit(Mesh& mesh) const {
            uint32_t base=uint32_t(mesh.vertices.size());
            Vec center=(hi+lo)*.5, radius=(hi-lo)*.5;
            for (size_t k=0;k<tip.size();++k) {
                auto vertex=*tip[k];
                Vec d=dir[k];
                Vec p=center+Vec{radius.x*d.x,radius.y*d.y,radius.z*d.z};
                // Keep the uneven outline but avoid duplicate support
                // vertices and steep triangular peaks against the sky.
                vertex.pos=p*.68+Vec(vertex.pos)*.32;
                vertex.normal=unit(Vec(vertex.normal)*.72+d*.28);
                mesh.vertices.push_back(vertex);
            }
            for (uint32_t k=0;k<6;++k) {
                uint32_t a=base+k, b=base+(k+1)%6;
                mesh.indices.insert(mesh.indices.end(),{base+13,a,b, a,a+6,b,
                    a+6,b+6,b, base+12,b+6,a+6});
            }
        }
    };
    Mesh result;
    std::unordered_map<uint32_t,uint32_t> stem;
    std::unordered_map<float,Crown> crowns;
    const auto& v=source.vertices;
    for (size_t i=0; i<source.indices.size(); i+=3) {
        const Vertex& first=v[source.indices[i]];
        if (first.material.y==57) {
            for (int j=0; j<3; ++j) {
                auto id=source.indices[i+j];
                auto added=stem.emplace(id,uint32_t(result.vertices.size()));
                if (added.second) result.vertices.push_back(v[id]);
                result.indices.push_back(added.first->second);
            }
            continue;
        }
        if (first.material.y<53 || first.material.y>56) return {};
        if (first.uv.x<0) continue;
        auto& crown=crowns.try_emplace(first.uv.y,first.uv.y).first->second;
        if (crowns.size()>64) return {};
        for (int j=0; j<3; ++j) {
            const auto& point=v[source.indices[i+j]];
            if (point.uv.y!=first.uv.y) return {};
            crown.add(point);
        }
    }
    if (crowns.empty()) return {};
    for (const auto& entry : crowns) entry.second.emit(result);
    return result;
}

// Rolling tags store the tyre radius and the longitudinal axle station.
// Use those along with the actual inner/outer sidewall and rim positions.
// Ordinary clustering would collapse small tyres into the wheel arches.
struct Wheel {
    double inside=6., outside=0., radius=0., z=0., rim=0.;
    int sign=1;
    void add(const Vertex& v, double height) {
        radius=-20.-v.uv.x;
        z=v.uv.y;
        sign=v.pos.x<0 ? -1 : 1;
        inside=std::min(inside,fabs(double(v.pos.x)));
        outside=std::max(outside,fabs(double(v.pos.x)));
        if (v.material.y==62)
            rim=std::max(rim,std::hypot(v.pos.y+height-radius,v.pos.z-z));
    }
    void emit(Mesh& mesh, double height) const {
        constexpr uint32_t n=10;
        auto ring=[&](double x,double r,double part,bool radial) {
            auto first=uint32_t(mesh.vertices.size());
            for (uint32_t j=0;j<n;++j) {
                double a=circle*j/n, c=cos(a), s=sign*sin(a);
                Vec normal=radial ? Vec{0,c,s} : Vec{double(sign),0,0};
                mesh.vertices.push_back({{sign*x,radius-height+r*c,z+r*s},normal,
                                         {4.6,part,0},{-20.-radius,z,0}});
            }
            return first;
        };
        auto band=[&](uint32_t a,uint32_t b) {
            for (uint32_t i=0;i<n;++i) {
                uint32_t j=(i+1)%n;
                mesh.indices.insert(mesh.indices.end(),{a+i,a+j,b+i,b+i,a+j,b+j});
            }
        };
        const double hub=std::clamp(rim,.44*radius,.73*radius);
        band(ring(inside,radius,7,true),ring(outside,radius,7,true));
        band(ring(outside,radius,7,false),ring(outside,hub,7,false));
        uint32_t face=ring(outside,hub,62,false);
        for (uint32_t i=2;i<n;++i) mesh.indices.insert(mesh.indices.end(),{face,face+i-1,face+i});
    }
};

struct Cell {
    Vec pos{},normal{};
    double weight=0.;
};

// Quantize positions in object space, sharing the geometry across material
// seams. Keep a finer lattice for thin luminous strips and separate them
// from the sheet metal. Large panels outweigh the small trim on top.
Mesh cluster(const Mesh& src, const std::vector<double>& weights, double step) {
    std::vector<Cell> cells;
    std::unordered_map<uint64_t,uint32_t> index;
    std::vector<uint32_t> merged(src.vertices.size(),UINT32_MAX);
    for (size_t i=0;i<src.vertices.size();++i) {
        if (!weights[i]) continue;
        const auto& v=src.vertices[i];
        const Vec p=v.pos;
        int part=int(v.material.y);
        bool lamp=part==58 || part==59;
        auto bin=[](double x,double pitch){return uint64_t(1024+int(floor(x/pitch)));};
        uint64_t key=(bin(p.x,lamp ? .145 : step)<<24) |
                     (bin(p.y,lamp ? .024 : step*.62)<<12) |
                      bin(p.z,lamp ? .14 : step*1.18);
        if (lamp) key|=uint64_t(part)<<36;
        auto item=index.emplace(key,uint32_t(cells.size()));
        if (item.second) cells.emplace_back();
        merged[i]=item.first->second;
        auto& c=cells[merged[i]];
        c.pos=c.pos+p*weights[i];
        c.normal=c.normal+Vec(v.normal)*weights[i];
        c.weight+=weights[i];
    }
    for (auto& c:cells) {
        c.pos=c.pos/c.weight;
        c.normal=unit(c.normal);
    }
    struct Face {
        std::array<uint32_t,3> ids;
        double area=0.;
    };
    std::unordered_map<uint64_t,Face> faces;
    for (size_t i=0;i<src.indices.size();i+=3) {
        auto a=src.indices[i], b=src.indices[i+1], c=src.indices[i+2];
        std::array<uint32_t,3> shape{merged[a],merged[b],merged[c]};
        std::sort(shape.begin(),shape.end());
        if (shape[2]==UINT32_MAX || shape[0]==shape[1] || shape[1]==shape[2]) continue;
        uint64_t key=(uint64_t(shape[0])<<32)|(uint64_t(shape[1])<<16)|shape[2];
        Vec origin=src.vertices[a].pos;
        double area=cross(Vec(src.vertices[b].pos)-origin,Vec(src.vertices[c].pos)-origin).length2();
        Face& kept=faces[key];
        if (area>kept.area) kept={{a,b,c},area};
    }
    Mesh result;
    std::unordered_map<uint32_t,uint32_t> corners;
    for (const auto& item:faces) {
        const auto& f=item.second;
        if (!f.area) continue;
        const auto& paint=src.vertices[f.ids[0]].material;
        for (uint32_t id:f.ids) {
            uint32_t key=merged[id]*256+uint32_t(paint.y);
            auto entry=corners.emplace(key,uint32_t(result.vertices.size()));
            if (entry.second) {
                auto v=src.vertices[id];
                const auto& cell=cells[merged[id]];
                v.pos=cell.pos;
                if (cell.normal.length2()>.9) v.normal=cell.normal;
                v.material=paint;
                result.vertices.push_back(v);
            }
            result.indices.push_back(entry.first->second);
        }
    }
    return result;
}

Mesh car(const Mesh& source, double height) {
    std::array<Wheel,4> wheels;
    std::vector<double> weights(source.vertices.size());
    for (size_t i=0;i<source.indices.size();i+=3) {
        auto a=source.indices[i], b=source.indices[i+1], c=source.indices[i+2];
        Vec p=source.vertices[a].pos;
        double area=cross(Vec(source.vertices[b].pos)-p,Vec(source.vertices[c].pos)-p).length();
        for (auto id:{a,b,c}) {
            const auto& v=source.vertices[id];
            if (v.uv.x < -20.05 && v.uv.x > -22. && fabs(v.uv.y)<6.)
                wheels[(v.uv.y>0 ? 2 : 0)+(v.pos.x>0 ? 1 : 0)].add(v,height);
            else weights[id]+=area;
        }
    }
    Mesh reduced;
    for (double pitch : {.23,.31,.4,.5}) {
        reduced=cluster(source,weights,pitch);
        if (reduced.indices.size()<=400*3) break;
    }
    for (const auto& wheel:wheels) if (wheel.radius>0.) wheel.emit(reduced,height);
    return reduced;
}
} // namespace lod

Mesh cityLod(const Mesh& mesh, const Asset& asset) {
    if (mesh.indices.size()<=3*500) return mesh;
    auto reduced=asset.kind==22 ? lod::parkTree(mesh) : lod::car(mesh,asset.half.y);
    if (reduced.indices.size()<3*48 || reduced.indices.size()>=mesh.indices.size()) return mesh;
    return reduced;
}
