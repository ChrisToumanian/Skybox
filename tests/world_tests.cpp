#include "net.hpp"
#include "environment.hpp"
#include "doors.hpp"
#include "scenery.hpp"
#include "seating.hpp"
#include "client/editor.hpp"
#include <iostream>
#include <stdexcept>
using namespace skybox;
static void check(bool ok, const char* message) {
    if (!ok)
        throw std::runtime_error(message);
}
static void checkTerrainBrushes() {
    // Include the pole and the longitude wrap. A circular footprint must
    // work on either side of a storage cell, regardless of the map seam.
    for (Vec up : {Vec{0,1,0}, Vec{-1,0,0}, unit(Vec{1.,-.3,1.})}) {
        Planet seeded;
        const Vec center=surface(seeded,up);
        const double base=sample(seeded,up).height;
        Vec along=unit(cross(up,Vec{0.,0.,1.}));
        auto direction=[&](double m) { return unit(up*seeded.radius+along*m); };
        auto change=[&](const Planet& p,double m) {
            Vec at=direction(m);
            return sample(p,at).height-sample(seeded,at).height;
        };
        Planet edited=seeded;
        TerrainEdit stroke{TerrainTool::Raise,center,10.,0.};
        check(applyTerrain(edited,stroke),"raise terrain");
        double lift=change(edited,0.);
        check(lift>0 && change(edited,8)>0 && change(edited,8)<lift &&
              fabs(change(edited,8)-change(edited,-8))<1.e-6,"circular feathered edge");
        check(change(edited,10.1)==0 && change(edited,-300.)==0 &&
              sample(edited,up*-1).height==sample(seeded,up*-1).height,"outside brush changed");
        auto previous=edited;
        stroke.tool=TerrainTool::Lower;
        check(applyTerrain(edited,stroke),"lower terrain");
        check(fabs(change(edited,0.))<1.e-7 && change(previous,0.)==lift &&
              !seeded.terrain,"terrain snapshot isolation");
        stroke.tool=TerrainTool::Flatten;
        stroke.level=base+1.25;
        check(applyTerrain(edited,stroke),"level pad");
        for (double metres : {-4.,0.,4.})
            check(fabs(sample(edited,direction(metres)).height-stroke.level)<1.e-5,"flat center");
        check(change(edited,11.)==0,"flatten spill");
        const auto pad=surface(edited,up);
        check(fabs(pad.length()-seeded.radius-stroke.level)<1.e-5 &&
              walkRadius(edited,up)>=pad.length()-1.e-5,"ground collision on a pad");
        if (stroke.level>0.) {
            auto hit=pickSurface(edited,{},pad+up*5.,up*-1.,10.);
            check(hit.valid && !hit.target && (hit.point-pad).length()<.04,"placement on sculpted terrain");
        }
        check(!sceneryCleared(edited,up),"ordinary sculpting cleared scenery");
        const auto beforeClear=edited;
        stroke={TerrainTool::Clear,pad,10.};
        check(applyTerrain(edited,stroke),"clear scenery");
        for (double m : {-10.1,-9.9,0.,9.9,10.1}) {
            const Vec n=direction(m);
            check(sceneryCleared(edited,n)==(fabs(m)<10.) && !sceneryCleared(beforeClear,n),
                  "clear footprint or snapshot isolation");
            check(sample(edited,n).height==sample(beforeClear,n).height,"clear changed elevation");
        }
        Vec corner=unit(up*seeded.radius+(along+cross(up,along))*8.);
        check(!sceneryCleared(edited,corner) && !sceneryCleared(edited,up*-1.),
              "clear reached outside its circular footprint");
        check(applyTerrain(edited,{TerrainTool::Raise,pad,8.}) && sceneryCleared(edited,up) &&
              sample(edited,up).height>sample(beforeClear,up).height,"sculpting lost clear mask");
        auto valid=edited.terrain;
        check(!applyTerrain(edited,{TerrainTool(4),pad}) && valid==edited.terrain,"unknown terrain tool");
        check(!applyTerrain(edited,{TerrainTool::Clear,pad,minClearRadius-.01}) &&
              valid==edited.terrain,"undersized clear mask");
        stroke.radius=maxBrushRadius+1.;
        check(!applyTerrain(edited,stroke) && valid==edited.terrain,"invalid brush changed terrain");
        stroke.radius=minClearRadius;
        stroke.center={};
        check(!applyTerrain(edited,stroke) && valid==edited.terrain,"invalid brush origin");
    }
}
static void checkClearStones() {
    Planet seeded;
    const Vec focus=destination(seeded,Region::Meadow).axes.y;
    Vec root;
    scenery::scatterCells(seeded,focus,scenery::boulderGrid,125.,scenery::boulderLayer,
        [&](Vec n,double,double,double,scenery::Random) {
            if (!root.length2() && walkRadius(seeded,n)>surface(seeded,n).length()+.4) root=n;
        });
    check(root.length2()>.99,"missing climbable stone");
    const Vec soil=surface(seeded,root), eye=soil+root*5.;
    Planet cleared=seeded;
    check(applyTerrain(cleared,{TerrainTool::Clear,soil,12.}),"clear boulder field");
    check(fabs(walkRadius(cleared,root)-soil.length())<1.e-8 &&
          walkRadius(seeded,root)>soil.length()+.4,"ghost boulder collision or stale snapshot");
    const auto before=pickSurface(seeded,{},eye,root*-1.,6.);
    const auto after=pickSurface(cleared,{},eye,root*-1.,6.);
    check(before.valid && after.valid && (after.point-soil).length()<.001 &&
          (before.point-soil).length()>.39,"cleared stone still intercepts picks");
    for (int type : {0,scenery::boulderLayer}) {
        auto count=[&](const Planet& p) {
            std::array<int,2> totals{};
            scenery::scatterCells(p,root,type ? scenery::boulderGrid : 1.05,50.,type,
                [&](Vec,double distance,double,double,scenery::Random) { ++totals[distance>12.]; });
            return totals;
        };
        const auto all=count(seeded), remaining=count(cleared);
        check(all[0] && !remaining[0] && all[1] && all[1]==remaining[1],
              "stone removal exceeded or missed the brush footprint");
    }
}
static void checkFacePlacement(const Planet& p, const Body& site) {
    // Isolate each face and aim off-center. The new piece must stay flush
    // while following the ray continuously across the struck surface.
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
            check((hit.preview.center - point - normal * (.5 * size)).length() < 1e-8,
                  "off-center placement missed the contact");
            check((hit.preview.axes.x - base.axes.x).length() < 1e-8 &&
                      (hit.preview.axes.y - base.axes.y).length() < 1e-8,
                  "mounting face must retain its orientation");
            Hit snapped=aim(viewer,atan2(q.x,-q.z),asin(q.y),p,{base},size,placementReach,0,false,{},size);
            check(snapped.canPlace && !hit.gridStep && snapped.gridStep==size &&
                  (snapped.point-hit.point).length()<1.e-8 &&
                  (snapped.gridCenter-base.center-normal*(.5*size)).length()<1.e-8 &&
                  (snapped.preview.center-base.center-normal*size).length()<1.e-8 &&
                  (cross(snapped.gridX,normal)-snapped.gridZ).length()<1.e-8,
                  "grid missed the centre of a cube face or moved the picking ray");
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
static void checkBuildCamera(const Planet& p) {
    // The second cube's top is above eye level, but plainly visible from
    // the follow camera. An eye ray aimed at that point hits its side.
    Body player{{},{0.,p.radius+410.,0.}};
    const Vec camera=player.foot+Vec{.47,4.,3.};
    Block lower{1,player.foot+Vec{0.,.5,-1.2},{},1.};
    Block upper{2,lower.center+Vec{0.,1.,0.},{},1.};
    const Blocks stack{lower,upper};
    const Vec top=upper.center+Vec{0.,.5,0.};
    for (double x:{-.43,.0,.43}) {
        Vec target=top+Vec{x,0.,.13}, dir=target-camera;
        auto hit=aimFrom(player,camera,dir,p,stack,1.,placementReach,0,false,{},1.);
        auto picked=pickSurfaceFrom(player,camera,dir,p,stack,editReach,nullptr,true);
        check(hit.canPlace && hit.target==upper.id && picked.target==upper.id &&
              (picked.point-target).length()<1.e-7 && (hit.point-target).length()<1.e-7 &&
              (hit.preview.center-upper.center-Vec{0.,1.,0.}).length()<1.e-7,
              "follow camera could not stack on visible top");
        auto prop=aimFrom(player,camera,dir,p,stack,1.,placementReach,3);
        check(prop.canPlace && prop.target==upper.id &&
              fabs(prop.preview.axes.local(player.eye()-prop.preview.center).x)<1.e-6,
              "off-axis prop should still face the avatar");
    }
    Block deck{3,player.foot-Vec{0.,.5,0.},{},1.};
    auto self=aimFrom(player,camera,player.foot-camera,p,{deck},1.,placementReach,0,false,{},1.);
    check(self.target==deck.id && !self.canPlace,"camera placement ignored player collision");
    check(!aimFrom(player,camera,{},p,stack,1.,placementReach).valid,"empty build ray");
    // Only the eye-to-contact distance counts, even with the camera
    // displaced several metres toward or away from the contact.
    const Vec edge=player.eye()-Vec{0.,0.,152.4};
    for (double z:{-3.,3.}) {
        const Vec from=player.eye()+Vec{1.,2.,z};
        for (double extra:{0.,.01}) {
            const Vec face=edge-Vec{0.,0.,extra};
            const Block block{4,face-Vec{0.,0.,.5},{},1.};
            auto hit=aimFrom(player,from,face-from,p,{block},1.,placementReach,0,false,{},1.);
            auto pick=pickSurfaceFrom(player,from,face-from,p,{block},editReach,nullptr,true);
            check(hit.canPlace==(extra==0.) && pick.valid==(extra==0.),"500 ft camera reach");
        }
    }
    const Vec ground{0.,walkRadius(p,{0.,1.,0.}),0.};
    deck.center=ground+Vec{0.,24.,0.};
    player.foot=ground+Vec{0.,editReach-1.68,0.};
    check(terrainVisibleFrom(player,player.eye()+Vec{0.,3.,0.},p,{},ground) &&
          !terrainVisibleFrom(player,player.eye()+Vec{0.,3.,0.},p,{deck},ground),
          "camera brush visibility or obstruction");
    player.foot.y+=.01;
    check(!terrainVisibleFrom(player,player.eye()-Vec{0.,3.,0.},p,{},ground),
          "camera extended terrain reach");
}
static void checkGroundGrid(const Planet& p) {
    // A different observer, heading and elevation must pick the same cell.
    // Include a pole, the map seam and a diagonal across three cube faces.
    for (Vec up : {Vec{0.,1.,0.}, Vec{-1.,0.,0.}, unit({1.,1.,1.})}) {
        const Frame patch=northFrame(up);
        const double step=.75;
        auto place=[&](double east, double north, double height) {
            Vec n=unit(up*p.radius+patch.x*east+patch.z*north);
            Body viewer{northFrame(n),n*(walkRadius(p,n)+height)};
            return aim(viewer,east,-acos(-1.)*.5,p,{},step,placementReach,0,false,{},step);
        };
        const Hit first=place(.29,.18,4.), again=place(-.23,-.32,10.), next=place(.87,-.1,6.);
        const Vec expected=up*walkRadius(p,up);
        check(first.canPlace && again.canPlace && next.canPlace && first.gridStep==step &&
              (first.gridCenter-expected).length()<1.e-7 &&
              (first.preview.center-again.preview.center).length()<1.e-7 &&
              (first.preview.center-expected-up*(.46*step)).length()<1.e-7,
              "terrain grid moved with the viewer or missed the ground");
        check((next.normal-unit(up*p.radius+first.gridX*step)).length()<1.e-9 &&
              fabs(next.gridCenter.length()-walkRadius(p,next.normal))<1.e-7,
              "adjacent grid cell missed the next terrain sample");
    }
}
static void checkFaceStretch(const Planet& p) {
    // A moved and tilted preview still transmits offsets in its original frame.
    EditTool base;
    base.source = {7, {0., p.radius+8., 0.}, {}, 1.25, 0, 0, {2., 1., .5}};
    base.offset = {.32, -.17, .48};
    base.rotation = .72;
    base.tilt = -.31;
    base.preview = transformed(base.source, base.offset, base.rotation, base.tilt);
    auto project = [](EditTool& e) {
        e.pickedPoint = e.preview.center;
        Body camera{{}, e.preview.center + Vec{0., -1.68, 6.}};
        e.project(1920, 1080, camera, 0., 0.);
    };
    auto direction = [](const EditTool& e, int face) {
        return e.stretchDirections[face%3] * (face < 3 ? 1. : -1.);
    };
    auto pull = [&](EditTool& e, int face, bool shift) {
        Vec d = direction(e, face);
        Vec start = (e.center+d*124.)*e.scale;
        e.start(EditTool::firstStretch+face, int(start.x), int(start.y), shift);
        return [&, start, d](double distance) {
            Vec end = start + d*(distance*e.scale);
            e.drag(int(end.x), int(end.y));
        };
    };
    // Looking squarely at a face collapses an axis. Looking along a
    // diagonal projects two different edges onto the same screen line.
    for (double yaw : {0., .7853981633974483, -.7853981633974483}) {
        EditTool e;
        e.preview = e.source = transformed(base.source, {}, yaw, 0.);
        project(e);
        for (int face=0; face<6; ++face) {
            Vec tip = e.center + direction(e,face)*124.;
            check(e.hit(tip.x, tip.y, EditTool::stretchMode)==EditTool::firstStretch+face,
                  "stretch handle hidden behind another face");
        }
    }
    project(base);
    const Block& b = base.preview;
    for (int face=0; face<6; ++face) {
        EditTool e = base;
        auto drag = pull(e, face, false);
        Vec normal = face%3==0 ? b.axes.x : face%3==1 ? b.axes.y : b.axes.z;
        if (face>=3) normal = normal*-1.;
        const Vec fixed = b.center - normal*b.support(normal);
        for (double distance : {44., -9., -500., 0.}) {
            drag(distance);
            const Block& next = e.preview;
            check((next.center-normal*next.support(normal)-fixed).length()<1.e-7,
                  "opposite stretch face drifted");
            Vec delta = b.axes.world(next.halfExtents()-b.halfExtents());
            check(cross(delta,normal).length()<1.e-7, "stretch changed a perpendicular dimension");
            check((transformed(e.source,e.offset,e.rotation,e.tilt).center-next.center).length()<1.e-7,
                  "server offset would move stretched preview");
            if (distance>0.) check(next.support(normal)>b.support(normal), "pulling outward shrank the face");
            if (distance<0.) check(next.support(normal)<b.support(normal), "pulling inward grew the face");
            if (distance==-500.) check(fabs(EditTool::component(next.stretch,face%3)-minStretch)<1.e-8,
                                       "face did not clamp at minimum thickness");
        }
        check((e.preview.stretch-b.stretch).length()<1.e-8, "returning to press position lost initial shape");
    }
    const Vec foot = b.center - b.axes.y*b.halfExtents().y;
    for (int face : {0, 4, 5}) {
        EditTool e = base;
        auto drag = pull(e, face, true);
        for (double distance : {50., -30., 3000., -3000., 0.}) {
            drag(distance);
            double factor = e.preview.stretch.x/b.stretch.x;
            check(validStretch(e.preview.stretch) && (e.preview.stretch-b.stretch*factor).length()<1.e-7,
                  "proportional stretch distorted a non-cubic shape");
            check((e.preview.center-b.axes.y*e.preview.halfExtents().y-foot).length()<1.e-7,
                  "proportional stretch lifted the base");
            check(distance>0. ? factor>1. : distance<0. ? factor<1. : fabs(factor-1.)<1.e-8,
                  "proportional drag reversed or drifted");
        }
    }
    base.resize(1, 2.125);
    check(base.centimetres(1)=="212.5" &&
          (base.preview.center-b.axes.y*base.preview.halfExtents().y-foot).length()<1.e-7,
          "entered height moved the lower face");
}
static void checkEditSnapping(const Planet& p) {
    const double degree = acos(-1.)/180.;
    const Frame north = northFrame(unit({.43,.71,-.58}));
    for (int slot : {0, 3}) {
        Block level{7, north.y*(p.radius+8.), north, 1., slot*2};
        // Reselect a tilted, turned piece, then rotate it again before pressing Shift.
        EditTool base;
        base.source = transformed(level, {}, 19*degree, -27*degree);
        base.rotation = 6*degree;
        base.tilt = 4*degree;
        base.preview = transformed(base.source, {}, base.rotation, base.tilt);
        base.pickedPoint = level.center;
        Body camera{north, level.center + north.z*6. - north.y*1.68};
        base.project(1920, 1080, camera, 0., 0.);
        for (int handle : {3, 5}) {
            EditTool e = base;
            const auto& ring = e.rings[handle==3 ? 0 : 1];
            auto point = [&](double angle) {
                return (e.center + ring.at(angle*degree*ring.sign))*e.scale;
            };
            Vec start = point(0.);
            auto rotate = [&](double delta, double yaw, double tilt, double tolerance = 1.e-8) {
                Vec end = point(delta);
                e.drag(int(lround(end.x)), int(lround(end.y)));
                Frame expected = transformed(level, {}, yaw*degree, tilt*degree).axes;
                check((e.preview.axes.x-expected.x).length()<tolerance &&
                      (e.preview.axes.y-expected.y).length()<tolerance,
                      "editor rotation lost absolute heading or horizon tilt");
            };
            e.start(handle, int(lround(start.x)), int(lround(start.y)), true);
            if (handle==3) {
                rotate(19., 45., -23.);
                rotate(-25., 0., -23.);
                rotate(158., 180., -23.);
            } else {
                rotate(-20., 25., -45.);
                rotate(22., 25., 0.);
                rotate(127., 25., 105.);
            }
            // A new ordinary drag must release the snap. Allow for whole cursor pixels.
            e.start(handle, int(lround(start.x)), int(lround(start.y)));
            rotate(10., handle==3 ? 190. : 25., handle==5 ? 115. : -23., .04);
        }

        // Face the source diagonally so a free screen drag moves all three local axes.
        base.offset = {.03, -.03, .03};
        base.preview = transformed(base.source, base.offset, base.rotation, base.tilt);
        const Frame& f = base.source.axes;
        camera = Body{f, base.preview.center + unit(f.x+f.z)*6. - f.y*1.68};
        base.project(1920, 1080, camera, -45*degree, 0.);
        auto move = [&](int handle, Vec delta, Vec expected) {
            EditTool e = base;
            e.start(handle, 960, 540, true);
            Vec pixels = delta * (e.pixels*e.scale);
            e.drag(960+int(lround(pixels.x)), 540+int(lround(pixels.y)));
            check((e.offset-expected).length()<1.e-8 &&
                  (e.preview.center-e.source.center-f.world(expected)).length()<1.e-8,
                  "Shift move missed the source-relative 10 cm grid");
        };
        move(0, base.directions[0]*.29, {.3, -.03, .03});
        move(1, base.directions[1]*-.29, {.03, -.3, .03});
        move(2, base.directions[2]*.29, {.03, -.03, .3});
        move(4, {.26*sqrt(2.), .26, 0.}, {.3, -.3, -.2});
    }
}
static void checkOverlapPlacement(const Planet& p, const Body& site) {
    const Frame& f = site.axes;
    Block wall{101, site.foot + f.y * 15., f};
    Body viewer{f, wall.center + f.z * 4. - f.y * 1.68};
    // The aim ray clears the neighbour, but the new piece crosses its edge.
    Block neighbour{102, wall.center + f.x * .73 + f.z, f};
    for (int slot : {0, tv}) {
        auto hit = aim(viewer, 0., 0., p, {wall, neighbour}, 1., 7., slot, false, 2);
        const auto& piece = hit.preview;
        check(hit.target == wall.id && hit.canPlace && solidsIntersect(piece, neighbour),
              "static overlap prevented placement");
        check(!solidsIntersect(piece, wall) &&
                  (piece.center - hit.point - f.z * piece.support(f.z)).length() < 1.e-5,
              "turned piece lost flush face contact");
        check(canBuildAt(piece, {neighbour}, p) && !canFit(piece, {neighbour}, p),
              "overlap permission leaked into strict fit");
    }

    constexpr int vehicleSlot = 56;
    const auto saved = assets[vehicleSlot];
    for (int kind : {20, 24}) {
        assets[vehicleSlot].kind = kind;
        assets[vehicleSlot].half = {.5, .5, .5};
        neighbour.finish = vehicleSlot * 2;
        auto hit = aim(viewer, 0., 0., p, {wall, neighbour}, 1., 7.);
        check(hit.target == wall.id && !hit.canPlace && !canBuildAt(neighbour, {hit.preview}, p),
              "vehicle overlap allowed");
    }
    assets[vehicleSlot] = saved;

    Block pillar{103, site.foot - f.y * 1., f, 1., 0, 0, {1., 3., 1.}};
    check(canBuildAt(pillar, {}, p) && !canFit(pillar, {}, p), "partly embedded pillar rejected");
    pillar.center = pillar.center - f.y;
    check(!canBuildAt(pillar, {}, p), "completely buried pillar accepted");
}
static void checkStructuralSnapping(const Planet& p) {
    // Deliberately mix the catalog slots. It is the package kind that
    // determines the connection, even after sorting or installing new packs.
    constexpr int deck = 53, rail = 31, pile = 47, beam = 44, plank = 22;
    auto saved = assets;
    auto part = [](int slot, int kind, Vec half) {
        assets[slot].kind = kind;
        assets[slot].ready = true;
        assets[slot].half = half;
    };
    part(deck, 14, {1., .12, 1.});
    part(rail, 15, {.06, .54, 1.});
    part(pile, 16, {.09, 1., .09});
    part(beam, 17, {.05, .1, 1.});
    part(plank, 17, {.025, .05, 1.});
    auto site = destination(p, Region::Meadow);
    for (int slot : {deck, rail, pile, beam, plank}) {
        auto h = aim(site, .25, -.53, p, {}, 1., 7., slot);
        const auto& obj = h.preview;
        Vec offset = obj.axes.local(obj.center - h.point);
        double height = obj.center.length() - walkRadius(p, unit(obj.center));
        check(h.valid && h.canPlace && !obj.prop(), "place timber on soil");
        check(hypot(offset.x, offset.z) < 1.e-6, "timber drifted away from the cursor");
        check(height > 0. && height <= obj.halfExtents().y + .002, "floating or buried timber");
    }
    Block foundation{123, site.foot + site.axes.y * 19., site.axes};
    foundation = transformed(foundation, {}, .673, .23);
    auto shoot = [&](const Block& base, int slot, Vec face, Vec aimOffset, Blocks others = {},
                     bool join = true) {
        others.push_back(base);
        Vec normal = base.axes.world(face);
        Vec point = base.center + base.axes.world(aimOffset) + normal * base.support(normal);
        Vec eye = point + normal * 4.8;
        Body viewer{site.axes, eye - site.axes.y * 1.68};
        Vec q = site.axes.local(normal * -1.);
        auto h = aim(viewer, atan2(q.x, -q.z), asin(q.y), p, others, 1., 7., slot, join, {}, join ? 1. : 0.);
        check(h.valid && h.target == base.id, "missed structural target");
        check(!h.gridStep, "grid overrode a structural joint");
        return h;
    };
    auto at = [](const Hit& h, const Block& base, Vec delta) {
        return h.canPlace && (h.preview.center - base.center - base.axes.world(delta)).length() < 1.e-6 &&
               (h.preview.axes.x - base.axes.x).length() < 1.e-6 &&
               (h.preview.axes.y - base.axes.y).length() < 1.e-6;
    };
    constexpr Vec top{0.,1.,0.}, x{1.,0.,0.}, z{0.,0.,1.};
    auto span = shoot(foundation, deck, top, {});
    check(at(span, foundation, {0.,.62,0.}), "deck top on ordinary foundation");
    auto base = span.preview;
    base.id = 124;
    // The same deck accepts a free rail anywhere, including fractions of
    // the width of a post. Edge alignment requires an explicit join.
    for (double xPos : {.331, .338}) {
        auto placed = shoot(base, rail, top, {xPos,0.,-.147}, {}, false);
        check(at(placed, base, {xPos,.66,-.147}), "rail snapped without an explicit join");
    }
    Blocks supports;
    for (double s : {-1., 1.}) {
        auto edge = shoot(base, deck, top, z * (.87 * s));
        check(at(edge, base, z * (2. * s)) && at(shoot(base, deck, z * s, {}), base, z * (2. * s)),
              "end face and upper lip must agree");
        edge.preview.id = 125;
        check(!shoot(base, deck, top, z * (.87 * s), {edge.preview}).canPlace,
              "occupied deck extension");
        auto fence = shoot(base, rail, top, x * (.62 * s));
        check(at(fence, base, {.94*s,.66,0.}), "rail not seated on deck edge");
        fence.preview.id = 126;
        check(at(shoot(fence.preview, rail, x, z * (.64 * s)), fence.preview, z * (2. * s)),
              "rail lengthwise join");
        auto leg = shoot(base, pile, x * s, {});
        check(at(leg, base, {.91*s,-1.12,0.}), "piling not under deck");
        leg.preview.id = s < 0 ? 127 : 128;
        supports.push_back(leg.preview);
        check(at(shoot(leg.preview, pile, top * -1., {}), leg.preview, top * -2.) &&
              at(shoot(leg.preview, pile, x * s, top * -.47), leg.preview, top * -2.),
              "pile extension downward");
    }
    check(at(shoot(supports[0], pile, x, {}), supports[0], x * 1.82), "pile pair spacing");
    for (int i : {0, 1}) {
        auto joined = shoot(supports[i], deck, top, {}, {supports[1-i]});
        check(joined.canPlace && (joined.preview.center - base.center).length() < 1.e-6 &&
              fabs(joined.preview.stretch.x - 1.) < 1.e-6, "deck across two supports");
    }
    base.stretch = {1.45, 2., 1.84};
    auto longer = shoot(base, deck, z, {});
    auto handrail = shoot(base, rail, top, x);
    check(at(longer, base, z * 2.84) && fabs(longer.preview.halfExtents().y - .24) < 1.e-6,
          "stretched deck cross section");
    check(at(handrail, base, {1.39,.78,0.}) && fabs(handrail.preview.halfExtents().z - 1.84) < 1.e-6,
          "stretched deck rail fit");
    check(at(shoot(base, pile, x, {}), base, {1.36,-1.24,0.}), "stretched deck piling fit");
    Block post{171, site.foot - site.axes.y * .73, site.axes, 1., pile*2};
    check(canFit(post, {}, p), "pile must enter the bed");
    post.finish = 0;
    check(!canFit(post, {}, p), "buried ordinary block accepted");
    post.finish = pile * 2;
    post.center = site.foot - site.axes.y * 1.02;
    check(!canFit(post, {}, p), "fully buried pile accepted");
    auto stock = shoot(foundation, beam, top, x * .128);
    check(at(stock, foundation, {.128,.6,0.}), "timber on ordinary block");
    auto timber = stock.preview;
    timber.id = 172;
    timber.stretch = {1.4, .75, 2.35};
    for (double s : {-1., 1.}) {
        check(at(shoot(timber, beam, z * s, {}), timber, z * (s * 3.35)) &&
              at(shoot(timber, beam, top, z * (s * 2.13)), timber, z * (s * 3.35)),
              "extended timber end join");
        auto pair = shoot(timber, beam, x * s, {});
        check(at(pair, timber, x * (s * .12)) && pair.preview.stretch.z == 2.35,
              "side-by-side timber fit");
        check(at(shoot(timber, plank, x * s, z), timber, {.095*s,.025,1.35}),
              "mixed stock must share top and end");
    }
    assets = saved;
}

static void checkPackSeats(const Planet& p) {
    // Half-extents of the baked models. Origins include headrests, legs
    // and towels, so the top of the collision box isn't the seat surface.
    struct Sample { const char* name; Vec half; double height; };
    const Sample samples[]={
        {"Bentwood Chair",{.232,.474,.255},.489},
        {"Adirondack Chair",{.417,.569,.482},.486},
        {"Linen Sofa",{1.538,.522,.463},.546},
        {"Cane Bar Stool",{.307,.560,.307},.853},
        {"Lagoon Chaise",{.456,.444,1.07},.449},
        {"Oasis Divan",{1.101,.471,.489},.499},
    };
    constexpr int slot=materialCount-1;
    auto original=assets[slot];
    auto& decor=assets[slot];
    decor.kind=21;
    decor.name="Teak Side Table";
    check(!seating(slot),"ordinary decor must not be a seat");
    Frame f=orient(unit({1.,2.,-4.}),unit({2.,3.,2.}));
    Vec ground=f.y*(p.radius+20.);
    for (auto& sample:samples) {
        decor.name=sample.name;
        decor.half=sample.half;
        check(seating(slot),"seat recognition independent of install order");
        for (double size:{.82,1.,1.19}) {
            Block item{387,ground+f.y*(decor.half.y*size),f,size,slot*2};
            double x=decor.half.x>1. ? -.45 : 0.;
            Vec foot=ground+f.x*x+f.z*(decor.half.z*size+.32);
            auto seat=nearbySeat(foot,{item},item.id);
            check(seat.id==item.id && dot(seat.front,f.z)>.999 && dot(seat.up,f.y)>.999,
                  "seat follows furniture orientation");
            Vec local=f.local(foot+seat.offset-ground);
            check(fabs(local.x-x)<1.e-6 && fabs(local.y-sample.height*size)<1.e-6 &&
                  local.z>0. && local.z<decor.half.z*size,"seat follows scaled cushion");
            Vec extended=foot-f.x*1.9;
            check(nearbySeat(extended,{item},item.id).id && !nearbySeat(extended,{item}).id,
                  "deliberate clicks, not implicit sitting, have longer reach");
            check(!nearbySeat(foot+f.z*3.,{item},item.id).id &&
                  !nearbySeat(foot,{item},item.id+1).id,"reject stale or out of reach seat");
        }
    }
    decor.kind=13;
    decor.half={.95,.24,.215};
    Block benchProp{388,ground+f.y*.24,f,1.,slot*2};
    Vec end=ground+f.x*(.72+seatReach-.03);
    check(nearbySeat(end,{benchProp},388).id && !nearbySeat(end,{benchProp}).id &&
          !nearbySeat(end+f.x*.06,{benchProp},388).id,"bench reach measured from nearest cushion");
    assets[slot]=original;
}

static void checkFurnitureClearance(const Planet& p) {
    constexpr int planter = materialCount - 2, chair = materialCount - 1;
    auto oldPlanter = assets[planter], oldChair = assets[chair];
    assets[planter].kind = 22;
    assets[planter].half = {2.22, 2.89, 2.25};
    assets[chair].kind = 21;
    assets[chair].half = {.232, .475, .255};

    Frame f = northFrame(unit({1, 2, 3}));
    Vec origin = f.y * (p.radius + 500);
    // Half a metre between the planter rim and the bentwood chair. Both are
    // turned across the path, so their old box corners cut into the aisle.
    Frame diagonal = orient(f.y, unit(f.x + f.z));
    Block tree{2, origin + f.world({-1.28, 2.89, 0}), diagonal, 1, planter * 2};
    Block seat{3, origin + f.world({.505, .475, 0}), diagonal, 1, chair * 2};
    check(!tree.overlaps(origin) && !seat.overlaps(origin), "clear gap between round props");
    check(tree.overlaps(origin - f.x * .05) && seat.overlaps(origin + f.x * .05),
          "planter rim and chair still solid");
    check(tree.overlaps(origin, .32), "explicit wider clearance still respected");
    auto tilted = transformed(tree, {}, 0, .02);
    check(!tilted.overlaps(origin + f.x * .1), "tilted tree crown blocked the path");
    check(tilted.overlaps(origin - f.x * .2), "tilted planter lost collision");

    Blocks lane{{1, origin - f.y * .5, f, 1, 0, 0, {8, 1, 8}}, tree, seat};
    Vec start = origin + f.z * 2;
    Body walker{orient(unit(start), f.x), start};
    Motion walk;
    walk.forward = 1;
    for (int i = 0; i < 55; ++i)
        move(walker, walk, p, lane);
    Vec end = f.local(walker.foot - origin);
    check(fabs(end.x) < .001 && fabs(end.y) < .001 && end.z < -1.95,
          "snagged or deflected in a half-metre cafe aisle");
    assets[planter] = oldPlanter;
    assets[chair] = oldChair;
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
    constexpr double wallLimit = .5 - bodyWidth;
    b = {orient(unit(origin + f.x * wallLimit), unit(f.x + f.z * .6)), origin + f.x * wallLimit};
    Vec direction = unit(f.x - f.z * 1.4);
    forward.yaw = atan2(dot(direction, b.axes.x), -dot(direction, b.axes.z));
    for (int i = 0; i < 135; i++) {
        Vec old = b.foot;
        move(b, forward, p, floor);
        Vec local = f.local(b.foot - origin);
        if (fabs(local.x - wallLimit) > .0003)
            std::cerr << "Wall step " << i << " x " << local.x << " z " << local.z << " y " << local.y
                      << '\n';
        check(fabs(local.x - wallLimit) < .0003, "wall penetration");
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
        auto hit = aim(site, .25, -.65, p, {}, 1, 7, material);
        check(hit.canPlace && (hit.preview.center - hit.point - hit.normal * .46).length() < 1.e-8,
              "foundation missed the ground contact");
    }
    auto table = aim(site, .21, -.65, p, {}, 1, 7, litTable);
    check(table.canPlace && table.preview.prop(), "place table off-grid");
    table.preview.id = 24;
    auto top = table.preview.center + table.preview.axes.y * table.preview.halfExtents().y;
    Vec look = site.axes.local(unit(top - site.eye()));
    auto screen = aim(site, atan2(look.x, -look.z), asin(look.y), p, {table.preview}, 1, 7, tv);
    check(screen.target == 24 && screen.canPlace && screen.preview.prop(), "TV fits on table");
    check(
        (screen.preview.center - top - screen.preview.axes.y * screen.preview.halfExtents().y).length() <
            .00001,
        "TV floats above tabletop");
    check(dot(screen.preview.axes.z, unit(site.eye() - screen.preview.center)) > .65, "TV faces viewer");
    lamp.preview.id = 23;
    auto withLamp = aim(site, 1.4, -.72, p, {lamp.preview}, 1, 7);
    auto withoutLamp = aim(site, 1.4, -.72, p, {}, 1, 7);
    check((withLamp.preview.center - withoutLamp.preview.center).length() < .00001,
          "prop disturbed ground placement");
    Block inclined{903, withoutLamp.preview.center + f.z * 4, f};
    auto withTilt = aim(site, 1.4, -.72, p, {transformed(inclined, {}, .5, .4)}, 1, 7);
    check((withTilt.preview.center - withoutLamp.preview.center).length() < .00001 &&
              (withTilt.preview.axes.x - withoutLamp.preview.axes.x).length() < .00001,
          "tilted wall disturbed ground placement");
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
    bool steep = false, rock = false, downhill = false, scramble = false;
    for (int i = 0; i < 12000 && (!steep || !rock || !downhill || !scramble); ++i) {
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
        if (!scramble && normal.length()>1.15 && normal.length()<1.30 && ground-q.length()<.001) {
            // Find a continuous bank above the old walking limit, excluding
            // ledges and boulders that could be mistaken for a climb.
            Vec ahead=unit(q+unit(normal)*.16);
            double rise=surface(p,ahead).length()-ground;
            if (rise>.18 && rise<.21 && walkRadius(p,ahead)-ground-rise<.001) {
                Body walker{f,q};
                Motion m;
                m.forward=1;
                m.yaw=atan2(dot(normal,f.x),-dot(normal,f.z));
                for (int j=0;j<3;++j) move(walker,m,p,{});
                check(walker.foot.length()>ground+.05 && walker.velocity.length2()==0.,
                      "did not scramble up a climbable bank");
                check((walker.foot-q).length()<.9*3.*tick*p.walk,"sprinted up a steep bank");
                scramble=true;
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
    check(steep && rock && downhill && scramble, "failed to exercise slope and boulder traversal");
    std::cout << "Steep terrain, scrambling and natural boulder traversal passed.\n";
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
    // Cross the same storm in the direction of travel. The leading shelf
    // should be sharper than the trailing rain and move with the radar.
    const auto compass=northFrame(unit(here));
    Vec travel=unit(compass.x*(-.69)-compass.z*.29);
    auto edge=[&](double offset) {return here+travel*(forecastRadius(p)*offset);};
    double head=0.,wake=0.;
    for(int i=0;i<64;++i) {
        const double d=.32+.62*i/64.;
        auto wet=[&](Vec at) {
            auto rain=weatherAt(p,weather,at,0.).x;
            check(fabs(cloudCover(p,weather,at,0.)-(.17+.79*rain))<1.e-8,"rain out of step with cloud shelf");
            return rain*(1.-rain);
        };
        head+=wet(edge(d));
        wake+=wet(edge(-d));
    }
    check(head<wake && weatherAt(p,weather,edge(1.05),0.).x==0. &&
          weatherAt(p,weather,edge(1.05),190.).x>0.,"weather front direction or travel");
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
    // Clear is a temporary local break. Do not change the preset or
    // suppress a storm created by another admin elsewhere on the planet.
    p.weather=0;
    Forecasts fronts;
    setWeather(p,fronts,opposite,3,1.);
    setWeather(p,fronts,here,1,2.);
    check(fronts.size()==2 && weatherAt(p,fronts,here,3.).length()==0. &&
          weatherAt(p,fronts,opposite,3.).x==1.,"clear changed distant weather");
    auto twoStorms=fronts;
    setWeather(p,twoStorms,here,3,10.);
    check(twoStorms.size()==2 && weatherAt(p,twoStorms,here,11.).x==1. &&
          weatherAt(p,twoStorms,opposite,11.).x==1.,"storm replaced remote weather");
    check(frontStrength(fronts.back(),200.)>0. && frontStrength(fronts.back(),200.)<1. &&
          (frontCenter(p,fronts.back(),200.)-unit(here)).length()<1.e-7,"clearing should fade in place");
    check(weatherChoice(p,fronts,here,303.)==0 &&
          cloudCover(p,fronts,here,303.)==cloudCover(p,{},here,303.),"clearing persisted");
    pruneForecasts(fronts,303.);
    check(fronts.empty(),"expired front still on radar");

    // Watch a naturally seeded dry front pass over a dune field. A forced
    // thunderstorm exposes the same potential cells for comparison.
    p.climate=p.basin=true;
    const Vec desert=unit({-.559,.373,-.741})*p.radius;
    Planet thunder=p, dust=p;
    thunder.weather=3;
    dust.weather=5;
    Sample soil{45.,0.,0.,.80,.18,0.,0.,.36};
    check(dustSupply(soil)==1.,"dry desert lost its dust source");
    soil.moisture=.26;
    const double fringe=dustSupply(soil);
    soil.moisture=.305;
    check(fringe>0. && fringe<1. && dustSupply(soil)<fringe,"desert edge did not taper");
    soil.moisture=.18;
    soil.heat=.53;
    check(habitatOf(soil)==Habitat::Steppe && dustSupply(soil)==0.,"dry grassland lifted dust");
    soil.heat=.35;
    check(dustSupply(soil)==1.,"cold desert lost its dust source");
    soil.heat=.80;
    soil.dune=1.;
    check(dustSupply(soil)==1.,"dry dunes lost their dust source");
    soil.river=.27;
    check(dustSupply(soil)==0.,"dust over a river");
    soil.river=0.;
    soil.height=-.1;
    check(dustSupply(soil)==0.,"dust over water");
    const Vec pole{0.,1.,0.};
    Forecasts localDust;
    setWeather(thunder,localDust,pole,5);
    check(weatherAt(thunder,localDust,pole,0.).x==1. &&
          weatherAt(thunder,localDust,pole,0.).z==0. &&
          cloudCover(thunder,localDust,pole,0.)==cloudCover(thunder,{},pole,0.),
          "local dust replaced weather outside a desert");
    check(weatherAt(dust,{},pole,0.).z==1.,"explicit planet-wide dust override");
    int cores=0, dryBolts=0;
    for (int t=480;t<744;t+=12) {
        check(strikes(dust,{},desert,t).empty(),"forced blowing dust generated lightning");
        for (const auto& bolt : strikes(thunder,{},desert,t)) {
            if (weatherAt(p,{},bolt.ground,bolt.time).z>.75 && cloudCover(p,{},bolt.ground,bolt.time)>.85)
                ++cores;
        }
        for (const auto& bolt : strikes(p,{},desert,t)) {
            auto local=weatherAt(p,{},bolt.ground,bolt.time);
            if (local.x>.83) continue;
            check(local.z>.75 && cloudCover(p,{},bolt.ground,bolt.time)>.85,"lightning in weak dust");
            const auto source=sample(p,unit(bolt.ground));
            const Forecasts blowing{{unit(bolt.ground),5}};
            double elevation=0.;
            auto bank=weatherAt(thunder,blowing,bolt.ground,t,&elevation);
            check(fabs(bank.z-dustSupply(source))<1.e-8 && fabs(elevation-source.height)<1.e-6,
                  "local dust failed to follow the same source or elevation as natural dust");
            auto nearby=strikes(p,{},bolt.ground,t);
            check(std::any_of(nearby.begin(),nearby.end(),[&](const Strike& other) {
                return other.time==bolt.time && other.seed==bolt.seed;
            }),"dry lightning changed between listeners");
            ++dryBolts;
        }
    }
    check(dryBolts>0 && dryBolts<cores,"dust should excite only occasional storm cells");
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
static void checkExpedition(const Planet& planet) {
    Visitor visitor{};
    for (int pose : {1,2,3}) {
        visitor.restToward(pose,.2);
        check(visitor.posture==pose && visitor.restAmount>0. && visitor.restAmount<1.,"rest is gradual");
        visitor.restToward(pose,1.5);
        check(visitor.restAmount==1. && visitor.eyeDrop()>.4,"rest converges");
        visitor.restToward(0,.1);
        check(visitor.posture==pose && visitor.restAmount<1.,"get up");
        visitor.restToward(0,1.);
        check(!visitor.posture && !visitor.eyeDrop(),"upright");
    }
    Vec up=unit({1,.14,-.55});
    for (int window=0;window<4;++window) {
        int visible=0;
        for (int i=0;i<2600;++i) {
            auto star=meteorAt(planet,up,26.*window+i*.01);
            if (star.energy<=0.) continue;
            ++visible;
            check(dot(star.head,up)>0. && fabs(dot(star.head,star.trail))<1.e-7,"meteor path");
        }
        check(visible>=85 && visible<=86,"meteor cadence");
    }
    check(dot(eveningPlanet(0.,0.),{1,0,0})>.6,"planet above midnight horizon");
    std::array<int,11> count{};
    for (uint32_t seed=1;seed<1200;++seed) {
        scenery::Random r{seed};
        auto kind=scenery::rockType(r);
        ++count.at(kind);
        int tris=0;
        scenery::stone({},1.,r,.5,[&](Vec a,Vec b,Vec c,Vec tag) {
            ++tris;
            check(tag.x==1.+kind/32.,"stone material");
            for (Vec v : {a,b,c}) check(v.length2()<3. && fabs(v.y)<1.25,"stone envelope");
            check(cross(b-a,c-a).length2()>1.e-16,"stone triangle");
        });
        check(tris>=10 && tris<=55,"stone complexity");
    }
    for (int n:count) check(n>40,"missing rock variety");
    Block wall{1,Vec{planet.radius+501.,0.,0.},northFrame({1,0,0})};
    wall.stretch={6.,2.,.08};
    check(validStretch(wall.stretch) && validStretch({125.67,minStretch,maxStretch}) &&
          !validStretch({-1.,2.,1.}) && !validStretch({1.,.04,1.}) &&
          !validStretch({maxStretch+.01,1.,1.}) && !validStretch({NAN,1.,1.}) &&
          !validStretch({1.,1.,INFINITY}),"safe edit limits");
    check(fabs(wall.support(wall.axes.z)-.04)<1.e-6,"thin wall");
    Block joint=wall;
    joint.id=2;
    joint.stretch={1.,1.,1.};
    joint.center=wall.center+wall.axes.x*3.45;
    check(!canFit(joint,{wall},planet),"far end of stretched wall");
    joint.center=wall.center+wall.axes.x*3.5;
    check(canFit(joint,{wall},planet),"flush end of wall");
    wall.stretch.x=200.125;
    const auto& f = wall.axes;
    Vec end = wall.center + f.x * 99.24;
    Body viewer{f, end + f.z * 3. - f.y * 1.68};
    auto pointed = aim(viewer, 0., 0., planet, {wall}, 1., 7.);
    check(pointed.target == wall.id && wall.withinReach(viewer.eye(), 7.) &&
          !wall.withinReach(viewer.eye()+f.z*5., 7.), "reach must follow long wall faces");
    check(wall.overlaps(end) && !wall.overlaps(end+f.z*.42), "long wall end collision");
    check(cameraRoom(planet, {wall}, viewer.eye(), f.z*-1., 7.) < 3., "long wall camera");
    joint.center=end;
    check(!canFit(joint,{wall},planet), "distant joint overlaps long wall");
}
static void checkAutomobile(const Planet& p) {
    constexpr int slot=materialCount-2;
    auto prior=assets[slot];
    auto& asset=assets[slot];
    asset.kind=24;
    asset.color=0x79AA74;
    asset.half={1.1,.93,2.16};
    Body meadow=destination(p,Region::Meadow);
    Frame f=meadow.axes;
    Vec pavement=meadow.foot+f.y*81.;
    Block deck{1,pavement-f.y*.5,f,1.,0,0,{100.,1.,160.}};
    Block car{2,pavement+f.y*.93,f,1.,2*slot};
    Blocks road{deck,car};
    auto occupied=[&](const Block& v) {return Body{orient(unit(v.center),v.axes.x*(-1.)),v.center};};
    check(automobile(slot) && openCar(slot) && !building(slot) && car.prop() &&
          hull(road,2)==&road[1] && boardable(p,car,road),"car boarding");
    auto seat=nearbySeat(car.center,road,car.id);
    check(nearbySeat(car.center-f.z*3.4,road,car.id).id==car.id &&
          !nearbySeat(car.center,road,0).id,"replicated driver follows reserved car across staggered snapshots");
    check(seat.id==2 && (seat.offset-f.world({.4,-.14,-.05})).length()<1.e-6 &&
          dot(seat.front,f.z)>.999,"driver seat and heading");
    check(cameraRoom(p,road,car.center,f.z,5.,car.id)>4.9,"camera inside own vehicle");
    constexpr int treeSlot=slot-1;
    auto previousTree=assets[treeSlot];
    assets[treeSlot].kind=22;
    assets[treeSlot].half={5.,5.,5.};
    Block tree{3,pavement+f.y*5.+f.x*4.+f.z*4.,f,1.,2*treeSlot};
    check(cameraRoom(p,{tree},car.center,f.z,8.,car.id)>7.9,"canopy clears chase camera");
    tree.center=tree.center-f.x*4.;
    check(cameraRoom(p,{tree},car.center,f.z,8.,car.id)<3.,"trunk blocks chase camera");
    assets[treeSlot]=previousTree;
    check(!boardable(p,car,{}) && !boardable(p,deck,road),"cannot drive in mid-air or board pavement");
    auto viewer=Body{f,pavement+f.z*4.};
    auto hit=aim(viewer,0.,-.4,p,{deck},1.,7.,slot);
    check(hit.canPlace && dot(hit.preview.axes.z,f.z)>.999,"park a car facing the player");

    Motion gas;
    gas.forward=1;
    Body driver=occupied(car);
    auto advance=[&](int steps, Motion m) {
        for (int i=0;i<steps;i++) drive(driver,car,m,p,road);
    };
    Motion turn;
    turn.strafe=1;
    advance(30,turn);
    check(dot(car.axes.z,f.z)>.99999 && driver.velocity.length2()==0.,"turned in place");
    advance(120,gas);
    double speed=driver.velocity.length();
    check(speed>11. && speed<15. && dot(car.center-road[1].center,f.z)>12.,"car acceleration");
    check((driver.foot-car.center).length()<.0001 &&
          fabs(dot(car.center-pavement,f.y)-.93)<1.e-6,"driver follows road");
    advance(30,{});
    check(driver.velocity.length()>speed-1.2 && driver.velocity.length()<speed,"coasting");
    advance(24,turn);
    check(dot(car.axes.z,f.x)<-.22 && dot(driver.axes.forward(0.),car.axes.z)>.999,"right turn");
    auto stop=gas;
    stop.sprint=1;
    advance(72,stop);
    check(driver.velocity.length2()==0.,"handbrake must override throttle");
    Motion reverse;
    reverse.forward=-1;
    advance(65,reverse);
    check(dot(driver.velocity,car.axes.z)<-3.,"reverse gear");
    Vec facing=car.axes.z;
    advance(23,turn);
    check(dot(car.axes.z,cross(f.y,facing))>.1,"steer in reverse");

    // Tyre grip redirects the vehicle at parking speed. At highway speed
    // the nose turns ahead of the velocity, with bounded lateral slip.
    for (double initial : {5.,24.}) {
        car=road[1];
        driver=occupied(car);
        driver.velocity=f.z*initial;
        advance(30,turn);
        const double slip=fabs(dot(driver.velocity,driver.axes.x));
        if (initial<10.) check(slip<.6 && -dot(f.x,car.axes.z)>.4,"low-speed steering");
        else check(slip>1.2 && slip<6. && -dot(f.x,car.axes.z)>.28 && -dot(f.x,car.axes.z)<.5 &&
                   driver.velocity.length()>20.,
                   "speed-sensitive controlled slide");
    }

    // Flat out from a standstill. Gear changes interrupt the pull, but the
    // car has to climb through every one of them to its top speed.
    {
        const Blocks airfield{[&] {
            Block strip=deck;
            strip.stretch=strip.stretch*60.;
            strip.center=pavement-f.y*strip.halfExtents().y;
            return strip;
        }()};
        car=road[1];
        driver=occupied(car);
        double last=0.;
        for (int i=0;i<900;++i) {
            drive(driver,car,gas,p,airfield);
            const double now=driver.velocity.length();
            check(now>=last-1.e-6 || now>22.,"stuck in a gear change");
            last=now;
        }
        check(last>22. && last<24.01,"top speed of the open car");
    }

    // Analog steering, gas and braking must not quantize to keyboard states.
    auto sampleDriver=[&](double throttle,double steering,bool brake) {
        car=road[1];
        driver=occupied(car);
        if (brake) driver.velocity=f.z*10.;
        Motion input;
        input.forward=throttle;
        input.strafe=steering;
        input.sprint=brake;
        advance(24,input);
        return std::pair<double,double>{driver.velocity.length(),-dot(car.axes.z,f.x)};
    };
    auto half=sampleDriver(.5,.5,false);
    auto full=sampleDriver(1.,1.,false);
    check(half.first>1. && half.first<.65*full.first && half.second>0. &&
          half.second<.6*full.second,"partial throttle and steering");
    auto light=sampleDriver(-.25,0.,true);
    auto heavy=sampleDriver(-1.,0.,true);
    check(light.first>heavy.first+1. && light.first<9.7,"partial trigger braking");

    // The level deck and shallow curb must be traversable. The thin wall
    // and other cars should stop the vehicle even at maximum speed.
    Block curb{3,pavement+f.world({0.,.055,8.}),f,1.,0,0,{9.,.11,6.}};
    Block fence{4,pavement+f.world({0.,1.,18.}),f,1.,0,0,{9.,2.,.055}};
    Block parkedCar{5,pavement+f.world({0.,.93,20.}),f,1.,2*slot};
    for (const Block& obstacle : {fence,parkedCar}) {
        road={deck,road[1],curb,obstacle};
        car=road[1];
        driver=occupied(car);
        driver.velocity=f.z*24.;
        advance(70,gas);
        double travel=dot(car.center-pavement,f.z);
        check(travel>15. && travel<15.86 && driver.velocity.length2()==0.,"vehicle hit a wall or car");
        advance(25,reverse);
        check(dot(car.center-pavement,f.z)<travel-.25,"reverse out of contact");
    }

    // A blocked driver-side door must route the exit to the opposite side.
    car=road[1];
    driver=occupied(car);
    road={deck,car,Block{8,pavement+f.world({1.44,1.,0}),f,1.,0,0,{.38,2.,8.}}};
    land(driver,car,p,road);
    check(dot(driver.foot-pavement,f.x)<-1.3 && !car.overlaps(driver.foot) &&
          !road.back().overlaps(driver.foot),"car exit through wall");

    Block slope=transformed(deck,{},0.,.23);
    car.axes=slope.axes;
    car.center=slope.center+slope.axes.y*1.43;
    road={slope,car};
    driver=occupied(car);
    check(boardable(p,car,road),"cannot board on a ramp");
    advance(75,gas);
    check(dot(car.axes.y,slope.axes.y)>.9999 && fabs(dot(car.center-slope.center,slope.axes.y)-1.43)<.001 &&
          (car.center-road[1].center).length()>4.,"car failed to follow ramp");
    road[1]=car;
    land(driver,car,p,road);
    check(!car.overlaps(driver.foot) && !slope.overlaps(driver.foot) && driver.velocity.length2()==0.,
          "exit onto sloped road");

    // Go over a constructed ramp with and without a hard bank in flight.
    // Rebuild each chassis from the same pose data used in prediction.
    const Block ramp=transformed({14,pavement+f.y*5.,f,1.,0,0,{18.,1.,18.}}, {},0.,.24);
    for (int bank : {-1,0,1}) {
        const Vec forward=ramp.axes.z*(dot(ramp.axes.z,f.y)>0 ? 1. : -1.);
        car.center=ramp.center+ramp.axes.y*1.43;
        car.axes=orient(ramp.axes.y,cross(ramp.axes.y,forward));
        driver=occupied(car);
        driver.velocity=forward*20.;
        driver.carMotion=carMotionFor(driver.axes,car.axes);
        road={deck,ramp};
        int launches=0,longest=0,tipped=0,bounces=0;
        double peak=0.;
        for (int i=0;i<226;++i) {
            Motion input=gas;
            if (bank && driver.carMotion.airTicks==28) {
                // Simulate leaving a rock with a severe lateral lean.
                driver.carMotion.roll=bank*1.24;
                car.axes=chassis(driver);
            }
            Body coast=driver;
            Block copy=car;
            const Vec incoming=driver.velocity;
            const bool airborne=driver.carMotion.airTicks!=0;
            if (airborne) {
                drive(coast,copy,{},p,road);
                input.strafe=bank ? bank : 1;
                input.sprint=1;
                input.forward=-1;
            }
            advance(1,input);
            if (airborne) {
                check((coast.velocity-driver.velocity).length()<1.e-7 && (copy.center-car.center).length()<1.e-7 &&
                      (copy.axes.y-car.axes.y).length()<1.e-7 && (copy.axes.z-car.axes.z).length()<1.e-7,
                      "airborne controls altered vehicle motion");
                if (!bank && dot(incoming,f.y)<-3.5 && dot(driver.velocity,f.y)>.3) {
                    ++bounces;
                    check(fabs(dot(driver.velocity,f.z))>.92*fabs(dot(incoming,f.z)),
                          "lost momentum on landing");
                }
                if (bounces) peak=std::max(peak,dot(car.center-pavement,f.y)-.93);
            }
            const Frame pose=chassis(driver);
            check((pose.y-car.axes.y).length()<.0001 && (pose.z-car.axes.z).length()<.0001 &&
                  driver.velocity.length()<30.,"vehicle pose prediction");
            launches+=driver.carMotion.airTicks==1;
            longest=std::max(longest,driver.carMotion.airTicks);
            if (driver.carMotion.airTicks==48) {
                Block checkpoint=car;
                parkVehicle(checkpoint,p,road);
                check(boardable(p,checkpoint,road) && fabs(dot(checkpoint.center-pavement,f.y)-.93)<.002,
                      "airborne checkpoint must return to the deck");
            }
            if (driver.carMotion.tipTicks && bank*dot(car.axes.x,f.y)>.97) ++tipped;
        }
        check(launches==1 && longest>50 && !driver.carMotion.tipTicks && !driver.carMotion.airTicks &&
              dot(car.axes.y,f.y)>.999 && boardable(p,car,road),"ramp jump and upright recovery");
        check(bank ? tipped>45 : driver.velocity.length()>20. && bounces==1 && peak>.025 && peak<.12,
              "banked rollover or clean landing");
    }

    // A broadside impact rolls all the way over without injecting a
    // bank angle. Righting twists back and briefly unloads the chassis.
    for (int side : {-1,1}) {
        car={2,pavement+f.y*5.,f,1.,2*slot};
        road={deck,car};
        driver=occupied(car);
        check(!requestCarRighting(driver.carMotion),"launched a level car with the righting button");
        driver.velocity=f.x*(side*14.)-f.y*12.;
        driver.carMotion.airTicks=1;
        check(!requestCarRighting(driver.carMotion),"righted a car in free fall");
        advance(78,{});
        check(driver.carMotion.tipTicks<0 && dot(car.axes.y,f.y)<-.995,"broadside landing did not roll onto roof");
        check(requestCarRighting(driver.carMotion),"could not right an inverted car");
        double clearance=0.;
        for (int i=0;i<32;++i) {
            check(!requestCarRighting(driver.carMotion),"re-triggered the recovery impulse");
            Vec priorUp=car.axes.y;
            advance(1,gas);
            double height=dot(car.center-pavement,f.y)-car.support(f.y);
            check(height>-.001 && dot(priorUp,car.axes.y)>.98 && fabs(driver.carMotion.roll)<3.142 &&
                  (car.axes.y-chassis(driver).y).length()<.0001,"clipped or snapped during recovery");
            clearance=std::max(clearance,height);
        }
        check(clearance>.2 && clearance<.35 && !driver.carMotion.tipTicks && boardable(p,car,road),
              "righting should pop up briefly and land on the tyres");
    }

    car.axes=f;
    car.center=meadow.foot+f.y*.93;
    road={car};
    driver=occupied(car);
    check(boardable(p,car,road),"cannot board on soil");
    advance(45,gas);
    check((car.center-road[0].center).length()>1.,"cannot drive on soil");
    // Traverse the long ramp, narrow crest and slip face in both directions.
    // The driver should keep momentum when the crest lies between axles.
    const auto sand=destination(p,Region::Dunes);
    const Vec wind=duneWind(sand.axes.y);
    for (const Vec heading : {wind,wind*(-1.)}) {
        car.axes=orient(sand.axes.y,cross(sand.axes.y,heading));
        car.center=sand.foot+sand.axes.y*asset.half.y;
        road={car};
        driver=occupied(car);
        check(boardable(p,car,road),"cannot board on sand");
        int longest=0;
        for (int i=0;i<480;++i) {
            advance(1,gas);
            longest=std::max(longest,driver.carMotion.airTicks);
        }
        check(longest>16,"sand crest failed to launch the vehicle");
        check(dot(car.center-sand.foot,heading)>110. && driver.velocity.length()>17.,
              "vehicle stalled on a sand crest");
    }

    // Use actual generated stones. Require a soft crossing at low speed
    // and a stronger upward impulse on a large boulder at road speed.
    bool small=false,large=false;
    scenery::scatterCells(p,meadow.axes.y,scenery::boulderGrid,125.,scenery::boulderLayer,
        [&](Vec n,double,double,double,scenery::Random) {
            if (small && large) return;
            const Vec spot=surface(p,n);
            const double height=walkRadius(p,n)-spot.length();
            const bool big=height>.62;
            if (big ? large : (small || height<.20 || height>.32)) return;
            const Vec direction=northFrame(n).z;
            for (int sign : {-1,1})
                if (fabs(surface(p,unit(spot+direction*(4.*sign))).length()-spot.length())>.5) return;
            const Vec start=unit(spot+direction*6.);
            const Vec heading=orient(start,northFrame(n).x).forward(0.);
            car.center=start*(walkRadius(p,start)+asset.half.y);
            car.axes=orient(start,cross(start,heading));
            road={car};
            driver=occupied(car);
            driver.velocity=heading*(big ? 18. : 5.);
            int air=0;
            for (int j=0;j<(big ? 52 : 165);++j) {
                advance(1,big ? gas : Motion{});
                air=std::max(air,driver.carMotion.airTicks);
            }
            check(dot(car.center-road.front().center,heading)>9. && driver.velocity.length()>2.,
                  "natural stone blocked car");
            check(big ? air>12 : air==0,"stone response should depend on height and speed");
            (big ? large : small)=true;
        });
    check(small && large,"no suitable natural boulders found for vehicle tests");
    Vec sea{};
    for (int i=0;i<100;++i) {
        sea={cos(i*.73),0.,sin(i*.73)};
        if (sample(p,sea).height < -25.) break;
    }
    car.axes=northFrame(sea);
    car.center=sea*(p.radius+.93);
    Block pier{6,sea*(p.radius-.5),car.axes,1.,0,0,{8.,1.,14.}};
    road={pier,car};
    check(boardable(p,car,road),"car on low pier");
    driver=occupied(car);
    advance(200,gas);
    const double edge=dot(car.center-road[1].center,road[1].axes.z);
    check(edge>9. && flooded(p,car) && immersion(p,car)<3. && driver.carMotion.airTicks>0,
          "car should plunge from a low pier and start sinking");
    const double depth=immersion(p,car);
    advance(600,{});
    check(immersion(p,car)>depth+9. && immersion(p,car)<depth+10. && driver.carMotion.airTicks<CarMotion::unsettled,
          "abandoned car should keep sinking gently in deep water");
    Block bottom=car;
    check(parkVehicle(bottom,p,road) && !boardable(p,bottom,road),"submerged car parking");
    for (int i=0;i<20000 && driver.carMotion.airTicks;++i) advance(1,{});
    check((car.center-bottom.center).length()<.20 && !driver.carMotion.airTicks && flooded(p,car),
          "sinking did not stop on the seabed");
    advance(60,gas);
    check(driver.velocity.length2()==0.,"flooded engine drove on seabed");
    for (unsigned color : {0x79AA74,0x20232B,0xFFB01C,0x6381B5}) {
        asset.color=color;
        const double maxDepth=color==0x79AA74 || color==0x20232B ? 1. : .8;
        double previous=25.;
        for (double water : {.25,.50,.65,maxDepth+.01}) {
            Block crossing=pier;
            crossing.center=crossing.center-sea*water;
            crossing.stretch.z=80.;
            car=road[1];
            car.center=car.center-sea*water;
            driver=occupied(car);
            road={crossing,road[1]};
            check(boardable(p,car,road)==(water<maxDepth),"wading threshold by vehicle");
            advance(100,gas);
            double speedNow=driver.velocity.length();
            check(speedNow<previous && (water<maxDepth ? speedNow>.7 : speedNow==0.),
                  "water should gradually limit power until the engine floods");
            previous=speedNow;
        }
    }
    assets[slot]=prior;
    std::cout << "Car steering, momentum, braking, terrain, vehicle contacts and exit passed.\n";
}
static void checkCoastalDriving() {
    // A saved SUV pointing downhill. The wheel plane goes from 33.557°
    // to 33.790° then flattens again within three metres. The old cutoff
    // rejected even the first millimetre under throttle.
    const Planet p{3081991,45000.};
    constexpr int slot=materialCount-2;
    auto prior=assets[slot];
    assets[slot].kind=24;
    assets[slot].half={1.1495,.9245,2.522};
    const Vec c{7360.38835864,36040.75248764,-25945.80922180};
    const Vec x{-.9172060556,.1318706269,.3759563664}, y{-.265059793,.5025322348,-.8229244553};
    const Block start{1,c,{x,y,cross(x,y)},1.,2*slot};
    const Vec up=unit(c);
    const Frame f=orient(up,cross(start.axes.z,up));
    const Blocks scene{start};
    check(boardable(p,start,scene),"cannot board SUV on the coastal grade");
    for (int steer : {-1,0,1}) {
        Block car=start;
        Body driver{f,c};
        driver.carMotion=carMotionFor(f,car.axes);
        Motion gas;
        gas.forward=1;
        gas.strafe=steer;
        for (int i=0;i<150;++i) {
            drive(driver,car,gas,p,scene);
            check(driver.velocity.length2()>.001,"SUV stalled starting downhill");
            if (i==28) check(boardable(p,car,scene) && car.center.length()<c.length()-.3,
                             "cannot descend and reboard on a hillside");
        }
        check((car.center-c).length()>15.,"SUV did not clear the coastal slope");
    }
    // On a 39 degree bank, allow climbing, descending and traversing.
    const Vec n=unit(c-f.forward(0.)*120.-f.x*82.);
    Block bank=start;
    bank.center=surface(p,n)+n*assets[slot].half.y;
    bank.axes=orient(n,f.x);
    check(parkVehicle(bank,p,scene) && dot(n,bank.axes.y)<.8,"coastal bank fixture");
    const Vec descent=unit(bank.axes.y-n*dot(n,bank.axes.y));
    for (const Vec heading : {descent,cross(n,descent),descent*(-1.)}) {
        Block car=bank;
        car.axes=orient(n,cross(n,heading));
        check(parkVehicle(car,p,scene),"cannot park across a bank");
        Body driver{orient(n,cross(heading,n)),car.center};
        driver.carMotion=carMotionFor(driver.axes,car.axes);
        Motion m;
        m.forward=1;
        for (int i=0;i<60;++i) drive(driver,car,m,p,scene);
        check(dot(car.center-bank.center,heading)>2.,"cannot drive up, down or across a bank");
    }
    // At the edge of a 45 degree face a downhill car can still back
    // away from a stop, or continue down across the old hard cutoff.
    const Vec edge=unit(c-f.forward(0.)*86.-f.x*22.);
    Block car=start;
    car.center=surface(p,edge)+edge*assets[slot].half.y;
    car.axes=orient(edge,f.x);
    check(parkVehicle(car,p,scene) && dot(edge,car.axes.y)<.74,"cliff fixture");
    const Vec down=unit(car.axes.y-edge*dot(edge,car.axes.y));
    car.axes=orient(edge,cross(edge,down));
    check(parkVehicle(car,p,scene),"cliff approach");
    Body driver{orient(edge,cross(down,edge)),car.center};
    driver.carMotion=carMotionFor(driver.axes,car.axes);
    const Body atEdge=driver;
    const Block parked=car;
    Motion m;
    m.forward=-1;
    for (int i=0;i<60;++i) drive(driver,car,m,p,scene);
    check(dot(parked.center-car.center,down)>.4,"cannot back away from a steep face");
    driver=atEdge;
    car=parked;
    m.forward=1;
    for (int i=0;i<75;++i) drive(driver,car,m,p,scene);
    check(dot(car.center-parked.center,down)>4. && driver.velocity.length()>6.,
          "stopped at the parking grade on a descent");

    // Saved 4x4 on a 44.997 degree bank. Its front wheels point
    // diagonally uphill, with the fall line to the driver's left.
    assets[slot].half={1.10,.93,2.16};
    assets[slot].color=0x79AA74;
    const Vec cliff{-15060.42864413,6731.09141409,-41915.57798250};
    const Vec east{.9413521641,-.1925871981,.2770672740}, normal{.1763821854,-.4191523672,-.8906181099};
    const Frame frame{east,normal,cross(east,normal)};
    const Vec radial=unit(cliff);
    const Frame seat=orient(radial,cross(frame.z,radial));
    for (double speed : {0.,8.,17.}) {
        car={1,cliff,frame,1.,2*slot};
        driver={seat,cliff,frame.z*speed};
        driver.carMotion=carMotionFor(seat,frame);
        for (int i=0;i<60;++i) {
            drive(driver,car,m,p,scene);
            check(driver.velocity.length()>.03 && driver.velocity.length()<30.,
                  "lost all momentum on a cross slope");
        }
        const Vec delta=car.center-cliff;
        check(dot(delta,seat.x)<-.4 && dot(delta,seat.forward(0.))>.7*speed,
              "tyres failed to slide left while carrying momentum along the bank");
    }
    // Start from a boardable pose and hit the steeper cross slope at
    // speed. No staged wheel tilt or airborne state is needed to flip.
    const Vec runup=unit(cliff-seat.forward(0.)*4.);
    const Vec approach=seat.forward(.2);
    car={1,surface(p,runup)+runup*.93,orient(runup,cross(runup,approach)),1.,2*slot};
    check(parkVehicle(car,p,scene) && boardable(p,car,scene),"sidehill rollover fixture");
    driver={orient(runup,cross(approach,runup)),car.center,car.axes.z*22.};
    driver.carMotion=carMotionFor(driver.axes,car.axes);
    for (int i=0;i<70;++i) drive(driver,car,m,p,scene);
    check(driver.carMotion.tipTicks<0 && dot(car.axes.y,unit(car.center))<-.35,
          "steep high-speed traverse should be able to overturn the car");
    // Turn directly into the cliff. Run-up buys some altitude, but even
    // with the throttle pinned the car must fall back down the face.
    const Vec uphill=unit(radial*dot(radial,normal)-normal);
    car.center=surface(p,radial)+radial*.93;
    car.axes=orient(radial,cross(radial,uphill));
    check(parkVehicle(car,p,scene),"cliff run-up fixture");
    const Vec toe=car.center;
    driver={orient(radial,cross(uphill,radial)),toe,car.axes.z*8.};
    driver.carMotion=carMotionFor(driver.axes,car.axes);
    double high=0.;
    for (int i=0;i<120;++i) {
        drive(driver,car,m,p,scene);
        high=std::max(high,dot(car.center-toe,radial));
    }
    check(high>1. && high<5. && dot(car.center-toe,radial)<high-2.,
          "did not run out of grip and slide back off the cliff");
    // The front wheels drop into a narrow wash. Its wheel plane goes
    // from 29 to over 50 degrees before the rear axle clears the lip.
    const Vec ridge=unit({-.33470670711,.15050806662,-.93022510292});
    const Vec heading{.80966490692,.55096730294,-.20218251554};
    car.center=surface(p,ridge)+ridge*.93;
    car.axes=orient(ridge,cross(ridge,heading));
    check(parkVehicle(car,p,scene) && dot(ridge,car.axes.y)>.82 && dot(ridge,car.axes.y)<.90,
          "wash fixture");
    const Vec lip=car.center;
    driver={orient(ridge,cross(heading,ridge)),lip,car.axes.z*.49};
    driver.carMotion=carMotionFor(driver.axes,car.axes);
    for (int i=0;i<75;++i) {
        const Vec was=driver.foot;
        drive(driver,car,m,p,scene);
        check(driver.velocity.length()>.4 && (driver.foot-was).length()<.5,
              "stalled or teleported over the lip of a wash");
    }
    check(dot(driver.foot-lip,ridge)<-3. && dot(driver.velocity,ridge)<-4.,
          "did not carry momentum down the wash");
    assets[slot]=prior;
    std::cout << "Downhill starts, side slopes, low gear, loose banks and wash descents passed.\n";
}
static void checkDoorways(const Planet& p) {
    const auto meadow=destination(p,Region::Meadow);
    const Frame f=orient(meadow.axes.y,meadow.axes.forward(.57));
    const Vec base=meadow.foot+f.y*75.;
    constexpr int slot=materialCount-1;
    const Asset backup=assets[slot];
    for (int type:{0,1,2}) for (double scale:{1.,1.5}) {
        auto& asset=assets[slot];
        asset.name=type==0?"Grand Avenue Hotel":type==1?"Chalet Door":"Water Door";
        asset.kind=type==0?19:25;
        asset.half=type==0?Vec{3.,5.5,3.}:type==1?Vec{.63,1.24,.16}:Vec{.9,1.58,.16};
        Blocks scene{{1,base-f.y*.5,f,1.,0,0,{50,1,50}},
                     {2,base+f.y*(asset.half.y*scale),f,1.,2*slot,0,{scale,scale,scale}}};
        auto& building=scene[1];
        auto d=doorway(building);
        auto person=[&](double x,double z) {
            const Vec foot=base+f.world({x,.01,z+d.z});
            return Body{orient(unit(foot),f.x),foot};
        };
        Body walker=person(0.,1.85);
        auto hit=aim(walker,0.,0.,p,scene,1.,4.);
        check(hit.target==2 && doorHit(building,hit.point),"closed door centre not clickable");
        check(!doorBlocked(building,walker.foot) && !doorBlocked(building,person(0.,.065).foot) &&
              doorBlocked(building,person(-.5*d.width,.14).foot),
              "instant open must only test the final leaf position");
        Motion walk;
        walk.forward=1;
        for (int i=0;i<40;++i) move(walker,walk,p,scene);
        check(dot(walker.foot-base,f.z)>d.z,"walked through closed door");
        ++building.finish;
        check(doorBlocked(building,person(0.,d.hinge()-d.z).foot),"closing on a player");
        auto panel=aim(person(-.5*d.width,1.85),0.,0.,p,scene,1.,4.);
        check(panel.target==2 && doorHit(building,panel.point),"swung panel not clickable");
        walker=person(0.,1.85);
        check(cameraRoom(p,scene,walker.eye(),f.z*(-1.),3.)>2.95,"invisible barrier in doorway");
        for (int i=0;i<55;++i) move(walker,walk,p,scene);
        check(dot(walker.foot-base,f.z)<d.z-1.,"open entrance blocked");
        if (type!=0) continue;
        check(fabs(dot(walker.foot-base,f.y)-.05)<.001,"tower floor height");
        check(canFit({3,base+f.y*.55,f},scene,p) &&
              !canFit({3,base+f.y*.55+f.x*d.half.x,f},scene,p),"tower has no buildable interior");
        auto floorHit=aim(walker,0.,-.96,p,scene,.38,7.);
        check(floorHit.canPlace && floorHit.target==2,"tower interior floor not pickable");
        for (int i=0;i<135;++i) move(walker,walk,p,scene);
        check(dot(walker.foot-base,f.z)>-d.z,"walked through rear wall");
    }
    assets[slot]=backup;
}

static void checkCabin(const Planet& p) {
    const Body meadow=destination(p,Region::Meadow);
    const Frame f=orient(meadow.axes.y,meadow.axes.forward(1.06));
    const Vec base=meadow.foot+f.y*75.;
    constexpr int slot=materialCount-1;
    auto& asset=assets[slot];
    const auto backup=asset;
    asset.name="A-Frame Cabin";
    asset.kind=25;
    asset.half={4.,4.2,6.};
    const Body builder{f,base+f.z*9.};
    const Block platform{1,base-f.y*.5,f,1.,0,0,{50,1,50}};
    const Block wall{2,base+f.y*5.,f,1.,0,0,{12.,10.,1.}};
    auto placed=aim(builder,0.,-std::atan2(1.68,9.),p,{platform},1.,20.,slot);
    check(placed.canPlace && dot(placed.preview.axes.z,f.z)>.99 &&
          fabs(dot(placed.preview.center-base,f.y)-4.2)<.001,"cabin is not seated on its base");
    for (bool join:{false,true}) {
        auto side=aim(builder,0.,0.,p,{wall},1.,20.,slot,join);
        check(side.valid && !side.canPlace && !side.inset,"cabin attached as a standalone door");
    }
    for (Vec s:{Vec{1,1,1},Vec{1.32,1.12,.92}}) {
        auto at=[&](double x,double y,double z) {return base+f.world({x*s.x,y*s.y,z*s.z});};
        auto person=[&](double x,double y,double z) {
            const Vec foot=at(x,y,z);
            return Body{orient(unit(foot),f.x),foot};
        };
        Blocks scene{platform,{2,at(0.,4.2,0.),f,1.,slot*2,0,s}};
        auto& cabin=scene[1];
        auto walker=person(0.,0.,7.);
        auto pos=[&] {return f.local(walker.foot-base);};
        auto walk=[&](int forward,int strafe,double metres) {
            Motion motion;
            motion.forward=forward;
            motion.strafe=strafe;
            for (int i=0;i<int(std::round(metres/(p.walk*tick)));++i) move(walker,motion,p,scene);
        };
        walk(1,0,4.5*s.z);
        check(fabs(pos().y-.65*s.y)<.001 && pos().z>3.*s.z && pos().z<3.4*s.z,"entry steps and closed leaves");
        auto hit=aim(person(0.,.6,4.6),0.,0.,p,scene,1.,4.);
        check(hit.target==2 && doorHit(cabin,hit.point),"cabin door not clickable from deck");
        check(!doorBlocked(cabin,walker.foot) && doorBlocked(cabin,at(.90,.6,3.38)),"opening sweep clearance");
        ++cabin.finish;
        check(doorBlocked(cabin,at(0.,.65,2.94)),"cabin should not close on a player");
        auto leaf=aim(person(-.90,.6,4.65),0.,0.,p,scene,1.,4.);
        check(leaf.target==2 && doorHit(cabin,leaf.point),"open cabin leaf not selectable");
        walk(1,0,pos().z-1.3*s.z);
        check(pos().z<1.4*s.z && fabs(pos().y-.6*s.y)<.001,"cabin entrance blocked");
        check(canFit({3,at(1.,.6,0.)+f.y*.5,f},scene,p),"cabin interior does not accept furniture");
        auto roof=pickSurface(p,scene,at(6.,4.5,-1.),f.x*(-1.),10.);
        check(roof.target==2 && (roof.point-at(2.,4.5,-1.)).length()<.001,"pitched roof contact");
        walk(0,-1,.67*s.x);
        walk(1,0,6.15*s.z);
        check(pos().z<-4.5*s.z && fabs(pos().y-3.68*s.y)<.001,"loft stairs blocked");
        walk(0,1,1.26*s.x);
        walk(-1,0,8.7*s.z);
        check(pos().z<1.90*s.z && pos().z>1.5*s.z,"walked through closed balcony doors");
        const auto upper=aim(person(0.,3.68,.90),3.14159,0.,p,scene,1.,4.);
        check(upper.target==2 && doorHit(cabin,upper.point,true) && !doorHit(cabin,upper.point),
              "balcony panel is not independently clickable");
        toggleDoor(cabin,true);
        check(doorBlocked(cabin,at(0.,3.68,1.90),true) &&
              !doorBlocked(cabin,at(0.,.65,2.94),true),"balcony doors blocked by wrong occupant");
        toggleDoor(cabin,false);
        check(!doorOpen(cabin) && doorOpen(cabin,true),"entry reset the upper pair");
        walk(-1,0,1.4*s.z);
        check(pos().z>2.5*s.z && pos().z<2.92*s.z && fabs(pos().y-3.68*s.y)<.001,
              "balcony access or guardrail");
        walker=person(-.67,3.68,-4.95);
        walk(-1,0,6.2*s.z);
        check(pos().z>1.*s.z && fabs(pos().y-.6*s.y)<.001,"cannot descend loft stairs");
    }
    assets[slot]=backup;
    std::cout << "A-frame placement, hinged entry, stair access, stretched roof and balcony passed.\n";
}

static void checkDunes(const Planet& p) {
    const Body site=destination(p,Region::Dunes);
    const auto sand=sample(p,site.axes.y);
    check(sand.dune>.9 && sand.heat>.5 && sand.moisture<.38,"dunes landmark outside dry basin");
    const Vec wind=duneWind(site.axes.y);
    check(fabs(dot(wind,site.axes.y))<1.e-10,"wind is not tangent to planet");
    int flat=0,steep=0;
    double rise=0., run=0.;
    for (int i=-175;i<=175;++i) {
        const Vec spot=site.foot+wind*i;
        if (sample(p,unit(spot)).dune<.98) continue;
        double slope=sample(p,unit(spot+wind*.5)).height-sample(p,unit(spot-wind*.5)).height;
        if (fabs(slope)<.04) ++flat;
        if (slope<-.42) { ++steep; run-=slope; }
        rise=std::max(rise,slope);
    }
    check(flat>12 && steep>10 && run/steep>.48 && run/steep<.76 && rise<.44,"sand ramp and slip face");
    Planet old=p;
    old.continents=false;
    check(sample(old,site.axes.y).dune==0.,"dune field changed a legacy coastal planet");
    old.ocean=false;
    check(sample(old,site.axes.y).dune==0.,"dune field changed a legacy dry planet");
}

static void checkCanoe(const Planet& p) {
    Vec up{};
    for (int i=0;i<100;++i) {
        up={cos(i*.73),0.,sin(i*.73)};
        if (sample(p,up).height < -25.) break;
    }
    Body rider{northFrame(up),up*(p.radius+.35)};
    const int slot=materialCount-1;
    auto prior=assets[slot];
    assets[slot].kind=20;
    assets[slot].half={.47,.265,2.2};
    auto hit=aim(rider,0.,-.48,p,{},1.,7.,slot);
    check(hit.canPlace && fabs(hit.point.length()-p.radius)<1.e-6,"floating canoe placement");
    const auto snapped=aim(rider,0.,-.48,p,{},1.,placementReach,slot,false,{},1.);
    check(snapped.canPlace && snapped.gridStep==1. && fabs(snapped.gridCenter.length()-p.radius)<1.e-6 &&
          fabs(snapped.preview.center.length()-p.radius-canoeFreeboard)<1.e-6,
          "snapped canoe lost flotation");
    Blocks fleet{hit.preview};
    auto& boat=fleet[0];
    boat.id=24;
    rider={orient(boat.axes.y,boat.axes.x*(-1.)),boat.center};
    check(nearbySeat(rider.foot,fleet,24).id==24,"canoe seat");
    Motion row;
    row.forward=1;
    for (int i=0;i<90;++i) paddle(rider,boat,row,p,fleet);
    check(rider.velocity.length()>8. && fabs(rider.foot.length()-p.radius-canoeFreeboard)<1.e-6,
          "canoe propulsion on spherical ocean");
    Vec before=rider.foot, forward=boat.axes.z;
    row.forward=0;
    row.strafe=1;
    for (int i=0;i<30;++i) paddle(rider,boat,row,p,fleet);
    check((before-rider.foot).length()>2. && dot(forward,boat.axes.z)<.8 &&
          dot(boat.axes.z,rider.axes.forward(0.))>.9999,"coasting turn");
    Block wall{25,boat.center+boat.axes.z*3.,boat.axes,1.,0,0,{8.,2.,.5}};
    Blocks obstacles{wall};
    for (int i=0;i<80;++i) {
        row.forward=1;
        row.strafe=0;
        paddle(rider,boat,row,p,obstacles);
    }
    check((wall.center-boat.center).length()>=2.44 && rider.velocity.length2()==0.,
          "canoe stopped at wall");
    land(rider,boat,p,fleet);
    check(!boat.overlaps(rider.foot),"safe dismount");
    assets[slot]=prior;
}
int wmain() {
    try {
        Planet p{};
        checkTerrainBrushes();
        checkClearStones();
        checkGroundGrid(p);
        checkBuildCamera(p);
        checkCanoe(p);
        checkDoorways(p);
        checkCabin(p);
        checkDunes(p);
        checkAutomobile(p);
        checkCoastalDriving();
        checkEnvironment(p);
        checkExpedition(p);
        checkFaceStretch(p);
        checkEditSnapping(p);
        checkStructuralSnapping(p);
        checkPackSeats(p);
        checkFurnitureClearance(p);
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
        for (int i = 0; i < int(std::size(locations)); ++i) {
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
        checkFacePlacement(p, swimmer);
        input.vertical = 1;
        for (int i = 0; i < 180; i++)
            move(swimmer, input, p, {});
        check(swimmer.eye().length() > p.radius, "resurface");
        // A submerged key-down is an ascent only, including the final
        // stretch to the surface. The next press is a single jump.
        Body deep = under;
        deep.foot=deep.axes.y*(p.radius-2.2);
        deep.velocity={};
        for(int i=0;i<90;++i){
            input.waterJump=i==0;
            move(deep,input,p,{});
            check(deep.swimming(p),"held ascent launched a water jump");
        }
        check(deep.atSurface(p),"swimmer reaches surface");
        const Frame shore=swimmer.axes;
        auto platform=[&](double lip,double thickness){
            return Block{101,shore.y*(p.radius+lip-.5*thickness)+shore.forward(0.)*1.5,
                         shore,1.,0,0,{3.,thickness,2.}};
        };
        for (double height : {.35,.77,.98,1.30}) {
            Body approach=swimmer;
            Blocks pier{platform(height,height>1. ? 2. : .12)};
            Motion stroke;
            stroke.forward=1;
            for (int i=0;i<48;++i) move(approach,stroke,p,pier);
            check(approach.atSurface(p) &&
                  dot(approach.foot-swimmer.foot,shore.forward(0.))<.32,"swam under dock lip");
            for (int i=0;i<75;++i){
                stroke.waterJump=i==0;
                stroke.vertical=int(approach.swimming(p));
                stroke.forward=i<40;
                move(approach,stroke,p,pier);
                check(!pier[0].overlaps(approach.foot),"jump clipped dock");
            }
            if(height<1.)
                check(fabs(approach.foot.length()-p.radius-height)<.003,"jump to low dock");
            else
                check(approach.swimming(p),"vaulted a high quay");
        }
        Body confined=swimmer;
        Blocks lowRoof{platform(.85,.10)};
        lowRoof[0].center=shore.y*(p.radius+.80);
        input.waterJump=true;
        move(confined,input,p,lowRoof);
        check(confined.foot.length()<=p.radius-1.05 && !lowRoof[0].overlaps(confined.foot),
              "breached through overhang");
        confined.foot=shore.y*(p.radius-1.43);
        confined.velocity={};
        lowRoof[0].center=shore.y*(p.radius+.45);
        move(confined,input,p,lowRoof);
        check(!lowRoof[0].overlaps(confined.foot),"splashdown through thin deck");
        p.ocean = false;
        auto a = spawn(p, 5678, {}), b = spawn(p, 5678, {});
        checkFacePlacement(p, a);
        checkOverlapPlacement(p, a);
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
        check((stack.preview.center - stack.point - stack.normal*.5).length() < 1.e-6, "flush face");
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
