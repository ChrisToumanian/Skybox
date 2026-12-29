#pragma once
#include "mesh.hpp"
#include <array>
#include <cmath>

namespace skybox {
namespace critter {
// Local +Z points toward the nose. Share the section table between animals
// and generate one vertex at each pole, avoiding pinched, zero-area triangles.
inline const auto circle = [] {
    std::array<Vec,48> ring;
    for (int i=0; i<48; ++i) {
        double a=i*6.283185307179586/48.;
        ring[i]={cos(a),sin(a),0.};
    }
    return ring;
}();
struct Sample {
    Vec point, color;
    double material=1.;
};
inline Vec dye(Vec a,Vec b,double t) { return a+(b-a)*t; }

// Independent dorsal and ventral landmarks let the same skin turn from
// the back into the neck, skull and jaw, without a separate head sphere.
struct Profile {
    double backZ,backY,bellyZ,bellyY,width;
    Vec at(double x,double y) const {
        return {width*x,mix(bellyY,backY,.5+.5*y),mix(bellyZ,backZ,.5+.5*y)};
    }
};
struct Joint {
    Vec p;
    double width,depth,shade=1.;
};

struct Sculpt {
    Mesh& mesh;
    Vec origin,right,up,forward;
    double size;
    Vec world(Vec p) const { return right*p.x+up*p.y+forward*p.z; }

    template<class Shape>
    void loft(int sides,int rings,Shape shape,double circumference=0.,double length=0.) const {
        const auto start=uint32_t(mesh.vertices.size());
        // For fur, scales and plumage, put the UV seam underneath. Duplicate
        // the last vertex with the first normal, never the wrapping UV.
        const bool skin=circumference>0.;
        const int pitch=sides+int(skin);
        const auto last=start+1+pitch*rings;
        mesh.vertices.resize(last+1);
        auto* out=mesh.vertices.data()+start;
        for (int j=0; j<=rings+1; ++j) {
            const bool pole=j==0 || j==rings+1;
            for (int i=0; i<(pole?1:pitch); ++i) {
                auto a=circle[(i*48/sides+(skin?36:0))%48];
                auto sample=shape(j,a.x,a.y);
                auto p=sample.point, c=sample.color;
                Vec uv=skin ? Vec{(pole?.5:double(i)/sides)*circumference,length*j/(rings+1.),sample.material}
                            : Vec{p.x+p.z*.48,p.y*.43+p.z*.24,sample.material};
                *out++={p,{}, {5.+std::clamp(c.x,0.,.999),std::clamp(c.y,0.,1.),std::clamp(c.z,0.,1.)},
                        uv};
            }
        }
        auto index=mesh.indices.size();
        mesh.indices.resize(index+6*rings*sides);
        auto* triangles=mesh.indices.data()+index;
        auto at=[&](uint32_t k){ return Vec(mesh.vertices[k].pos); };
        for (int j=0; j<rings; ++j) {
            auto row=start+1+j*pitch;
            for (int i=0; i<sides; ++i) {
                auto a=row+i, b=row+(i+1)%pitch;
                Vec across=at(b)-at(row+(i+sides-1)%sides);
                Vec along=at(j+1==rings?last:a+pitch)-at(j?a-pitch:start);
                mesh.vertices[a].normal=unit(cross(across,along));
                // The local basis becomes left-handed in the chart.
                if (!j) {
                    *triangles++=start; *triangles++=a; *triangles++=b;
                }
                if (j+1==rings) {
                    *triangles++=a; *triangles++=last; *triangles++=b;
                } else {
                    *triangles++=a; *triangles++=a+pitch; *triangles++=b;
                    *triangles++=b; *triangles++=a+pitch; *triangles++=b+pitch;
                }
            }
            if (skin) mesh.vertices[row+sides].normal=mesh.vertices[row].normal;
        }
        for (auto k : {start,last}) {
            auto row=k==start?start+1:last-pitch;
            Vec sum{};
            for (int i=0; i<sides; ++i) sum=sum+(at(k)-at(row+i));
            mesh.vertices[k].normal=unit(sum);
        }
        for (auto i=start; i<=last; ++i) {
            auto& v=mesh.vertices[i];
            v.pos=origin+world(v.pos)*size;
            v.normal=world(v.normal);
        }
    }

