// Included next to the terrain rings. Use the terrain's own bedding and
// fracture shader so sedimentary bands continue through the arch opening.
static void weatheredRock(Mesh& mesh, const Planet& p, const Chart& chart, Vec center) {
    arenite::nearby(p, unit(chart.toWorld(center)), 760., [&](const arenite::Formation& f) {
        const auto& rock = arenite::geometry(f);
        const auto first = uint32_t(mesh.vertices.size());
        std::array<Vec, arenite::Surface::end + 2> normals{};
        rock.faces([&](int a, int b, int c) {
            const Vec n = unit(cross(rock.points[b] - rock.points[a], rock.points[c] - rock.points[a]));
            for (int i : {a, b, c}) {
                normals[i] = normals[i] + n;
                mesh.indices.push_back(first + i);
            }
        });
        const Vec base = chart.toLocal(f.base);
        auto local = [&](Vec v) { return chart.axes.local(f.axes.world(v)); };
        const auto& s = f.ground;
        const auto cover = groundCover::surfaceAt(s);
        Point face{{}, 0., 1., s.height, s.heat, s.moisture, 0., 0., cover.color, float(cover.snow)};
        for (size_t i = 0; i < rock.points.size(); ++i) {
            const Vec v = rock.points[i], n = unit(normals[i]);
            face.height = s.height + v.y;
            // Bake sky occlusion on the underside and at the foot. Direct
            // light and cast shadows still use the full solid in both passes.
            const double cavity = std::max(smooth(.09, -.88, n.y), 1. - smooth(0., 1.4, v.y));
            mesh.vertices.push_back({base + local(v), local(n), {0., 0., 1.}, groundCoords(face),
                                     uint32_t(255. * cavity) << 16});
        }
        if ((base - center).length2() < 42. * 42.) {
            if (f.arch) {
                for (double side : {-1., 1.})
                    contact(mesh, center, base + local({.75 * f.span * side, 0., 0.}), 1.64 * f.depth, .53);
            } else contact(mesh, center, base, 1.2 * f.span, .53);
        }
    });
}
