// Included in namespace skybox. The sampler runs on both peers, with no
// dependency on the camera, tessellation or order of neighbouring queries.
static double alpineWeathering(Vec n,Vec p,const Planet& planet,double base,double strength) {
    if (strength<=0. || base<=24.) return base;
    const double spread=planet.climate ? 1.52 : 1.;
    auto field=[&](Vec q,unsigned channel) {
        return noise(q,planet.seed+channel*19531u);
    };

    // Pick up the large-scale dip of the existing mountain belt. Project
    // its gradient into the tangent plane, with a soft reversal across the
    // divide so the drainage from opposing slopes meets without a seam.
    Vec gradient;
    double axis=noiseSlope(p/(621.*spread),planet.seed+170u*19531u,&gradient,true);
    gradient=gradient-n*dot(gradient,n);
    gradient=gradient/sqrt(.10+gradient.length2());
    Vec along=cross(n,gradient);
    Vec down=gradient*(axis/sqrt(.011+axis*axis));
    double exposure=smooth(24.,108.,base)*smooth(0.,.65,strength);

    // Summit retreat is gradual. Resistant beds stand higher than the
    // neighbouring saddles, and no single altitude becomes a flat ceiling.
    double cap=228.+36.*field(p/302.,440);
    double excess=std::max(0.,base-cap);
    double hardness=smooth(.21,.71,field(p/215.,459));
    double rounding=(.40-.31*hardness)*excess*excess/(54.+excess);
    double wall=smooth(42.,187.,base)*(1.-.49*smooth(cap,cap+91.,base));
    // The main channel bends across the dip and splits into tributaries.
    double bend=sin(.037*base+2.3*field(p/236.,460));
    Vec q=p+along*(16.*field(p/116.,441)+21.*bend)-down*(24.*wall);
    double relief=0., arm=0., scale=96., amount=18.;
    // A short line filter follows the dip. Each smaller tributary inherits
    // its parent's course, then cuts sideways as it works up the headwall.
    // Round the narrow bottoms rather than taking a sharp absolute value.
    Vec dip{};
    for (unsigned i=0;i<3;++i) {
        Vec at=q/scale, offset=down*.70;
        Vec slope;
        double center=noiseSlope(at,planet.seed+(442+i)*19531u,&slope,true);
        double trunk=.56*center+.22*(field(at-offset,442+i)+field(at+offset,442+i));
        arm=.54*arm+trunk;
        double side=sqrt(.0016+arm*arm);
        double channel=1.-smooth(.041,.285,side);
        double bank=smooth(.055,.35,side)*(1.-smooth(.35,.76,side));
        double incision=.32+.26*smooth(-.55,.64,trunk+axis)+.16*hardness;
        double detail=.43+.57/(1.+.62*dip.length2());
        relief+=amount*detail*(.24*bank-incision*channel+.075);
        dip=dip*.82+(slope-n*dot(slope,n))*(arm/side);
        q=q+along*(scale*.49*arm)-down*(scale*.21*channel);
        scale*=.425;
        amount*=.435;
    }
    double face=hardness*smooth(130.,231.,base)*(1.-smooth(.06,.42,fabs(axis)));
    if (!planet.regional) {
        // Resistant rock stands in bosses between converging gullies. Two
        // differently oriented joint sets give each summit a distinct cap
        // and vary the width of the saddle between neighbouring summits.
        Vec block=p+along*(21.*bend)+down*(18.*field(p/139.,461));
        double a=field(block/107.,462),b=field((block+down*24.)/64.,463);
        double rock=sqrt(.018+a*a+.39*b*b);
        double rib=sqrt(.009+arm*arm);
        double divide=smooth(79.,220.,base);
        double crest=(.52-rock)*(35.+22.*hardness)+(.30-rib)*12.;
        // Fold the lower shoulders across the main dip, letting a few
        // long broad ridges survive amid the smaller eroded spurs.
        double spur=field((block+along*(19.*arm))/89.,464);
        relief+=mix(9.*spur+4.*bend,crest,divide);
        // Excess height is lost preferentially on weak rock. This avoids
        // compressing an entire group of spires against the height limit.
        rounding+=smooth(235.,357.,base)*(1.-hardness)*(.19*excess+11.*rock);
    }
    return base+exposure*((.22+.78*wall)*relief-rounding+19.*face);
}

