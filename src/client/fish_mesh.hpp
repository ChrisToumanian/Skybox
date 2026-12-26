#pragma once
#include "mammal_mesh.hpp"
#include "fish.hpp"

namespace skybox {
inline void drawFish(Mesh& mesh,int kind,Vec center,Vec forward,Vec up,Vec coat,
                     double speed,double idle,double size,double distance) {
    using namespace aquatic;
    if (!fish(kind)) return;
    const int index=kind-first;
    const auto model=models[index];
    const double length=model.length;
    // Select resolution in body lengths. A school ten metres from the
    // viewer costs much less to animate than the same fish at arm's reach.
    const double apparent=distance/(length*size);
    const int lod=apparent>32. ? 2 : apparent>11. ? 1 : 0;
    static std::array<std::array<std::unique_ptr<wildlifeArt::Skin>,3>,count> skins;
    auto& art=skins[index][lod];
    if (!art) art=std::make_unique<wildlifeArt::Skin>(model.name,lod);
    const bool ray=kind==22;
    const Vec right=unit(cross(forward,up));
    auto rotate=[&](Vec p){return right*p.x+up*p.y+forward*p.z;};
    // Small swimmers beat faster. Keep phase continuous across successive
    // network segments, using speed only to change the stroke amplitude.
    const double phase=idle*(ray?3.85:6.1/std::sqrt(length));
    const double effort=.49+.49*smooth(.0,1.12,speed)+.35*smooth(1.2,3.2,speed);
    const double nod=sin(phase+2.), paddle=cos(phase*.78);
    const Float3 pigment{5.+std::min(.999,coat.x),coat.y,coat.z};
    auto base=uint32_t(mesh.vertices.size());
    mesh.vertices.resize(base+art->points.size());
    auto* out=mesh.vertices.data()+base;
    for (const auto& v:art->points) {
        // Same compact OWM layout as the mammal meshes. These four artist
        // weights instead control the nose, wave phase, fins and tail.
        double head=v.leg/255., body=v.front/255., fin=v.head/255., tail=v.tail/255.;
        Vec p=v.p,n=v.n;
        double wave=phase-5.*body;
        if (ray) {
            double flap=sin(phase-3.*body);
            p.y+=.105*length*fin*flap*effort;
            p.x+=.05*length*tail*sin(wave)*effort;
            n.x-=std::copysign(.38*fin,p.x)*flap*effort*n.y;
        } else {
            double amplitude=.027*body+.098*tail;
            p.x+=length*effort*(.016*head*nod+amplitude*sin(wave));
            p.y+=length*fin*.021*paddle;
            n.z-=n.x*effort*(5.*amplitude*cos(wave)-(.027+.23*tail)*sin(wave));
        }
        *out++={center+rotate(p)*size,rotate(n),pigment,{v.u,v.v,-20.-index}};
    }
    auto offset=mesh.indices.size();
    mesh.indices.resize(offset+art->triangles.size());
    for(size_t i=0;i<art->triangles.size();i+=3) {
        mesh.indices[offset+i]=base+art->triangles[i];
        mesh.indices[offset+i+1]=base+art->triangles[i+2];
        mesh.indices[offset+i+2]=base+art->triangles[i+1];
    }
}
} // namespace skybox
