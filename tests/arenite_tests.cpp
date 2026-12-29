#include "arenite.hpp"
#include <iostream>
#include <stdexcept>

using namespace skybox;
namespace {
void check(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

bool present(const Planet& p, const arenite::Formation& f) {
    bool found = false;
    arenite::nearby(p, f.axes.y, 1., [&](const auto& other) {
        if (other.seed == f.seed) found = true;
    });
    return found;
}

// Look up through the opening or beneath the projecting edge of a tower.
Hit underside(const Planet& p, const arenite::Formation& f) {
    const Vec up = f.arch ? f.axes.y : unit(f.base + f.axes.x * (.85 * f.span));
    const Vec eye = up * (walkRadius(p, up) + 1.68);
    Vec normal;
    double distance = 20.;
    check(arenite::ray(p, eye, up, distance, normal) && dot(normal, up) < -.5,
          "Upward ray missed the underside or saw a reversed face");
    const auto hit = pickSurface(p, {}, eye, up, 20.);
    check(hit.valid && hit.outcrop && !hit.target && (hit.point - eye - up * distance).length() < .001 &&
          dot(hit.normal, normal) > .999, "Brush and rock ray disagree");
    check(!pickSurface(p, {}, eye, up, distance - .01).valid, "Brush hit beyond its reach");
    check(terrainVisible(p, {}, eye, hit.point) && !terrainVisible(p, {}, eye, hit.point + up * 5.),
          "Terrain brush cannot target exposed rock or can reach through it");
    const double camera = cameraRoom(p, {}, eye, up, 20.);
    check(camera > 0. && camera < distance, "Camera clipped through the rock");
    bool ceiling = false;
    arenite::intervals(p, eye, 0., [&](double low, double high) {
        if (fabs(low - hit.point.length()) < .001 && high > low) ceiling = true;
    });
    check(ceiling, "Collision missed the underside");
    return hit;
}

void checkPassage(const Planet& p, const arenite::Formation& arch, Vec ceiling) {
    const Vec up = arch.axes.y;
    const Body start{arch.axes, up * walkRadius(p, up)};
    check(ceiling.length() > start.foot.length() + 1.8, "No headroom in the passage");
    Motion walk, rise;
    walk.forward = 1.;
    rise.flying = true;
    rise.vertical = 1;
    Body walker = start, flyer = start;
    for (int i = 0; i < 60; ++i) {
        move(walker, walk, p, {});
        move(flyer, rise, p, {});
    }
    check(dot(start.foot - walker.foot, arch.axes.z) > arch.depth &&
          walker.foot.length() < ceiling.length(), "Walker blocked or lifted onto the bridge");
    const double gap = ceiling.length() - flyer.foot.length() - 1.8;
    check(gap >= -.001 && gap < .25, "Flight did not stop at the underside");

    const Vec above = arch.base + up * 18.;
    const Hit top = pickSurface(p, {}, above, up * -1., 20.);
    check(top.valid && top.outcrop && dot(top.normal, up) > 0. && top.point.length() > ceiling.length(),
          "Downward ray missed the bridge deck");
    Body falling{arch.axes, above};
    for (int i = 0; i < 100; ++i) move(falling, {}, p, {});
    // The walking disk can touch a shoulder just above the centre ray.
    check((falling.foot - top.point).length() < .08 && falling.velocity.length2() < 1.e-8,
          "Body fell through the bridge");
}

void checkEdits(const Planet& p, const arenite::Formation& f, Vec contact) {
    const Vec up = unit(contact);
    const TerrainEdit remote{TerrainTool::Raise, f.base + f.axes.z * 18., minBrushRadius};
    Planet before = p;
    check(applyTerrain(before, remote) && present(before, f), "Distant brush removed rock");
    for (auto tool : {TerrainTool::Raise, TerrainTool::Lower, TerrainTool::Flatten, TerrainTool::Clear}) {
        // Even flattening to the existing floor leaves a persistent stamp.
        const TerrainEdit local{tool, contact, tool == TerrainTool::Clear ? minClearRadius : minBrushRadius,
                                tool == TerrainTool::Flatten ? sample(before, up).height : 0.};
        Planet edited = before, replay = p;
        check(applyTerrain(edited, local) && applyTerrain(replay, remote) && applyTerrain(replay, local),
              "Brush rejected a rock contact");
        check(!present(edited, f) && !present(replay, f) && present(before, f),
              "Rock removal failed to replay or changed an earlier snapshot");
        check(sample(edited, up).height == sample(replay, up).height, "Replayed soil differs");
        if (tool == TerrainTool::Clear)
            check(sample(edited, up).height == sample(before, up).height, "Clearing rock shifted the soil");
        for (const auto* world : {&edited, &replay}) {
            const auto hit = pickSurface(*world, {}, contact + up * 12., up * -1., 30.);
            check(hit.valid && !hit.outcrop && hit.point.length() < contact.length(),
                  "Removed rock still intercepts terrain rays");
            arenite::intervals(*world, contact, bodyWidth, [](double, double) {
                throw std::runtime_error("Removed rock still collides");
            });
        }
    }
}
} // namespace

int main() {
    Planet p;
    p.seed = 3081991;
    p.climate = p.basin = p.weathered = true;
    // One dry bench near Badlands. Find the rocks through the same fixed
    // cells as the landscape worker, then query again from each root.
    const Vec focus = unit({39420.25, 21893.29, -1832.32});
    std::optional<arenite::Formation> arch, tower;
    arenite::nearby(p, focus, 205., [&](const auto& f) { (f.arch ? arch : tower) = f; });
    check(arch && tower && present(p, *arch) && present(p, *tower), "Missing seeded arch or tower");
    Planet legacy = p;
    legacy.weathered = false;
    check(!present(legacy, *arch) && !present(legacy, *tower), "Outcrops changed a legacy world");
    const auto span = underside(p, *arch), rim = underside(p, *tower);
    checkPassage(p, *arch, span.point);
    checkEdits(p, *arch, span.point);
    checkEdits(p, *tower, rim.point);
    std::cout << "Checked arch " << arch->seed << " and tower " << tower->seed << '\n';
}
