#include "world.hpp"
#include "seating.hpp"
#include "doors.hpp"
#include "aframe.hpp"
#include "inset.hpp"
#include "scenery.hpp"
#include "geography.hpp"
#include "basin.hpp"
#include "runoff.hpp"
#include "weathering.hpp"
#include "arenite.hpp"
#include <random>
#include <unordered_map>

namespace skybox {
Frame orient(Vec up, Vec east) {
    Vec z = unit(cross(east, up));
    return {cross(up, z), up, z};
}
Frame northFrame(Vec up) {
    Vec pole = std::abs(up.y) > .98 ? Vec{0, 0, 1} : Vec{0, 1, 0};
    return orient(up, unit(cross(up, pole)));
}
uint32_t hash32(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352dU;
    x ^= x >> 15;
    x *= 0x846ca68bU;
    return x ^ (x >> 16);
}
static double noiseSlope(Vec p, uint32_t seed, Vec* gradient, bool quintic=false) {
    int ix = int(floor(p.x)), iy = int(floor(p.y)), iz = int(floor(p.z));
    constexpr uint32_t A = 0x9e3779b1U, B = 0x7f4a7c15U, C = 0x94d049bbU;
    uint32_t base = seed + ix * A + iy * B + iz * C;
    auto fade = [quintic](double t) {
        return quintic ? t*t*t*(10.+t*(6.*t-15.)) : t*t*(3.-2.*t);
    };
    double x = fade(p.x - ix), y = fade(p.y - iy), z = fade(p.z - iz);
    auto row = [&](uint32_t h) { return mix(hash32(h), hash32(h + A), x); };
    // Route fine erosion along the gradient of the parent elevation.
    // The gradient uses the same eight lattice values as the height.
    if (gradient) {
        Vec d{p.x-ix,p.y-iy,p.z-iz};
        auto dx=[&](uint32_t h) {return double(hash32(h+A))-double(hash32(h));};
        double gx=mix(mix(dx(base),dx(base+B),y),mix(dx(base+C),dx(base+B+C),y),z);
        double gy=mix(row(base+B)-row(base),row(base+C+B)-row(base+C),z);
        double gz=mix(row(base+C),row(base+B+C),y)-mix(row(base),row(base+B),y);
        auto slope=[quintic](double t) {
            double a=t*(1.-t);
            return quintic ? 5.*a*a : a;
        };
        *gradient=Vec{gx*slope(d.x),gy*slope(d.y),gz*slope(d.z)}*(12./4294967295.);
    }
    return mix(mix(row(base), row(base + B), y), mix(row(base + C), row(base + C + B), y), z) *
               (2. / 4294967295.) -
           1.;
}

double noise(Vec p, uint32_t seed) {
    return noiseSlope(p,seed,nullptr);
}

namespace {
double duneField(Vec n, Vec p, const Planet& planet) {
    auto layer=[&](double size,uint32_t salt){return noise(p/size,planet.seed+salt*19531);};
    // A whole number of crests around the equator closes the longitude
    // seam. Compress wavelength and height together away from the equator.
    constexpr double circle=6.283185307179586;
    const double waves=std::max(1.,round(circle*planet.radius/137.));
    const double length=circle*planet.radius/waves;
    const double period=length*sqrt(std::max(0.,1.-n.y*n.y));
    // Neighbouring lobes advance at different speeds. The flanks of
    // thinner lobes run downwind and curl around their deeper centres.
    const double along=p.y+8.*layer(128,203);
    const double curl=sin(along/22.+1.36*layer(218,205));
    const double bend=15.*sin(along/79.+1.11*layer(349,203))+
                      8.*curl+1.95*sin(along/11.4+.7*curl)+7.*layer(194,204);
    const double turn=atan2(n.z,n.x)*(waves/circle)+(.19*p.y+bend)/length;
    auto ridge=[](double phase,double wavelength,double relief) {
        phase-=floor(phase);
        // Long convex windward ramp. Keep the slip face close to the
        // angle of repose and round the foot into the interdune trough.
        const double t=std::max(0.,phase/.665);
        const double ramp=relief*t*t*(1.55-.55*t);
        const double fall=relief-.558*wavelength*(phase-.665);
        const double lee=fall>=1.2 ? fall : fall<=-1.2 ? 0. : (fall+1.2)*(fall+1.2)/4.8;
        const double crest=std::max(0.,.54-fabs(lee-ramp));
        return std::min(ramp,lee)-crest*crest/2.16;
    };
    const double relief=period*(.085+.037*curl+.011*sin(along/11.4+.7*curl)+.016*layer(177,206));
    const double high=ridge(turn,period,relief);
    // Offset, shorter trains merge into the upwind shoulders. Soft union
    // at the saddles avoids a crease in the floor between migrating ridges.
    const double wing=sin(along/14.7+layer(92,207)*1.7);
    const double low=ridge(2.*turn-.53+.067*wing-.078*curl,period*.5,
                           period*(.028+.021*wing+.009*layer(74,211)));
    const double saddle=std::max(0.,1.65-fabs(high-low));
    return 34.+6.*layer(776,208)+3.3*layer(145,209)+.51*layer(32,210)
           +std::max(high,low)+saddle*saddle/6.6;
}
} // namespace

#include "erosion.inl"

// Index the unperturbed sphere in metres, so strokes cross poles and longitude
// seams without special cases. Each sample visits only its own cell, in server
// order. The two-level index shares untouched pages with landscape workers.
struct TerrainLayer {
    struct Stamp {
        Vec center;
        double radius, level;
        TerrainTool tool;
        unsigned repeats = 1;
    };
    // Keep masks out of height sampling and elevation edits out of scatter
    // queries. Both invalidate any solid formation touching their footprint.
    struct Cell {
        std::vector<Stamp> elevation, masks;
        bool touches(Vec center, double radius) const {
            auto overlaps = [&](const Stamp& s) {
                const double reach = s.radius + radius;
                return (center-s.center).length2() < reach*reach;
            };
            return std::any_of(masks.begin(),masks.end(),overlaps) ||
                   std::any_of(elevation.begin(),elevation.end(),overlaps);
        }
    };
    using Page = std::unordered_map<uint64_t, Cell>;
    std::array<std::shared_ptr<Page>, 128> pages;
    size_t count = 0, masks = 0;
    // Mask-only edits share a token, even across copy-on-write snapshots.
    // The first change in elevation forks the cached height field.
    struct ElevationRevision {};
    std::shared_ptr<const ElevationRevision> elevationRevision;

