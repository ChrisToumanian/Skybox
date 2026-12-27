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
    const double nod=sin(phase+2.), paddle=cos(phase*.78), scull=sin(phase*.78);
    const double breathe=sin(idle*(ray?2.6:3.9/std::sqrt(length)));
    // Reef fish steer more with their pectorals, while the open-water
    // species transfer power through the narrow base of the caudal fin.
    const bool reef=kind>=17 && kind<=19;
    const double reach=length*(reef?.026:.014)*(1.08-.36*effort);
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
            // Flexible wing tips lag the leading edge. Shorten the
            // projected span as they rise to conserve the disc's breadth.
            const double angle=phase-2.25*body-.94*fin;
            const double flap=sin(angle), lift=.127*effort*flap;
            p.y+=length*fin*lift;
            p.x*=1.-3.4*fin*lift*lift;
            p.x+=.038*length*tail*sin(wave)*effort;
            p.y+=.019*length*tail*sin(wave-.89);
            n.x-=std::copysign(1.,p.x)*fin*(.44*flap-.271*fin*cos(angle))*effort*n.y;
            n.z-=.30*fin*cos(angle)*effort*n.y;
        } else {
            const double phaseY=sin(wave), phaseX=cos(wave);
            const double amplitude=.029*body+(reef?.056:.085)*tail;
            const double sweep=effort*amplitude*phaseY;
            p.x+=length*(effort*.015*head*nod+sweep);
            p.z+=length*tail*2.30*sweep*sweep;
            n.z-=n.x*effort*(5.*amplitude*phaseX-(.029+(reef?.16:.238)*tail)*phaseY);
            if (lod<2) {
                const double outward=v.p.x<0.?-1.:1.;
                if (fin>0.) {
                    // A cupped recovery stroke followed by a straight
                    // power stroke. The joint stays welded to the flank.
                    const double curl=scull+.47*fin*paddle;
                    p.x+=outward*reach*fin*curl;
                    p.y+=reach*fin*(paddle-.23*fin*scull);
                    p.z+=reach*fin*(.83*curl-.42*paddle);
                    n.z+=outward*n.x*.18*curl*fin;
                } else if (v.v<.69) {
                    // Expand the operculum between mouthfuls of water.
                    const double gill=smooth(.175,.257,v.u)*(1.-smooth(.26,.347,v.u));
                    p.x+=outward*length*.0043*gill*n.x*n.x*(1.+breathe);
                } else if (v.u<.70) {
                    const double rim=v.v>.85 ? (v.v-.872)/.103 : (v.v-.72)/.114;
                    p.x-=length*.012*rim*rim*effort*phaseX;
                    n.z-=n.x*.057*effort*rim*phaseY;
                }
            }
        }
        *out++={center+rotate(p)*size,rotate(n),pigment,{v.u,v.v,-30.-index}};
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
