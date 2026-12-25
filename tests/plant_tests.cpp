#include "client/plants.hpp"
#include <array>
#include <iostream>
#include <stdexcept>
using namespace skybox;

static void require(bool condition, const char* problem) {
    if (!condition)
        throw std::runtime_error(problem);
}

// Exercise the near/far split off the chart origin and both sides of a
// change in ring width. A triangle must never reference the hollow part
// of a coarser ring or an empty vertex after the worker results are joined.
static void landscapeCheck() {
    Planet p;
    p.seed=973121;
    Vec n=unit({.65404329659,-.33190102731,.6797566287});
    Chart chart{northFrame(n),surface(p,n)};
    auto landscape=buildLandscape(p,chart,{17.5,0,-23.125});
    auto& mesh=landscape.terrain;
    int runoff=0, debris=0, hollows=0;
    for (auto index:mesh.indices) {
        require(index<mesh.vertices.size(),"invalid terrain index");
        const auto& v=mesh.vertices[index];
        if (v.material.x>.5f) continue;
        require(Vec(v.normal).length2()>.92 && Vec(v.pos).length()<12000,"invalid ground vertex");
        runoff+=bool(v.paint&255);
        debris+=bool(v.paint&65280);
        hollows+=bool(v.paint&0xff0000);
        require(!(v.paint&0xff000000),"terrain markings changed the paint opacity");
    }
    require(runoff>100 && debris>100,"missing drainage or talus");
    require(hollows>100,"missing terrain occlusion");
}

static Mesh garden(double distance) {
    Mesh m;
    for (uint32_t i = 1; i <= 24; ++i) {
        Vec base = {double(i), 0., 1.};
        plants::joshua(m, base, 4.2, i, distance);
        plants::tree(m, base, 8., i, distance, i % 2 != 0);
        auto form = i % 3 == 0   ? plants::TreeForm::Aspen
                    : i % 3 == 1 ? plants::TreeForm::Coastal
                                 : plants::TreeForm::Oak;
        plants::broadleaf(m, base, 9., i, distance, form, i % 3 == 1 ? 0. : .78);
        plants::shrub(m, base, .91, i, distance, i % 3 == 0 ? .84 : .158);
        plants::grass(m, base, .46, i, distance, .28, .56, i % 2 == 0);
    }
    return m;
}

int main() {
    try {
        auto map = plants::foliageAtlas();
        require(map == plants::foliageAtlas(), "unstable foliage texture");
        std::array<int, 8> samples{};
        for (int y = 0; y < plants::textureSize; ++y) {
            for (int x = 0; x < plants::textureSize; ++x) {
                auto pixel = (y * plants::textureSize + x) * 2;
                if (map[pixel] >= 90)
                    samples[(y / 512) * 4 + x / 256]++;
            }
        }
        for (int n : samples)
            require(n > 500 && n < 120000, "missing foliage cutout");
        landscapeCheck();
        auto a = garden(4), b = garden(4), farMesh = garden(96);
        require(a.vertices.size() == b.vertices.size() && a.indices == b.indices,
                "non-repeatable plant geometry");
        require(farMesh.vertices.size() * 2 < a.vertices.size(), "distant geometry too dense");
        for (auto form : {plants::TreeForm::Aspen, plants::TreeForm::Coastal, plants::TreeForm::Oak}) {
            Mesh nearTree, distantTree;
            plants::broadleaf(nearTree, {}, 8., 341, 5, form, .54);
            plants::broadleaf(distantTree, {}, 8., 341, 101, form, .54);
            auto has = [](const Mesh& m, plants::Species part) {
                for (const auto& v : m.vertices)
                    if (int(v.material.x) == part)
                        return true;
                return false;
            };
            const auto trunk = form == plants::TreeForm::Aspen ? plants::AspenBark : plants::SmoothBark;
            require(has(nearTree, plants::Spray) && has(nearTree, plants::Crown) && has(nearTree, trunk),
                    "incomplete broadleaf tree");
            require(!has(distantTree, plants::Spray) && has(distantTree, plants::Crown) &&
                        has(distantTree, trunk),
                    "incorrect distant silhouette");
            require(nearTree.vertices.size() > 4 * distantTree.vertices.size(), "distant tree too dense");
            require(
                (Vec(nearTree.vertices.front().pos) - Vec(distantTree.vertices.front().pos)).length() <
                    1.e-6,
                "tree moved between detail levels");
        }
        for (auto i : a.indices)
            require(i < a.vertices.size(), "out-of-range index");
        for (size_t i = 0; i < a.vertices.size(); ++i) {
            const auto& v = a.vertices[i];
            require((Vec(v.pos) - Vec(b.vertices[i].pos)).length2() < 1.e-10, "unstable placement");
            require(Vec(v.pos).length() < 50 && Vec(v.normal).length() > .98, "invalid plant geometry");
            require(v.material.x >= plants::Spruce && v.material.x < plants::JoshuaBark + 1,
                    "unknown plant material");
            require(v.uv.z >= 0 && v.uv.z < 1, "invalid bend");
        }
        std::cout << "Plant tests passed. Near/remote vertices " << a.vertices.size() << " / "
                  << farMesh.vertices.size() << "\n";
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
