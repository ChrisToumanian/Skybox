#pragma once
#include "mesh.hpp"
#include <numeric>
#include <tuple>

namespace skybox {
// Reconnect shallow facets split by UV seams at export. Keep the actual
// indices split (decals, protected end caps and hinges rely on them).
// Never smooth around a hard crease or across two material boundaries.
inline void blendModelSeams(Mesh& mesh) {
    std::vector<uint32_t> order(mesh.vertices.size());
    std::iota(order.begin(),order.end(),0u);
    auto key=[&](uint32_t i) {
        const auto& v=mesh.vertices[i];
        // Car doors, the steering wheel and axles carry a transform tag.
        const float moving=std::abs(v.uv.x)>=20.f ? v.uv.x : 0.f;
        return std::tuple{v.pos.x,v.pos.y,v.pos.z,v.material.y,v.uv.z,moving};
    };
    std::sort(order.begin(),order.end(),[&](auto a,auto b) {return key(a)<key(b);});
    for (size_t begin=0,end;begin<order.size();begin=end) {
        end=begin+1;
        while (end<order.size() && key(order[begin])==key(order[end])) ++end;
        // Avoid quadratic work on an untrusted mesh with coincident vertices.
        if (end-begin<2 || end-begin>16) continue;
        Vec normals[16];
        for (size_t i=begin;i<end;++i) normals[i-begin]=unit(mesh.vertices[order[i]].normal);
        for (size_t i=begin;i<end;++i) {
            const Vec normal=normals[i-begin];
            Vec sum{};
            for (size_t j=begin;j<end;++j) {
                const auto next=normals[j-begin];
                double alignment=dot(normal,next);
                sum=sum+next*smooth(.81,.935,alignment);
            }
            mesh.vertices[order[i]].normal=unit(sum);
        }
    }
}

// An object-space estimate of how much of the hemisphere is hidden by
// nearby parts of this *same* model. Bake once per incoming mesh before
// instancing. No new texture, attribute, GPU pass or asset format.
// material.z is otherwise unused on joinery, stone, timber and furnishings.
// Animated doors and glazing do not contribute to the occupancy field.
inline void shadeModel(Mesh& mesh) {
    if (mesh.indices.size()<12 || mesh.vertices.empty()) return;
    constexpr int side=48;
    Vec low=mesh.vertices.front().pos,high=low;
    for (const auto& v:mesh.vertices) {
        Vec p=v.pos;
        low={std::min(low.x,p.x),std::min(low.y,p.y),std::min(low.z,p.z)};
        high={std::max(high.x,p.x),std::max(high.y,p.y),std::max(high.z,p.z)};
    }
    Vec size=high-low;
    const double span=std::max({size.x,size.y,size.z});
    if (span<.003) return;
    const double resolution=(side-3)/span;
    auto voxel=[&](Vec p){ return (p-low)*resolution+Vec{1.5,1.5,1.5}; };
    auto solid=[](const Vertex& v) {
        return v.material.x>4.7f || (v.material.y>.5f && v.uv.z<2.505f);
    };
    std::array<unsigned char,side*side*side> grid{};
    auto index=[&](Vec p) {return (int(p.x)*side+int(p.y))*side+int(p.z);};
    // Sample the two short edges. Bound work even on downloaded models
    // made entirely of long, overlapping triangles.
    int budget=320000;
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
    // A binary hit on a thin rail can darken one corner of a whole panel.
    // Interpolate cell centres instead so closely spaced vertices agree.
    auto occupied=[&](Vec q) -> double {
        q=q-Vec{.5,.5,.5};
        if (q.x<0 || q.x>=side-1 || q.y<0 || q.y>=side-1 || q.z<0 || q.z>=side-1)
            return 0.;
        auto at=&grid[index(q)];
        double x=q.x-int(q.x), y=q.y-int(q.y), z=q.z-int(q.z);
        auto plane=[=](int i) {
            return mix(mix(at[i],at[i+1],z),mix(at[i+side],at[i+side+1],z),y);
        };
        return mix(plane(0),plane(side*side),x);
    };
    for (auto& v:mesh.vertices) {
        if (!solid(v)) continue;
        const Vec p=voxel(v.pos), n=unit(v.normal);
        const Vec u=unit(cross(n,fabs(n.y)>.85 ? Vec{1,0,0} : Vec{0,1,0}));
        const Vec w=cross(n,u);
        double blocked=0.;
        for (int k=-1;k<=1;++k) for(int j=-1;j<=1;++j) {
            const Vec ray=n*1.68+(u*k+w*j)*1.59;
            // Composite increasing radii front-to-back, never counting
            // the same occluder as three independent layers.
            double nearHit=occupied(p+ray);
            double middle=occupied(p+ray*1.65);
            double farHit=occupied(p+ray*2.68);
            blocked+=nearHit+(1.-nearHit)*(.76*middle+(1.-middle)*.39*farHit);
        }
        v.material.z=float(std::min(.44,.53*blocked/9.));
    }
}
} // namespace skybox
