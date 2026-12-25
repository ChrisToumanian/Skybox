#include "world.hpp"
#include "scenery.hpp"
#include "geography.hpp"
#include <random>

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
static double noiseSlope(Vec p, uint32_t seed, Vec* gradient) {
    int ix = int(floor(p.x)), iy = int(floor(p.y)), iz = int(floor(p.z));
    constexpr uint32_t A = 0x9e3779b1U, B = 0x7f4a7c15U, C = 0x94d049bbU;
    uint32_t base = seed + ix * A + iy * B + iz * C;
    auto fade = [](double t) { return t * t * (3 - 2 * t); };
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
        *gradient=Vec{gx*d.x*(1-d.x),gy*d.y*(1-d.y),gz*d.z*(1-d.z)}*(12./4294967295.);
    }
    return mix(mix(row(base), row(base + B), y), mix(row(base + C), row(base + C + B), y), z) *
               (2. / 4294967295.) -
           1.;
}

double noise(Vec p, uint32_t seed) {
    return noiseSlope(p,seed,nullptr);
}

// All octaves sample the sphere in metres. There are no longitude seams or
// duplicated poles, and changing radius doesn't scale a metre of sand.
Sample sample(const Planet& planet, Vec n) {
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
    // Keep the original height function for existing coastal saves.
    double coast;
    if (planet.continents) {
        double large = geography(planet.seed).landmass(unit(q));
        double detail = .058*f(q,635,41) + .034*f(q,192,42) + .021*f(r,61,43);
        coast = large*1.54 + detail;
        // Clusters of detached, low islands just beyond the continental shelf.
        double chain = f(q,1820,73) + .48*f(q,430,74) + .22*f(r,95,75);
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
    double grass = smooth(.30, .59, humidity);
    double cold = 1. - smooth(.12, .39, heat);
    double rolling = 7 + floorH * .23 + 8 * f(q, 123, 47) + 3 * f(r, 51, 48) + drift;
    double ridged = 1. - fabs(f(r, 204, 49));
    double mountain = 47 + ridged * ridged * 105 + 35 * f(q, 365, 50) + h * .47 + drift;
    double land = mix(mix(desert + strata, rolling, grass), mountain, cold);
    // One zero contour creates ocean shores, enclosed lakes and small islands.
    double continentalShelf =
        coast > 0 ? 190 * coast / (1 + 3 * coast) : 155 * coast / (1 - 1.75 * coast);
    double height =
        continentalShelf + inland * land + (.24 * f(p, 8, 51) + .77 * f(r, 31, 52)) * (1 - inland);
    double river = 0;
    if (planet.continents && height>-5.) {
        river = geography(planet.seed).valley(n,q-p,planet.radius,height);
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
        double alpine=1.-smooth(.27,.397,heat);
        double basin=desert+strata;
        if (alpine>0.) {
            // A long alpine divide intersects shorter tributary ridges. A
            // rounded cross section near the valley floor gives way to a
            // much sharper arete. Keep the large folds independent of the
            // fine domain warp so the ridges read from several km away.
            Vec crust=p*.72+q*.28;
            Vec ridgePoint=turn(crust);
            Vec slope;
            double trunk=noiseSlope(crust/621.,planet.seed+170*19531,&slope)+.148*f(ridgePoint,242,171);
            slope=slope-n*dot(n,slope);
            slope=turn(slope/sqrt(.043+slope.length2()));
            double spine=std::max(0.,1.044-sqrt(trunk*trunk+.0021)*1.12);
            double side=std::max(0.,1.-fabs(f(ridgePoint,295,172))*1.08);
            double uplift=std::clamp(.57+.5*f(p,1320,173)+.205*f(ridgePoint,406,174),.15,1.);
            double edge=spine*spine;
            double divide=edge*(.83+.31*side)+side*side*(.31-.18*edge);
            double bowl=smooth(.16,.805,divide);
            double base=11.+30.*uplift+191.*divide*uplift;
            // Extending the same ridge into a smaller fold produces high
            // horns at intersections, and moraines that run out in the basin.
            double weight=(.069+.956*bowl)*(.74+.39*uplift);
            double wavelength=171., amplitude=66.;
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
            // Leave enough clearance below the server's flight ceiling.
            if (base>288.) base=288.+87.*(base-288.)/(87.+base-288.);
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
    return {height, wash * inland, rock * inland * (1 - grass), heat, humidity, river};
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
                              double base = p.radius + sample(p, n).height;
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
};
// Walk the radial line through the player's feet. Only consider surfaces on
// the correct side of the player, even when a fast fall crosses a thin tile.
Floor clearance(Vec up, double height, double terrain, const Blocks& blocks, double step) {
    Floor result{terrain, terrain, 1.e12};
    for (const auto& o : blocks) {
        if (foliage(o.finish / 2)) continue;
        Vec delta = up * height - o.center;
        if (delta.length2() > 100. && delta.length2() > 2.*o.collisionHalf().length2()+12.)
            continue;
        double align = dot(o.axes.y, up);
        if (align < .99995) {
            Contact c;
            if (!tiltedContact(o, delta, up, bodyWidth, step, c)) continue;
            if (c.high <= step + .00001)
                result.bottom = std::max(result.bottom, height + c.high);
            else if (c.low >= bodyHeight - .00001)
                result.ceiling = std::min(result.ceiling, height + c.low - bodyHeight - .0001);
            continue;
        }
        Vec local = o.axes.local(delta);
        auto shape = footprint(o);
        if (!shape.contains(local, bodyWidth))
            continue;
        double top = height + (shape.core.y - local.y) / align;
        double underside = height + (-shape.core.y - local.y) / align;
        if (top <= height + step + .00001)
            result.bottom = std::max(result.bottom, top);
        else if (underside >= height + bodyHeight - .00001)
            result.ceiling = std::min(result.ceiling, underside - bodyHeight - .0001);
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
        for (const auto& o : blocks) {
            if (foliage(o.finish / 2)) continue;
            Vec delta = target - o.center;
            if (delta.length2() > 100. && delta.length2() > 2.*o.collisionHalf().length2()+12.)
                continue;
            if (dot(o.axes.y, up) < .99995) {
                Contact c;
                if (tiltedContact(o, delta, up, bodyWidth, step, c) && c.high > step + .00001 &&
                    c.low < bodyHeight && c.depth > deepest) {
                    deepest = c.depth;
                    correction = c.push;
                }
                continue;
            }
            Vec a = o.axes.local(delta);
            auto shape = footprint(o);
            double half = shape.core.y;
            if (a.y >= half - step - .00001 || a.y + bodyHeight <= -half)
                continue;
            Vec offset = shape.separation(a);
            double radius = bodyWidth + shape.radius;
            double d2 = offset.length2();
            if (d2 >= radius * radius)
                continue;
            if (d2 < 1.e-16)
                return false;
            double distance = sqrt(d2);
            if (radius - distance > deepest) {
                deepest = radius - distance;
                correction = o.axes.world(offset) * ((deepest + .00001) / distance);
            }
        }
        if (deepest == 0)
            return true;
        target = target + correction;
    }
    return false;
}
} // namespace
bool Block::overlaps(Vec feet, double width) const {
    if (foliage(finish / 2)) return false;
    Vec delta = feet - center;
    if (delta.length2() > 100. && delta.length2() > 2.*collisionHalf().length2()+12.) return false;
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
        auto bounds = clearance(a.y, height, walkRadius(p, a.y), blocks, 0);
        double top = std::min(p.radius + 440., bounds.ceiling);
        if (top < bounds.bottom)
            return;
        height = std::clamp(height + m.vertical * 8. * tick, bounds.bottom, top);
        Vec foot = a.y * height;
        Vec target = foot + unit(travel) * (std::max(10., p.sprint) * tick);
        if (slide(target, blocks, 0)) {
            auto next = unit(target);
            if (walkRadius(p, next) <= height + .0001)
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
    const Floor here = clearance(up, start, walkRadius(p, up, bare), blocks, .035);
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
        // along it. Traversing diagonally must not bypass the 45 degree limit.
        double land = p.radius + sample(p, unit(b.foot + d)).height;
        const double run = d.length();
        constexpr double maxGrade = 1.; // tan(45 degrees)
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
            if (rise > -1.5 * d.length() && fabs(rise) > .24 * d.length())
                d = d * (d.length() / sqrt(d.length2() + rise * rise));
        }
        const double step = walking ? stepHeight : 0.;
        Vec target = up * height + d;
        // A thin deck can initially be above the head. Until the rising
        // body reaches its lip, continue the surface probe so forward
        // input cannot carry the swimmer underneath during takeoff.
        if (p.ocean && nextSpeed > 0. && height < p.radius-.65) {
            Vec probe = up * (p.radius-.65) + d;
            Vec startProbe = probe;
            if (slide(probe,blocks,0.) && (probe-startProbe).length() <= d.length()+.001)
                target = target + (probe-startProbe);
        }
        if (slide(target, blocks, step)) {
            Vec direction = unit(target);
            double finalLand = p.radius + sample(p, direction).height;
            double terrain = walkRadius(p, direction, finalLand);
            Floor there = clearance(direction, height, terrain, blocks, step);
            // A low ceiling can prevent a step up. Do not embed the head
            // in an overhang, even when approaching on a steep slope.
            // A rising foot meeting the side of a boulder or an uphill
            // step should keep ascending, not land on the first jump tick.
            if ((nextSpeed <= 0. || there.bottom < height) && there.bottom <= there.ceiling &&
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
    if (p.ocean && height < p.radius - 1.12 && nextSpeed <= 0.) {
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
    if (p.ocean) {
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
    if (!p.ocean)
        return spawn(p, hash32(p.seed + variant + uint32_t(region)), {});
    std::mt19937 rng(hash32(p.seed + variant + uint32_t(region) * 311u));
    auto random = [&]() { return rng() * (1. / 4294967296.); };
    bool beach = region == Region::Coast || region == Region::Island;
    double top = -1e9;
    Body best{};
    for (int i = 0; i < (beach ? (variant ? 2600 : 18000) : 2400); ++i) {
        double y = random() * 2 - 1, a = random() * 6.2831853, r = sqrt(1 - y * y);
        Vec n = {r * sin(a), y, r * cos(a)};
        auto s = sample(p, n);
        if (s.height < .7)
            continue;
        Frame frame = northFrame(n);
        Vec foot = n * (p.radius + s.height);
        auto at = [&](double x, double z) {
            return sample(p, unit(foot + frame.x * x + frame.z * z)).height;
        };
        double score = 0;
        if (beach) {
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
    if (!p.ocean || std::abs(boat.center.length()-p.radius-canoeFreeboard) > .15 ||
        dot(boat.axes.y,unit(boat.center)) < .995) return false;
    double end = boat.halfExtents().z;
    for (double z : {-end,0.,end})
        if (walkRadius(p,unit(boat.center+boat.axes.z*z)) > p.radius-.16) return false;
    if (!canFit(boat,blocks,p)) return false;
    for (const auto& other : blocks)
        if (other.id != boat.id && other.overlaps(boat.center-boat.axes.y*.43)) return false;
    return true;
}

void paddle(Body& rider, Block& boat, const Motion& m, const Planet& p, const Blocks& blocks) {
    // Both peers integrate the same 60 Hz step. Preserve the component
    // along the keel and damp sideways drift much more quickly.
    const Frame axes=rider.axes;
    Vec forward=axes.forward(m.strafe*1.68*tick);
    double speed=dot(rider.velocity,forward);
    double target=m.forward>0 ? 10.8 : m.forward<0 ? -4.5 : 0.;
    double response=m.forward ? (speed*target<0 ? 4.2 : 1.58) : 1.12;
    Vec side=rider.velocity-forward*speed;
    Vec velocity=forward*mix(speed,target,1.-exp(-response*tick))+side*exp(-7.*tick);
    if (velocity.length2()<.0009) velocity={};
    auto attempt=[&](Vec travel, Vec heading) {
        Vec up=unit(rider.foot+travel*tick);
        Block next=boat;
        next.center=up*(p.radius+canoeFreeboard);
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

    Road(const Planet& p, const Block& car, const Blocks& blocks) : planet(p) {
        const double radius = car.halfExtents().length() + 1.5;
        for (const auto& o : blocks) {
            if ((car.id && o.id == car.id) || foliage(o.finish/2)) continue;
            if ((car.center-o.center).length2() > 2.*(radius*radius+o.collisionHalf().length2())) continue;
            if (o.withinReach(car.center, radius)) nearby.push_back(&o);
        }
    }

    // Cast down from just above a tyre. Only sufficiently horizontal,
    // load-bearing surfaces may lift it. Test at the actual wheel position
    // so one axle can cross a joint while the other stays on the old road.
    double support(Vec point, Vec up, double limit) const {
        double level=walkRadius(planet,unit(point))-point.length();
        for (const auto* slab : nearby) {
            if (!building(slab->finish/2)) continue;
            Vec dir=slab->axes.local(up);
            if (dir.y<.79) continue;
            Vec q=slab->axes.local(point-slab->center), h=slab->halfExtents();
            double t=(h.y-q.y)/dir.y;
            if (t<=level || t>limit || fabs(q.x+dir.x*t)>h.x+.012 || fabs(q.z+dir.z*t)>h.z+.012)
                continue;
            level=t;
        }
        if (planet.ocean && point.length()+level<planet.radius-.045) return -1.e6;
        return level;
    }

    bool settle(Block& car, Vec heading) const {
        Vec h=car.halfExtents(), up=unit(car.center);
        Vec origin=car.center-up*h.y;
        if (h.x<.05 || h.z<.10) return false;
        Vec side=unit(cross(up,heading)), front=cross(side,up);
        double x=h.x*.77, z=h.z*.64;
        double under=support(origin,up,.41);
        if (under<-.59 || under>.41) return false;
        double limit=under+.24+.68*hypot(x,z);
        auto tyre=[&](double i, double j){return support(origin+side*i+front*j,up,limit);};
        double a=tyre(-x,-z), b=tyre(x,-z), c=tyre(-x,z), d=tyre(x,z);
        double level=(a+b+c+d)*.25;
        double roll=(b+d-a-c)/ (4*x), grade=(c+d-a-b)/(4*z);
        // Reject deep holes, diagonal steps beyond the suspension travel,
        // and gradients too steep to hold the road.
        if (fabs(level-under)>.34 || fabs(a+d-b-c)>1.14 || roll*roll+grade*grade>.44) return false;
        Vec normal=unit(up-side*roll-front*grade);
        car.axes=orient(normal,cross(normal,front+up*grade));
        car.center=origin+up*(std::max(level,under-.08)+h.y/dot(normal,up));
        return true;
    }

    // Box/box separating axes detect even narrow posts and oblique walls.
    // Leave room under the chassis for paving lips and suspension movement.
    // Return the shallowest horizontal contact normal to slide along a scrape.
    Vec contact(const Block& car) const {
        Vec h=car.halfExtents();
        double lift=std::min(.137,h.y*.22);
        h.y-=lift;
        Vec center=car.center+car.axes.y*lift, up=unit(center);
        const Frame& f=car.axes;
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
                Vec plane=n-up*dot(n,up);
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

bool parked(const Planet& p, Block& car, const Blocks& blocks) {
    if (dot(car.axes.y,unit(car.center))<.79) return false;
    Road road(p,car,blocks);
    return road.settle(car,car.axes.z) && road.contact(car).length2()<.5;
}

void leaveCar(Body& driver, const Block& car, const Planet& p, const Blocks& blocks) {
    driver.velocity={};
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
        const auto bounds=clearance(unit(point),point.length(),point.length(),blocks,.23);
        Vec foot=unit(point)*(bounds.bottom+.015);
        for (const auto* o : road.nearby)
            if (o->overlaps(foot-outward*.32)) return false;
        return place(foot);
    };
    // Try both doors before considering the ends or the roof. A wall
    // immediately alongside the driver must never become a shortcut.
    for (double z : {0., h.z*.53, -h.z*.53})
        for (double s : {1., -1.})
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

bool boardable(const Planet& p, const Block& object, const Blocks& blocks) {
    if (canoe(object.finish/2)) return afloat(p,object,blocks);
    Block car=object;
    return automobile(car.finish/2) && parked(p,car,blocks);
}

void drive(Body& driver, Block& car, const Motion& m, const Planet& p, const Blocks& blocks) {
    if (canoe(car.finish/2)) return paddle(driver,car,m,p,blocks);
    if (!automobile(car.finish/2)) return;
    // All integrated state is in the replicated pose. The chassis pitch and
    // roll are reconstructed at the wheel contacts on every predicted step.
    const Frame f=driver.axes;
    Vec forward=f.forward(0.);
    double v=dot(driver.velocity,forward);
    bool braking=m.forward*v<0;
    if (!m.forward || braking || m.sprint) {
        double drag=m.sprint ? 12.3 : braking ? 15. : .94+.0038*v*v;
        v=std::copysign(std::max(0.,fabs(v)-drag*tick),v);
    } else {
        double top=m.forward>0 ? 24. : 7.4;
        double thrust=m.forward>0 ? 7.4 : 4.7;
        v+=m.forward*thrust*(1.-v*v/(top*top))*tick;
    }
    // Bicycle steering follows the direction of travel. Reduce lock as
    // speed rises, preserving a tight turning circle while parking.
    double axle=std::max(1.65,car.halfExtents().z*1.28);
    double yaw=m.strafe*tick*v*.648/(axle+.455*fabs(v))*(m.sprint ? 1.48 : 1.);
    Vec heading=f.forward(yaw);
    Vec velocity=driver.velocity+forward*(v-dot(driver.velocity,forward));
    Vec slip=velocity-heading*dot(heading,velocity);
    // Locked rear wheels can swing out at speed, but regain grip when
    // stopping so the car doesn't creep sideways after a handbrake turn.
    double grip=m.sprint ? 14.-11.4*std::clamp(fabs(v)/5.,0.,1.) : 14.;
    velocity=velocity-slip*(1.-exp(-grip*tick));
    if (velocity.length2()<.0004) {
        driver.velocity={};
        return;
    }
    Road road(p,car,blocks);
    Vec normal;
    auto attempt=[&](Vec travel, Vec facing) {
        Block next=car;
        next.center=driver.foot+travel*tick;
        if (!road.settle(next,facing)) return false;
        normal=road.contact(next);
        if (normal.length2()>.5) return false;
        car=next;
        Vec up=unit(car.center);
        driver={orient(up,cross(facing,up)),car.center,travel-up*dot(travel,up)};
        return true;
    };
    if (attempt(velocity,heading)) return;
    double closing=dot(velocity,normal);
    Vec slideAlong=velocity-normal*closing;
    if (closing<0 && slideAlong.length2()>.01*velocity.length2() && attempt(slideAlong*.95,forward)) return;
    if (yaw!=0. && attempt(velocity,forward)) return;
    driver.velocity={};
}

void land(Body& rider, const Block& boat, const Planet& p, const Blocks& blocks) {
    if (automobile(boat.finish/2)) return leaveCar(rider,boat,p,blocks);
    rider.velocity={};
    const double width=boat.halfExtents().x+.46;
    const Vec start=boat.center;
    double best=p.radius-.01;
    for (double dx : {width,-width}) {
        Vec up=unit(boat.center+boat.axes.x*dx);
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

// The same support is resolved from the replicated feet and bench on
// every client. Only the pose moves, never the player's collision body.
BenchSeat nearbySeat(Vec foot,const Blocks& blocks,uint32_t requested) {
    BenchSeat result{};
    double nearest=.94*.94;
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
        if (!bench(b.finish/2) || (b.center-foot).length2()>2.6) continue;
        if (dot(b.axes.y,unit(foot))<.96) continue;
        Vec local=b.axes.local(foot-b.center), extent=b.halfExtents();
        if (extent.x<.28 || fabs(local.x)>extent.x+.12) continue;
        double height=extent.y-local.y;
        if (height<-.05 || height>.66) continue;
        double side=local.z<-.01?-1.:1.;
        Vec contact{std::clamp(local.x,.23-extent.x,extent.x-.23),extent.y,side*.049};
        auto offset=b.axes.world(contact-local);
        double distance=offset.length2();
        if (distance<nearest) {
            nearest=distance;
            result={b.id,offset,b.axes.z*side,b.axes.y};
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

bool canFit(const Block& next, const Blocks& blocks, const Planet& p) {
    int slot = next.finish / 2;
    Vec up = unit(next.center);
    double burial = .44 * next.size;
    if (structural(slot)) {
        // Let a piling reach into the bed without allowing a completely
        // buried post, thin deck or timber that could never be selected.
        double visible = next.support(up);
        double limit = visible - std::min(.02 * next.size, .2 * visible);
        burial = assets[slot].kind == pileKind ? limit : std::min(burial, limit);
    }
    if (next.center.length() < walkRadius(p, up) - burial)
        return false;
    // Tilted boxes also separate along edge cross-products. Keep the same
    // two millimetre tolerance for contacts along every unit axis.
    for (const auto& o : blocks) {
        if (foliage(o.finish/2)) continue;
        Vec d = next.center - o.center;
        if (o.id == next.id || d.length2() > 2.*(o.halfExtents().length2() + next.halfExtents().length2()))
            continue;
        auto separates = [&](Vec n) {
            // Seat mouldings and window frames in shallow wall reveals.
            // A butt joint still uses the original tolerance for other kits.
            const bool trim = architecture(slot) || architecture(o.finish/2);
            double embed = trim ? std::min(.18,.9*std::min(o.support(n),next.support(n))) : .002;
            return fabs(dot(d,n))+embed >= o.support(n)+next.support(n);
        };
        bool separate = separates(next.axes.x) || separates(next.axes.y) || separates(next.axes.z) ||
                        separates(o.axes.x) || separates(o.axes.y) || separates(o.axes.z);
        if (!separate)
            for (Vec a : {next.axes.x,next.axes.y,next.axes.z})
                for (Vec b : {o.axes.x,o.axes.y,o.axes.z}) {
                    Vec n = cross(a,b);
                    if (n.length2()>1.e-12 && separates(unit(n))) separate = true;
                }
        if (!separate)
            return false;
    }
    return true;
}
// Intersect in the block's own tangent frame, retaining the actual hit face.
static double rayBox(const Block& block, Vec origin, Vec dir, Vec& normal, double margin = 0, bool collision = false) {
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
// Sweep an expanded box for near-plane clearance and sample the same relief
// (including climbable boulders) that supports the player.
double cameraRoom(const Planet& planet, const Blocks& blocks, Vec origin, Vec dir, double reach, uint32_t ignore) {
    if (reach <= 0) return 0;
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
Hit aim(const Body& b, double yaw, double pitch, const Planet& p, const Blocks& blocks, double size,
        double reach, int material, bool join) {
    Hit h;
    Vec o = b.eye(), dir = b.axes.forward(yaw, pitch);
    double end = reach;
    const Block* found = nullptr;
    for (auto& obj : blocks) {
        if ((obj.center - o).length2() > 2.*(reach*reach+obj.halfExtents().length2()))
            continue;
        Vec normal;
        double t = rayBox(obj, o, dir, normal);
        if (t < end) {
            end = t;
            found = &obj;
            h.normal = normal;
        }
    }
    auto above = [&](Vec v) { return v.length() - walkRadius(p, unit(v)); };
    bool terrain = false;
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
            terrain = true;
            end = t;
            break;
        }
    }
    // A canoe placement ray stops on the sea surface, not the seabed.
    if (canoe(material) && p.ocean && o.length()>p.radius) {
        double a=dot(o,dir), discriminant=a*a-(o.length2()-p.radius*p.radius);
        if (a<0 && discriminant>=0) {
            double t=-a-sqrt(discriminant);
            if (t>=0 && t<end) {
                h.valid=true;
                h.point=o+dir*t;
                h.normal=unit(h.point);
                auto& boat=h.preview;
                boat.finish=material*2;
                boat.size=size;
                boat.center=h.normal*(p.radius+canoeFreeboard);
                boat.axes=orient(h.normal,cross(h.normal,b.axes.forward(yaw)));
                h.canPlace=!boat.overlaps(b.foot) && afloat(p,boat,blocks);
                return h;
            }
        }
    }
    if (!terrain && !found)
        return h;
    h.valid = true;
    h.point = o + dir * end;
    auto& next = h.preview;
    next.size = size;
    next.finish = material * 2;
    // +Z is the front of all prop models, including the television glass.
    // At a vertical aim use the player's heading to resolve the singularity.
    auto facePlayer = [&](Vec up, Vec at) {
        Vec east = cross(up, o - at);
        if (east.length2() < 1.e-8) east = cross(b.axes.forward(yaw), up);
        return orient(up, east);
    };
    if (next.prop()) {
        // Props have an independent base at the actual ray intersection.
        // Flush on a deck, slightly buried on soil so the rim doesn't float.
        Vec up = unit(h.point);
        if (terrain)
            h.normal = up;
        else {
            h.target = found->id;
            if (dot(h.normal, up) > .65) up = h.normal;
        }
        next.axes = facePlayer(up, h.point);
        double depth = next.support(h.normal);
        if (terrain)
            depth -= size * (foliage(material) ? .012 : next.furniture() ? .022 : material == 3 ? .07 : .05);
        else if (dot(h.normal, up) <= .65) {
            // Side placement offsets the center horizontally. Turn toward
            // the player from that center and solve for a flush contact.
            double low = 0, high = next.halfExtents().length();
            for (int i = 0; i < 20; ++i) {
                next.axes = facePlayer(up, h.point + h.normal * depth);
                double required = next.support(h.normal);
                if (fabs(required - depth) < .000001 || i == 19) break;
                if (required > depth) low = depth;
                else high = depth;
                depth = (low + high) * .5;
            }
        }
        next.center = h.point + h.normal * depth;
    } else if (terrain) {
        // Place the base at the actual intersection. A small inset keeps a
        // thin board grounded without burying it as the slope changes.
        h.normal = unit(h.point);
        next.axes = northFrame(h.normal);
        double half = next.halfExtents().y;
        next.center = h.point + h.normal * (half - std::min(.04 * size, .16 * half));
    } else {
        // A face sets the local axes, never the cursor's position on it.
        // Only an explicit kit join can move a piece to a mating edge.
        h.target = found->id;
        next.axes = found->axes;
        if (!join || !joinStructure(h, *found, blocks))
            next.center = h.point + h.normal * next.support(h.normal);
        else if (!next.withinReach(o, reach))
            return h;
    }
    h.canPlace = (!automobile(material) || parked(p,next,blocks)) &&
                 !next.overlaps(b.foot) && canFit(next, blocks, p);
    return h;
}
} // namespace skybox
