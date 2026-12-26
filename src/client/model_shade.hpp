#pragma once
#include "mesh.hpp"

namespace skybox {
// An object-space estimate of how much of the hemisphere is hidden by
// nearby parts of this *same* model. Bake once per incoming mesh before
// instancing. No new texture, attribute, GPU pass or asset format.
// material.z is otherwise unused on joinery, stone, timber and furnishings.
// Animated doors and glazing do not contribute to the occupancy field.
inline void shadeModel(Mesh& mesh) {
    if (mesh.indices.size()<12 || mesh.vertices.empty()) return;
    constexpr int side=40;
    Vec scale{};
    for (const auto& v:mesh.vertices) {
        scale.x=std::max(scale.x,fabs(double(v.pos.x)));
        scale.y=std::max(scale.y,fabs(double(v.pos.y)));
        scale.z=std::max(scale.z,fabs(double(v.pos.z)));
    }
    const double span=std::max({scale.x,scale.y,scale.z});
    if (span<.003) return;
    const double resolution=(side-2)*.5/span;
    auto voxel=[&](Vec p){ return p*resolution+Vec{side*.5,side*.5,side*.5}; };
    auto solid=[](const Vertex& v) {
        return v.material.x>4.7f || (v.material.y>.5f && v.uv.z<2.505f);
    };
    std::array<unsigned char,side*side*side> grid{};
    auto index=[&](Vec p) {return (int(p.x)*side+int(p.y))*side+int(p.z);};
    // Sample the two short edges. Bound work even on downloaded models
    // made entirely of long, overlapping triangles.
    int budget=160000;
    for (size_t i=0;i<mesh.indices.size();i+=3) {
        const auto& first=mesh.vertices[mesh.indices[i]];
        if (!solid(first)) continue;
        Vec a=voxel(first.pos), b=voxel(mesh.vertices[mesh.indices[i+1]].pos);
        Vec c=voxel(mesh.vertices[mesh.indices[i+2]].pos);
        if ((a-b).length2()>(c-b).length2()) std::swap(a,c);
        if ((a-c).length2()>(b-c).length2()) std::swap(a,b);
        const int rows=1+int((b-a).length());
        for (int j=0;j<=rows;++j) {
            const Vec start=a+(b-a)*(double(j)/rows);
            const Vec edge=(c-a)*(1.-double(j)/rows);
            const int columns=1+int(edge.length());
            budget-=columns+1;
            if (budget<0) return;
            const Vec stride=edge/double(columns);
            for (int k=0;k<=columns;++k) grid[index(start+stride*k)]=1;
        }
    }
    auto occupied=[&](Vec q) {
        return q.x>=0 && q.x<side && q.y>=0 && q.y<side && q.z>=0 && q.z<side && grid[index(q)]!=0;
    };
    for (auto& v:mesh.vertices) {
        if (!solid(v)) continue;
        const Vec p=voxel(v.pos), n=unit(v.normal);
        const Vec u=unit(cross(n,fabs(n.y)>.85 ? Vec{1,0,0} : Vec{0,1,0}));
        const Vec w=cross(n,u);
        double blocked=0.;
        for (int k=-1;k<=1;++k) for(int j=-1;j<=1;++j) {
            const Vec ray=n*1.43+(u*k+w*j)*1.62;
            // The first shell clears the surface voxel, avoiding self shade.
            if (occupied(p+ray)) blocked+=1.;
            else if (occupied(p+ray*1.68)) blocked+=.70;
            else if (occupied(p+ray*2.6)) blocked+=.34;
        }
        v.material.z=float(.44*blocked/9.);
    }
}
} // namespace skybox