    static int cell(double metres) { return int(floor(metres / maxBrushRadius)); }
    static uint64_t key(int x, int y, int z) {
        // At 24 metres per cell the equator needs 19 bits plus sign.
        constexpr uint64_t mask=(1ull<<21)-1;
        return (uint64_t(x)&mask) | ((uint64_t(y)&mask)<<21) | ((uint64_t(z)&mask)<<42);
    }
    static unsigned page(uint64_t id) {
        return hash32(uint32_t(id) ^ (uint32_t(id >> 32) * 0x9e3779b1u)) % 128;
    }
    const Cell* find(int x, int y, int z) const {
        auto id = key(x,y,z);
        const auto& part = pages[page(id)];
        if (!part) return nullptr;
        auto found = part->find(id);
        return found == part->end() ? nullptr : &found->second;
    }
    const Cell* find(Vec pos) const {
        return find(cell(pos.x),cell(pos.y),cell(pos.z));
    }
    void append(const Stamp& stamp) {
        ++count;
        const bool clear = stamp.tool == TerrainTool::Clear;
        if (clear) ++masks;
        else elevationRevision=std::make_shared<const ElevationRevision>();
        const Vec c = stamp.center;
        const double r = stamp.radius;
        for (int z = cell(c.z-r); z <= cell(c.z+r); ++z)
            for (int y = cell(c.y-r); y <= cell(c.y+r); ++y)
                for (int x = cell(c.x-r); x <= cell(c.x+r); ++x) {
                    auto id = key(x,y,z);
                    auto& part = pages[page(id)];
                    if (!part) part = std::make_shared<Page>();
                    else if (part.use_count() > 1) part = std::make_shared<Page>(*part);
                    auto& bucket = (*part)[id];
                    auto& list = clear ? bucket.masks : bucket.elevation;
                    // A held brush at one spot costs one distance test per sample.
                    if (!list.empty() && list.back().tool == stamp.tool &&
                        list.back().level == stamp.level && list.back().radius == r &&
                        (list.back().center-c).length2() < 1.e-16)
                        ++list.back().repeats;
                    else list.push_back(stamp);
                }
    }
    double height(Vec pos, double base) const {
        const auto* bucket = find(pos);
        if (!bucket) return base;
        double h = base;
        for (const auto& s : bucket->elevation) {
            const double d2 = (pos-s.center).length2();
            if (d2 >= s.radius*s.radius) continue;
            const bool flat = s.tool == TerrainTool::Flatten;
            double weight = 1. - smooth(flat ? .60 : .15, 1., sqrt(d2) / s.radius);
            if (flat) {
                if (s.repeats > 1) weight = 1. - pow(1. - weight, s.repeats);
                h = mix(h, s.level, weight);
            } else h += (s.tool == TerrainTool::Raise ? .35 : -.35) * weight * s.repeats;
            // Clamp every operation, so a saturated hill can be lowered immediately.
            h = std::clamp(h, base-64., base+64.);
        }
        return h;
    }
};

bool sameElevation(const std::shared_ptr<const TerrainLayer>& a,const std::shared_ptr<const TerrainLayer>& b) {
    return (a ? a->elevationRevision.get() : nullptr)==(b ? b->elevationRevision.get() : nullptr);
}

bool sceneryCleared(const Planet& planet, Vec up) {
    if (!planet.terrain || !planet.terrain->masks) return false;
    const Vec root = up*planet.radius;
    const auto* bucket = planet.terrain->find(root);
    if (!bucket) return false;
    for (const auto& mask : bucket->masks)
        if ((root-mask.center).length2() <= mask.radius*mask.radius) return true;
    return false;
}

bool arenite::shaped(const Planet& planet, Vec up, double radius) {
    if (!planet.terrain) return false;
    // Stamps already occupy every cell crossed by their brush. Search the
    // outcrop's footprint, independent of brush size, stroke order or LOD.
    const Vec c=up*planet.radius;
    using Layer=TerrainLayer;
    for (int z=Layer::cell(c.z-radius); z<=Layer::cell(c.z+radius); ++z)
        for (int y=Layer::cell(c.y-radius); y<=Layer::cell(c.y+radius); ++y)
            for (int x=Layer::cell(c.x-radius); x<=Layer::cell(c.x+radius); ++x) {
                auto bucket=planet.terrain->find(x,y,z);
                if (bucket && bucket->touches(c,radius)) return true;
            }
    return false;
}
bool applyTerrain(Planet& p, const TerrainEdit& e) {
    if (!(validTerrainBrush(e.tool,e.radius) &&
          fabs(e.center.length()-p.radius) < p.altitudeLimit() && fabs(e.level) < p.altitudeLimit()) ||
        (p.terrain && p.terrain->count >= maxTerrainEdits)) return false;
    auto layer = p.terrain ? std::make_shared<TerrainLayer>(*p.terrain) : std::make_shared<TerrainLayer>();
    p.terrain = layer; // Release unshared pages before checking ownership in append().
    layer->append({unit(e.center)*p.radius, e.radius, e.level, e.tool});
    return true;
}

// All octaves sample the sphere in metres. There are no longitude seams or
// duplicated poles, and changing radius doesn't scale a metre of sand.
// Build the continental elevation separately from the local weathering.
// All inputs live on the sphere, so neither the poles nor the dateline
// require special tiles. The finest folds end where the local relief starts.
template<class Field>
static double continentalRelief(Vec p,double coast,double belt,double span,bool grouped,Field f) {
    if (coast<=0.) return 0.;
    const double shield=smooth(.0,.16,coast);
    const double upland=.5+.5*f(p,span*.51,610);
    const double plateau=90.+880.*upland*upland+140.*f(p,span*.17,611)
                         +65.*f(p,span*.034,612)+24.*f(p,span*.009,613);
    double h=std::max(0.,plateau);
    if (belt>0.) {
        // Warp at the scale of the range. No metre-scale noise in the
        // coordinates of a kilometre-high fold, which would create spikes.
        Vec v=p+Vec{f(p,span*.16,615),f(p,span*.18,616),f(p,span*.145,617)}*(.031*span);
        double strength=smooth(-.72,.68,f(v,span*.65,618));
        // A broad elevated core ties adjacent peaks together. Secondary
        // folds inherit the main divide instead of popping up independently.
        double root=grouped ? 1410.+1270.*strength : 510.+2420.*strength;
        double weight=1., ridges=0.;
        double size=span*.079, amplitude=grouped ? 2340. : 2870.;
        for(int k=0;k<6;++k) {
            double a=f(v,size,620+k);
            double crest=grouped ? std::max(0.,1.006-sqrt(.000009+a*a)*2.0)
                                 : std::max(0.,1.02-sqrt(.0004+a*a)*1.32);
            if (grouped) {
                double shoulder=crest*(1.28-.28*crest);
                ridges+=amplitude*weight*crest*shoulder;
                weight=.16+.84*shoulder*sqrt(weight);
            } else {
                ridges+=amplitude*weight*crest*crest;
                weight=.25+.75*crest*weight;
            }
            v={.8*v.y+.6*v.z,-.8*v.x+.36*v.y-.48*v.z,-.6*v.x-.48*v.y+.64*v.z};
            size*=.478;
            amplitude*=grouped ? .637 : .49;
        }
        h+=belt*(root+(.39+.61*strength)*ridges);
    }
    // Round the very highest summits without slicing off their tips.
    if (grouped) {
        if (h>8010.) h=8010.+520.*(h-8010.)/(520.+h-8010.);
    } else if (h>7350.) h=7350.+1400.*(h-7350.)/(1400.+h-7350.);
    return h*shield;
}
// Secondary fault ranges on the flanks of the continental divides. Long
// ridges fall away into smooth valley floors, leaving room for dune fields.
// Work in rotated Cartesian frames on the sphere, without latitude seams.
template<class Field>
static double basinRelief(Vec p, double coast, double belt, double humidity, double& apron, Field f) {
    double support=smooth(.015,.17,coast)*(1.-smooth(.51,.92,belt));
    if (support<=0.) return 0.;
    double arid=1.-smooth(.22,.50,humidity);
    // Keep humid lowlands contiguous. The steepest fault blocks belong to dry belts.
    support*=.085+.915*arid*arid;
    double uplift=smooth(-.38,.42,f(p,57000.,712)+.21*arid+.25*belt);
    if (uplift<=0.) return 0.;
    Vec v{.8*p.x+.6*p.z, .36*p.x+.8*p.y-.48*p.z, -.48*p.x+.6*p.y+.64*p.z};
    v.y*=.52;
    double fold=f(v,10500.,713)+.16*f(v,4300.,714)+.032*f(v,1460.,715);
    // A wider ramp of talus leads to steep fault scarps and finally the
    // serrated crest. Leave the lowest third nearly flat.
    double d=fabs(fold);
    if (d>=.56) return 0.;
    double foot=1.-smooth(.035,.56,d);
    double scarp=1.-smooth(.0,.302,d);
    double shoulder=foot*foot;
    double wall=.29*shoulder+.71*scarp;
    apron=wall*support*uplift;
    double height=530.+820.*arid+570.*belt+420.*f(v,13000.,716);
    double relief=wall*height;
    // Branches and cross gullies break the skyline into alternating
    // light-catching spurs and dark recesses on the same bedrock.
    double weight=shoulder, scale=2850., amp=375.;
    for(int i=0;i<4;++i) {
        double spur=1.-smooth(.0,.74,fabs(f(p,scale,717+i)));
        relief+=amp*weight*(spur-.32);
        weight*=.35+.65*spur;
        amp*=.49;
        scale*=.44;
    }
    return std::max(0.,relief)*support*uplift;
}
static Sample seededSample(const Planet& planet, Vec n) {
    Vec p = n * planet.radius;
    auto f = [&](Vec q, double period, uint32_t salt) {
        return noise(q / period, planet.seed + salt * 19531);
    };
    Vec q = p + Vec{f(p, 157, 1), f(p, 173, 2), f(p, 144, 3)} * 52;
    Vec r = q + Vec{f(q, 46, 4), f(q, 37, 5), f(q, 49, 6)} * 9;
    double floorH = f(p, 680, 7) * 29 + f(q, 270, 8) * 12;
    double creek = std::abs(f(r, 159, 9) + .085 * f(r, 33, 10));
    double wash = 1 - smooth(.018, .074, creek);
    double high = smooth(.035, .325, creek);
    double mass = f(q, 216, 11) * .65 + f(r, 91, 12) * .35;
    double shelf = smooth(-.28, .57, mass);
    double rock = high * smooth(-.17, .33, mass);
    double blade = std::abs(f(r, 87, 13) + .15 * f(r, 32, 14));
    double fin = std::max(0., 1. - blade * 1.87);
    double pinnacle = std::max(0., 1 - 1.7 * std::abs(f(r, 125, 15)) - blade * 1.5);
    double spire = pinnacle * pinnacle;
    double h = high * (5 + 23 * shelf * shelf + rock * (16 * fin * fin + 55 * spire * spire));
    // Short, converging erosion cuts leave narrow spurs below the cap rock.
    double rib = std::abs(f(r, 31, 23) + .15 * f(p, 10, 24));
    h += rock * (4.2 - 5. * smooth(.0, .26, rib)) * (.1 + .9 * fin);
    h += rock * (f(r, 23, 16) * 3.8 + f(p, 9, 17) * 1.2);
    // Harder layers of sandstone weather more slowly than the beds between them.
    double bed = h + floorH + f(q, 72, 18) * 2;
    h += rock * (1.05 * sin(bed * .69) + .26 * sin(bed * 1.38 + .8));
    double drift = 2.4 * f(q, 43, 19) + .53 * f(r, 11, 20) + .14 * f(p, 3.4, 21);
    double desert = floorH + h + drift * (1 - .8 * wash) - 1.35 * wash;
    if (!planet.ocean)
        return {desert, wash, rock, .72, 0};
    // Differential weathering, with uneven beds and gullies cutting across them.
    double cut = std::abs(f(r, 18, 29) + .18 * f(q, 6, 30));
    double scar = (1 - smooth(.01, .135, cut)) * (.9 + .7 * f(r, 49, 31));
    // Fractures cut into resistant caps. Limit the height of the summit
    // without flattening the sedimentary layers lower down.
    double cap = 49. + 8 * f(q, 167, 33) + 3. * f(q, 62, 34);
    double mesa = std::min(h, cap) + .095 * std::max(0., h - cap);
    double shelfRock = rock * smooth(13., 31., mesa);
    double ledges =
        2.25 * smooth(19., 22., mesa) + 4.7 * smooth(32., 36., mesa) + 3.25 * smooth(42., 44., mesa);
    double strata = mesa - h + rock * (.33 * sin(bed * 1.73 + .71 * f(p, 21, 32)) - scar * 2.2) +
                    shelfRock * (ledges - 3.4 * scar + 2.5 * f(r, 17, 35) + .7 * f(r, 5, 36));
    // Thin competent beds break through the softer upland material. Broad
    // ledges taper into rills running down the face of the mesa. Keep low
    // washes, valley floors, and the entire coast at their original heights.
    double exposed = rock * smooth(10., 29., mesa);
    if (exposed > 0.) {
        double strike = f(q, 83, 56);
        double bedLevel = bed + strike * 2.7 + f(q, 29, 57) * .48;
        double part = bedLevel * .228 + .072 * f(q, 17, 58);
        double within = part - floor(part);
        double riser = smooth(.26, .73, within) - within;
        double channel = f(q, 19, 59) + .2 * f(q, 9, 60);
        double gully = 1. - smooth(.015, .21, fabs(channel));
        double smallShelf = smooth(-.32, .48, f(q, 38, 61));
        strata += exposed * ((.63 + .82 * smallShelf) * riser + 1.14 * smallShelf - .47 -
                             (1.14 + .37 * strike) * gully + .14 * f(q, 5, 62));
    }
    const bool wide=planet.largeWorld() && planet.climate && planet.continents;
    const bool grouped=planet.groupedRanges();
    const double span=wide ? planet.radius*.103 : 0.;
    double hinterland=0.;
    // Keep the original height function for existing coastal saves.
    double coast;
    if (planet.continents) {
        double large = geography(planet.seed).landmass(wide ? n : unit(q));
        if (wide) {
            // Separate shoreline roughness from the regional shelf. A
            // beach cove must never raise a whole mountain or change climate.
            large+=.019*f(p,span*.19,600)+.006*f(p,span*.045,601)+.0018*f(p,span*.01,602);
            hinterland=large*1.54;
        }
        double detail = .058*f(q,635,41) + .034*f(q,192,42) + .021*f(r,61,43);
        coast = large*1.54 + (wide ? .091*detail : detail);
        // Clusters of detached, low islands just beyond the continental shelf.
        double chain = f(q,1820,73) + .48*f(q,430,74) + .22*f(r,95,75);
        // Restrict the small offshore islets to groups on shelf banks.
        if (grouped && large<.12 && large>-.33) {
            double bank=f(p,span*.137,605)+.32*f(p,span*.043,606);
            chain-=.92*smooth(-.17,.10,bank);
        }
        coast = std::max(coast, .34*(chain-.96) - 1.9*std::max(0.,fabs(large+.10)-.067));
    } else {
        coast = .64*f(q,2140,40) + .27*f(q,635,41) + .16*f(q,192,42) + .047*f(r,61,43) - .077;
    }
    double inland = smooth(.008, .183, coast);
    double heat = std::clamp(1. - fabs(n.y) + .16 * f(q, 830, 44), 0., 1.);
    double humidity =
        std::clamp(.47 + .71 * f(q, 1330, 45) + .13 * f(q, 240, 46) + .3 * smooth(.8, .97, heat), 0., 1.);
    if (planet.continents) {
        double scale=std::clamp(planet.radius*.16,1600.,30000.);
        double regional=.46+.66*f(q,scale,78)+.24*f(q,scale*.35,79)+.27*smooth(.80,.97,heat);
        humidity=std::clamp(.24*humidity+.76*regional,0.,1.);
    }
    // Climate is sampled on the sphere (no UV wrap or singular polar grid).
    // The wet equatorial belt gives way to subtropical highs, then to a
    // maritime temperate zone. Large regional anomalies allow dry tropics.
    const bool climate=planet.climate && planet.continents;
    double belt=0., maritime=0.;
    if (climate) {
        const double lat=fabs(n.y);
        const double regional=wide ? span : std::clamp(planet.radius*.103,1200.,12600.);
        // Weather systems and rain shadows grow with circumference.
        // Keep local weathering coordinates out of these continental fields.
        const double weather=grouped ? .084*f(p,1.54*span,301)+.025*f(p,.42*span,302)
                                     : .085*f(q,regional,301)+.052*f(q,wide ? .153*span : 880.,302);
        const double zone=std::clamp(lat+weather,0.,1.);
        heat=std::clamp(1.-lat*sqrt(lat)+weather*(1.-.7*lat)
                        +(grouped ? .008*f(p,.106*span,303) : .021*f(q,wide ? .022*span : 260.,303)),0.,1.);
        maritime=wide ? 1.-smooth(.005,.108,hinterland) : 1.-smooth(.035,.36,coast);
        const double equator=1.-smooth(.06,.38,zone);
        const double dry=smooth(.16,.41,zone)*(1.-smooth(.48,.70,zone));
        const double rainfall=.474+.21*equator-.177*dry+.12*maritime;
        const double background=grouped ? .73*f(p,regional*1.68,78)+.195*f(p,regional*.61,79)
                                        : .71*f(q,regional,78)+.24*f(q,regional*.35,79);
        // Broad, oblique orogenic belts cut across climate zones. Damp
        // inland winds lose moisture past a divide, opening rain shadows.
        const double rangeNoise=f(p,regional*.78,310)+(grouped ? .105 : .26)*f(wide ? p : q,regional*.29,311);
        double activity=f(p,regional,312);
        if (grouped) {
            // Join summits along long zero contours, with a contiguous
            // high spine and a much broader zone of diminishing foothills.
            belt=(1.-smooth(.092,.385,fabs(rangeNoise)))*smooth(-.25,.27,activity);
        } else belt=(1.-smooth(.035,.335,fabs(rangeNoise)))*smooth(-.27,.42,activity);
        const double lee=smooth(.03,.19,rangeNoise)*(1.-smooth(.25,.56,rangeNoise));
        double localWet=grouped ? .061*f(p,.23*span,45)+.019*f(p,.086*span,46)
                               : .14*f(q,wide ? span*.115 : 760.,45)
                                +.062*f(q,wide ? span*.027 : 203.,46)+(wide ? .025*f(p,2300.,604) : 0.);
        humidity=std::clamp(rainfall+background+localWet
                         -.158*lee*(1.-maritime)+.085*belt,0.,1.);
    }
    double grass = smooth(.30, .59, humidity);
    double cold = 1. - smooth(.12, .39, heat);
    // Polar plains should not all be mountain ranges. Where ranges do
    // form, widen their high shoulders instead of stretching every slope.
    const double orogen=grouped ? belt : climate ? std::max(belt,(1.-smooth(.185,.42,heat))*
        (.13+.78*smooth(-.28,.36,f(p,wide ? .21*span : 2340.,313)))) : 0.;
    if (climate) cold=orogen;
    const double hillock=3.*f(r,51,48);
    double rolling = 7 + floorH * .23 + 8 * f(q, 123, 47) + hillock + drift;
    double ridged = 1. - fabs(f(r, 204, 49));
    double mountain = 47 + ridged * ridged * 105 + 35 * f(q, 365, 50) + h * .47 + drift;
    double land = mix(mix(desert + strata, rolling, grass), mountain, cold);
    // One zero contour creates ocean shores, enclosed lakes and small islands.
    double continentalShelf =
        coast > 0 ? 190 * coast / (1 + 3 * coast) : 155 * coast / (1 - 1.75 * coast);
    double height =
        continentalShelf + inland * land + (.24 * f(p, 8, 51) + .77 * f(r, 31, 52)) * (1 - inland);
    double foothills=wide ? continentalRelief(p,hinterland,orogen,span,grouped,f) : 0.;
    double apron=0.;
    if (planet.basinRanges())
        foothills+=basinRelief(p,hinterland,orogen,humidity+.39*(1.-smooth(.32,.72,heat)),apron,f);
    double river = 0;
    if (planet.continents && height>-5.) {
        river = geography(planet.seed).valley(n,q-p,planet.radius,height,wide ? &foothills : nullptr);
        humidity = std::max(humidity,.65*river);
    }
    // Keep the old shore profiles, beaches and riverbanks. All upland
    // detail below is sampled by the server, map, collision and viewport.
    if (planet.continents && height > 22. && inland > 0.) {
        // Rotate each octave in 3D. A fixed world direction would cut
        // longitude seams and make one hemisphere noticeably smoother.
        auto turn=[](Vec v) {
            return Vec{.8*v.y+.6*v.z,-.8*v.x+.36*v.y-.48*v.z,-.6*v.x-.48*v.y+.64*v.z};
        };
        double alpine=climate ? orogen : 1.-smooth(.27,.397,heat);
        double basin=desert+strata;
        if (alpine>0.) {
            // A long alpine divide intersects shorter tributary ridges. A
            // rounded cross section near the valley floor gives way to a
            // much sharper arete. Keep the large folds independent of the
            // fine domain warp so the ridges read from several km away.
            const double spread=climate ? 1.52 : 1.;
            Vec crust=(p*.72+q*.28)/spread;
            Vec ridgePoint=turn(crust);
            Vec slope;
            double trunk=noiseSlope(crust/621.,planet.seed+170*19531,&slope)+.148*f(ridgePoint,242,171);
            slope=slope-n*dot(n,slope);
            slope=turn(slope/sqrt(.043+slope.length2()));
            double spine=std::max(0.,1.044-sqrt(trunk*trunk+.0021)*1.12);
            double side=std::max(0.,1.-fabs(f(ridgePoint,295,172))*1.08);
            double uplift=std::clamp((climate?.665:.57)+.5*f(p,1320*spread,173)+.205*f(ridgePoint,406,174),.15,1.);
            double edge=spine*spine;
            double divide=edge*(.83+.31*side)+side*side*(.31-.18*edge);
            double bowl=smooth(.16,.805,divide);
            double base=11.+30.*uplift+191.*divide*uplift;
            if (climate) base+=uplift*(31.*bowl+55.*divide);
            // Extending the same ridge into a smaller fold produces high
            // horns at intersections, and moraines that run out in the basin.
            double weight=(.069+.956*bowl)*(.74+.39*uplift);
            double wavelength=171.*spread, amplitude=climate ? 76. : 66.;
            ridgePoint=turn(p*.52+r*.48);
            for (int k=0;k<5;++k) {
                double axis=f(ridgePoint,wavelength,175+k);
                // A short line filter cuts narrow ribs in the direction of
                // descent. It is symmetric so opposing faces meet at the crest.
                if (k>=1 && k<4) {
                    Vec delta=slope*(wavelength*.68);
                    double along=f(ridgePoint+delta,wavelength,175+k)+f(ridgePoint-delta,wavelength,175+k);
                    axis=.67*axis+.277*along;
                }
                double fold=std::max(0.,1.025-sqrt(.0014+axis*axis));
                double crest=fold*fold;
                base+=weight*amplitude*(crest-.36);
                weight=std::min(1.,.034+.24*bowl+weight*(.21+.83*crest));
                ridgePoint=turn(ridgePoint);
                slope=turn(slope);
                wavelength*=.47;
                amplitude*=.479;
            }
            // Avalanche chutes incise the exposed rock below the divide.
            // Keep the trough's centre quiet, and the upper crest irregular.
            double spur=f(r,43,183)+.26*f(p,16,184);
            double chute=1.-smooth(.002,.29,std::abs(spur));
            base+=bowl*(2.37*f(p,25,185)-3.91*chute);
            if (planet.basin) base=alpineWeathering(n,p,planet,base,alpine);
            // Leave enough clearance below the server's flight ceiling.
            if (climate) {
                if (base>310.) base=310.+54.*(base-310.)/(54.+base-310.);
            } else if (base>288.) base=288.+87.*(base-288.)/(87.+base-288.);
            // The continental folds now supply the skyline. Smaller ridges
            // add texture without making every valley a field of peaks.
            if (grouped) base=14.+base*(.36+.45*smooth(.41,.96,divide));
            mountain=base+drift*(.25+.42*bowl);
        }
        if (grass<1. && alpine<1. && rock>.035) {
            // A weathering front cuts back from the dry river network.
            // Its broad talus skirts rise gently, then successive resistant
            // layers form ledges, vertical walls and nearly level summits.
            double width=f(turn(q),125,104);
            double front=.552*shelf+.078*fin+.249*mass+.093*width-.298*(1.-high);
            double crack=f(turn(r),42,105)+.29*f(p,16,106);
            double cutbank=.026*f(r,29,107)+.008*f(p,11,109)-.032*(1.-smooth(.0,.21,fabs(crack)));
            double t=front+cutbank;
            double rill=1.-smooth(.01,.37,fabs(crack));
            double rubble=f(r,57,112)+.51*f(r,23,113)+.27*f(p,11,114);
            double skirt=9.*smooth(.018,.33,front)+16.*smooth(.177,.52,front);
            double benches=4.8*smooth(.284,.34,t)+7.2*smooth(.391,.441,t);
            double face=21.*smooth(.472,.509,t)+18.*smooth(.557,.587,t);
            double top=10.*smooth(.61,.654,t)+3.*smooth(.702,.742,t);
            double scraps=(2.4*f(r,18,110)+.65*f(p,6,111))*smooth(.03,.42,t);
            double fan=smooth(.07,.36,t)*(1.-smooth(.45,.64,t));
            double stack=skirt+benches+face+top+scraps+fan*(rubble*5.6-4.1*rill);
            double floor=desert-h;
            basin=mix(basin,floor+stack,smooth(.035,.476,rock));
        }
        double range=mix(mix(basin,rolling,grass),mountain,alpine);
        double scale=smooth(22.,45.,height)*inland;
        height+=scale*(range-land);
    }
    // Wind-blown basins form in warm, dry continental interiors. Preserve
    // the older ocean/shore generator, river channels and marine shelves.
    double dune=0.;
    if (planet.continents && coast>.19 && heat>.415 && humidity<.45 && height>9.) {
        const double ergSize=grouped ? span*.36 : wide ? span*.08 : std::min(1480.,planet.radius*.14);
        const double erg=-f(p,ergSize,222)-.28*f(p,ergSize*.37,201);
        dune=smooth(.03,.335,erg)*(climate ? smooth(.54,.705,heat)*(1.-smooth(.11,.55,orogen)) : smooth(.415,.575,heat))*(1.-smooth(.289,.45,humidity))
             *smooth(.19,.31,coast)*smooth(9.,27.,height);
        if (apron>0.) dune*=1.-smooth(.045,.33,apron);
        if (dune>0.) height=mix(height,planet.basin ? windDunes(n,p,planet) : duneField(n,p,planet),dune);
    }
    if (climate && planet.basin && !planet.regional && !planet.earlyRelief) {
        // Roll the wooded and grassland shoulders back from the shore.
        // Use continuous climate fields, leaving active channels, sand
        // ridges and the high range to their own erosion models.
        double lowland=smooth(8.,30.,height)*smooth(172.,99.,height)*smooth(.96,.24,orogen)
                      *smooth(.24,.455,humidity)*smooth(.15,.25,heat)
                      *smooth(.32,0.,dune)*smooth(.17,0.,river);
        if (lowland>0.) {
            Vec grade;
            double rise=noiseSlope((p*.80+q*.20)/259.,planet.seed+501u*19531u,&grade,true);
            // Bend shallow drains along the broad hill's contour. Let the
            // bend die away smoothly where there is no preferred direction.
            Vec along=cross(n,grade);
            along=along/sqrt(.38+along.length2());
            Vec reach=p*.66+q*.34+along*(43.*mass);
            double valley=f(reach,134.,502);
            double branch=f(reach+(r-q)+along*(21.*valley),63.,503);
            double bank=fabs(valley+.24*branch);
            double hollow=1.-smooth(.0,.29+.11*mass,bank);
            double shoulder=smooth(.0,.54,bank)*(1.-smooth(.54,1.04,bank));
            double wet=smooth(.37,.79,humidity);
            double runoff=smooth(-.54,.42,branch-.27*rise)*(.69+1.35*wet);
            // Open grasslands keep longer uninterrupted slopes. Wetter
            // woods have a little more relief and deeper, broken swales.
            double rolls=(4.2+1.65*wet)*rise+1.84*shoulder-.69-runoff*hollow;
            double shift=rolls-grass*(.46-.21*wet)*(hillock+drift);
            // Ease into a four-metre limit without clipping the crowns.
            height+=lowland*shift/sqrt(1.+shift*shift/16.);
        }
    }
    if (planet.weathered)
        height-=frostRetreat(p,planet.seed,height,rock*inland*(1.-grass),orogen,heat,humidity,river,dune,wash);
    // Below the old 4 km radius limit the same continental profile is
    // squeezed into much less ground. Scale the bed before edits so the
    // grade stays walkable, while brush strokes and buildings stay in metres.
    if (planet.radius<4000. && planet.continents) height*=planet.radius/4000.;
    if (wide) {
        height+=foothills;
        // Temperature falls with altitude. Keep low-latitude tree lines
        // higher than those shared by the maritime and subpolar ranges.
        heat=std::max(0.,heat-.000091*std::max(0.,height-100.));
    } else if (climate) heat=std::max(0.,heat-.00117*std::max(0.,height-65.));
    return {height, wash*inland*(1.-dune), rock*inland*(1.-grass)*(1.-dune), heat, humidity, river, dune,
            climate ? fabs(n.y) : -1., maritime, wide};
}
#include "basin.inl"

// Randomized 3-D lattice corners inside a thin shell project to circular
// impacts on the sphere. No UV seam or pole singularity. With <= .2 jitter
// and < .76 cell reach the eight adjacent corners cover every contributor.
static Sample lunarSample(const Planet& p, Vec n) {
    Vec point=n*p.radius;
    const double relief=lunarRelief(p);
    const double broad=noise(n*3.7,p.seed+315u)+.42*noise(n*9.3,p.seed+773u);
    const double stone=noise(n*33.,p.seed+988u);
    const bool highlands=p.biomeMask & (1<<int(Habitat::Alpine));
    double basalt=smooth(-.47,.37,broad+.21*stone);
    if(!highlands) basalt=.36+.52*basalt;
    double height=(.69-.19*basalt+.055*stone)*relief;
    double ejecta=0., floor=0.;
    auto impacts=[&](double cell, uint32_t salt, double density) {
        const double grid=p.radius/cell;
        const Vec here=n*grid;
        const int i=int(std::floor(here.x)),j=int(std::floor(here.y)),k=int(std::floor(here.z));
        const double wear=noise(here*11.,p.seed+salt);
        for (int corner=0;corner<8;++corner) {
            int x=i+(corner&1),y=j+((corner>>1)&1),z=k+(corner>>2);
            uint32_t key=hash32((p.seed+salt) ^ (uint32_t(x)*0x9e3779b1u) ^
                                (uint32_t(y)*0xbf58476du) ^ (uint32_t(z)*0x94d049bbu));
            auto offset=[](uint32_t h) {return double(h&255u)*(.4/255.)-.2;};
            Vec center{x+offset(key),y+offset(key>>8),z+offset(key>>16)};
            if ((center-here).length2()>.76*.76) continue;
            double depth=center.length();
            double weight=1.-smooth(.18,.33,std::abs(depth-grid));
            if (weight<=0.) continue;
            const auto ageSeed=hash32(key^0x890e7d51u);
            if(double(ageSeed&65535u)/65536.>=density) continue;
            // Older, partly buried impacts retain a wide depression but
            // only broken fragments of the bright rim and ejecta blanket.
            const double fresh=double(ageSeed>>16)/65535.;
            const double warp=1.+(.10-.071*fresh)*wear;
            const double size=.148+.183*double(key>>24)/255.;
            double d=(center*(grid/depth)-here).length()*warp/size;
            if (d>=1.72) continue;
            double radius=size*cell;
            double bowl=1.-smooth(.26,.97,d);
            double rim=smooth(.71,.98,d)*(1.-smooth(.98,1.37,d));
            double peak=(1.-smooth(.04,.27,d))*smooth(30.,140.,radius);
            double drop=std::min(radius*.245,relief*.205)*(.54+.46*fresh);
            height+=weight*drop*((.18+.32*fresh+.17*wear)*rim-bowl+.30*peak);
            floor=std::max(floor,bowl*weight);
            double apron=smooth(.78,1.01,d)*(1.-smooth(1.,1.72,d));
            const double rays=noise(here*23.,salt+56u)*.31+.34*wear;
            ejecta=std::max(ejecta,weight*(.22+.78*fresh)*(.59*rim+.41*apron+.43*peak)*(1.+rays));
        }
    };
    impacts(.46*p.radius,614u,.97);
    impacts(.105*p.radius,871u,.82);
    if (p.radius>900.) impacts(std::min(.031*p.radius,1360.),219u,.66);
    if (p.radius>3600.) impacts(std::min(.007*p.radius,210.),1229u,.58);
    if (p.radius>14500.) impacts(48.,750u,.49);
    impacts(17.3,523u,.18);

    // Anisotropic drifts follow broad changes in relief. Warp in 3D so
    // there is no preferred latitude or discontinuity across a chart edge.
    const Vec drift=unit(Vec{.71,.34,-.52}+Vec{.3,-.3,.3}*noise(n*2.,p.seed+363u));
    const Vec q=point+Vec{13.,-12.,9.}*noise(point/68.,p.seed+577u);
    const double ridges=noiseSlope(q/67.+drift*(dot(q,drift)/32.),p.seed+591u,nullptr,true);
    const double shoulders=noiseSlope(q/174.,p.seed+839u,nullptr,true);
    const double drifts=(.78+.22*basalt)*(1.-.67*floor);
    height+=drifts*(std::min(7.,relief*.13)*(ridges+.27*ridges*ridges)+
                    std::min(17.,relief*.21)*shoulders);
    double outcrop=noise(point/82.,p.seed+42u);
    double rubble=noise(point/13.,p.seed+51u);
    double roughness=.83-.42*basalt-.25*floor+.51*ejecta;
    height+=roughness*(std::min(4.2,relief*.06)*outcrop+.59*rubble+
                       .105*noise(point/2.6,p.seed+91u)+.027*noise(point/.64,p.seed+83u));
    Sample result{};
    result.height=height;
    result.rock=std::clamp(basalt*.86+floor*.18-.20*ejecta+.115*outcrop+.078*rubble+.11*ridges+.065*shoulders,0.,1.);
    result.wash=std::clamp(ejecta*(1.+.18*stone+.13*rubble),0.,1.);
    result.latitude=std::abs(n.y);
    result.heat=.32;
    return result;
}

Sample sample(const Planet& planet, Vec n) {
    Sample result = planet.lunar ? lunarSample(planet,n) :
                    planet.basin && planet.regional ? basin::landform(planet,n) : seededSample(planet,n);
    result.biomeMask=planet.biomeMask;
    if (planet.terrain && planet.terrain->count != planet.terrain->masks)
        result.height = planet.terrain->height(n*planet.radius, result.height);
    if (planet.lunar) result.height=std::max(1.2,result.height);
    return result;
}
double walkRadius(const Planet& p, Vec up, double terrain) {
    double support = terrain;
    scenery::scatterCells(p, up, scenery::boulderGrid, 2.2, scenery::boulderLayer,
                          [&](Vec n, double distance, double, double value, scenery::Random rng) {
                              double width = scenery::boulderWidth(value);
                              if (distance > width * 1.55)
                                  return;
                              Frame frame = northFrame(n);
                              Vec ray = frame.local(up);
                              const auto ground=sample(p,n);
                              if (ground.dune>=.5) return;
                              double base = p.radius + ground.height;
                              Vec foot = ray * (base / ray.y);
                              // Intersect the radial foot ray with the actual crown and bevel triangles.
                              scenery::stone({}, width, rng, 0, [&](Vec a, Vec b, Vec c, Vec) {
                                  Vec edge = b - a, other = c - a, normal = cross(edge, other);
                                  double denom = dot(normal, ray);
                                  if (fabs(denom) < 1.e-10)
                                      return;
                                  Vec offset = Vec{foot.x, 0, foot.z} - a;
                                  double u = dot(cross(offset, other), ray) / denom;
                                  double v = dot(cross(edge, offset), ray) / denom;
                                  if (u >= -1.e-8 && v >= -1.e-8 && u + v <= 1.00000001)
                                      support =
                                          std::max(support, base / ray.y - dot(normal, offset) / denom);
                              });
                          });
    return support;
}
double walkRadius(const Planet& p, Vec up) {
    return walkRadius(p, up, p.radius + sample(p, up).height);
}

namespace {
constexpr double bodyHeight = 1.8, stepHeight = .41;
constexpr double gravity = 20., jumpSpeed = 6.9, terminalSpeed = 26.;

// Doorways are compound solids. Generated boxes never enter a world save,
// the stream or the spatial index. Each query retains its parent object ID.
Block doorLeaf(const Block& b, const Doorway& d, double side) {
    const Frame local=d.swing(side,doorOpen(b,d.loft) ? doorArc : 0.);
    const Vec center=d.pivot(side)+local.world({-side*d.leafWidth()*.5,d.bottom()+d.height*.5,0});
    const Frame axes{b.axes.world(local.x),b.axes.y,b.axes.world(local.z)};
    return {b.id,b.center+b.axes.world(center),axes,1.,0,0,{d.leafWidth(),d.height,.3*d.wall}};
}
template<class Predicate>
bool eachSolid(const Block& b, const Predicate& test) {
    if (!hasDoor(b)) return test(b);
    const auto d=doorway(b);
    const auto h=d.half;
    auto box=[&](Vec lo, Vec hi) {
        return test(Block{b.id,b.center+b.axes.world((lo+hi)*.5),b.axes,1.,0,0,hi-lo});
    };
    const double front=d.z-d.wall, edge=d.width*.5;
    if (aFrameCabin(b.finish/2)) {
        if (cabinShell(b,d,test)) return true;
    } else {
        if (tower(b.finish/2)) {
            if (box({-h.x,-h.y,-h.z},{h.x,d.bottom(),h.z}) ||
                box({-h.x,towerCeiling(b),-h.z},h) ||
                box({-h.x,-h.y,-h.z},{h.x,h.y,-h.z+d.wall}) ||
                box({-h.x,-h.y,-h.z},{-h.x+d.wall,h.y,h.z}) ||
                box({h.x-d.wall,-h.y,-h.z},h)) return true;
        } else if (box({-h.x,-h.y,front},{h.x,d.bottom(),h.z})) return true;
        if (box({-h.x,-h.y,front},{-edge,h.y,h.z}) ||
            box({edge,-h.y,front},h) ||
            box({-edge,d.bottom()+d.height,front},{edge,h.y,h.z})) return true;
    }
    // Use a continuous closed surface so the centre seam remains clickable
    // even after rounding on a distant part of a large planet.
    auto leaves=[&](const Doorway& frame) {
        if (!doorOpen(b,frame.loft))
            return box({-edge,frame.bottom(),frame.hinge()-.15*frame.wall},
                       {edge,frame.bottom()+frame.height,frame.hinge()+.15*frame.wall});
        return test(doorLeaf(b,frame,-1.)) || (!frame.single && test(doorLeaf(b,frame,1.)));
    };
    return leaves(d) || (aFrameCabin(b.finish/2) && leaves(doorway(b,true)));
}

// The extended panel can project well beyond the original thin frame.
double solidRadius2(const Block& b) {
    if (!doorOpen(b) && !doorOpen(b,true)) return b.halfExtents().length2();
    const auto d=doorway(b);
    const double z=std::max(d.half.z,d.z+d.leafWidth());
    return d.half.x*d.half.x+d.half.y*d.half.y+z*z;
}

// A box swept by a disk in the object's XZ plane. Trim only round props,
// leaving walls, decks and rectangular furniture flush along every edge.
struct Footprint {
    Vec core;
    double radius;

