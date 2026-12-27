#pragma once
#include "mesh.hpp"

namespace skybox {
// Ease the sharp cut edges left on individual parts by older pack exporters.
// Only closed, independent rectangular solids in Mesh._prism order qualify.
// The three copies of each corner become the ends of three rolled edges.
// Reusing those vertices keeps the original face normals, hinge IDs, cap
// distances and vertex budget. Do this once on import, never per instance.
inline int easeJoinery(Mesh& mesh) {
    auto& v=mesh.vertices;
    auto& indices=mesh.indices;
    const auto count=indices.size();
    if (count<36) return 0;
    std::vector<unsigned> refs(v.size());
    for (auto i:indices) ++refs[i];
    constexpr int corners[][4]={{0,2,3,1},{4,5,7,6},{0,4,6,2},{1,3,7,5},{0,1,5,4},{2,6,7,3}};
    constexpr int offsets[]={0,1,2,5};
    int finished=0;
    // Avoid multiplying the cost of repeating detailing on large assemblies.
    const auto limit=count+std::min<size_t>(96*48,384+count/2);
    for(size_t base=0;base+36<=count && indices.size()+96<=limit;base+=3) {
        const auto* ix=indices.data()+base;
        const auto& first=v[*ix];
        int part=int(first.material.y);
        if (part==0 || part==26 || part>=46 || refs[*ix]!=2) continue;
        Vec lo=v[ix[0]].pos;
        Vec delta[]={Vec(v[ix[5]].pos)-lo,Vec(v[ix[1]].pos)-lo,Vec(v[ix[6]].pos)-lo};
        const double small=std::min({delta[0].length(),delta[1].length(),delta[2].length()});
        if(small<.011) continue;
        Vec dir[]={unit(delta[0]),unit(delta[1]),unit(delta[2])};
        if (dot(cross(dir[0],dir[1]),dir[2])<.99999) continue;
        uint32_t face[3][8]{};
        Vec p[8];
        for(int c=0;c<8;++c) p[c]=lo+delta[0]*(c&1)+delta[1]*((c>>1)&1)+delta[2]*((c>>2)&1);
        bool valid=true;
        for(int f=0;f<6 && valid;++f) {
            auto q=ix+6*f;
            if(q[0]!=q[3] || q[2]!=q[4]) { valid=false; break; }
            int axis=(f/2+2)%3;
            for(int j=0;j<4;++j) {
                auto id=q[offsets[j]];
                const Vertex& a=v[id];
                const int c=corners[f][j];
                if(refs[id]!=(j%2?1u:2u) || a.material.y!=first.material.y || a.uv.z!=first.uv.z ||
                   (Vec(a.pos)-p[c]).length2()>1e-11 ||
                   dot(unit(a.normal),dir[axis])*(f%2?1.:-1.)<.999) { valid=false; break; }
                face[axis][c]=id;
            }
        }
        if(!valid) continue;
        const double width=std::min(.166*small,part==7 || part==11 || part==45 ? .0055 :
                                             part==2 || part==3 || part==41 ? .014 : .008);
        auto tri=[&](uint32_t a,uint32_t b,uint32_t c) {
            Vec n=cross(Vec(v[b].pos)-v[a].pos,Vec(v[c].pos)-v[a].pos);
            if (dot(n,v[a].normal)<0.) std::swap(b,c);
            indices.insert(indices.end(),{a,b,c});
        };
        for(int c=0;c<8;++c) {
            Vec inset{};
            for(int i=0;i<3;++i) inset=inset+dir[i]*((c&(1<<i))?-width:width);
            for(int i=0;i<3;++i) {
                auto& out=v[face[i][c]];
                out.pos=p[c]+inset+dir[i]*((c&(1<<i))?width:-width);
            }
            tri(face[0][c],face[1][c],face[2][c]);
        }
        for(int i=0;i<3;++i) for(int c=0;c<8;++c) if(!(c&(1<<i))) {
            auto a=face[(i+1)%3], b=face[(i+2)%3];
            const int e=c|(1<<i);
            tri(a[c],b[c],b[e]);
            tri(a[c],b[e],a[e]);
        }
        ++finished;
        base+=33;
    }
    return finished;
}
}