    // Transport an elliptical section down a bent limb or toe. The axes
    // follow the bisector at each joint so the elbow and heel stay closed.
    template<size_t N>
    void sweep(const Joint (&path)[N],Vec across,Vec base,Vec tip,int sides,double mat,
               double circumference=0.,double length=0.) const {
        std::array<Vec,N> rightAxis{},depthAxis{};
        for (size_t k=1;k<N-1;++k) {
            Vec axis=unit(unit(path[k].p-path[k-1].p)+unit(path[k+1].p-path[k].p));
            depthAxis[k]=unit(cross(axis,across));
            across=rightAxis[k]=cross(depthAxis[k],axis);
        }
        loft(sides,int(N)-2,[&](int j,double x,double y) {
            auto a=path[j];
            Vec normal=rightAxis[j]*x+depthAxis[j]*y;
            Vec point=a.p+rightAxis[j]*(x*a.width)+depthAxis[j]*(y*a.depth);
            return Sample{point,dye(base,tip,smooth(.16,.89,j/double(N-1)))*(a.shade+.068*normal.y),mat};
        },circumference,length);
    }

    // The poles follow the long bone. Blend into the shadow where the
    // limb joins the body, with a lighter guard-hair edge on the outside.
    void oval(Vec a,Vec b,double width,double depth,Vec rgb,int sides,int rings,
              double material=1.) const {
        Vec axis=unit(b-a);
        Vec v=unit(cross(axis,fabs(axis.x)<.95?Vec{1,0,0}:Vec{0,1,0}));
        Vec u=cross(v,axis);
        loft(sides,rings,[&](int j,double x,double y) {
            Vec arc=circle[(j*24+(rings+1)/2)/(rings+1)];
            Vec normal=u*x+v*y;
            Vec p=a+(b-a)*(.5-.5*arc.x)+(u*(x*width)+v*(y*depth))*arc.y;
            double light=material==1.? .962+.094*normal.y*arc.y : 1.;
            return Sample{p,rgb*light,material};
        });
    }
};

// Concentric elliptical contours describe a lid, iris and cornea. Shape
// the pupil separately so the reptiles can have narrow vertical slits.
inline void eye(const Sculpt& s,Vec center,Vec gaze,double r,Vec rim,Vec iris,
                double pupil,double aperture,bool distant) {
    Vec across=unit(cross({0.,1.,0.},gaze)),vertical=cross(gaze,across);
    Vec ink{.036,.024,.031};
    if (distant) {
        s.oval(center-gaze*(r*.44),center+gaze*(r*.32),r,r,ink,6,2,0.);
        return;
    }
    constexpr double width[]={0.,.99,1.21,1.07,.95,.89,.78,.65,.57,.32,0.};
    constexpr double height[]={-.73,-.37,-.07,.086,.12,.14,.235,.29,.326,.37,.396};
    s.loft(16,9,[&](int j,double x,double y) {
        double k=smooth(5.,8.,j);
        Vec at=across*(x*width[j]*mix(1.,pupil,k))
              +vertical*(y*width[j]*aperture*(.923-.08*x*x))+gaze*height[j];
        Vec pigment=j<4 ? rim*(1.-.32*y) : j<6 ? ink : j<8 ? iris*(.84-.44*y) : ink;
        return Sample{center+at*r,pigment,0.};
    });
    if (aperture>.51) {
        Vec spot=center+(gaze*.363+vertical*(.33*aperture)+across*.222)*r;
        s.oval(spot-gaze*(.06*r),spot+gaze*(.07*r),.147*r,.147*r,{.99,.985,.932},6,2,0.);
    }
}
} // namespace critter

// A pack-defined ellipsoid in a caller-supplied animated bone frame.
inline void drawCritterPart(Mesh& mesh,Vec center,Vec right,Vec up,Vec forward,Vec halfSize,
                            Vec rgb,bool distant) {
    critter::Sculpt part{mesh,center,right,up,forward,1.};
    part.oval({0,0,-halfSize.z},{0,0,halfSize.z},halfSize.x,halfSize.y,rgb,
              distant?4:8,distant?2:5);
}

void drawRabbit(Mesh& mesh,Vec foot,Vec forward,Vec up,Vec coat,double hop,double speed,
                double idle,bool distant,double size,double earLength=1.,double tailSize=1.,
                double distance=0.);
} // namespace skybox