    Vec separation(Vec local) const {
        return {local.x - std::clamp(local.x, -core.x, core.x), 0,
                local.z - std::clamp(local.z, -core.z, core.z)};
    }
    bool contains(Vec local, double width) const {
        return separation(local).length2() < (radius + width) * (radius + width);
    }
    double support(Vec axis) const {
        double reach = core.x * fabs(axis.x) + core.y * fabs(axis.y) + core.z * fabs(axis.z);
        return radius ? reach + radius * sqrt(axis.x * axis.x + axis.z * axis.z) : reach;
    }
};
Footprint footprint(const Block& o) {
    Vec r = o.collisionHalf();
    int slot = o.finish / 2;
    int kind = slot > litTable ? assets[slot].kind : 0;
    // Compact decor includes the bentwood seats, cafe tables and fountain.
    // Long decor such as the trellis retains its rectangular footprint.
    double minor = std::min(r.x, r.z);
    bool roundDecor = kind == 21 && std::max(r.x, r.z) <= 1.2 * minor;
    if (slot == 3 || slot == 4 || diffuser(slot) || kind == 22 || kind == 23 || roundDecor)
        return {{r.x - minor, r.y, r.z - minor}, minor};
    return {r, 0.};
}
// Intersect the vertical line through a player's feet with the tilted box
// expanded by the player's horizontal disk. The interval gives both the
// floor and ceiling. The shortest horizontal escape gives the wall slide.
struct Contact {
    double low = -1.e9, high = 1.e9, depth = 1.e9;
    Vec push;
};
bool tiltedContact(const Block& o, Vec delta, Vec up, double width, double step, Contact& hit) {
    auto shape = footprint(o);
    auto test = [&](Vec axis) {
        double side = dot(delta, axis), vertical = dot(axis, up);
        Vec flat = axis - up * vertical;
        double length = flat.length();
        double reach = shape.support(o.axes.local(axis)) + width * length;
        if (fabs(vertical) < 1.e-8) {
            if (fabs(side) >= reach) return false;
        } else {
            double a = (-reach - side) / vertical, b = (reach - side) / vertical;
            hit.low = std::max(hit.low, std::min(a, b));
            hit.high = std::min(hit.high, std::max(a, b));
            if (hit.low >= hit.high) return false;
        }
        if (length > 1.e-8) {
            double middle = side + vertical * ((step + bodyHeight) * .5);
            double depth = (reach + fabs(vertical) * ((bodyHeight - step) * .5) - fabs(middle)) / length;
            if (depth < hit.depth) {
                hit.depth = depth;
                hit.push = flat * (std::copysign(depth + .00001, middle) / length);
            }
        }
        return true;
    };
    if (!test(up)) return false;
    for (Vec axis : {o.axes.x, o.axes.y, o.axes.z}) {
        if (!test(axis)) return false;
        Vec edge = cross(up, axis);
        if (edge.length2() > 1.e-12 && !test(unit(edge))) return false;
    }
    // Round off the corners of the horizontal footprint.
    Vec r = shape.core;
    for (double x : {-r.x, r.x})
        for (double y : {-r.y, r.y})
            for (double z : {-r.z, r.z}) {
                Vec corner = delta - o.axes.world({x, y, z});
                Vec normal = corner - up * dot(up, corner);
                if (normal.length2() > 1.e-12 && !test(unit(normal))) return false;
            }
    return true;
}
struct Floor {
    double terrain, bottom, ceiling;
    bool blocked = false;
};
// Walk the radial line through the player's feet. Only consider surfaces on
// the correct side of the player, even when a fast fall crosses a thin tile.
Floor clearance(const Planet& planet, Vec up, double height, double terrain, const Blocks& blocks, double step) {
    Floor result{terrain, terrain, 1.e12};
    // The same rock can support a walker on its roof and leave clear
    // headroom in the passage below. Reject lateral entry into a pier.
    arenite::intervals(planet, up*height, bodyWidth, [&](double low, double high) {
        if (high <= height + step + .00001)
            result.bottom = std::max(result.bottom, high);
        else if (low >= height + bodyHeight - .00001)
            result.ceiling = std::min(result.ceiling, low - bodyHeight - .0001);
        else {
            result.blocked = true;
            // Recover a body spawned or teleported inside the rock.
            result.bottom = std::max(result.bottom, high);
        }
    });
    auto probe=[&](const Block& o) {
        const Vec delta=up*height-o.center;
        double align = dot(o.axes.y, up);
        if (align < .99995) {
            Contact c;
            if (!tiltedContact(o, delta, up, bodyWidth, step, c)) return false;
            if (c.high <= step + .00001)
                result.bottom = std::max(result.bottom, height + c.high);
            else if (c.low >= bodyHeight - .00001)
                result.ceiling = std::min(result.ceiling, height + c.low - bodyHeight - .0001);
            return false;
        }
        Vec local = o.axes.local(delta);
        auto shape = footprint(o);
        if (!shape.contains(local, bodyWidth))
            return false;
        double top = height + (shape.core.y - local.y) / align;
        double underside = height + (-shape.core.y - local.y) / align;
        if (top <= height + step + .00001)
            result.bottom = std::max(result.bottom, top);
        else if (underside >= height + bodyHeight - .00001)
            result.ceiling = std::min(result.ceiling, underside - bodyHeight - .0001);
        return false;
    };
    for (const auto& o : blocks) {
        if (foliage(o.finish/2)) continue;
        const double d2=(up*height-o.center).length2();
        if (d2>100. && d2>2.*solidRadius2(o)+12.) continue;
        eachSolid(o,probe);
    }
    return result;
}

// Project the attempted move out of the wall, retaining the full component
// along it. Resolve the deepest contact first so internal corners between
// adjoining cubes don't deflect the player on a continuous flat face.
bool slide(Vec& target, const Blocks& blocks, double step) {
    for (int pass = 0; pass < 5; ++pass) {
        Vec up = unit(target);
        Vec correction;
        double deepest = 0;
        auto blocked=[&](const Block& o) {
            Vec delta = target - o.center;
            if (dot(o.axes.y, up) < .99995) {
                Contact c;
                if (tiltedContact(o, delta, up, bodyWidth, step, c) && c.high > step + .00001 &&
                    c.low < bodyHeight && c.depth > deepest) {
                    deepest = c.depth;
                    correction = c.push;
                }
                return false;
            }
            Vec a = o.axes.local(delta);
            auto shape = footprint(o);
            double half = shape.core.y;
            if (a.y >= half - step - .00001 || a.y + bodyHeight <= -half)
                return false;
            Vec offset = shape.separation(a);
            double radius = bodyWidth + shape.radius;
            double d2 = offset.length2();
            if (d2 >= radius * radius)
                return false;
            if (d2 < 1.e-16)
                return true;
            double distance = sqrt(d2);
            if (radius - distance > deepest) {
                deepest = radius - distance;
                correction = o.axes.world(offset) * ((deepest + .00001) / distance);
            }
            return false;
        };
        for (const auto& o : blocks) {
            if (foliage(o.finish/2)) continue;
            const double d2=(target-o.center).length2();
            if (d2>100. && d2>2.*solidRadius2(o)+12.) continue;
            if (eachSolid(o,blocked)) return false;
        }
        if (deepest == 0)
            return true;
        target = target + correction;
    }
    return false;
}
} // namespace
bool doorHit(const Block& b, Vec worldPoint,bool loft) {
    if (loft ? !aFrameCabin(b.finish/2) : !hasDoor(b)) return false;
    const auto d=doorway(b,loft);
    const auto p=b.axes.local(worldPoint-b.center);
    if (p.y<d.bottom()-.06 || p.y>d.bottom()+d.height+.12) return false;
    // Either jamb remains operable when the leaves are seen edge-on.
    if (fabs(p.x)<=d.width*.5+.14 && p.z>=d.z-d.wall-.02 && p.z<=d.z+.02) return true;
    if (!doorOpen(b,loft)) return false;
    return doorLeaf(b,d,-1.).withinReach(worldPoint,.065) ||
           (!d.single && doorLeaf(b,d,1.).withinReach(worldPoint,.065));
}
bool doorBlocked(const Block& b, Vec feet,bool loft) {
    if (loft ? !aFrameCabin(b.finish/2) : !hasDoor(b)) return false;
    const auto d=doorway(b,loft);
    // Instant switch. Only a body at the *destination* of a panel
    // obstructs it. Somebody directly in front can always open it.
    Block next=b;
    toggleDoor(next,loft);
    return doorLeaf(next,d,-1.).overlaps(feet) ||
           (!d.single && doorLeaf(next,d,1.).overlaps(feet));
}
bool Block::overlaps(Vec feet, double width) const {
    if (foliage(finish / 2)) return false;
    Vec delta = feet - center;
    if (delta.length2() > 100. && delta.length2() > 2.*solidRadius2(*this)+12.) return false;
    if (hasDoor(*this)) return eachSolid(*this,[&](const Block& part){return part.overlaps(feet,width);});
    Vec up = unit(feet);
    if (dot(axes.y, up) < .99995) {
        Contact c;
        return tiltedContact(*this, delta, up, width, .035, c) && c.high > .035 && c.low < bodyHeight;
    }
    Vec a = axes.local(delta);
    auto shape = footprint(*this);
    return a.y < shape.core.y - .035 && a.y + bodyHeight > -shape.core.y &&
           shape.contains(a, width);
}
static void stepBody(Body& b, const Motion& m, const Planet& p, const Blocks& blocks,
                     const Vec* displacement) {
    if (m.flying) {
        // Keep level flight tangent to the planet as the radial axis changes.
        const auto& a = b.axes;
        Vec f = a.forward(m.yaw), travel = f * m.forward + cross(f, a.y) * m.strafe;
        double height = b.foot.length();
        auto bounds = clearance(p, a.y, height, walkRadius(p, a.y), blocks, 0);
        double top = std::min(p.radius + p.flightLimit(), bounds.ceiling);
        if (top < bounds.bottom)
            return;
        height = std::clamp(height + m.vertical * 8. * tick, bounds.bottom, top);
        Vec foot = a.y * height;
        Vec target = foot + unit(travel) * (std::max(10., p.sprint) * tick);
        if (slide(target, blocks, 0)) {
            auto next = unit(target);
            const auto nextBounds = clearance(p, next, height, walkRadius(p, next), blocks, 0);
            if (!nextBounds.blocked && nextBounds.bottom <= height + .0001 && height <= nextBounds.ceiling + .0001)
                foot = next * height;
        }
        b = {orient(unit(foot), a.x), foot, {}};
        return;
    }
    const bool launch = (m.waterJump || b.jumpBuffer > 0) && b.atSurface(p);
    if (b.swimming(p) && !launch) {
        auto& a = b.axes;
        Vec forward = a.forward(m.yaw);
        double depth = p.radius - b.foot.length();
        Vec desired = forward * (m.forward * cos(m.pitch)) + cross(forward, a.y) * m.strafe;
        if (desired.length2() > 1)
            desired = unit(desired);
        desired = desired * (m.sprint ? 5.1 : 3.15);
        double vertical = m.vertical ? m.vertical * 2.85 : m.forward * sin(m.pitch) * 3.15;
        if (!m.vertical && std::abs(vertical) < .86)
            vertical = 0;
        double buoyancy = vertical == 0 ? std::clamp((depth - 1.28) * 3., -.85, .43) : 0.;
        Vec v = b.velocity * .906 + (desired + a.y * (vertical + buoyancy)) * .094;
        Vec target = b.foot + v * tick;
        // Keep a surfaced swimmer alongside the lip of thin docks. Sliding
        // this probe also keeps the tangent component along the quay. Diving
        // deliberately still lets you swim under a floating platform.
        if (!blocks.empty()) {
            const double reach = depth <= 1.55 && vertical >= 0 ? depth - .65 : 0.;
            Vec probe = target + a.y * reach;
            Vec start = probe;
            if (slide(probe, blocks, 0.) && (probe-start).length() <= tick*v.length()+.001)
                target = target + (probe-start);
        }
        Vec up = unit(target);
        double bed = walkRadius(p, up);
        double radius = std::max(bed, std::min(p.radius - 1.23, target.length()));
        Vec foot = up * radius;
        auto blocked = [&](Vec pos) {
            return std::any_of(blocks.begin(), blocks.end(),
                               [&](const Block& o) { return o.overlaps(pos); });
        };
        if (blocked(foot)) {
            // Slide along a submerged wall or the underside of a pier.
            Vec horizontal = up * std::max(bed, b.foot.length());
            if (!blocked(horizontal)) {
                foot = horizontal;
                v = v - up * dot(v, up);
            } else {
                foot = a.y * std::max(walkRadius(p, a.y),
                                      std::min(p.radius - 1.23, b.foot.length() + dot(v, a.y) * tick));
                if (blocked(foot)) {
                    b.velocity = {};
                    return;
                }
                up = a.y;
                v = up * dot(v, up);
            }
        }
        if (foot.length() >= p.radius - 1.12)
            v = {};
        else if (radius == bed || radius >= p.radius - 1.23)
            v = v - up * dot(v, up);
        b = {orient(up, a.x), foot, v};
        return;
    }
    const Vec up = b.axes.y;
    const double start = b.foot.length();
    const double bare = p.radius + sample(p, up).height;
    const Floor here = clearance(p, up, start, walkRadius(p, up, bare), blocks, .035);
    const bool grounded = start <= here.bottom + .0001 && b.velocity.length2() < 1.e-10;
    // Consume a press only after the physics sweep finds a valid takeoff.
    // Prediction, replay and the server all buffer the same single edge.
    const int request = m.vertical > 0 ? Body::bufferTicks : b.jumpBuffer;
    const bool jumping = launch || ((grounded || b.jumpGrace > 0) && request > 0);
    const bool walking = grounded && !jumping;
    if (walking && !m.forward && !m.strafe && fabs(start - here.bottom) < .00001)
        return;
    // Give all swimmers the same crest relative to the waterline. The
    // ordinary swept jump still handles ceilings, sides and landing.
    constexpr double waterJumpHeight = 1.02;
    double speed = launch ? sqrt(2. * gravity * (p.radius - start + waterJumpHeight)) :
                   jumping ? jumpSpeed : dot(b.velocity, up);
    // Integrate exactly for one fixed tick, then sweep to the first floor
    // or ceiling. Keep a downward velocity at a ceiling to resume falling.
    double nextSpeed = std::max(-terminalSpeed, speed - gravity * tick);
    double height = start + (speed + nextSpeed) * (.5 * tick);
    if (height >= here.ceiling) {
        height = here.ceiling;
        nextSpeed = -gravity * tick * .5;
    }
    const bool landed = height <= here.bottom;
    if (landed) {
        height = here.bottom;
        nextSpeed = 0.;
    }
    Vec nextUp = up;
    double floor = here.bottom;
    if (m.forward || m.strafe) {
        Vec f = b.axes.forward(m.yaw);
        Vec d = displacement ? *displacement :
            unit(f * m.forward + cross(f, up) * m.strafe) * ((m.sprint ? p.sprint : p.walk) * tick);
        // Measure the local grade across the direction of travel as well as
        // along it. Traversing diagonally must not bypass the scramble limit.
        double land = p.radius + sample(p, unit(b.foot + d)).height;
        const double run = d.length();
        constexpr double maxGrade = 1.45; // about 55 degrees
        if (run > 1.e-8 && land > bare + .000001 && (land > start - .045 || !walking)) {
            Vec across = unit(cross(up, d));
            Vec mid = b.foot + d * .5;
            double rise = (land - bare) / run;
            double side = (sample(p, unit(mid + across * .10)).height -
                           sample(p, unit(mid - across * .10)).height) /
                          .20;
            Vec slope = d * (rise / run) + across * side;
            if (slope.length2() > maxGrade * maxGrade) {
                d = d - slope * (dot(slope, d) / slope.length2());
                land = p.radius + sample(p, unit(b.foot + d)).height;
                if (land > bare + .001)
                    d = {};
            }
        }
        if (walking && fabs(start - here.terrain) < .04 && d.length2() > 1.e-12) {
            double rise = walkRadius(p, unit(b.foot + d), land) - start;
            double grade = rise / d.length();
            if (grade > -1.5 && fabs(grade) > .24) {
                // Trade speed for short, hand-assisted steps up steep banks.
                // Leave descents and ordinary walks at their surface speed.
                double pace = 1.-.49*smooth(.68,1.36,(land-bare)/d.length());
                d = d * (pace / sqrt(1.+grade*grade));
            }
        }
        const double step = walking ? stepHeight : 0.;
        Vec target = up * height + d;
        // A thin deck can initially be above the head. Until the rising
        // body reaches its lip, continue the surface probe so forward
        // input cannot carry the swimmer underneath during takeoff.
        if (p.ocean && !p.lunar && nextSpeed > 0. && height < p.radius-.65) {
            Vec probe = up * (p.radius-.65) + d;
            Vec startProbe = probe;
            if (slide(probe,blocks,0.) && (probe-startProbe).length() <= d.length()+.001)
                target = target + (probe-startProbe);
        }
        if (slide(target, blocks, step)) {
            Vec direction = unit(target);
            double finalLand = p.radius + sample(p, direction).height;
            double terrain = walkRadius(p, direction, finalLand);
            Floor there = clearance(p, direction, height, terrain, blocks, step);
            // A low ceiling can prevent a step up. Do not embed the head
            // in an overhang, even when approaching on a steep slope.
            // A rising foot meeting the side of a boulder or an uphill
            // step should keep ascending, not land on the first jump tick.
            if (!there.blocked && (nextSpeed <= 0. || there.bottom < height) && there.bottom <= there.ceiling &&
                finalLand <= std::max(height, bare) + (target - up * height).length() * maxGrade + .001 &&
                (walking || terrain <= height + .18)) {
                nextUp = direction;
                floor = there.bottom;
            }
        }
    }
    // A landing at the old position must follow the new support too.
    // Otherwise a descending walker can hover millimetres above the
    // ground with zero velocity on every tick, unable to jump.
    if (height <= floor || (landed && height - floor <= .16)) {
        height = floor;
        nextSpeed = 0.;
    } else if (landed) {
        height = std::max(floor, height - .5 * gravity * tick * tick);
        nextSpeed = -gravity * tick;
    }
    if (p.ocean && !p.lunar && height < p.radius - 1.12 && nextSpeed <= 0.) {
        // Don't lift a swimmer through a low overhang after a blocked jump.
        // The swim solver handles buoyancy when the head is below a deck.
        if (start >= p.radius - 1.12)
            height = std::max(height, p.radius - 1.23);
        nextSpeed = 0.;
    }
    // Only stepping off support starts grace. A jump consumes it, even
    // if the player immediately hits a ceiling. Never refresh it in free fall.
    int grace = 0;
    if (!jumping && nextSpeed < 0.)
        grace = landed ? Body::graceTicks : std::max(0,b.jumpGrace-1);
    const int buffered = jumping ? 0 : std::max(0,request-1);
    b = {orient(nextUp, b.axes.x), nextUp * height, nextUp * nextSpeed, grace, buffered};
}

void move(Body& b, const Motion& m, const Planet& p, const Blocks& blocks) {
    stepBody(b,m,p,blocks,nullptr);
}

// Resolve horizontal contact in the local tangent plane. The same solver runs
// on predicted copies and on the server's authoritative bodies.
void moveAmong(Body& b, const Motion& m, const Planet& p, const Blocks& blocks,
               const std::vector<Body*>& neighbors) {
    if (neighbors.empty() || m.flying || b.swimming(p) || (!m.forward && !m.strafe))
        return move(b,m,p,blocks);
    constexpr double separation = .68;
    const Vec up = b.axes.y, f = b.axes.forward(m.yaw);
    const double speed = (m.sprint ? p.sprint : p.walk)*tick;
    Vec step = unit(f*m.forward + cross(f,up)*m.strafe)*speed;
    auto horizontal = [&](Vec d) { return d-up*dot(d,up); };
    auto clear = [&](const Body& from, const Body& to) {
        for (const auto* other : neighbors) {
            if (other == &from || fabs(dot(other->foot-to.foot,up)) > 1.62) continue;
            double before = horizontal(from.foot-other->foot).length2();
            double after = horizontal(to.foot-other->foot).length2();
            if (after + 1.e-6 < std::min(before,separation*separation)) return false;
        }
        return true;
    };
    for (Body* other : neighbors) {
        Vec delta = other->foot-b.foot;
        if (fabs(dot(delta,up)) > 1.62) continue;
        Vec axis = horizontal(delta);
        double gap = axis.length();
        if (gap < 1.e-5 || gap >= separation+speed) continue;
        Vec toward = axis/gap;
        double normal = dot(step,toward);
        double space = std::max(0.,gap-separation);
        if (normal <= space) continue;
        // A small, resisted shove. Use the regular terrain and block sweeps,
        // and never displace a bystander off a ledge or into somebody else.
        if (other->velocity.length2() < 1.e-10 && !other->swimming(p) && b.velocity.length2() < 1.e-10) {
            Body pushed = *other;
            Motion nudge;
            nudge.forward = 1;
            Vec push = toward*std::min(.30*tick,(normal-space)*.08);
            stepBody(pushed,nudge,p,blocks,&push);
            Vec shift = pushed.foot-other->foot;
            if (shift.length2() < .0004 && pushed.velocity.length2() < 1.e-10 && clear(*other,pushed)) {
                *other = pushed;
                space += std::max(0.,dot(shift,toward));
            }
        }
        // Keep tangential input. Break an exact head-on tie consistently
        // toward the walker's right, then follow the clear side around.
        Vec side = cross(toward,up);
        double across = dot(step,side);
        double glide = std::min(speed*.82, fabs(across)+.31*(normal-space));
        step = toward*space + side*(across < -1.e-6 ? -glide : glide);
        if (step.length2()>speed*speed) step = unit(step)*speed;
    }
    Body trial = b;
    stepBody(trial,m,p,blocks,&step);
    if (clear(b,trial)) b = trial;
    else {
        Motion vertical = m;
        vertical.forward = vertical.strafe = 0;
        move(b,vertical,p,blocks);
    }
}

Body spawn(const Planet& p, uint32_t entropy, const Blocks& blocks) {
    if (p.ocean && !p.lunar) {
        for (int retry = 0; retry < 8; ++retry) {
            auto site = destination(p, Region::Coast, entropy + retry);
            if (std::none_of(blocks.begin(), blocks.end(),
                             [&](const Block& obj) { return obj.overlaps(site.foot, 1); }))
                return site;
        }
    }
    std::mt19937 rng(entropy);
    auto random = [&]() { return rng() * (1. / 4294967296.); };
    Body best{};
    double record = -1e10;
    // Favour a walkable overlook facing an open valley. Keep a fresh random
    // set of candidates on every connection, even with the same terrain seed.
    for (int i = 0; i < 96; ++i) {
        double y = random() * 2 - 1, a = random() * 6.2831853, r = sqrt(1 - y * y);
        Vec n = {r * sin(a), y, r * cos(a)};
        Frame axes = northFrame(n);
        Vec base = surface(p, n);
        bool blocked = false;
        for (auto& obj : blocks)
            if (obj.overlaps(base, 1))
                blocked = true;
        if (blocked)
            continue;
        auto rise = [&](double x, double z) {
            return dot(surface(p, unit(base + axes.x * x + axes.z * z)) - base, n);
        };
        double slope = hypot(rise(1, 0), rise(0, 1)) + .3 * fabs(rise(0, -3));
        double view = 0;
        for (double x : {-.58, 0., .45}) {
            for (double d : {8., 40., 125., 310.}) {
                double h = rise(x * d, -d) / d;
                view += std::clamp(-h, -.4, .24);
            }
        }
        double score = view - 3 * slope + random() * .51;
        if (score > record) {
            best = {axes, base};
            record = score;
        }
    }
    best.foot = best.axes.y * walkRadius(p, best.axes.y);
    return best;
}

// Search only a sparse, repeatable set of points. No global height or biome map.
Body destination(const Planet& p, Region region, uint32_t variant) {
    if (!p.ocean || p.lunar)
        return spawn(p, hash32(p.seed + variant + uint32_t(region)), {});
    std::mt19937 rng(hash32(p.seed + variant + uint32_t(region) * 311u));
    auto random = [&]() { return rng() * (1. / 4294967296.); };
    bool beach = region == Region::Coast || region == Region::Island;
    const bool dunes=region==Region::Dunes && p.continents;
    const bool panorama=p.largeWorld() && region==Region::Alpine;
    const int attempts=panorama ? 16000 : dunes ? 24000 : beach ? (variant ? 2600 : 18000) : 2400;
    int strong=0;
    double top = -1e9;
    Body best{};
    for (int i = 0; i < attempts && strong<16; ++i) {
        double y = (random() * 2 - 1)*(dunes ? .49 : 1.), a = random() * 6.2831853, r = sqrt(1 - y * y);
        Vec n = {r * sin(a), y, r * cos(a)};
        auto s = sample(p, n);
        if (s.height < .7 || (panorama && s.height<top-1800.))
            continue;
        Frame frame = northFrame(n);
        Vec foot = n * (p.radius + s.height);
        auto at = [&](double x, double z) {
            return sample(p, unit(foot + frame.x * x + frame.z * z)).height;
        };
        double score = 0;
        if (dunes) {
            if (s.dune<=0. && top>0.) continue;
            if (s.dune>.98) ++strong;
            // Look diagonally upwind across a flat trough. Prefer sites
            // with a second ridge in view and room to start driving.
            const Vec wind=duneWind(n);
            Vec front=unit(cross(n,wind)*1.14-wind);
            frame=orient(n,cross(front,n));
            const double slope=hypot(at(1,0)-s.height,at(0,1)-s.height);
            const auto near=sample(p,unit(foot+front*58.));
            const auto far=sample(p,unit(foot+front*192.));
            score=s.dune*80.+12.*near.dune+9.*far.dune-66.*slope
                +std::clamp(near.height-s.height,-12.,12.)*.44;
            if (p.basinRanges() && s.dune>.80 && slope<.32) {
                // Point the arrival view across open sand to a ridge above
                // the nearer crests. Only rank the handful of good sites.
                double bestView=0.;
                Frame bestFrame=frame;
                for (int j=0;j<8;j++) {
                    Vec look=frame.forward(j*.7853981633974483);
                    auto grade=[&](double meters) {
                        return (surface(p,unit(foot+look*meters)).length()-foot.length()-2.)/meters;
                    };
                    double lip=std::max({.02,grade(70.),grade(221.),grade(590.)});
                    double wall=std::max({grade(1750.),grade(3500.),grade(7100.)});
                    double value=std::clamp(wall-lip,0.,.41);
                    if (value>bestView) { bestView=value; bestFrame=orient(n,cross(look,n)); }
                }
                score+=bestView*100.;
                frame=bestFrame;
            }
        } else if (beach) {
            if (s.height > 12)
                continue;
            Vec slope = frame.x * (at(6, 0) - at(-6, 0)) + frame.z * (at(0, 6) - at(0, -6));
            if (slope.length() < .12)
                continue;
            frame = orient(n, unit(cross(n, slope)));
            double depth = -at(0, -40), far = at(0, -110);
            score =
                std::clamp(depth, -8., 5.) - fabs(s.height - 3.) * .9 + std::clamp(-at(0, -22), -5., 1.);
            score += std::clamp(at(35, -58), 0., 8.) * .34 + std::clamp(at(-55, -43), 0., 9.) * .22;
            score += std::clamp(far, -4., 7.) * .6 + std::clamp(at(0, -78), -3., 4.) * .45;
            if (region == Region::Island)
                score += s.heat * 16 + s.moisture * 10 + std::clamp(at(13, -8), 0., 5.) * .71 +
                         std::clamp(at(21, -12), 0., 6.) * .76 + std::clamp(-at(0, 145), -5., 6.);
            else {
                score += (1 - s.moisture) * 2.6 - 12 * std::max(.46 - s.heat, 0.);
                if (!variant)
                    score -= 3. * fabs(at(0, -8) - .55) + 2 * std::max(0., at(0, -16) + 1.);
            }
            if (depth < 2 || at(0, -22) > 0)
                score -= 12;
        } else {
            double slope = hypot(at(1, 0) - s.height, at(0, 1) - s.height);
            score = -slope * 3 + std::clamp((s.height - at(0, -80)) * .07, -3., 3.);
            if (region == Region::Desert) {
                if (at(0, -6) > s.height + .5 || at(0, -25) > s.height + 1 || at(0, -90) < 3 ||
                    at(0, -135) < 4)
                    continue;
                score += s.rock * 1.3 - 10 * s.moisture - 12 * std::max(.4 - s.heat, 0.) +
                         std::clamp(at(53, -116) * .053, 0., 4.) +
                         std::clamp((s.height - at(0, -32)) * .18, -1., 2.);
            }
            if (region == Region::Meadow)
                score += -9 * fabs(s.moisture - .57) - 7 * fabs(s.heat - .64);
            if (region == Region::Forest)
                score += std::clamp(at(0, -58) * .09, -6., 2.) + 7 * s.moisture - 13 * fabs(s.heat - .42);
            if (region == Region::Alpine)
                score += s.height * .025 - 6 * s.heat + std::clamp(at(0, -280) * .034, -3., 4.);
            if (s.height < 7)
                score -= 6;
        }
        // Latitude and rainfall can turn yesterday's meadow candidate into
        // a steppe. Prefer the named habitat on the new generation, keeping
        // the best terrain fallback if this seed has no matching patches.
        if (p.climate && int(region)<=int(Region::Alpine) && habitatOf(s)==Habitat(int(region)))
            score+=64.;
        if (panorama) {
            // A summit destination should have a walkable outlook, a clear
            // foreground and a view across the enclosing range.
            const double slope=hypot(at(1,0)-s.height,at(0,1)-s.height);
            const double edge=std::min(s.height-at(0,-25),s.height-at(0,-90));
            const double valley=s.height-at(0,-2400);
            score=s.height-1800.*slope+std::clamp(38.*edge,-1000.,560.)
                    +std::clamp(.60*valley,-800.,1150.);
        }
        if (score > top) {
            best = {frame, foot};
            top = score;
        }
    }
    if (top < -1e8) {
        Planet dry = p;
        dry.ocean = false;
        auto b = spawn(dry, hash32(variant + p.seed), {});
        b.foot = surface(p, b.axes.y);
        return b;
    }
    best.foot = best.axes.y * walkRadius(p, best.axes.y);
    return best;
}

Block transformed(Block source, Vec offset, double angle, double tilt) {
    // Turn around the planet's vertical, then tilt around the turned local
    // right axis. Reselecting an already tilted prop preserves these controls.
    Vec up = unit(source.center);
    auto turn = [&](Vec v) {
        return v*cos(angle) + cross(v,up)*sin(angle) + up*(dot(v,up)*(1.-cos(angle)));
    };
    source.center = source.center + source.axes.world(offset);
    if (angle || tilt)
        source.axes = orient(unit(turn(source.axes.y*cos(tilt)+source.axes.z*sin(tilt))), turn(source.axes.x));
    return source;
}
// The rider's foot tracks the hull origin and its negative local Z points
// forward, so a normal authoritative body pose carries the entire boat state.
bool afloat(const Planet& p, const Block& boat, const Blocks& blocks) {
    if (!p.ocean || p.lunar || std::abs(boat.center.length()-p.radius-canoeFreeboard*boat.size) > .15 ||
        dot(boat.axes.y,unit(boat.center)) < .995) return false;
    double end = boat.halfExtents().z;
    for (double z : {-end,0.,end})
        if (walkRadius(p,unit(boat.center+boat.axes.z*z)) > p.radius-.16*boat.size) return false;
    if (!canFit(boat,blocks,p)) return false;
    for (const auto& other : blocks)
        if (other.id != boat.id && other.overlaps(boat.center-boat.axes.y*(.43*boat.size))) return false;
    return true;
}

void paddle(Body& rider, Block& boat, const Motion& m, const Planet& p, const Blocks& blocks) {
    // Both peers integrate the same 60 Hz step. Preserve the component
    // along the keel and damp sideways drift much more quickly.
    const Frame axes=rider.axes;
    Vec forward=axes.forward(m.strafe*1.68*tick);
    double speed=dot(rider.velocity,forward);
    double target=m.forward*(m.forward>0 ? 10.8 : 4.5);
    double response=m.forward ? (speed*target<0 ? 4.2 : 1.58) : 1.12;
    Vec side=rider.velocity-forward*speed;
    Vec velocity=forward*mix(speed,target,1.-exp(-response*tick))+side*exp(-7.*tick);
    if (velocity.length2()<.0009) velocity={};
    auto attempt=[&](Vec travel, Vec heading) {
        Vec up=unit(rider.foot+travel*tick);
        Block next=boat;
        next.center=up*(p.radius+canoeFreeboard*boat.size);
        next.axes=orient(up,cross(up,heading));
        if (!afloat(p,next,blocks)) return false;
        boat=next;
        rider.foot=next.center;
        rider.axes=orient(up,next.axes.x*(-1.));
        rider.velocity=travel-up*dot(travel,up);
        return true;
    };
    // Allow pivoting away from shore, or backing away from a blocked turn.
    if (!attempt(velocity,forward) &&
        !(m.strafe && (attempt({},forward) || attempt(velocity,axes.forward(0.)))))
        rider.velocity={};
}

namespace {
// Gather once per tick. Each wheel, the chassis and a possible glancing
// contact can then reuse the same short list even on a busy city block.
struct Road {
    const Planet& planet;
    std::vector<const Block*> nearby;
    std::vector<Block> walls;

