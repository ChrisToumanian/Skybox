#include "net.hpp"
#include "environment.hpp"
#include <iostream>
#include <stdexcept>
using namespace skybox;
static void check(bool ok, const char* message) {
    if (!ok)
        throw std::runtime_error(message);
}
static void checkFaceSnapping(const Planet& p, const Body& site) {
    // Isolate each face above the surface. Aim off-centre to catch a preview
    // that tracks the cursor instead of snapping to the neighbour's centre.
    const Frame& frame = site.axes;
    for (double size : {.5, 1., 1.75}) {
        Block base{7, site.foot + frame.y * 15, frame, size};
        for (Vec normal : {frame.x, frame.y, frame.z, frame.x * -1, frame.y * -1, frame.z * -1}) {
            Vec tangent = fabs(dot(normal, frame.x)) < .5 ? frame.x : frame.z;
            Vec eye = base.center + normal * 5 + tangent * .8;
            Body viewer{frame, eye - frame.y * 1.68};
            Vec point = base.center + normal * (.5 * size) - tangent * (.31 * size);
            Vec q = frame.local(unit(point - eye));
            Hit hit = aim(viewer, atan2(q.x, -q.z), asin(q.y), p, {base}, size, 7);
            check(hit.target == base.id && hit.canPlace, "face not buildable");
            check((hit.normal - normal).length() < 1e-8, "wrong face");
            check((hit.preview.center - base.center - normal * size).length() < 1e-8,
                  "snapped centre must be one cell along the face normal");
            check((hit.preview.axes.x - base.axes.x).length() < 1e-8 &&
                      (hit.preview.axes.y - base.axes.y).length() < 1e-8,
                  "snapped grid must retain its orientation");
            if (fabs(dot(normal, frame.y)) < .5) {
                auto prop = aim(viewer, atan2(q.x, -q.z), asin(q.y), p, {base}, 1, 7, tv);
                auto toEye = prop.preview.axes.local(eye - prop.preview.center);
                double depth = dot(normal, prop.preview.center - prop.point);
                check(prop.target == base.id && prop.canPlace && toEye.z > 0 && fabs(toEye.x) < 1.e-6 &&
                          fabs(depth - prop.preview.support(normal)) < 1.e-5,
                      "side-mounted TV must face player and sit flush");
            }
        }
    }
}
static void checkMovement(const Planet& p) {
    auto site = destination(p, Region::Meadow);
    auto f = site.axes;
    Vec origin = site.foot + f.y * 12;
    Body b{f, origin};
    Blocks floor;
    for (int z = -14; z <= 2; ++z)
        for (int x = -1; x <= 1; ++x)
            floor.push_back(
                {unsigned(floor.size() + 1), origin + f.world({double(x), -.5, double(z)}), f, 1, 4});
    {
        Body walker = b, bystander{f, origin-f.z*1.4};
        bystander.axes = orient(unit(bystander.foot),f.x);
        Motion walk;
        walk.forward = 1;
        Vec start = bystander.foot;
        double nearest = 100.;
        for (int i=0; i<65; ++i) {
            moveAmong(walker,walk,p,floor,{&bystander});
            nearest = std::min(nearest,(walker.foot-bystander.foot).length());
        }
        double pushed = (bystander.foot-start).length();
        std::cout << "Closest approach " << nearest << " m, push " << pushed << " m.\n";
        check(nearest>.67 && nearest<.72,"player collision distance");
        check(pushed>.01 && pushed<.18,"resisted player shove");
        check(dot(walker.foot-bystander.foot,f.z)<-.5,"slide around standing player");
        std::cout << "Player collision, gentle shove and continuous slide passed.\n";
    }
    Motion tap;
    tap.vertical = 1;
    double apex = 0;
    for (int i = 0; i < 55; ++i) {
        move(b, (i == 0 || i == 22) ? tap : Motion{}, p, floor);
        apex = std::max(apex, dot(b.foot - origin, f.y));
        check(!b.swimming(p), "air counted as swimming");
    }
    check(apex > 1.1 && apex < 1.22 && (origin - b.foot).length() < .0001, "one-block jump and landing");
    for (int sprint : {0,1}) {
        Motion walking;
        walking.forward = 1;
        walking.sprint = sprint;
        Motion press = walking;
        press.vertical = 1;
        // Land mid-stride on a 1.5% descent. The next step drops just
        // 1-2 mm, enough to expose a body hovering over the previous floor.
        Blocks ramp{transformed({1, origin - f.y*.5, f}, {}, 0., -.015)};
        Body landing{f, origin + f.y*.01, f.y*-1.};
        move(landing, walking, p, ramp);
        check(landing.velocity.length2() == 0., "missed shallow ramp landing");
        move(landing, press, p, ramp);
        check(dot(landing.velocity,f.y) > 6., "walking jump after a shallow landing");

        // A press arriving a couple ticks before the foot touches down
        // must launch once, with no second impulse when the player lands.
        Body buffered{f, origin + f.y*.03, f.y*-1.};
        move(buffered, press, p, floor);
        check(buffered.jumpBuffer > 0 && dot(buffered.velocity,f.y)<0., "jumped before touchdown");
        move(buffered, walking, p, floor);
        move(buffered, walking, p, floor);
        check(dot(buffered.velocity,f.y)>6. && !buffered.jumpBuffer, "lost buffered walking jump");
        for (int i=0; i<55; ++i) move(buffered, walking, p, floor);
        check(buffered.velocity.length2()==0. && fabs(dot(buffered.foot-origin,f.y))<.001,
              "repeated walking jump from one press");

        Body downhill{f,origin+f.y};
        auto stairs=floor;
        stairs.push_back({999,origin+f.y*.5,f});
        Motion downhillStep;
        downhillStep.forward=1;
        downhillStep.sprint=sprint;
        for (int i=0;i<25 && !downhill.jumpGrace;++i)
            move(downhill,downhillStep,p,stairs);
        check(downhill.jumpGrace==Body::graceTicks,"missing downhill grace");
        Body late = downhill;
        for (int i=0;i<Body::graceTicks-1;++i) move(downhill,downhillStep,p,stairs);
        move(downhill,tap,p,stairs);
        check(dot(downhill.velocity,f.y)>6 && !downhill.jumpGrace,"downhill jump lost");
        move(downhill,tap,p,stairs);
        check(dot(downhill.velocity,f.y)<6.4,"double jump during grace");
        for (int i=0;i<Body::graceTicks;++i) move(late,downhillStep,p,stairs);
        move(late,tap,p,stairs);
        check(dot(late.velocity,f.y)<0,"jump allowed too late in fall");
    }
    std::cout << "Downhill jumps at walk and sprint speeds passed.\n";
    Blocks roof = floor;
    roof.push_back({100, origin + f.y * 2.65, f});
    for (int i = 0; i < 60; ++i) {
        move(b, i == 0 ? tap : Motion{}, p, roof);
        check(dot(b.foot - origin, f.y) < .351, "head passed through roof");
    }
    check((b.foot - origin).length() < .001, "floating under ceiling");
    Block step{101, origin + f.world({0, .5, -1}), f};
    auto course = floor;
    course.push_back(step);
    Motion forward;
    forward.forward = 1;
    for (int i = 0; i < 17; i++)
        move(b, forward, p, course);
    check(dot(b.foot - origin, f.y) < .0001, "walked through full cube");
    for (int i = 0; i < 51; i++) {
        auto m = i < 25 ? forward : Motion{};
        m.vertical = i == 0;
        move(b, m, p, course);
    }
    check(fabs(dot(b.foot - origin, f.y) - 1) < .001, "failed to jump onto adjacent block");
    for (int i = 0; i < 50; i++)
        move(b, {}, p, floor);
    check(fabs(dot(b.foot - origin, f.y)) < .001, "did not fall after removing support");
    b = {f, origin + f.y * 55};
    for (int i = 0; i < 300; ++i)
        move(b, {}, p, floor);
    check((origin - b.foot).length() < .001, "long fall tunneled through ground");
    // Approach a rotated row while pressing into it, crossing the seams.
    for (int z = 1; z >= -13; --z)
        floor.push_back({uint32_t(200 - z), origin + f.world({1, .5, double(z)}), f});
    b = {orient(unit(origin + f.x * .19), unit(f.x + f.z * .6)), origin + f.x * .19};
    Vec direction = unit(f.x - f.z * 1.4);
    forward.yaw = atan2(dot(direction, b.axes.x), -dot(direction, b.axes.z));
    for (int i = 0; i < 135; i++) {
        Vec old = b.foot;
        move(b, forward, p, floor);
        Vec local = f.local(b.foot - origin);
        if (fabs(local.x - .19) > .0003)
            std::cerr << "Wall step " << i << " x " << local.x << " z " << local.z << " y " << local.y
                      << '\n';
        check(fabs(local.x - .19) < .0003, "wall penetration");
        check(dot(old - b.foot, f.z) > .056, "caught on seam of a rotated wall");
    }
    auto lamp = aim(site, .21, -.65, p, {}, 1, 7, 3);
    auto pot = aim(site, .25, -.65, p, {}, 1, 7, 4);
    check(lamp.canPlace && pot.canPlace &&
              (lamp.preview.center - lamp.point - lamp.normal * .43).length() < .0001,
          "lamp did not follow ground click");
    check((pot.preview.center - pot.point - pot.normal * .45).length() < .0001,
          "ceramic did not follow click");
    for (int material : {3, 4, tv, litTable, 8}) {
        auto placed = aim(site, .25, -.65, p, {}, 1, 7, material);
        Vec toEye = placed.preview.axes.local(site.eye() - placed.preview.center);
        check(placed.valid && toEye.z > 0 && fabs(toEye.x) < 1.e-6, "front must face player");
    }
    for (int material : {0, 1, 2, 5}) {
        auto grid = aim(site, .25, -.65, p, {}, 1, 7, material);
        Vec sector = grid.normal * (p.radius / 96.);
        auto fixed = northFrame(unit({round(sector.x), round(sector.y), round(sector.z)}));
        check(grid.valid && (grid.preview.axes.x - fixed.x).length() < 1.e-8 &&
              (grid.preview.axes.y - fixed.y).length() < 1.e-8,
              "first foundation must retain sector grid orientation");
    }
    auto table = aim(site, .21, -.65, p, {}, 1, 7, litTable);
    check(table.canPlace && table.preview.freePlaced(), "place table off-grid");
    table.preview.id = 24;
    auto top = table.preview.center + table.preview.axes.y * table.preview.halfExtents().y;
    Vec look = site.axes.local(unit(top - site.eye()));
    auto screen = aim(site, atan2(look.x, -look.z), asin(look.y), p, {table.preview}, 1, 7, tv);
    check(screen.target == 24 && screen.canPlace && screen.preview.freePlaced(), "TV fits on table");
    check(
        (screen.preview.center - top - screen.preview.axes.y * screen.preview.halfExtents().y).length() <
            .00001,
        "TV floats above tabletop");
    check(dot(screen.preview.axes.z, unit(site.eye() - screen.preview.center)) > .65, "TV faces viewer");
    lamp.preview.id = 23;
    auto withLamp = aim(site, 1.4, -.72, p, {lamp.preview}, 1, 7);
    auto withoutLamp = aim(site, 1.4, -.72, p, {}, 1, 7);
    check((withLamp.preview.center - withoutLamp.preview.center).length() < .00001,
          "prop disturbed grid");
    Block inclined{903, withoutLamp.preview.center + f.z * 4, f};
    auto withTilt = aim(site, 1.4, -.72, p, {transformed(inclined, {}, .5, .4)}, 1, 7);
    check((withTilt.preview.center - withoutLamp.preview.center).length() < .00001 &&
              (withTilt.preview.axes.x - withoutLamp.preview.axes.x).length() < .00001,
          "tilted wall disturbed ground grid");
    Block edited = transformed(step, {2, 0, 0}, .76);
    check(canFit(edited, {step}, p) &&
              !canFit(transformed(edited, {-1.5, 0, -1.3}, -.76),
                      {{120, edited.center + edited.axes.world({-1.5, 0, -1.3}), f}}, p),
          "rotated collision");
    Block panel{901, origin, f, 1, tv * 2};
    auto turned = transformed(panel, {}, .64, .39);
    auto twice = transformed(transformed(panel, {}, 0, .39), {}, .64);
    check((turned.axes.x - twice.axes.x).length() < 1.e-8 &&
          (turned.axes.y - twice.axes.y).length() < 1.e-8 &&
          fabs(dot(turned.axes.y, f.y) - cos(.39)) < 1.e-8,
          "turn after tilt must preserve local tilt");
    auto tilted = transformed(panel, {}, .4, acos(-1.) * .5);
    check(tilted.overlaps(origin) && !tilted.overlaps(origin + f.y * .4),
          "player collision must use tilted object bounds");
    Body drop{f, origin + f.y * 2};
    for (int i = 0; i < 60; ++i) move(drop, {}, p, {tilted});
    check(fabs(dot(drop.foot - origin, f.y) - tilted.halfExtents().z) < .0001,
          "landing on a tilted panel");
    std::cout << "Movement, wall slide, props and editing passed. Jump apex " << apex << " m.\n";
}
static void checkSlopes(const Planet& p) {
    auto site = destination(p, Region::Desert);
    bool steep = false, rock = false, downhill = false;
    for (int i = 0; i < 12000 && (!steep || !rock || !downhill); ++i) {
        Vec up = unit(site.foot + site.axes.x * (int(hash32(i) % 300) - 150) +
                      site.axes.z * (int(hash32(i + 1) % 270) - 135));
        auto f = northFrame(up);
        Vec q = surface(p, up);
        if (q.length() < p.radius + 4)
            continue;
        auto derivative = [&](Vec axis) {
            return (sample(p, unit(q + axis * .08)).height - sample(p, unit(q - axis * .08)).height) /
                   .16;
        };
        Vec normal = f.x * derivative(f.x) + f.z * derivative(f.z);
        double ground = walkRadius(p, up);
        if (!downhill && normal.length()>.35 && normal.length()<.85 && ground-q.length()<.001) {
            Body walker{f,up*ground};
            Motion m;
            m.forward = 1;
            m.yaw = atan2(-dot(normal,f.x),dot(normal,f.z));
            for (int j=0; j<5; ++j) move(walker,m,p,{});
            if (walker.foot.length()<ground-.06) {
                m.vertical = 1;
                move(walker,m,p,{});
                check(dot(walker.velocity,walker.axes.y)>6.,"jump on descending terrain");
                downhill = true;
            }
        }
        if (!steep && normal.length() > 1.7 && ground - q.length() < .001) {
            Body walker{f, q};
            Motion m;
            m.forward = 1;
            m.yaw = atan2(dot(normal, f.x), -dot(normal, f.z));
            for (int j = 0; j < 24; ++j)
                move(walker, m, p, {});
            check(walker.foot.length() <= q.length() + .01, "climbed a cliff");
            steep = true;
        }
        if (!rock && ground > q.length() + .24 && normal.length() < .25) {
            Vec start = unit(q + f.z * 1.7);
            Body hiker{orient(start, f.x), start * walkRadius(p, start)};
            Motion m;
            m.forward = 1;
            for (int j = 0; j < 48; ++j) {
                if (hiker.velocity.length2()==0. || hiker.jumpGrace) {
                    Body takeoff = hiker;
                    Motion press = m;
                    press.vertical = 1;
                    move(takeoff,press,p,{});
                    for (int k=0; k<6; ++k) move(takeoff,m,p,{});
                    check(dot(takeoff.velocity,takeoff.axes.y)>3., "boulder canceled a walking jump");
                }
                move(hiker, m, p, {});
                double base = surface(p, hiker.axes.y).length();
                if (hiker.foot.length() - base > .2 &&
                    fabs(walkRadius(p, hiker.axes.y) - hiker.foot.length()) < .001)
                    rock = true;
            }
        }
    }
    check(steep && rock && downhill, "failed to exercise slope and boulder traversal");
    std::cout << "Steep terrain and natural boulder traversal passed.\n";
}
static void checkEnvironment(Planet p) {
    p.hour=12;
    p.dayMinutes=0;
    p.weather=1;
    Vec here{p.radius,0,0}, opposite=here*(-1.);
    check(localHour(p,0,here)==12 && localHour(p,0,opposite)==0,"opposite solar time");
    check(dot(here,sunlight(12))>0 && dot(opposite,sunlight(12))<0,"terminator");
    Forecasts weather;
    setWeather(p,weather,here,3);
    check(weatherAt(p,weather,here,0).x==1 && weatherAt(p,weather,opposite,0).x==0,
          "regional thunderstorm");
    setWeather(p,weather,opposite,4);
    check(weatherAt(p,weather,opposite,0).y==1 && weatherAt(p,weather,here,0).x==1,
          "independent weather");
    int count=0;
    for (int t=0;t<84;t+=6) {
        auto nearby=strikes(p,weather,here,t);
        auto same=strikes(p,weather,here,t);
        check(nearby.size()==same.size(),"strike count");
        for (size_t i=0; i<nearby.size(); ++i) {
            auto& bolt=nearby[i];
            double surfaceRadius=p.radius+std::max(0.,sample(p,unit(bolt.ground)).height);
            check(fabs(bolt.ground.length()-surfaceRadius)<.001,"strike touches surface");
            check(bolt.time==same[i].time && bolt.seed==same[i].seed,"strike repeatability");
            check(fabs(bolt.arrival(bolt.ground+Vec{686,0,0})-bolt.time-2)<.00001,"sound delay");
            ++count;
        }
    }
    check(count>0,"no lightning in a storm");
    auto w = weatherAt(p,weather,here,180).x;
    check(w>0 && w<1 && (frontCenter(p,weather.front(),180)-unit(here)).length()>0,
          "storm drifts and weakens");
    check(weatherAt(p,weather,here,301).x==0 && weatherChoice(p,weather,here,301)==1 &&
          cloudCover(p,weather,here,301)==cloudCover(p,{},here,301),"storm returns to local climate");
    pruneForecasts(weather,301);
    check(weather.size()==1 && weather.front().kind==4,"only spent shower removed");
    setWeather(p,weather,here,2,305);
    check(weatherAt(p,weather,here,304).x==0 && weatherAt(p,weather,here,305).x==.65 &&
          weatherAt(p,weather,here,610).x==0,"rain uses server time");
    std::cout << "Regional sunlight, weather, lightning and thunder delay passed.\n";
}
static void checkAlpineDivide() {
    Planet p;
    p.seed = 973121;
    const auto frame = northFrame(unit({.0829,.8294,.5518}));
    double low = 500., high = -500.;
    // Cross the same range as the gallery camera. Check a broad relief
    // range and continuity without prescribing a particular ridge profile.
    for (int x=-1000; x<=1000; x+=20) {
        for (int z=-1000; z<=1000; z+=20) {
            Vec point = frame.y*p.radius + frame.x*x + frame.z*z;
            double h = sample(p,unit(point)).height;
            check(h > -500 && h < 440, "alpine terrain outside flight or replication bounds");
            double adjacent = sample(p,unit(point+frame.x*.001)).height;
            check(fabs(h-adjacent)<.05, "discontinuous alpine sampler");
            low = std::min(low,h);
            high = std::max(high,h);
        }
    }
    check(high-low>140., "lost alpine valley relief");
    std::cout << "Alpine divide elevations " << low << " to " << high << " m.\n";
}
int wmain() {
    try {
        Planet p{};
        checkEnvironment(p);
        checkMovement(p);
        checkSlopes(p);
        checkAlpineDivide();
        int sea = 0, rivers = 0;
        constexpr int total = 32000;
        for (int i = 0; i < total; ++i) {
            double y = (i + .5) * 2 / total - 1, r = sqrt(1 - y * y), a = i * 2.3999632297;
            auto land=sample(p, {r*cos(a),y,r*sin(a)});
            check(land.height > -500 && land.height < 440, "world terrain out of bounds");
            sea+=land.height<0;
            if (land.river>.8 && land.height<0) ++rivers;
        }
        std::cout << "Water coverage: " << 100. * sea / total << "%\n";
        check(rivers>4,"swimmable river channels");
        check(sea > total * .55 && sea < total * .65, "ocean fraction");
        for (int i = 0; i < 6; ++i) {
            Body site = destination(p, Region(i));
            auto s = sample(p, site.axes.y);
            std::cout << locations[i] << " h " << s.height << " heat " << s.heat << " humidity "
                      << s.moisture << "\n";
            check(s.height > 0, "landmark on land");
        }
        Body swimmer = destination(p, Region::Coast);
        Motion input;
        input.forward = 1;
        for (int i = 0; i < 820 && !swimmer.swimming(p); i++)
            move(swimmer, input, p, {});
        check(swimmer.swimming(p), "water entry");
        for (int i = 0; i < 300; ++i)
            move(swimmer, input, p, {});
        input.forward = 0;
        input.vertical = -1;
        for (int i = 0; i < 120; i++)
            move(swimmer, input, p, {});
        check(swimmer.eye().length() < p.radius, "dive");
        // A buoyant swimmer should be able to move away from an overhead block.
        Body under = swimmer;
        Blocks roof{{5, under.foot + under.axes.y * 2.3001, under.axes, 1, 4}};
        Motion along;
        along.forward = 1;
        for (int i = 0; i < 75; i++)
            move(under, along, p, roof);
        check((under.foot - swimmer.foot).length() > 1.5, "escape under deck");
        Block lamp{4, under.foot + under.axes.x * .61 + under.axes.y * .5, under.axes, 1, 6};
        check(!lamp.overlaps(under.foot), "walk past lamp");
        lamp.finish = 0;
        check(lamp.overlaps(under.foot), "solid block collision");
        checkFaceSnapping(p, swimmer);
        input.vertical = 1;
        for (int i = 0; i < 180; i++)
            move(swimmer, input, p, {});
        check(swimmer.eye().length() > p.radius, "resurface");
        p.ocean = false;
        auto a = spawn(p, 5678, {}), b = spawn(p, 5678, {});
        checkFaceSnapping(p, a);
        check((a.foot - b.foot).length() < 1e-9, "repeatability");
        Planet other = p;
        other.seed++;
        check((surface(other, a.axes.y) - a.foot).length() > .001, "different seed");
        auto h = aim(a, 0, -.61, p, {}, 1, 7);
        check(h.valid && h.canPlace, "terrain hit");
        h.preview.id = 1;
        Blocks blocks{h.preview};
        auto d = unit(h.preview.center - a.eye());
        Vec q = a.axes.local(d);
        auto stack = aim(a, atan2(q.x, -q.z), asin(q.y), p, blocks, 1, 7);
        check(stack.target == 1, "hit block before ground");
        check(fabs((stack.preview.center - h.preview.center).length() - 1) < 1.e-6, "face snap");
        check(!aim(a, 0, 1.3, p, {}, 1, 7).valid, "sky");
        check(!aim(a, 0, -1.56, p, {}, 1, 7).canPlace, "self overlap");
        std::stringstream s;
        Block copy;
        s << std::setprecision(17) << h.preview;
        s >> copy;
        check(s && copy.id == 1 && (copy.center - h.preview.center).length() < 1e-7, "save roundtrip");
        Motion m;
        m.forward = 1;
        for (int i = 0; i < 60; i++)
            move(a, m, p, {});
        m.sprint = 1;
        auto c = b;
        for (int i = 0; i < 60; i++)
            move(c, m, p, {});
        double ratio = (c.foot - b.foot).length() / (a.foot - b.foot).length();
        check(p.sprint == 6.4 && ratio > 1.25 && ratio < 1.65, "moderate sprint");
        Vec eye = b.eye() + b.axes.y*15;
        Vec back = b.axes.z;
        Block wall;
        wall.center = eye + back*3;
        wall.axes = b.axes;
        check(cameraRoom(p, {wall}, eye, back, 24) < 2.5, "follow camera clears wall");
        check(cameraRoom(p, {}, eye, b.axes.y, 24) == 24, "unobstructed camera");
        check(cameraRoom(p, {}, eye, b.axes.y*(-1), 24) < 17, "follow camera clears ground");
        p.radius = 4000;
        Vec n = unit({.0001, 1., .0001});
        Body polar{northFrame(n), surface(p, n)};
        for (int i = 0; i < 50000; i++)
            move(polar, m, p, {});
        check((polar.foot - surface(p, polar.axes.y)).length() < 1e-6, "smaller planet surface");
        check(fabs(polar.axes.x.length() - 1) < 1.e-7, "orthonormal basis");
        std::cout << "World tests passed.\n";
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
    return 0;
}
