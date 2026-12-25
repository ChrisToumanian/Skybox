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
double noise(Vec p, uint32_t seed) {
    int ix = int(floor(p.x)), iy = int(floor(p.y)), iz = int(floor(p.z));
    constexpr uint32_t A = 0x9e3779b1U, B = 0x7f4a7c15U, C = 0x94d049bbU;
    uint32_t base = seed + ix * A + iy * B + iz * C;
    auto fade = [](double t) { return t * t * (3 - 2 * t); };
    double x = fade(p.x - ix), y = fade(p.y - iy), z = fade(p.z - iz);
    auto row = [&](uint32_t h) { return mix(hash32(h), hash32(h + A), x); };
    return mix(mix(row(base), row(base + B), y), mix(row(base + C), row(base + C + B), y), z) *
               (2. / 4294967295.) -
           1.;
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
    // Keep old coastal worlds, beaches, and valley floors on their original
    // surface. Use the carved valley floor to protect low riverbanks. These fields drive
    // the collision surface, streamed mesh, spawn search and map samples.
    if (planet.continents && height > 22. && inland > 0.) {
        if (cold > 0. && mountain > 28. && inland > .20) {
            // A broad glacial trough with interleaving, sharp arêtes. Side
            // spurs feed into the main divide instead of tracing its contour.
            double spine = f(r, 102, 81) + .23*f(q, 39, 82);
            double ridge = 1. - std::min(1., fabs(spine));
            double spur = f(r, 51, 83) + .24*f(q, 18, 84);
            double cirque = smooth(.08,.73,ridged);
            double split = fabs(f(q, 24, 85) + .24*f(p, 11, 86));
            double relief = 51.*(ridge*ridge-.39) + 28.*(.37-fabs(spur)) +
                            13.*(.31-split) + 3.2*f(p, 8, 87);
            mountain += smooth(.20,.83,inland)*smooth(28., 94., mountain) *
                        (cirque*(relief+23.*ridged*ridge) - 12.*(1.-cirque));
        }
        if (grass < 1. && cold < 1. && rock > .10 && mesa > 6.) {
            // Resistant cap rock survives in broad remnants bounded by
            // vertical joints. Softer beds retreat as two stepped aprons.
            double joint = fabs(f(r, 40, 88) + .16*f(q, 13, 89));
            double incision = 1. - smooth(.01, .23, joint);
            double edge = mesa + 6.*f(q, 80, 90) + 2.3*f(r, 22, 91) - 3.6*incision;
            double capField = smooth(24., 33., edge);
            double tower = smooth(37., 45., edge);
            double apron = 3.*smooth(9.,13.,edge) + 5.*smooth(16.,19.,edge);
            double plateau = cap + 10. + 13.*tower + 1.4*f(r, 21, 92) -
                             (2.5+2.*tower)*incision + .17*std::max(0.,h-cap);
            double base = mesa + .56*(strata+h-mesa) + apron - 3.1*incision;
            strata = mix(strata,mix(base,plateau,capField)-h,smooth(.10,.92,rock)*smooth(6.,18.,mesa));
        }
        double upland = mix(mix(desert + strata, rolling, grass), mountain, cold);
        height += smooth(22.,81.,height) * inland * (upland-land);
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
constexpr double bodyWidth = .31, bodyHeight = 1.8, stepHeight = .41;
constexpr double gravity = 20., jumpSpeed = 6.9, terminalSpeed = 26.;

// Vector from the closest point on a block's footprint to the cylinder axis.
Vec separation(Vec local, Vec extent) {
    return {local.x - std::clamp(local.x, -extent.x, extent.x), 0,
            local.z - std::clamp(local.z, -extent.z, extent.z)};
}
struct Floor {
    double terrain, bottom, ceiling;
};
// Walk the radial line through the player's feet. Only consider surfaces on
// the correct side of the player, even when a fast fall crosses a thin tile.
Floor clearance(Vec up, double height, double terrain, const Blocks& blocks, double step) {
    Floor result{terrain, terrain, 1.e12};
    for (const auto& o : blocks) {
        Vec delta = up * height - o.center;
        if (delta.length2() > 100.)
            continue;
        Vec local = o.axes.local(delta);
        double align = dot(o.axes.y, up);
        if (align < .5 || separation(local, o.halfExtents()).length2() >= bodyWidth * bodyWidth)
            continue;
        double top = height + (o.halfExtents().y - local.y) / align;
        double underside = height + (-o.halfExtents().y - local.y) / align;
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
        Vec correction;
        double deepest = 0;
        for (const auto& o : blocks) {
            Vec delta = target - o.center;
            if (delta.length2() > 100.)
                continue;
            Vec a = o.axes.local(delta);
            double half = o.halfExtents().y;
            if (a.y >= half - step - .00001 || a.y + bodyHeight <= -half)
                continue;
            Vec offset = separation(a, o.halfExtents());
            double d2 = offset.length2();
            if (d2 >= bodyWidth * bodyWidth)
                continue;
            if (d2 < 1.e-16)
                return false;
            double distance = sqrt(d2);
            if (bodyWidth - distance > deepest) {
                deepest = bodyWidth - distance;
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
    Vec a = axes.local(feet - center);
    return a.y < halfExtents().y - .035 && a.y + bodyHeight > -halfExtents().y &&
           separation(a, halfExtents()).length2() < width * width;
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
    if (b.swimming(p)) {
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
    const bool jumping = (grounded || b.jumpGrace > 0) && m.vertical > 0;
    const bool walking = grounded && !jumping;
    if (walking && !m.forward && !m.strafe && fabs(start - here.bottom) < .00001)
        return;
    double speed = jumping ? jumpSpeed : dot(b.velocity, up);
    // Integrate exactly for one fixed tick, then sweep to the first floor
    // or ceiling. Keep a downward velocity at a ceiling to resume falling.
    double nextSpeed = std::max(-terminalSpeed, speed - gravity * tick);
    double height = start + (speed + nextSpeed) * (.5 * tick);
    if (height >= here.ceiling) {
        height = here.ceiling;
        nextSpeed = -gravity * tick * .5;
    }
    if (height <= here.bottom) {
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
        if (slide(target, blocks, step)) {
            Vec direction = unit(target);
            double finalLand = p.radius + sample(p, direction).height;
            double terrain = walkRadius(p, direction, finalLand);
            Floor there = clearance(direction, height, terrain, blocks, step);
            // A low ceiling can prevent a step up. Do not embed the head
            // in an overhang, even when approaching on a steep slope.
            if (there.bottom <= there.ceiling &&
                finalLand <= std::max(height, bare) + (target - up * height).length() * maxGrade + .001 &&
                (walking || terrain <= height + .18)) {
                nextUp = direction;
                floor = there.bottom;
            }
        }
    }
    if (height <= floor || (walking && height - floor <= .16)) {
        height = floor;
        nextSpeed = 0.;
    } else if (walking) {
        height = std::max(floor, height - .5 * gravity * tick * tick);
        nextSpeed = -gravity * tick;
    }
    if (p.ocean && height < p.radius - 1.12) {
        height = std::max(height, p.radius - 1.23);
        nextSpeed = 0.;
    }
    // Only stepping off support starts grace. A jump consumes it, even
    // if the player immediately hits a ceiling. Never refresh it in free fall.
    int grace = 0;
    if (!jumping && nextSpeed < 0.)
        grace = walking ? Body::graceTicks : std::max(0,b.jumpGrace-1);
    b = {orient(nextUp, b.axes.x), nextUp * height, nextUp * nextSpeed, grace};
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

Block transformed(Block source, Vec offset, double angle) {
    source.center = source.center + source.axes.world(offset);
    source.axes = orient(source.axes.y, source.axes.x * cos(angle) + source.axes.z * sin(angle));
    return source;
}
bool canFit(const Block& next, const Blocks& blocks, const Planet& p) {
    if (next.center.length() < walkRadius(p, unit(next.center)) - .44 * next.size)
        return false;
    // Test both sets of face normals so rotated objects can sit flush.
    auto extent = [](const Block& b, Vec n) {
        Vec r = b.halfExtents();
        return r.x * fabs(dot(n, b.axes.x)) + r.y * fabs(dot(n, b.axes.y)) + r.z * fabs(dot(n, b.axes.z));
    };
    for (const auto& o : blocks) {
        Vec d = next.center - o.center;
        if (o.id == next.id || d.length2() > (o.size + next.size) * (o.size + next.size))
            continue;
        bool separate = false;
        for (Vec n : {next.axes.x, next.axes.y, next.axes.z, o.axes.x, o.axes.y, o.axes.z}) {
            if (fabs(dot(d, n)) + .002 >= extent(o, n) + extent(next, n)) {
                separate = true;
                break;
            }
        }
        if (!separate)
            return false;
    }
    return true;
}
// Intersect in the block's own tangent frame, retaining the actual hit face.
static double rayBox(const Block& block, Vec origin, Vec dir, Vec& normal, double margin = 0) {
    Vec o = block.axes.local(origin - block.center), d = block.axes.local(dir);
    double nearT = 0, farT = 1e9, half = block.halfExtents().y;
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
    if (!slab(o.x, d.x, block.axes.x, block.halfExtents().x) || !slab(o.y, d.y, block.axes.y, half) ||
        !slab(o.z, d.z, block.axes.z, block.halfExtents().z))
        return 1e9;
    return nearT;
}
// Sweep an expanded box for near-plane clearance and sample the same relief
// (including climbable boulders) that supports the player.
double cameraRoom(const Planet& planet, const Blocks& blocks, Vec origin, Vec dir, double reach) {
    if (reach <= 0) return 0;
    for (const auto& object : blocks) {
        Vec normal;
        reach = std::min(reach, rayBox(object, origin, dir, normal, .18));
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
        double reach, int material) {
    Hit h;
    Vec o = b.eye(), dir = b.axes.forward(yaw, pitch);
    double end = reach;
    const Block* found = nullptr;
    for (auto& obj : blocks) {
        if ((obj.center - o).length2() > (reach + obj.size) * (reach + obj.size))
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
    if (!terrain && !found)
        return h;
    h.valid = true;
    h.point = o + dir * end;
    auto& next = h.preview;
    next.size = size;
    next.finish = material * 2;
    if (next.freePlaced()) {
        // Props have an independent base at the actual ray intersection.
        // Flush on a deck, slightly buried on soil so the rim doesn't float.
        if (terrain) {
            h.normal = unit(h.point);
            next.axes = northFrame(h.normal);
        } else {
            h.target = found->id;
            next.axes = found->axes;
        }
        // The glass faces the viewer, including on rotated table tops.
        Vec east = cross(next.axes.y, o - h.point);
        if (display(material) && east.length2() > .000001)
            next.axes = orient(next.axes.y, east);
        Vec r = next.halfExtents(), n = next.axes.local(h.normal);
        double depth = r.x * fabs(n.x) + r.y * fabs(n.y) + r.z * fabs(n.z);
        if (terrain)
            depth -= size * (next.furniture() ? .022 : material == 3 ? .07 : .05);
        next.center = h.point + h.normal * depth;
    } else if (!terrain) {
        if (found->freePlaced()) {
            h.target = found->id;
            return h;
        }
        h.target = found->id;
        next.axes = found->axes;
        next.center = found->center + h.normal * ((size + found->size) * .5);
    } else {
        h.normal = unit(h.point);
        // A stable tangent grid per planetary sector. Existing foundations
        // extend their exact frame across sector boundaries.
        Vec n = h.normal;
        double scale = p.radius / 96.;
        Vec tile = unit({round(n.x * scale), round(n.y * scale), round(n.z * scale)});
        next.axes = northFrame(tile);
        Vec anchor = tile * p.radius;
        double nearest = 12 * size;
        for (auto& obj : blocks) {
            if (obj.freePlaced())
                continue;
            double d = (obj.center - h.point).length();
            if (d < nearest && fabs(obj.size - size) < .0001) {
                anchor = obj.center;
                next.axes = obj.axes;
                nearest = d;
            }
        }
        Vec loc = next.axes.local(h.point - anchor);
        loc.x = round(loc.x / size) * size;
        loc.z = round(loc.z / size) * size;
        Vec at = anchor + next.axes.world(loc);
        double ground = next.axes.local(unit(at) * walkRadius(p, unit(at)) - anchor).y;
        loc.y = ground + size * .46;
        if (nearest < 12 * size)
            loc.y = floor((loc.y + .05 * size) / size) * size;
        next.center = anchor + next.axes.world(loc);
    }
    h.canPlace = !next.overlaps(b.foot) && canFit(next, blocks, p);
    return h;
}
} // namespace skybox
