#include "client/stereo.hpp"
#include "client/model_edges.hpp"
#include <iostream>
#include <stdexcept>
using namespace skybox;

static void check(bool ok,const char* failure) {
    if (!ok) throw std::runtime_error(failure);
}
static void checkRig(Vec center,Frame axes) {
    for(double yaw:{0.,.5,-1.2,2.85}) {
        Frame rig=rigAxes(axes,yaw);
        const auto gaze=rigAxes(Frame{},-.76);
        Vec shift={.09,.02,-.13};
        auto l=onPlanet({shift-gaze.x*.032,gaze},center,rig);
        auto r=onPlanet({shift+gaze.x*.032,gaze},center,rig);
        check(((r.offset-l.offset)-l.axes.x*.064).length()<1e-9,"IPD or stereo handedness");
        check(((l.offset+r.offset)*.5-center-rig.world(shift)).length()<1e-9,"head translation");
        check(dot(r.axes.y,unit(center))>.999999,"local up");
        check(dot(l.axes.forward(0.),axes.forward(yaw-.76))>.99999999,"head and cab rotation");
    }
}

static void orbit() {
    Planet p;
    p.ocean=false;
    p.continents=false;
    // Accelerate a flying avatar so a full-size planet fits a short test.
    constexpr double tau=6.283185307179586;
    constexpr int steps=8192;
    p.sprint=(p.radius+419.)*tan(tau/steps)/tick;
    Motion flight;
    flight.flying=true;
    flight.forward=1.;
    Body pilot{};
    pilot.foot=pilot.axes.y*(p.radius+419.);
    auto start=pilot.foot;
    for(int i=0;i<steps;++i) {
        Frame prev=pilot.axes;
        move(pilot,flight,p,{});
        check(dot(pilot.axes.z,prev.z)>.99999,"frame discontinuity on planet");
        checkRig(pilot.eye(),pilot.axes);
    }
    check((pilot.foot-start).length()<.001,"circumnavigation");
    check(dot(pilot.axes.forward(0.),Vec{0.,0.,-1.})>.999999,"pole crossing");
    StereoEye left;
    left.left=-1.16; left.right=.94; left.top=1.04; left.bottom=-1.21;
    auto c=left.projection();
    check(fabs((1.+c.x)*(left.right-left.left)*.5-left.right)<1e-10,"FOV right");
    check(fabs((-1.+c.y)*(left.top-left.bottom)*.5-left.bottom)<1e-10,"FOV bottom");
}

static void trim() {
    Mesh mesh;
    for(auto c:{0,2,3,1,4,5,7,6,0,4,6,2,1,3,7,5,0,1,5,4,2,6,7,3}) {
        Vec p={(c&1)?.55:-.55,(c&2)?.8:-.8,(c&4)?.03:-.03};
        mesh.vertices.push_back({p,{}, {4.6,8.,0.},{0.,0.,2.51}});
    }
    for(unsigned i=0;i<24;i+=4) {
        auto& v=mesh.vertices;
        Vec n=unit(cross(Vec(v[i+1].pos)-v[i].pos,Vec(v[i+2].pos)-v[i].pos));
        for(auto j=i;j<i+4;++j) v[j].normal=n;
        for(auto k:{0,1,2,0,2,3}) mesh.indices.push_back(i+k);
    }
    Mesh weld=mesh;
    weld.indices.insert(weld.indices.end(),{1,3,6});
    check(!easeJoinery(weld),"modified welded face");
    check(easeJoinery(mesh)==1 && mesh.indices.size()==132 && mesh.vertices.size()==24,"chamfer count");
    for(size_t i=0;i<mesh.indices.size();i+=3) {
        auto point=[&](int k) { return Vec(mesh.vertices[mesh.indices[i+k]].pos); };
        check(dot(cross(point(1)-point(0),point(2)-point(0)),point(0))>0.,"inside-out trim");
        check(mesh.vertices[mesh.indices[i]].uv.z==2.51f,"hinge channel");
    }
}
int main() {
    try {orbit();trim();} catch(const std::exception& e) {std::cerr<<e.what()<<"\n"; return 1;}
    std::cout<<"Full planet stereo transport, asymmetric frustum and moving trim passed\n";
}