    Road(const Planet& p, const Block& car, const Blocks& blocks, double extra=0.) : planet(p) {
        const double radius = car.halfExtents().length() + 1.5+extra;
        for (const auto& o : blocks) {
            if ((car.id && o.id == car.id) || foliage(o.finish/2)) continue;
            if ((car.center-o.center).length2() > 2.*(radius*radius+solidRadius2(o))) continue;
            if (hasDoor(o)) {
                eachSolid(o,[&](const Block& piece) {
                    if (piece.withinReach(car.center,radius)) walls.push_back(piece);
                    return false;
                });
            } else if (o.withinReach(car.center, radius)) nearby.push_back(&o);
        }
        for (const auto& wall:walls) nearby.push_back(&wall);
    }

    // Cast down from just above a tyre. Only sufficiently horizontal,
    // load-bearing surfaces may lift it. Test at the actual wheel position
    // so one axle can cross a joint while the other stays on the old road.
    double support(Vec point, Vec up, double limit, bool* deck=nullptr, double* stone=nullptr) const {
        const Vec dirNormal=unit(point);
        const auto ground=sample(planet,dirNormal);
        const double soil=planet.radius+ground.height;
        const double surface=walkRadius(planet,dirNormal,soil);
        double level=surface-point.length();
        if (stone) *stone=surface-soil;
        arenite::intervals(planet,point,0.,[&](double, double high) {
            double t=high-point.length();
            if (t<=level || t>limit) return;
            level=t;
            if (stone) *stone=0.;
        });
        for (const auto* slab : nearby) {
            if (!building(slab->finish/2)) continue;
            Vec dir=slab->axes.local(up);
            if (dir.y<.79) continue;
            Vec q=slab->axes.local(point-slab->center), h=slab->halfExtents();
            double t=(h.y-q.y)/dir.y;
            if (t<=level || t>limit || fabs(q.x+dir.x*t)>h.x+.012 || fabs(q.z+dir.z*t)>h.z+.012)
                continue;
            level=t;
            if (deck) *deck=true;
            if (stone) *stone=0.;
        }
        return level;
    }