static double windDunes(Vec n,Vec p,const Planet& planet) {
    auto field=[&](double scale,unsigned channel) {
        return noise(p/scale,planet.seed+channel*19531u);
    };
    const double floorH=33.5+4.8*field(821.,451)+2.7*field(178.,452)+.30*field(39.,453);
    const double parallel=sqrt(n.x*n.x+n.z*n.z);
    if (parallel<=.16) return floorH;
    constexpr double circle=6.283185307179586;
    const double longitude=atan2(n.z,n.x)/circle;
    const double circumference=circle*planet.radius;
    double bend=8.7*field(136.,454)+1.94*field(54.,455)+.33*field(16.,456);
    double gust=smooth(-.18,.66,field(22.,487))*(.43*field(4.,488)+.16*field(1.7,489));
    double across=p.y+5.1*field(91.,457);

    // Rounded maximum with a width that vanishes at the dry floor, so
    // adding or dropping an empty neighbouring cell cannot change a sample.
    auto merge=[](double a,double b) {
        double width=std::min(2.18,.55*(a+b));
        double d=width-fabs(a-b);
        return std::max(a,b)+(d>0. ? .25*d*d/width : 0.);
    };
    auto train=[&](double spacing,double skew,double supply,uint32_t salt) {
        // An integral crest count and wrapped row IDs close the longitude
        // seam. Work in metres along each parallel, including on small maps.
        int count=std::max(1,int(round(circumference/spacing)));
        double stride=circumference/count;
        double period=stride*parallel;
        double phase=longitude*count+(skew*across+bend)/stride;
        int cell=int(floor(phase));
        double high=0.;
        for (int i=cell-1;i<=cell+1;++i) {
            double u=phase-i;
            if (u<-.64 || u>1.21) continue;
            int id=(i%count+count)%count;
            uint32_t row=hash32(planet.seed+uint32_t(id)*0x9e3779b1u+salt);
            auto random=[&](uint32_t key) {return hash32(row+key)*(2./4294967295.)-1.;};
            // Two overlapping scales of sand supply along the brink.
            // Thinner horns advance downwind faster than the central mass.
            double s=across/period+3.8*random(1);
            auto lobe=[&](double t,uint32_t channel) {
                int j=int(floor(t));
                double f=t-j;
                uint32_t key=uint32_t(j)*0x85ebca77u+channel;
                return mix(random(key),random(key+0x85ebca77u),f*f*(3.-2.*f));
            };
            double broad=lobe(s*1.58,3), fine=lobe(s*4.7,4);
            double crest=.558+.102*random(2)-.107*broad-.024*fine;
            double q=(u-crest)*period;
            double height=period*supply*(.112+.039*broad+.012*fine+.012*random(5));
            double reach=.32*supply*period+3.17*height;
            if (q<=-reach || q>2.24*height) continue;
            q-=gust*(1.-smooth(.012,.13,fabs(q)/height));

            // A convex stoss slope, a narrow rounded brink and an avalanche
            // face at about 30 degrees. The cubic toe meets the interdune
            // floor with zero slope and curvature, leaving room to traverse.
            double t=1.+q/reach;
            double ramp=height*t*t*t*(2.5-1.5*t);
            double drop=height-.571*q;
            double toe=std::min(1.36,.23*height);
            double lee=drop>=toe ? drop : drop<=-toe ? 0. :
                       (drop+toe)*(drop+toe)/(4.*toe);
            double width=std::min(.48,.104*height);
            double roundoff=std::max(0.,width-fabs(ramp-lee));
            double lobeH=std::min(ramp,lee)-.25*roundoff*roundoff/width;
            high=merge(high,lobeH);
        }
        return high;
    };
    double primary=train(157.,.19,1.,0x520d35b7u);
    double secondary=train(73.,-.125,.64,0x67ab7315u);
    double bed=merge(primary,secondary);
    if(!planet.regional) {
        // Secondary winds leave smaller oblique brinks. Where a deflation
        // hollow crosses a train, its two ends remain as wind-curved horns.
        double drift=train(49.,-.58,.43,0xa399364bu);
        double trough=smooth(.12,.85,field(65.,490)+.37*field(28.,491));
        double supply=.68+.32*smooth(-.79,.29,field(318.,492));
        bed=bed*supply*(1.-.54*trough);
        bed=merge(bed,drift*(.54+.46*smooth(-.55,.68,field(63.,493))));
        bed+=smooth(.6,5.,bed)*(.56*field(14.,494)+.091*field(5.,495));
    }
    return floorH+smooth(.16,.52,parallel)*bed;
}
