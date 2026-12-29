#pragma once
#include "world.hpp"
#include <mutex>
#include <numeric>

// A bounded, seed-local stream power approximation. See Schott et al.
// (2023), doi:10.1145/3592787, and Lim et al. (2022), arXiv:2210.14496.
// Work in metres on the unedited relief. No simulation tick or tile
// boundary can change a sample after players start editing the surface.
namespace skybox::basin {
class Runoff {
    static constexpr int side=129, count=side*side;
    static constexpr double cell=12., start=840., half=cell*(side-1)/2;
    std::once_flag ready;
    std::vector<float> cut;

    template<class Height, class Rain>
    void build(Height height,Rain rain) {
        std::vector<double> base(count),surface(count),water(count),supply(count),next(count);
        std::vector<int> order(count);
        std::iota(order.begin(),order.end(),0);
        for (int k:order) {
            double x=cell*(k%side)-half,z=start+cell*(k/side);
            base[k]=surface[k]=height(x,z);
            supply[k]=rain(x,z,base[k]);
        }
        constexpr int delta[]={-side,-1,1,side,-side-1,-side+1,side-1,side+1};
        for (int pass=0;pass<5;++pass) {
            // Route in descending order. Only positive drops contribute,
            // so no flow can revisit a cell. Distribute across downslope
            // neighbours to avoid 45-degree channels on broad hillsides.
            std::sort(order.begin(),order.end(),[&](int a,int b){
                return surface[a]==surface[b] ? a<b : surface[a]>surface[b];
            });
            water=supply;
            next=surface;
            for (int k:order) {
                if (k<side || k>=count-side || k%side==0 || k%side==side-1) continue;
                double sum=0.,steep=0.,weight[8];
                for (int j=0;j<8;++j) {
                    double drop=std::max(0.,surface[k]-surface[k+delta[j]]);
                    double grade=drop*(j<4 ? 1. : .70710678)/cell;
                    steep=std::max(steep,grade);
                    weight[j]=grade*grade*grade;
                    sum+=weight[j];
                }
                if (sum==0.) continue; // Closed dry hollows retain runoff.
                for(int j=0;j<8;++j)
                    water[k+delta[j]]+=.91*water[k]*weight[j]/sum;
                // Incise more below confluences. Keep headwalls resistant
                // and limit removal to a fraction of the downhill drop.
                double resistant=smooth(145.,211.,base[k]);
                double power=.92*steep*sqrt(water[k])*(1.-.65*resistant);
                double wear=std::min({power,steep*cell*.68,2.15});
                double local=base[k]-surface[k]+wear;
                double nearby=0.;
                for(int j=0;j<4;++j) nearby+=base[k+delta[j]]-surface[k+delta[j]];
                double depth=mix(local,nearby*.25,.17);
                next[k]=base[k]-depth*(.962-.21*resistant);
            }
            surface.swap(next);
        }
        cut.resize(count);
        for(int k=0;k<count;++k) cut[k]=float(base[k]-surface[k]);
    }
public:
    template<class Height,class Rain>
    double incision(double x,double z,Height height,Rain rain) {
        double edge=std::min(half-fabs(x),half-fabs(z-start-half));
        if(edge<=2.*cell) return 0.;
        std::call_once(ready,[&] {build(height,rain);});
        // Cubic B-splines retain smooth slopes across cell boundaries.
        double u=(x+half)/cell,v=(z-start)/cell;
        int i=int(u),j=int(v);
        auto weights=[](double t) {
            double s=1.-t;
            return std::array<double,4>{s*s*s/6.,(4.-3.*t*t*(2.-t))/6.,
                                        (4.-3.*s*s*(2.-s))/6.,t*t*t/6.};
        };
        auto a=weights(u-i),b=weights(v-j);
        double h=0.;
        for(int r=0;r<4;++r) for(int c=0;c<4;++c)
            h+=b[r]*a[c]*cut[(j+r-1)*side+i+c-1];
        return h*smooth(2.*cell,9.*cell,edge);
    }
};
} // namespace skybox::basin