    struct Ride {
        double lift=0., rock=0., imbalance=0., center=0.;
        bool supported=false, steep=false, natural=false;
    };
    // A moving chassis also needs the wheel plane below it during a jump.
    // A parking query must already be within suspension reach of that plane.
    bool settle(Block& car, Vec heading, Ride* ride=nullptr) const {
        Vec h=car.halfExtents(), up=unit(car.center);
        Vec origin=car.center-up*h.y;
        if (h.x<.05 || h.z<.10) return false;
        Vec side=unit(cross(up,heading)), front=cross(side,up);
        double x=h.x*.77, z=h.z*.64;
        bool deck=false;
        double middle=0.;
        double under=support(origin,up,.41*car.size,&deck,&middle);
        const double limit=std::max(0.,under)+.24*car.size+.68*hypot(x,z);
        double left=0.,right=0.;
        auto tyre=[&](double i, double j){
            double stone=0.;
            double floor=support(origin+side*i+front*j,up,limit,&deck,&stone);
            auto& peak=i>0. ? right : left;
            peak=std::max(peak,stone);
            // A point on a fractured stone can be much higher than the
            // rest of the contact patch. The tyre and spring take some
            // of that compression before it reaches the rigid chassis.
            return floor-.55*stone;
        };
        double a=tyre(-x,-z), b=tyre(x,-z), c=tyre(-x,z), d=tyre(x,z);
        // While the rear wheels are still on a low pier, don't average
        // the pier height with the ocean floor. Roll over the lip on
        // the last axle, then fall freely once there is no deck left.
        if (deck && planet.ocean && !planet.lunar &&
            fabs(origin.length()-planet.radius)<.6*car.size) {
            const double rim=std::max({a,b,c,d,under});
            for (auto* depth : {&a,&b,&c,&d,&under})
                if (*depth<rim-1.2*car.size) *depth=rim;
        }
        double level=(a+b+c+d)*.25;
        double roll=(b+d-a-c)/ (4*x), grade=(c+d-a-b)/(4*z);
        // Sliding tyres can follow steeper ground than the parking brake
        // can hold. Keep the tighter limit on constructed surfaces so
        // wheels on different floors never form a drivable ramp.
        const bool rolling=ride && !deck;
        const double slope2=roll*roll+grade*grade;
        const bool steep=!rolling && slope2>(deck ? .44 : 1.);
        // Two tyres may be completely off the escarpment. Limit the
        // resting attitude inferred from that pair to a 63° slide.
        if (rolling && slope2>4.) {
            const double scale=2./sqrt(slope2);
            roll*=scale;
            grade*=scale;
        }
        Vec normal=unit(up-side*roll-front*grade);
        const double clearance=h.y*(1./dot(normal,up)-1.);
        // A long wheelbase bridges more of a crest or shallow dip,
        // including natural ridges outside the dunes.
        double rise=.34*car.size;
        if (!deck) rise=std::max(rise,(under>level ? .55 : .35)*std::max(x,z));
        // The belly of a tilted car sits higher above its centre sample.
        // Don't spend that suspension allowance twice on a downhill step.
        double lift=std::max(level,under-.08*car.size)+clearance;
        if (rolling) lift=std::min(lift,under+.86*car.size);
        // In a wash the chassis bridges a hollow or unloads one corner.
        // Check travel at the fitted wheel plane instead of requiring
        // four simultaneous contacts as we do for parking and steps.
        const bool supported=!steep && (rolling ? fabs(lift)<=.45*car.size+.55 :
            under+(deck ? 0. : clearance)>=-.59*car.size && under-middle<=.41*car.size &&
            level-under<=rise && under-middle-level<=rise && fabs(a+d-b-c)<=1.14*car.size);
        if (!ride && !supported) return false;
        car.axes=orient(normal,cross(normal,front+up*grade));
        if (ride) *ride={lift,std::max({middle,left,right}),right-left,under,supported,steep,!deck};
        car.center=car.center+up*lift;
        return true;
    }

