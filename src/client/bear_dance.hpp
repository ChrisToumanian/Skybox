#pragma once
#include "mammal_mesh.hpp"
namespace skybox::concert {
const double pi=3.14159265359;
inline Vec pitch(Vec v,double a) {return {v.x,v.y*cos(a)+v.z*sin(a),v.z*cos(a)-v.y*sin(a)};}
inline Vec twist(Vec v,double a) {return {v.x*cos(a)+v.z*sin(a),v.y,v.z*cos(a)-v.x*sin(a)};}
inline Vec lean(Vec v,double a) {return {v.x*cos(a)+v.y*sin(a),v.y*cos(a)-v.x*sin(a),v.z};}
inline double random(int i){double v=sin(174.13*i+49.314)*1348.794;return v-floor(v);}

inline void pose(Mesh& mesh,Vec origin,Vec forward,Vec up,double scale,double dist,double beat,int id,
                 double stand,double settle,double lead,double offset) {
    const auto& art=wildlifeArt::skin(0,dist<12 ? 0:dist<34?1:2);
    const Vec right=unit(cross(forward,up));
    auto world=[&](Vec p){return right*p.x+up*p.y+forward*p.z;};
    const double b=beat+offset,tt=b*.48;
    const double step=b*pi, s=sin(step), c=cos(step),thump=cos(2*step);
    const double pulse=.5-.5*thump;
    const double dance=smooth(-.46,0.,b);
    const double still=(1.-stand);
    const double sit=settle*still;
    const double jump=dance*(.18+.065*random(id))*smooth(.0,.90,-thump)*(1.-smooth(39.,41.,b)+smooth(41.,43.,b));
    const double strength=.89+.17*random(id*3);
    const double hop=(.063-.059*thump)*dance*strength;
    const double groove=sin(step-.6)*dance;
    const double bop=sin(step*2-.45)*dance;
    const double rr=3.1*id;
    // Stand on the hind paws, pitching the spine up around the pelvis.
    double spine=sit*.795+stand*1.28-.082*bop+.05*groove-.028*cos(tt*2.+rr);
    double sway=dance*(.18*sin(step+.31)+.052*sin(step*.5+rr))+.03*still*sin(1.6*tt+rr);
    double turn=dance*(.32*sin(step-.55))+.046*still*cos(tt*1.5+rr);
    double nod=.181*stand+.145*sit+.052*sin(tt*2.+rr)+.17*bop+.03*groove;
    double glance=.24*still*sin(tt*2.45+rr)+dance*.165*sin(step*1.5+rr);
    double tilt=.08*still*sin(2.71*tt+rr)+.22*groove;
    double shimmy=smooth(7.55,8.,b)*(1.-smooth(15.5,16.,b));
    double clap=smooth(15.5,16.,b)*(1.-smooth(23.55,24.,b));
    double disco=smooth(23.55,24.,b)*(1.-smooth(31.55,32.,b));
    double wave=smooth(31.55,32.,b)*(1.-smooth(39.55,40.,b));
    double finish=smooth(42.8,43.93,b);
    if(finish>0.){sway*=1.-finish;nod+=.225*finish;turn*=1.-finish;}
    turn+=.41*shimmy*sin(step)+.346*disco*c;
    sway+=.165*disco*sin(step-.39);
    spine-=.18*clap*(.5+.5*thump);
    double arms[2],spread[2],elbow[2],kicks[2],kickZ[2];
    for (int i=0;i<2;i++) {
        double k=i?1.:-1.;
        double pump=2.24+.884*k*sin(step+.14);
        pump=mix(pump,1.7+.53*k*c,shimmy);
        pump=mix(pump,2.32+.54*cos(2.*step-.14),clap);
        pump=mix(pump,1.93+k*1.04*c,disco);
        pump=mix(pump,2.62+.39*k*s,wave);
        pump=mix(pump,2.91,finish);
        arms[i]=(pump+.09*sin(id*3.+step))*dance+(1.-dance)*stand*1.29 +.378*sit;
        spread[i]=k*(dance*(.63+.1*s+.14*k*c+.57*shimmy-.99*clap*(.48+.52*thump)+.45*disco+.22*wave)+.16*sit);
        elbow[i]=(.16+.22*pulse+.35*shimmy+.13*clap)*dance;
        kicks[i]=dance*(.14+.11*shimmy+.11*disco)*std::max(.0,k*s);
        kickZ[i]=dance*.24*std::max(.0,-k*s)*(.44+disco+shimmy);
    }
    double hipY=.795-.463*sit-.045*stand+hop+.013*still*cos(3.31*tt+rr);
    Vec hip{.128*groove,hipY+jump,-.464+.465*stand+.147*sit};
    const Vec base{0.,.795,-.464};
    auto torso=[&](Vec v){return twist(lean(pitch(v,spine),sway),turn);};
    const Vec neck{0.,.969,.244}, shoulder{.313,.665,.184};
    const Vec headRoot=hip+torso(neck-base);
    const Vec jaw=Vec{0.,.157*stand+.044*sit,.133*stand+.041*sit};
    double color=lead?.84:random(id+5);
    Float3 pigment{5.23+.45*color,.146+.19*color,.096+.091*color};
    auto first=uint32_t(mesh.vertices.size());
    mesh.vertices.resize(first+art.points.size());
    auto* out=mesh.vertices.data()+first;
    for(auto& v:art.points){
        Vec p=v.p,n=v.n;
        double x=p.x,h=p.y,z=p.z;
        int i=x>0.;
        double side=i?1.:-1.;
        double hw=v.head/255.;
        double fore=smooth(-.132,.074,z);
        
        double hind=smooth(-.206,-.455,z)*smooth(.872,.379,h);
        hind=mix(hind,1.-fore,1.-smooth(.30,.414,h));
        double ax=std::abs(x);
        double paw=smooth(.105,.305,ax)*smooth(-.115,.068,z)*smooth(.822,.347,h);
        paw=mix(paw,fore,1.-smooth(.314,.414,h));
        double inner=smooth(.0,.123,abs(x));
        Vec body=hip+torso(p-base);
        body.z-=.145*stand*smooth(.705,.33,h)*smooth(-.52,-.26,z);
        body.y+=.083*stand*smooth(-.16,.264,z);
        Vec normal=torso(n);
        if(hw>0.) {
            // Counter-rotate the head so the nose still points to the crowd.
            auto head=[&](Vec q){return twist(lean(pitch(q,nod),tilt),glance+turn*.55);};
            Vec hn=headRoot+head(p-neck)+jaw;
            body=body+(hn-body)*hw;
            normal=normal+(head(n)-normal)*hw;
        }
        if(hind>0.) {
            double low=1.-smooth(.05,.75,h);
            
            Vec q=p-base;
            Vec back=hip+pitch(q,sit*1.213);
            back.x+=low*(.118*side*inner*(sit+stand)-hip.x);
            back.y+=low*((kicks[i]+.045-hop)*stand-.071*sit);
            back.z+=low*(kickZ[i]-.018*stand);
            body=body+(back-body)*hind;
            normal=normal+(pitch(n,sit*1.27)-normal)*hind;
        }
        if(paw>0.) {
            Vec joint{side*shoulder.x,shoulder.y,shoulder.z};
            Vec elbowPos{side*.324,.358,.174};
            double bend=(1.-smooth(.23,.505,h))*elbow[i];
            auto arm=[&](Vec q){return twist(pitch(q,arms[i]),spread[i]*inner+turn*.69);};
            Vec r=elbowPos+pitch(p-elbowPos,bend);
            Vec front=hip+torso(joint-base)+arm(r-joint);
            front.x+=side*.108*stand*inner;
            body=body+(front-body)*paw;
            normal=normal+(arm(pitch(n,bend))-normal)*paw;
        }
        // Smooth folded underside of coat where the original quadruped texture meets.
        double tummy=stand*smooth(.78,.405,h)*smooth(-.645,-.357,z)*smooth(.32,.07,z)*smooth(.401,.17,ax);
        if(tummy>.001){
            Vec soft=unit(Vec{x*2.7,(body.y-hip.y-.40)*1.3,1.});
            normal=unit(normal+(soft-normal)*(.915*tummy));
            body.z+=tummy*(.052-.84*x*x);
        }
        auto val=[](double a){return uint32_t(255.*std::clamp(a,0.,1.));};
        uint32_t rest=val(.5+.81*x/1.36)|(val(.94*h/1.36)<<8)|(val(.5+.326*z/1.36)<<16);
        *out++={origin+world(body)*scale,world(normal),pigment,{v.u,v.v,-10.},rest};
    }
    size_t start=mesh.indices.size();
    mesh.indices.resize(start+art.triangles.size());
    for(size_t i=0;i<art.triangles.size();i+=3) {
        mesh.indices[start+i]=first+art.triangles[i];
        mesh.indices[start+i+1]=first+art.triangles[i+2];
        mesh.indices[start+i+2]=first+art.triangles[i+1];
    }
}
}