    // Box/box separating axes detect even narrow posts and oblique walls.
    // Leave room under the chassis for paving lips and suspension movement.
    // Return the shallowest horizontal contact normal to slide along a scrape.
    Vec contact(const Block& car, bool airborne=false) const {
        Vec h=car.halfExtents();
        double lift=std::min(.137*car.size,h.y*.22);
        h.y-=lift;
        Vec center=car.center+car.axes.y*lift, up=unit(center);
        const Frame& f=car.axes;
        // Probe the chassis perimeter separately from the tyres, so a
        // bridge can carry a vehicle or provide headroom beneath it.
        if (planet.weathered && !planet.lunar) {
            for (double i : {-1.,0.,1.}) for (double j : {-1.,0.,1.}) {
                const Vec offset=f.x*(i*h.x)+f.z*(j*h.z);
                const Vec probe=center+offset;
                const double y=probe.length(), half=h.y*fabs(dot(f.y,up));
                Vec normal;
                arenite::intervals(planet,probe,0.,[&](double low, double high) {
                    if (high<=y-half+.001 || low>=y+half-.001) return;
                    if (airborne && low>y) normal=up*-1.;
                    else if (airborne && high<y) normal=up;
                    else normal=offset.length2()>.001 ? unit(offset)*-1. : f.z;
                });
                if (normal.length2()>.5) return normal;
            }
        }
        for (auto* other : nearby) {
            Vec delta=center-other->center;
            Footprint shape=footprint(*other);
            const Frame& g=other->axes;
            Vec normal;
            double best=1.e9;
            auto separates=[&](Vec n){
                double distance=dot(delta,n);
                Vec axis=f.local(n);
                double span=fabs(axis.x)*h.x+fabs(axis.y)*h.y+fabs(axis.z)*h.z;
                double penetration=span+shape.support(g.local(n))-fabs(distance);
                if (penetration<=.0001) return true;
                Vec plane=airborne ? n : n-up*dot(n,up);
                double length=plane.length();
                if (length>1.e-6 && penetration<best*length) {
                    best=penetration/length;
                    normal=plane*std::copysign(1./length,distance);
                }
                return false;
            };
            if (separates(f.y) || separates(f.x) || separates(f.z) ||
                separates(g.y) || separates(g.x) || separates(g.z)) continue;
            bool clear=false;
            for (Vec a : {f.x,f.y,f.z})
                for (Vec b : {g.x,g.y,g.z}) {
                    Vec n=cross(a,b);
                    if (n.length2()>1.e-12 && separates(unit(n))) clear=true;
                }
            if (!clear) return normal;
        }
        return {};
    }
};

bool parked(const Planet& p, Block& car, const Blocks& blocks, bool allowFlooded=false) {
    if (dot(car.axes.y,unit(car.center))<.70) return false;
    Road road(p,car,blocks);
    return road.settle(car,car.axes.z) && (allowFlooded || !flooded(p,car)) && road.contact(car).length2()<.5;
}

void leaveCar(Body& driver, const Block& car, const Planet& p, const Blocks& blocks, int seat) {
    driver.velocity={};
    driver.carMotion={};
    Vec h=car.halfExtents(), up=unit(car.center);
    Road road(p,car,blocks);
    auto place=[&](Vec foot){
        if (car.overlaps(foot)) return false;
        for (const auto& o : blocks)
            if (o.id!=car.id && o.overlaps(foot)) return false;
        driver={orient(unit(foot),driver.axes.x),foot};
        return true;
    };
    auto exitAt=[&](Vec edge,Vec outward){
        Vec base=car.center+car.axes.world(edge);
        Vec candidate=base+outward*.53;
        double level=road.support(candidate,up,.49);
        if (level<-.89 || level>.49) return false;
        // A wheel is a point contact. Feet have width, so stand slightly
        // higher on a sloping deck using the same clearance as a walker.
        Vec point=candidate+up*level;
        const auto bounds=clearance(p,unit(point),point.length(),point.length(),blocks,.23);
        if (bounds.blocked || bounds.bottom+.015>bounds.ceiling) return false;
        Vec foot=unit(point)*(bounds.bottom+.015);
        for (const auto* o : road.nearby)
            if (o->overlaps(foot-outward*.32)) return false;
        return place(foot);
    };
    // Start beside this seat. Try the other door if a wall blocks the
    // preferred side, then the ends or roof as a last resort.
    const Vec cushion=seatOffset(car,seat);
    const double side=cushion.x<0. ? -1. : 1.;
    for (double z : {cushion.z, h.z*.53, -h.z*.53})
        for (double s : {side, -side})
            if (exitAt({s*h.x,-h.y,z},car.axes.x*s)) return;
    for (double s : {-1.,1.})
        if (exitAt({0,-h.y,s*h.z},car.axes.z*s)) return;
    Vec roof=car.center+car.axes.y*h.y;
    Contact c;
    if (tiltedContact(car,roof-car.center,up,bodyWidth,.035,c))
        roof=roof+up*c.high;
    place(roof+up*.018);
}
} // namespace

std::array<double,4> tyreSupport(const Planet& p,const Block& car,const Blocks& blocks,
                                 double track,double rearZ,double frontZ) {
    Road road(p,car,blocks);
    const auto up=unit(car.center);
    const double normal=std::max(.0,dot(up,car.axes.y));
    const Vec origin=car.center-car.axes.y*car.halfExtents().y;
    std::array<double,4> offsets{};
    for (int i=0;i<4;++i) {
        const Vec point=origin+car.axes.world({i%2?track:-track,0.,i<2?rearZ:frontZ})*car.size;
        offsets[i]=road.support(point,up,.29*car.size)*normal/car.size;
    }
    return offsets;
}

bool boardable(const Planet& p, const Block& object, const Blocks& blocks) {
    if (canoe(object.finish/2)) return afloat(p,object,blocks);
    Block car=object;
    return automobile(car.finish/2) && parked(p,car,blocks);
}

// The camera and steering frame remain tangent to the planet. A separate
// chassis frame lets the wheels, riders and headlights follow pitch and roll.
Frame chassis(const Body& driver) {
    const auto& motion=driver.carMotion;
    const Vec z=driver.axes.forward(0.,motion.pitch);
    const Vec side=driver.axes.x*(-1.);
    const Vec x=side*cos(motion.roll)+cross(z,side)*sin(motion.roll);
    return {x,cross(z,x),z};
}
CarMotion carMotionFor(const Frame& tangent, const Frame& car) {
    const Vec side=tangent.x*(-1.);
    return {0,0,asin(std::clamp(dot(car.z,tangent.y),-1.,1.)),
            atan2(dot(car.x,cross(car.z,side)),dot(car.x,side))};
}

bool requestCarRighting(CarMotion& motion) {
    if (motion.airTicks || !motion.tipTicks || abs(motion.tipTicks)>=CarMotion::righting)
        return false;
    motion.tipTicks=motion.tipTicks<0 ? -CarMotion::righting : CarMotion::righting;
    return true;
}

// Used on forced exits such as a disconnect in the middle of a jump.
// Prefer the surface directly below. At a ledge, find the closest patch
// wide enough for all four tyres without moving through a wall.
bool parkVehicle(Block& car, const Planet& p, const Blocks& blocks) {
    if (!automobile(car.finish/2)) return false;
    const Vec up=unit(car.center);
    const Frame horizontal=orient(up,cross(up,car.axes.z));
    const double height=car.halfExtents().y;
    // A narrow bridge may be many metres below an airborne car.
    Road below(p,car,blocks,std::max(0.,car.center.length()-walkRadius(p,up))+8.*car.size);
    for (int ring=0;ring<=8;++ring) {
        const int count=ring ? 12 : 1;
        for (int i=0;i<count;++i) {
            const Vec point=car.center+horizontal.forward(6.28318530718*i/count)*(ring*.82*car.size);
            const Vec n=unit(point);
            Block next=car;
            next.center=point;
            next.axes=orient(n,horizontal.x);
            const double drop=below.support(point-n*height,n,.52*car.size);
            next.center=point+n*drop;
            if (parked(p,next,blocks,true)) {
                car=next;
                return true;
            }
        }
    }
    return false;
}

namespace {
void emergencyStop(Body& driver, Block& car, const Planet& p, const Blocks& blocks) {
    driver.velocity={};
    if (!parkVehicle(car,p,blocks)) {
        // Keep the unsettled state until the server can restore a known
        // safe position. Never claim to be grounded in empty space.
        driver.carMotion.tipTicks=0;
        driver.carMotion.airTicks=CarMotion::unsettled;
        return;
    }
    driver={orient(unit(car.center),cross(car.axes.z,unit(car.center))),car.center};
    driver.carMotion=carMotionFor(driver.axes,car.axes);
}
// Limit the downward component on long falls, preserving lateral momentum.
// All velocities fit the same bound as a swimming or falling player.
Vec vehicleSpeed(Vec flat, Vec up, double vertical) {
    const double span=sqrt(std::max(0.,29.6*29.6-flat.length2()));
    return flat+up*std::clamp(vertical,-span,span);
}

void rollCar(Body& driver, Block& car, const Planet& p, const Blocks& blocks) {
    constexpr double pi=3.141592653589793;
    const auto motion=driver.carMotion;
    const int t=abs(motion.tipTicks);
    const bool roof=motion.tipTicks<0;
    const Vec up=unit(car.center), front=driver.axes.forward(0.);
    // Bodywork scrubs off the initial slide, even with no driver.
    Vec slide=(driver.velocity-up*dot(up,driver.velocity))*exp(-3.6*tick);
    if (slide.length2()<.0004) slide={};
    Road road(p,car,blocks);
    auto attempt=[&](Vec shift) {
        Block base=car;
        base.center=car.center+shift*tick;
        Road::Ride ride;
        if (!road.settle(base,front,&ride) || ride.steep || fabs(ride.lift)>1.5*car.size)
            return false;
        Body next{orient(unit(base.center),driver.axes.x),base.center,shift};
        next.carMotion=carMotionFor(next.axes,base.axes);
        if (t<CarMotion::recovered) {
            const double level=next.carMotion.roll;
            double hop=0., target=level, blend;
            if (t<CarMotion::righting) {
                // Settle relative to the *road*, so a roof or door rests
                // flat on a bank rather than balancing on one corner.
                const int duration=roof ? 32 : 21;
                const int elapsed=std::max(0,t-duration);
                const double rock=.14*sin(.32*elapsed)*exp(-.085*elapsed);
                target+=roof ? pi+rock : std::copysign(.5*pi+rock,motion.roll);
                blend=1./std::max(1,duration+1-t);
            } else {
                // Use the remaining fraction of a smoothstep, requiring
                // no extra state to reproduce the arc from a POSE packet.
                constexpr int duration=CarMotion::recovered-CarMotion::righting+1;
                const int elapsed=t-CarMotion::righting+1;
                const double before=smooth(0.,duration,elapsed-1);
                blend=(smooth(0.,duration,elapsed)-before)/(1.-before);
                const double u=double(elapsed)/duration;
                hop=.27*car.size*4.*u*(1.-u);
            }
            // Follow the short arc across the +/- pi seam on the roof.
            double delta=std::remainder(target-motion.roll,2.*pi);
            if (roof && t==1 && fabs(delta)>3.) delta=std::copysign(pi,motion.roll);
            next.carMotion.roll=std::remainder(motion.roll+blend*delta,2.*pi);
            next.carMotion.tipTicks=roof ? -t-1 : t+1;
            const Vec normal=base.axes.y;
            const double lift=base.halfExtents().y;
            base.axes=chassis(next);
            base.center=base.center+next.axes.y*((base.support(normal)-lift)/dot(next.axes.y,normal));
            if (hop>0.) {
                const Vec contact=base.center;
                base.center=contact+next.axes.y*hop;
                if (road.contact(base,true).length2()>.5) base.center=contact;
            }
            next.foot=base.center;
            // Continue sliding down a steep bank even on the doors.
            if (ride.natural) {
                const double cosine=dot(normal,up);
                next.velocity=shift+(normal-up*cosine)*(15.5*cosine*tick*smooth(.8,.6,cosine));
            }
        }
        if (road.contact(base,true).length2()>.5) return false;
        car=base;
        driver=next;
        return true;
    };
    if (attempt(slide) || attempt({})) return;
    // No room beside a wall to finish the roll.
    emergencyStop(driver,car,p,blocks);
}

void flyCar(Body& driver, Block& car, const Planet& p, const Blocks& blocks) {
    const Vec up=unit(car.center), front=driver.axes.forward(0.);
    auto state=driver.carMotion;
    const double vertical=dot(driver.velocity,up);
    Vec travel=driver.velocity-up*vertical;
    // Water drag dissipates the splash, then the car settles slowly
    // under its own weight. A deep lake can take longer than the normal
    // airborne timeout. The seabed is still the physical landing surface.
    const bool sinking=immersion(p,car)>.045*car.size;
    if (sinking) travel=travel*exp(-1.8*tick);
    const double lift=sinking ? mix(std::max(vertical,-3.),-.95,1.-exp(-6.*tick)) : vertical-15.5*tick;
    state.airTicks=std::min(CarMotion::unsettled-int(sinking),state.airTicks+1);
    // Once unloaded, tyres cannot steer, accelerate, brake or bank the
    // chassis. Only passive nose drop and the takeoff attitude remain.
    state.pitch=std::clamp(state.pitch-.42*tick*std::clamp(dot(travel,front)/6.,-1.,1.),-1.12,1.12);
    state.roll*=exp(-.18*tick);
    Road road(p,car,blocks);
    auto advance=[&](Vec flat) {
        Body next=driver;
        next.velocity=vehicleSpeed(flat,up,lift);
        next.foot=car.center+next.velocity*tick;
        next.axes=orient(unit(next.foot),driver.axes.x);
        next.carMotion=state;
        Block flying=car;
        flying.center=next.foot;
        flying.axes=chassis(next);
        Block landed=flying;
        Road::Ride ride;
        if (!road.settle(landed,front,&ride)) return false;
        const double impact=-dot(next.velocity,landed.axes.y);
        // When the axles straddle a ledge there is no usable wheel plane.
        // Follow the ballistic arc until both axles clear the lip.
        const double penetration=ride.steep ? ride.center : ride.lift;
        const Vec collision=road.contact(flying,true);
        // A corner of a pitched or banked car can hit a deck well before
        // the axle centre does. Use the actual chassis projection so a
        // valid hard landing goes through the suspension and roll logic
        // instead of the emergency stop intended for wedged vehicles.
        const double contactReach=(flying.support(landed.axes.y)-car.halfExtents().y)/
                                  dot(up,landed.axes.y);
        const bool touching=penetration>=0. || (!ride.steep && dot(collision,up)>.65 &&
                                                penetration>=-contactReach-.02*car.size);
        // At a convex break the fitted wheel plane may tilt down faster
        // than the height at the chassis. Once we cross the actual surface
        // on descent, land rather than discarding the horizontal velocity.
        if (touching && (impact>=0. || (ride.natural && lift<=0.))) {
            if (ride.steep || penetration>1.2*car.size || road.contact(landed).length2()>.5)
                return false;
            CarMotion level=carMotionFor(next.axes,landed.axes);
            const double lean=state.roll-level.roll;
            const double slip=dot(flat,next.axes.x);
            const bool hard=impact>5.8 && fabs(lean)>.82;
            const bool broadside=(impact>10. && fabs(level.roll)>.43) || (impact>7. && fabs(slip)>7.);
            next.foot=landed.center;
            next.velocity=flat;
            if (hard || broadside) {
                const bool roof=(impact>15.5 && fabs(lean)>.94) || (impact>10. && fabs(slip)>11.5);
                next.carMotion.tipTicks=roof ? -1 : 1;
                next.carMotion.airTicks=0;
                // For a level car tripped broadside, the outer tyres
                // catch first and the body tips toward its sideways drift.
                if (fabs(state.roll)<.08) next.carMotion.roll=std::copysign(.08,fabs(slip)>2. ? slip : level.roll);
                next.velocity=flat*.62;
                driver=next;
                car=landed;
                rollCar(driver,car,p,blocks);
            } else {
                // Carry the approach along the new surface. A firm landing
                // unloads the springs briefly. Its return speed is below
                // the threshold for a second bounce even on a hard hit.
                // On a steep bank the downward momentum also has a
                // tangential component. Transfer it into a downhill
                // slide instead of bouncing vertically in place.
                const double cosine=dot(up,landed.axes.y);
                const double transfer=ride.natural ? std::max(0.,impact)*smooth(.9,.656,cosine) : 0.;
                const Vec carried=(flat+(landed.axes.y-up*cosine)*transfer)*(1.-.065*smooth(6.,17.,impact));
                const double grade=std::max(lift,-dot(carried,landed.axes.y)/cosine);
                const double rebound=sinking ? 0. : 1.75*smooth(3.5,12.,impact);
                next.carMotion=level;
                if (rebound>.30) next.carMotion.airTicks=state.airTicks;
                next.velocity=vehicleSpeed(carried,up,grade+rebound);
                driver=next;
                car=landed;
            }
            return true;
        }
        if (collision.length2()>.5) return false;
        if (penetration>0.) {
            // During takeoff the rear axle can still ride the last few
            // centimetres of an inclined deck or the shoulder of a rock.
            if (penetration>(ride.rock>0. ? .65 : .08)*car.size) return false;
            flying.center=flying.center+up*penetration;
            next.foot=flying.center;
        }
        driver=next;
        car=flying;
        return true;
    };
    if (advance(travel) || advance({})) return;
    // A roof can stop an ascending car. If wedged on the descent, settle
    // on the closest unobstructed footprint instead of tunnelling through.
    if (lift>0.) {driver.velocity={}; return;}
    emergencyStop(driver,car,p,blocks);
}
} // namespace

// Pull of the open 4x4 in m/s^2. First gear is limited by the tyres, then a
// constant engine power fades with speed. The short dips are gear changes, at
// the speeds where the gearbox sound shifts. Speed alone picks the gear, so
// server and prediction agree without another field in the pose packet.
static double trailThrust(double v) {
    double pull=std::min(8.2,80./std::max(1.,v))-.94*smooth(0.,4.,v)-.0038*v*v;
    // Scale what is left after drag, so that a shift can never stall the car.
    for (double shift : {7.,12.5,18.4}) pull*=1.-.60*smooth(.42,.12,fabs(v-shift));
    return pull;
}

void drive(Body& driver, Block& car, const Motion& m, const Planet& p, const Blocks& blocks) {
    if (canoe(car.finish/2)) return paddle(driver,car,m,p,blocks);
    if (!automobile(car.finish/2)) return;
    if (driver.carMotion.airTicks==CarMotion::unsettled) return;
    if (driver.carMotion.tipTicks) return rollCar(driver,car,p,blocks);
    if (driver.carMotion.airTicks) return flyCar(driver,car,p,blocks);
    const Frame f=driver.axes;
    Vec forward=f.forward(0.);
    const double vertical=dot(driver.velocity,f.y);
    const Vec horizontal=driver.velocity-f.y*vertical;
    const double depth=immersion(p,car);
    const double water=smooth(.30*car.size,wadingLimit(car),depth);
    const double slipRatio=wheelSlip(driver.carMotion.pitch,driver.carMotion.roll);
    const double slide=slipRatio*slipRatio;
    const double traction=1.-slide;
    const bool trail=openCar(car.finish/2);
    double v=dot(horizontal,forward);
    bool braking=m.forward*v<0;
    if (!m.forward || braking || m.sprint) {
        // The original keyboard brake sends zero drive with the brake bit.
        // Analog drivers also send the negative trigger depth.
        double pressure=m.sprint && m.forward<0. ? -m.forward : 1.;
        double drag=m.sprint ? mix(.94,12.3,pressure) : braking ? (trail ? 11.5 : 15.) : .94+.0038*v*v;
        v=std::copysign(std::max(0.,fabs(v)-drag*traction*tick),v);
    } else {
        double top=m.forward>0 ? 24. : 7.4;
        double thrust=m.forward>0 ? 7.4 : 4.7;
        const double pull=trail && m.forward>0 ? trailThrust(v) : thrust*(1.-v*v/(top*top));
        v+=m.forward*pull*(1.-water)*traction*tick;
    }
    // Hills cost the heavy 4x4 speed and give some back on the way down. The
    // brakes and first gear still hold it at a crawl.
    if (trail && !m.sprint) {
        const double grade=dot(car.axes.y,forward)/std::max(.3,dot(car.axes.y,f.y));
        v=std::min(24.,v+3.5*std::clamp(grade,-.7,.7)*smooth(2.,8.,fabs(v))*traction*tick);
    }
    // Bicycle steering follows the direction of travel. Reduce lock as
    // speed rises, preserving a tight turning circle while parking.
    double axle=std::max(1.65,car.halfExtents().z*1.28);
    const double fast=smooth(5.,24.,fabs(v));
    double yaw=m.strafe*tick*v*.83/(axle+(.30+.07*fast)*fabs(v))*(m.sprint ? 1.34 : 1.);
    // Tyres only hold so much sideways force. Past that the front washes wide,
    // so fast corners need a lift. The handbrake can still swing the tail.
    if (trail) {
        const double limit=(m.sprint ? 26. : 17.)*tick/std::max(1.,fabs(v));
        yaw/=sqrt(1.+yaw*yaw/(limit*limit));
    }
    yaw*=(1.-water)*traction;
    Vec heading=f.forward(yaw);
    Vec velocity=horizontal+forward*(v-dot(horizontal,forward));
    Vec slip=velocity-heading*dot(heading,velocity);
    // Locked rear wheels can swing out at speed, but regain grip when
    // stopping so the car doesn't creep sideways after a handbrake turn.
    double grip=m.sprint ? 14.-11.2*std::clamp(fabs(v)/5.,0.,1.) : mix(14.,6.7,fast);
    const double speed=velocity.length();
    velocity=velocity-slip*(1.-exp(-grip*traction*traction*tick));
    // Rolling tyres redirect much of the side slip into the new heading.
    if (!m.sprint && speed>2. && velocity.length2()>1.)
        velocity=unit(velocity)*std::min(24.,mix(velocity.length(),speed,.69));
    if (depth>0.) velocity=velocity*exp(-(.45*depth/car.size+1.8*water)*tick);
    // Below the slip angle keep some torque in reserve at crawling speed.
    const double rollingSpeed=velocity.length();
    const double uphill=-dot(velocity,car.axes.y)/std::max(.1,dot(f.y,car.axes.y));
    if (uphill>.70*rollingSpeed && traction>0.) {
        const double sand=sample(p,f.y).dune;
        const double drag=10.5*smooth(.70+.09*sand,1.04,uphill/rollingSpeed)*smooth(.15,1.5,rollingSpeed);
        velocity=velocity*std::max(0.,1.-drag*traction*tick/rollingSpeed);
    }
    // Project gravity onto the bank and integrate the horizontal part.
    // A cross-slope accelerates sideways even at rest or under throttle.
    // The wheel plane supplies vertical travel in attempt() below.
    if (slide>0.) {
        const double up=dot(car.axes.y,f.y);
        velocity=velocity+(car.axes.y-f.y*up)*(15.5*up*slide*tick);
        if (velocity.length2()>24.*24.) velocity=unit(velocity)*24.;
    }
    if (velocity.length2()<.0004) {
        driver.velocity={};
        // An abandoned car over deep water still has to find the bed.
        if (!p.ocean || p.lunar || car.center.length()>p.radius+car.halfExtents().y+.02) return;
        velocity={};
    }
    Road road(p,car,blocks);
    Vec normal;
    auto attempt=[&](Vec travel, Vec facing) {
        Block next=car;
        next.center=driver.foot+travel*tick;
        Road::Ride ride;
        if (!road.settle(next,facing,&ride)) return false;
        double rate=-dot(travel,next.axes.y)/dot(f.y,next.axes.y);
        const double speedNow=travel.length();
        const double bump=smooth(.11,.84,ride.rock/car.size)*smooth(4.,13.,speedNow);
        const bool kick=bump>.035 && ride.lift>0. && !ride.steep && !water;
        // At a convex crest the ground falls away faster than gravity can
        // pull the wheels down. Carry the approach velocity over the lip.
        const double lip=ride.steep ? ride.center : ride.lift;
        const bool launch=speedNow>7. && vertical>1.35 && vertical-rate>.53 &&
                          vertical*tick>lip+.005;
        const bool drop=ride.natural && lip<vertical*tick-.18*car.size;
        const bool plunge=p.ocean && !p.lunar && !ride.supported && ride.center<-.59*car.size &&
                          car.center.length()<p.radius+car.halfExtents().y+.6*car.size;
        if (plunge || drop || ((kick || launch) && lip<.82*car.size)) {
            Body airborne{orient(unit(next.center),cross(facing,f.y)),next.center};
            airborne.carMotion=carMotionFor(airborne.axes,car.axes);
            airborne.carMotion.airTicks=1;
            const double impulse=kick ? std::min(9.,(.10+.33*bump)*speedNow) : 0.;
            double rise=plunge ? std::min(vertical,0.) : kick ? std::max(vertical,impulse) : vertical;
            if (kick) {
                auto& state=airborne.carMotion;
                state.pitch=std::clamp(state.pitch+std::copysign(.029*impulse,v),-.74,.74);
                state.roll=std::clamp(state.roll+.82*ride.imbalance/car.size,-1.25,1.25);
                travel=travel*(1.-.076*bump);
            }
            next.center=driver.foot+travel*tick+f.y*(plunge ? rise*tick : std::max(rise*tick,lip));
            next.axes=chassis(airborne);
            if (road.contact(next,true).length2()<.5) {
                airborne.foot=next.center;
                airborne.velocity=vehicleSpeed(travel,f.y,rise);
                car=next;
                driver=airborne;
                return true;
            }
        }
        if (!ride.supported) {
            if (ride.natural) normal=unit(next.axes.y-f.y*dot(f.y,next.axes.y));
            return false;
        }
        normal=road.contact(next);
        if (normal.length2()>.5) return false;
        // Carry momentum along the bank as it curves up. Retaining all
        // horizontal speed here would manufacture a vertical boost at a
        // cliff's base and let a fast car run up a wall.
        if (ride.natural && rate>0. && speedNow>1.) {
            const double cosine=dot(f.y,next.axes.y);
            const double inward=std::max(0.,rate-vertical)*cosine*smooth(.9,.65,cosine);
            travel=travel+(next.axes.y-f.y*cosine)*inward;
            rate-=inward*(1./cosine-cosine);
            // Above the traction limit only stored momentum can buy
            // height, even when the tyres straddle a near-vertical edge.
            if (cosine<.656 && ride.lift>0.) {
                const double remaining=driver.velocity.length2()-2.*15.5*ride.lift;
                const double ratio=std::clamp(remaining/(travel.length2()+rate*rate),0.,1.);
                const double factor=mix(1.,sqrt(ratio),smooth(.656,.55,cosine));
                travel=travel*factor;
                rate*=factor;
            }
        }
        // A dropping front axle cannot pull the chassis down faster
        // than free fall. Carry that bounded descent over the next lip.
        if (ride.natural) rate=std::max(rate,std::min(0.,vertical)-15.5*tick);
        car=next;
        Vec up=unit(car.center);
        driver={orient(up,cross(facing,up)),car.center,vehicleSpeed(travel-up*dot(travel,up),up,rate)};
        driver.carMotion=carMotionFor(driver.axes,car.axes);
        // A fast traverse beyond the side stability limit can put
        // the weight outside the downhill tyres. Use the cross-slope
        // angle alone so even a steep nose-first descent stays drivable.
        const double bank=fabs(driver.carMotion.roll);
        if (ride.natural && !water && bank>.97 && speedNow>14.) {
            driver.carMotion.tipTicks=driver.velocity.length()>18.5 ? -1 : 1;
            driver.velocity=driver.velocity*.72;
        }
        return true;
    };
    if (attempt(velocity,heading)) return;
    double closing=dot(velocity,normal);
    Vec slideAlong=velocity-normal*closing;
    if (closing<0 && slideAlong.length2()>.01*velocity.length2() && attempt(slideAlong*.95,forward)) return;
    if (yaw!=0. && attempt(velocity,forward)) return;
    driver.velocity={};
}

void land(Body& rider, const Block& boat, const Planet& p, const Blocks& blocks, int seat) {
    if (automobile(boat.finish/2)) return leaveCar(rider,boat,p,blocks,seat);
    rider.velocity={};
    const double width=boat.halfExtents().x+.46;
    const Vec start=boat.center+boat.axes.z*seatOffset(boat,seat).z;
    double best=p.radius-.01;
    for (double dx : {width,-width}) {
        Vec up=unit(start+boat.axes.x*dx);
        double level=std::max(p.radius,walkRadius(p,up));
        // Prefer a low dock to dropping the traveler between a pier and hull.
        for (const auto& b : blocks) {
            if (b.id==boat.id || foliage(b.finish/2) || dot(b.axes.y,up)<.998) continue;
            Vec local=b.axes.local(up*p.radius-b.center);
            Vec half=b.halfExtents();
            if (fabs(local.x)<=half.x && fabs(local.z)<=half.z && half.y-local.y<1.12)
                level=std::max(level,p.radius+half.y-local.y+.01);
        }
        if (level>p.radius+1.14 || level<=best) continue;
        Vec foot=up*level;
        Vec edge=start+boat.axes.x*std::copysign(boat.halfExtents().x+.16,dx);
        edge=unit(edge)*level;
        if (std::none_of(blocks.begin(),blocks.end(),[&](const Block& b){
                return b.overlaps(foot) || (b.id!=boat.id && b.overlaps(edge));
            })) {
            best=level;
            rider.foot=foot;
        }
    }
    if (best<p.radius) rider.foot=start+boat.axes.y*(boat.halfExtents().y+.005);
    rider.axes=orient(unit(rider.foot),rider.axes.x);
}

// The same support is resolved from the replicated feet and furniture on
// every client. Only the pose moves, never the player's collision body.
BenchSeat nearbySeat(Vec foot,const Blocks& blocks,uint32_t requested) {
    BenchSeat result{};
    double nearest=0.;
    for (auto& b:blocks) {
        if (requested && b.id!=requested) continue;
        if (requested && canoe(b.finish/2) && (b.center-foot).length2()<4.)
            return {b.id, b.axes.y*.08, b.axes.z, b.axes.y};
        // BOARD checks reach on the host. Remote vehicle and driver snapshots
        // arrive at different rates and can be several metres apart at speed.
        if (requested && automobile(b.finish/2)) {
            Vec seat=openCar(b.finish/2) ? Vec{.40,-.14,-.05} : Vec{};
            return {b.id, b.axes.world(seat)*b.size, b.axes.z, b.axes.y};
        }
        int slot=b.finish/2;
        auto seat=cushion(slot);
        if (!bench(slot) && !seat) continue;
        if (dot(b.axes.y,unit(foot))<.96) continue;
        Vec local=b.axes.local(foot-b.center), extent=b.halfExtents();
        Vec contact;
        double side=1.;
        if (seat) {
            if (extent.x<.135 || extent.z<.115) continue;
            double span=std::max(0.,std::min(seat->span*b.size,extent.x-.21));
            contact={std::clamp(local.x,-span,span),seat->height*b.size-extent.y,
                     std::max(seat->forward*b.size,extent.z-.31)};
        } else {
            if (extent.x<.28 || (!requested && fabs(local.x)>extent.x+.12)) continue;
            side=local.z<-.01?-1.:1.;
            contact={std::clamp(local.x,.23-extent.x,extent.x-.23),extent.y,side*.049};
        }
        Vec delta=contact-local;
        // A dedicated click has a longer, horizontal reach. Keep /sit
        // local so a distant chair won't steal an intended ground pose.
        if (delta.y<-.05 || delta.y>(requested || seat ? 1.07 : .66)) continue;
        double distance=delta.length2();
        double across=delta.x*delta.x+delta.z*delta.z;
        if (requested ? across>seatReach*seatReach : seat ? across>1. : distance>=.94*.94) continue;
        if (!result.id || distance<nearest) {
            nearest=distance;
            result={b.id,b.axes.world(delta),b.axes.z*side,b.axes.y};
        }
    }
    return result;
}
namespace {
constexpr int deckKind = 14, railKind = 15, pileKind = 16;

// Build in the struck piece's frame, even for a tilted or rotated span.
// Only the three local offsets and scale change. A joint still has to pass
// the ordinary placement checks for terrain, nearby objects and players.
bool joinStructure(Hit& hit, const Block& base, const Blocks& blocks) {
    auto& next = hit.preview;
    int slot = next.finish / 2, parent = base.finish / 2;
    Vec face = base.axes.local(hit.normal), at = base.axes.local(hit.point - base.center);
    Vec a = base.halfExtents(), b = next.halfExtents();
    auto sign = [](double x) { return x < 0. ? -1. : 1.; };
    double side = sign(at.x), end = sign(at.z);
    bool endJoin = fabs(face.z) > .5 || (face.y > .5 && fabs(at.z) > .63 * a.z);
    auto place = [&](Vec offset) {
        next.center = base.center + base.axes.world(offset);
        return true;
    };
    if (lumber(slot) && lumber(parent)) {
        // Keep each timber's own section. Same-stock joins carry custom
        // dimensions across the seam, leaving the new run free to extend.
        if (slot == parent) {
            if (endJoin || fabs(face.x) < .5) next.stretch.x = base.stretch.x;
            if (endJoin || fabs(face.y) < .5) next.stretch.y = base.stretch.y;
            if (!endJoin) next.stretch.z = base.stretch.z;
            b = next.halfExtents();
        }
        if (endJoin) return place({0., a.y - b.y, end * (a.z + b.z)});
        // Align the selected ends when laying unequal lengths side by side.
        double z = end * (a.z - b.z);
        if (fabs(face.x) > .5) return place({side * (a.x + b.x), a.y - b.y, z});
        return place({0., sign(face.y) * (a.y + b.y), z});
    }
    if (!bridge(slot) || !bridge(parent)) return false;
    int part = assets[slot].kind, support = assets[parent].kind;
    if (support == deckKind) {
        if (part == railKind) {
            next.stretch.z = std::clamp(a.z / b.z, minStretch, maxStretch);
            return place({side * std::max(0., a.x - b.x), a.y + b.y, 0.});
        }
        if (part == pileKind)
            return place({side * std::max(0., a.x - b.x), -a.y - b.y, 0.});
        if (endJoin) {
            next.stretch = {base.stretch.x, base.stretch.y, 1.};
            return place({0., 0., end * (a.z + b.z)});
        }
        if (fabs(face.x) > .5) {
            next.stretch = {1., base.stretch.y, base.stretch.z};
            return place({side * (a.x + b.x), 0., 0.});
        }
    }
    if (support == railKind && part == railKind) {
        next.stretch = {base.stretch.x, base.stretch.y, 1.};
        return place({0., 0., end * (a.z + b.z)});
    }
    if (support == pileKind && part == pileKind) {
        // The lower side is reachable from above even when the foot is
        // already underwater. The upper X face starts the opposite pile.
        if (fabs(face.y) > .5 || at.y < -.19 * a.y) {
            next.stretch = {base.stretch.x, 1., base.stretch.z};
            return place({0., sign(at.y) * (a.y + b.y), 0.});
        }
        next.stretch = base.stretch;
        if (fabs(face.x) > .5)
            return place({side * std::max(2. * a.x, 2. * (next.size - a.x)), 0., 0.});
        return place({0., 0., end * std::max(2. * a.z, 2. * next.size)});
    }
    if (support == pileKind && part == deckKind) {
        // Find an aligned mate with a coplanar top. Prefer the pair nearest
        // the stock width, then span both posts from outside edge to edge.
        double x = 0., best = b.x;
        for (const auto& post : blocks) {
            int other = post.finish / 2;
            if (&post == &base || !bridge(other) || assets[other].kind != pileKind) continue;
            Vec delta = base.axes.local(post.center - base.center);
            Vec r = post.halfExtents();
            if (fabs(delta.z) > .003 || fabs(delta.y + r.y - a.y) > .003 ||
                dot(post.axes.y, base.axes.y) < .99999 || fabs(dot(post.axes.x, base.axes.x)) < .99999)
                continue;
            double half = .5 * (fabs(delta.x) + a.x + r.x);
            if (fabs(half - b.x) >= best) continue;
            best = fabs(half - b.x);
            x = sign(delta.x) * (half - a.x);
            next.stretch.x = std::clamp(half / b.x, minStretch, maxStretch);
        }
        return place({x, a.y + b.y, 0.});
    }
    return false;
}
} // namespace

// Each component keeps its own separating axes (including a swung leaf).
// Never test a user-built desk against the entire volume of a tower.
static bool partsIntersect(const Block& a, const Block& b, bool trim) {
    const Vec delta=a.center-b.center;
    auto separates=[&](Vec n) {
        const double x=a.support(n), y=b.support(n);
        const double embed=trim ? std::min(.18,.9*std::min(x,y)) : .002;
        return fabs(dot(delta,n))+embed>=x+y;
    };
    if (separates(a.axes.x) || separates(a.axes.y) || separates(a.axes.z) ||
        separates(b.axes.x) || separates(b.axes.y) || separates(b.axes.z)) return false;
    for (Vec u : {a.axes.x,a.axes.y,a.axes.z})
        for (Vec v : {b.axes.x,b.axes.y,b.axes.z}) {
            Vec n=cross(u,v);
            if (n.length2()>1.e-12 && separates(unit(n))) return false;
        }
    return true;
}
static bool solidContact(const Block& a, const Block& b, double radiusSquaredA, bool trim) {
    if ((a.center - b.center).length2() > 2.*(radiusSquaredA + solidRadius2(b))) return false;
    return eachSolid(a, [&](const Block& first) {
        return eachSolid(b, [&](const Block& second) { return partsIntersect(first, second, trim); });
    });
}
bool solidsIntersect(const Block& a, const Block& b) {
    return solidContact(a, b, solidRadius2(a), false);
}
static bool placementFits(const Block& next, const Blocks& blocks, const Planet& p, bool allowOverlap) {
    int slot = next.finish / 2;
    Vec up = unit(next.center);
    double burial = .44 * next.size;
    if (allowOverlap || structural(slot)) {
        // Builds and pilings may sink into the ground. Keep a sliver
        // selectable even on thin or tilted pieces.
        double visible = next.support(up);
        double limit = visible - std::min(.02 * next.size, .2 * visible);
        burial = (allowOverlap || assets[slot].kind == pileKind) ? limit : std::min(burial, limit);
    }
    if (next.center.length() < walkRadius(p, up) - burial)
        return false;
    const double bound=solidRadius2(next);
    for (const auto& o : blocks) {
        if (allowOverlap ? !vehicle(o.finish/2) : foliage(o.finish/2)) continue;
        if (next.id && o.id == next.id) continue;
        const bool trim=!allowOverlap &&
            (architecture(slot) || architecture(o.finish/2) || door(slot) || door(o.finish/2));
        if (solidContact(next,o,bound,trim)) return false;
    }
    return true;
}
bool canFit(const Block& next, const Blocks& blocks, const Planet& p) {
    return placementFits(next, blocks, p, false);
}
bool canBuildAt(const Block& next, const Blocks& blocks, const Planet& p) {
    return placementFits(next, blocks, p, !vehicle(next.finish/2));
}
// Intersect in the block's own tangent frame, retaining the actual hit face.
static double raySolid(const Block& block, Vec origin, Vec dir, Vec& normal, double margin, bool collision) {
    Vec o = block.axes.local(origin - block.center), d = block.axes.local(dir);
    Vec half = collision ? block.collisionHalf() : block.halfExtents();
    double nearT = 0, farT = 1e9;
    auto slab = [&](double a, double v, Vec axis, double extent) {
        extent += margin;
        if (std::abs(v) < 1.e-10)
            return fabs(a) <= extent;
        double t = (-extent - a) / v, u = (extent - a) / v;
        if (t > u)
            std::swap(t, u);
        if (t > nearT) {
            nearT = t;
            normal = axis * (v > 0 ? -1 : 1);
        }
        farT = std::min(u, farT);
        return nearT < farT;
    };
    if (!slab(o.x, d.x, block.axes.x, half.x) || !slab(o.y, d.y, block.axes.y, half.y) ||
        !slab(o.z, d.z, block.axes.z, half.z))
        return 1e9;
    return nearT;
}
static double rayBox(const Block& block, Vec origin, Vec dir, Vec& normal, double margin = 0, bool collision = false,
                     Block* struckPiece = nullptr) {
    if (!hasDoor(block)) return raySolid(block,origin,dir,normal,margin,collision);
    // Most camera rays miss the building entirely. Reject them before
    // testing the separate walls, door frame, floor, roof and movable leaves.
    Vec face;
    const double extra=doorOpen(block) || doorOpen(block,true) ? doorway(block).leafWidth() : 0.;
    if (raySolid(block,origin,dir,face,margin+extra,collision)>=1.e9) return 1.e9;
    double first=1.e9;
    eachSolid(block,[&](const Block& piece) {
        const double t=raySolid(piece,origin,dir,face,margin,collision);
        if (t<first) {
            first=t;
            normal=face;
            if (struckPiece) *struckPiece=piece;
        }
        return first==0.;
    });
    return first;
}
// Sweep an expanded box for near-plane clearance and sample the same relief
// (including climbable boulders) that supports the player.
double cameraRoom(const Planet& planet, const Blocks& blocks, Vec origin, Vec dir, double reach, uint32_t ignore) {
    if (reach <= 0) return 0;
    Vec rockNormal;
    if (arenite::ray(planet,origin,dir,reach,rockNormal)) reach=std::max(0.,reach-.21);
    for (const auto& object : blocks) {
        Vec normal;
        if ((ignore && object.id==ignore) || foliage(object.finish/2)) continue;
        reach = std::min(reach, rayBox(object, origin, dir, normal, .18, true));
    }
    auto clear = [&](double d) {
        Vec p = origin + dir*d;
        return p.length() > walkRadius(planet, unit(p)) + .23;
    };
    for (double near = 0; near < reach;) {
        double far = std::min(near+.30, reach);
        if (!clear(far)) {
            for (int i=0; i<6; ++i) {
                double mid = (near+far)*.5;
                if (clear(mid)) near = mid;
                else far = mid;
            }
            return near;
        }
        near = far;
    }
    return reach;
}
static const Block* traceSurface(const Planet& p, const Blocks& blocks, Vec o, Vec dir, double& end,
                                 Vec& normalOut, const Block* preview, bool objectsOnly, bool& outcrop) {
    const Block* found = nullptr;
    const double reach = end;
    for (const auto& piece : blocks) {
        const auto& obj = preview && piece.id==preview->id ? *preview : piece;
        if ((obj.center - o).length2() > 2.*(reach*reach+solidRadius2(obj)))
            continue;
        Vec normal;
        double t = rayBox(obj, o, dir, normal);
        if (t < end) {
            end = t;
            found = &obj;
            normalOut = normal;
        }
    }
    if (objectsOnly && !found) return nullptr;
    outcrop=arenite::ray(p,o,dir,end,normalOut);
    if (outcrop) found=nullptr;
    auto above = [&](Vec v) { return v.length() - walkRadius(p, unit(v)); };
    for (double t = 0; t < end;) {
        double a = t;
        t = std::min(t + .105, end);
        if (above(o + dir * t) <= 0) {
            for (int k = 0; k < 9; ++k) {
                double mid = (t + a) * .5;
                if (above(o + dir * mid) > 0)
                    a = mid;
                else
                    t = mid;
            }
            end = t;
            outcrop=false;
            normalOut=unit(o+dir*t);
            return nullptr;
        }
    }
    return found;
}
Hit pickSurface(const Planet& p, const Blocks& blocks, Vec o, Vec dir, double reach,
                const Block* preview, bool objectsOnly) {
    Hit hit;
    double end=reach;
    auto found=traceSurface(p,blocks,o,dir,end,hit.normal,preview,objectsOnly,hit.outcrop);
    if (found) hit.target=found->id;
    hit.valid=found || (!objectsOnly && end<reach);
    hit.point=o+dir*end;
    return hit;
}
// Clip a unit camera ray to the avatar's reach sphere, including its rim.
// The camera may be either nearer to or further from the hit than the eye.
static double cameraRange(Vec eye, Vec origin, Vec dir, double reach) {
    Vec offset=origin-eye;
    const double chord2=reach*reach-cross(offset,dir).length2();
    if (!(reach>0. && chord2>=0.)) return 0.;
    return std::max(0.,sqrt(chord2)-dot(offset,dir)+1.e-8);
}
Hit pickSurfaceFrom(const Body& b, Vec origin, Vec direction, const Planet& p, const Blocks& blocks,
                    double reach, const Block* preview, bool objectsOnly) {
    const double length=direction.length();
    if (!(length>1.e-9 && std::isfinite(length))) return {};
    const Vec dir=direction/length;
    const double range=cameraRange(b.eye(),origin,dir,reach);
    if (range<=0.) return {};
    auto hit=pickSurface(p,blocks,origin,dir,range,preview,objectsOnly);
    if (hit.valid && (hit.point-b.eye()).length2()>reach*reach+1.e-5) return {};
    return hit;
}
static bool terrainAccessible(const Planet& p, const Blocks& blocks, Vec eye, Vec origin, Vec center) {
    const Vec ray = center-origin;
    const double distance = ray.length();
    if (!(distance > .001 && (center-eye).length2() <= editReach*editReach+1.e-5)) return false;
    auto hit = pickSurface(p,blocks,origin,ray/distance,distance);
    // pickSurface includes small boulders rooted on this same patch.
    return !hit.target && (!hit.valid || (hit.point-center).length2() <= 2.2*2.2);
}
bool terrainVisible(const Planet& p, const Blocks& blocks, Vec eye, Vec center) {
    return terrainAccessible(p,blocks,eye,eye,center);
}
bool terrainVisibleFrom(const Body& b, Vec origin, const Planet& p, const Blocks& blocks, Vec center) {
    return terrainAccessible(p,blocks,b.eye(),origin,center);
}

// Use fixed tangent patches on the reference sphere. Rounding the direction
// on a cube selects the same patch from any camera, including at the poles.
// Only the final height depends on the terrain, so sculpting won't slide a row.
static void snapGround(Hit& hit, const Planet& p, bool water) {
    const Vec up=unit(hit.point);
    const double divisions=std::max(16.,round(p.radius/768.));
    const Vec cube=up*(divisions/std::max({fabs(up.x),fabs(up.y),fabs(up.z)}));
    const Frame patch=northFrame(unit({round(cube.x),round(cube.y),round(cube.z)}));
    const Vec local=patch.local(up);
    const double scale=p.radius/local.y;
    auto snap=[&](double x) { return round(x*scale/hit.gridStep)*hit.gridStep; };
    hit.normal=unit(patch.world({snap(local.x),p.radius,snap(local.z)}));
    hit.gridCenter=hit.normal*(water ? p.radius : walkRadius(p,hit.normal));
    if (hit.outcrop) {
        // Keep a snapped roof cell on the roof. At the lip, avoid snapping
        // a placement through the opening onto a different floor.
        double nearest=1.e12;
        arenite::intervals(p,hit.gridCenter,0.,[&](double, double high) {
            const double difference=fabs(high-hit.point.length());
            if (difference < nearest) {
                nearest=difference;
                hit.gridCenter=hit.normal*high;
            }
        });
        if (nearest>hit.gridStep*2.) hit.gridCenter=hit.normal*hit.point.length();
    }
    const Frame axes=orient(hit.normal,patch.x);
    hit.gridX=axes.x;
    hit.gridZ=axes.z;
}

static void snapFace(Hit& hit, const Block& face) {
    // Centre the cells on this face. A single cube gets one mating point,
    // while an even number of cells straddles the middle of a longer wall.
    const Frame axes=orient(hit.normal,fabs(dot(hit.normal,face.axes.x))>.5 ? face.axes.z : face.axes.x);
    const Vec delta=hit.point-face.center;
    auto snap=[&](Vec axis) {
        const double half=std::max(0.,round(2.*face.support(axis)/hit.gridStep)-1.)*.5;
        const double index=round(dot(delta,axis)/hit.gridStep+half);
        return (std::clamp(index,0.,2.*half)-half)*hit.gridStep;
    };
    hit.gridX=axes.x;
    hit.gridZ=axes.z;
    hit.gridCenter=face.center+axes.world({snap(axes.x),dot(delta,hit.normal),snap(axes.z)});
}

static Hit aimRay(const Body& b, Vec o, Vec dir, Vec forward, const Planet& p, const Blocks& blocks,
                  double size, double reach, int material, bool join, std::optional<int> bearing, double gridStep) {
    Hit h;
    // A follow camera can see a top face above the player's eyes. Casting
    // again from the eyes would select a side or a nearer block instead.
    const Vec eye=b.eye();
    const double range=cameraRange(eye,o,dir,reach);
    if (!(range>0.)) return h;
    auto reachable=[&](Vec point) { return (point-eye).length2()<=reach*reach+1.e-5; };
    if (!join && gridStep>0.) h.gridStep=gridStep;
    // Turn in the placement plane before computing contact, clearance or flotation.
    auto turned = [&](Frame axes) {
        if (!bearing) return axes;
        auto compass = northFrame(axes.y);
        double c = cos(*bearing*turnStep), s = sin(*bearing*turnStep);
        return Frame{compass.x*c + compass.z*s, axes.y, compass.z*c - compass.x*s};
    };
    double end = range;
    auto found=traceSurface(p,blocks,o,dir,end,h.normal,nullptr,false,h.outcrop);
    bool terrain=!found && end<range;
    // A canoe placement ray stops on the sea surface, not the seabed.
    if (canoe(material) && p.ocean && !p.lunar && o.length()>p.radius) {
        double a=dot(o,dir), discriminant=a*a-(o.length2()-p.radius*p.radius);
        if (a<0 && discriminant>=0) {
            double t=-a-sqrt(discriminant);
            if (t>=0 && t<end) {
                h.valid=true;
                h.outcrop=false;
                h.point=o+dir*t;
                h.normal=unit(h.point);
                if (h.gridStep) snapGround(h,p,true);
                auto& boat=h.preview;
                boat.finish=material*2;
                boat.size=size;
                boat.center=h.normal*(p.radius+canoeFreeboard*boat.size);
                boat.axes=turned(orient(h.normal,cross(h.normal,forward)));
                h.canPlace=reachable(h.point) && (!h.gridStep || reachable(h.gridCenter)) &&
                           !boat.overlaps(b.foot) && afloat(p,boat,blocks);
                return h;
            }
        }
    }
    if (!terrain && !found)
        return h;
    h.valid = true;
    h.point = o + dir * end;
    if (!reachable(h.point) || (found && h.normal.length2()<.5)) return h;
    auto& next = h.preview;
    next.size = size;
    next.finish = material * 2;
    if (h.gridStep) {
        if (terrain) snapGround(h,p,false);
        else if (hasDoor(*found)) {
            // A swung leaf, jamb or tower wall has its own finite surface.
            Block piece;
            rayBox(*found,o,dir,h.normal,0.,false,&piece);
            snapFace(h,piece);
        } else snapFace(h,*found);
    }
    const Vec point=h.gridStep ? h.gridCenter : h.point;
    // +Z is the front of all prop models, including the television glass.
    // At a vertical aim use the player's heading to resolve the singularity.
    auto facePlayer = [&](Vec up, Vec at) {
        Vec east = cross(up, eye - at);
        if (east.length2() < 1.e-8) east = cross(forward, up);
        return turned(orient(up, east));
    };
    // A cabin needs a supporting floor. Its entrance must never cut a
    // wall opening or snap the entire house onto the side of a block.
    if (aFrameCabin(material) && !terrain && dot(h.normal,unit(point))<.96) return h;
    if (join && !terrain && (door(material) || glazing(material)) && std::abs(dot(h.normal,unit(h.point)))<.35) {
        h.target=found->id;
        if (!wallOpening(*found,h)) return h;
        Block fitted=next;
        fitted.id=found->id;
        h.canPlace=fitted.withinReach(eye,reach) && !fitted.overlaps(b.foot) && canFit(fitted,blocks,p);
        h.inset=true;
        return h;
    }
    if (next.prop() || door(material) || tower(material) || glazing(material)) {
        // Props have an independent base at the actual ray intersection.
        // Flush on a deck, slightly buried on soil so the rim doesn't float.
        Vec up = unit(point);
        if (terrain)
            h.normal = up;
        else {
            h.target = found->id;
            if (dot(h.normal, up) > .65) up = h.normal;
        }
        next.axes = facePlayer(up, point);
        double depth = next.support(h.normal);
        if (terrain)
            depth -= size * (foliage(material) ? .012 : next.furniture() ? .022 : material == 3 ? .07 : .05);
        else if ((door(material) || glazing(material)) && fabs(dot(h.normal,up))<.35) {
            // Start flush to either side of a wall. A turn changes the
            // required clearance, unlike the fitted opening handled above.
            next.axes=turned(orient(up,cross(up,h.normal)));
            depth=next.support(h.normal);
        } else if (dot(h.normal, up) <= .65) {
            // Side placement offsets the center horizontally. Turn toward
            // the player from that center and solve for a flush contact.
            double low = 0, high = next.halfExtents().length();
            for (int i = 0; i < 20; ++i) {
                next.axes = facePlayer(up, point + h.normal * depth);
                double required = next.support(h.normal);
                if (fabs(required - depth) < .000001 || i == 19) break;
                if (required > depth) low = depth;
                else high = depth;
                depth = (low + high) * .5;
            }
        }
        next.center = point + h.normal * depth;
    } else if (terrain) {
        // Place the base at the actual intersection. A small inset keeps a
        // thin board grounded without burying it as the slope changes.
        h.normal = unit(point);
        next.axes = turned(h.gridStep ? Frame{h.gridX,h.normal,h.gridZ} : northFrame(h.normal));
        double half = next.halfExtents().y;
        next.center = point + h.normal * (half - std::min(.04 * size, .16 * half));
    } else {
        // A kit join takes precedence over a free or gridded contact.
        h.target = found->id;
        next.axes = found->axes;
        if (!join || !joinStructure(h, *found, blocks)) {
            next.axes = turned(next.axes);
            next.center = point + h.normal * next.support(h.normal);
        } else if (!next.withinReach(eye, reach))
            return h;
    }
    h.canPlace = (!h.gridStep || reachable(point)) &&
                 (!automobile(material) || parked(p,next,blocks)) &&
                 !next.overlaps(b.foot) && (join ? canFit(next, blocks, p) : canBuildAt(next, blocks, p));
    return h;
}
Hit aimFrom(const Body& b, Vec origin, Vec direction, const Planet& p, const Blocks& blocks,
            double size, double reach, int material, bool join, std::optional<int> bearing, double gridStep) {
    const double length=direction.length();
    if (!(length>1.e-9 && std::isfinite(length))) return {};
    const Vec dir=direction/length;
    const Vec local=b.axes.local(dir);
    return aimRay(b,origin,dir,b.axes.forward(atan2(local.x,-local.z)),p,blocks,size,reach,material,join,bearing,gridStep);
}
Hit aim(const Body& b, double yaw, double pitch, const Planet& p, const Blocks& blocks, double size,
        double reach, int material, bool join, std::optional<int> bearing, double gridStep) {
    return aimRay(b,b.eye(),b.axes.forward(yaw,pitch),b.axes.forward(yaw),p,blocks,size,reach,material,join,bearing,gridStep);
}
} // namespace skybox
