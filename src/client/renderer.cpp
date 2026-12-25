#include "renderer.hpp"
#include "forms.hpp"
#include "plants.hpp"
#include "textures.hpp"
#include <chrono>

namespace skybox {
using namespace gl;
namespace {
void texture(int i, GLuint tex) {
    ActiveTexture(texture0 + i);
    glBindTexture(GL_TEXTURE_2D, tex);
}
void detailTexture(GLuint& id, int slot, GLenum format, const std::vector<uint8_t>& pixels) {
    glGenTextures(1, &id);
    texture(slot, id);
    glTexImage2D(GL_TEXTURE_2D, 0, format == GL_RGBA ? GL_RGBA8 : 0x822B, textures::size, textures::size,
                 0, format, GL_UNSIGNED_BYTE, pixels.data());
    GenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
}
} // namespace
Renderer::Renderer() {
    GenFramebuffers(1, &target);
    glGenTextures(2, screen);
    bolt.init("bolt.vert","bolt.frag");
    finish.init("screen.vert", "finish.frag");
    sky.init("screen.vert", "sky.frag");
    scene.init("scene.vert", "scene.frag");
    depth.init("depth.vert", "depth.frag");
    overlay.init("screen.vert", "ui.frag");
    tags.init("tags.vert", "tags.frag");
    particles.init("particles.vert", "particles.frag");
    shelter.init(512);
    travelerShadow.init(768);
    canopy.init(1024);
    for (auto& layer : shadows) {
        layer[0].init(2048);
        layer[1].init(3072);
    }
    GenVertexArrays(1, &emptyVAO);
    glGenTextures(1, &foliageMap);
    texture(3, foliageMap);
    const auto& leaves = plants::foliageAtlas();
    glTexImage2D(GL_TEXTURE_2D, 0, 0x822B, plants::textureSize, plants::textureSize, 0, 0x8227,
                 GL_UNSIGNED_BYTE, leaves.data());
    GenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, 0x813D, 5);
    detailTexture(cloudMap, 4, 0x8227, textures::clouds());
    detailTexture(groundMap, 5, GL_RGBA, textures::ground());
    detailTexture(rockMap, 11, GL_RGBA, textures::strata());
    glGenTextures(1, &noiseMap);
    texture(0, noiseMap);
    std::vector<unsigned char> noise(256 * 256);
    for (uint32_t i = 0; i < noise.size(); ++i)
        noise[i] = static_cast<unsigned char>(hash32(i) >> 24);
    glTexImage2D(GL_TEXTURE_2D, 0, 0x8229, 256, 256, 0, 0x1903, GL_UNSIGNED_BYTE, noise.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
}
Renderer::~Renderer() {
    DeleteFramebuffers(1, &target);
    glDeleteTextures(2, screen);
    DeleteVertexArrays(1, &emptyVAO);
    glDeleteTextures(1, &noiseMap);
    glDeleteTextures(1, &foliageMap);
    glDeleteTextures(1, &cloudMap);
    glDeleteTextures(1, &groundMap);
    glDeleteTextures(1, &rockMap);
}
void Renderer::resize(int w, int h) {
    width = w;
    height = h;
    for (int i = 0; i < 2; ++i) {
        texture(0, screen[i]);
        glTexImage2D(GL_TEXTURE_2D, 0, i ? 0x81A6 : GL_RGBA, w, h, 0, i ? GL_DEPTH_COMPONENT : GL_RGBA,
                     i ? GL_UNSIGNED_INT : GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, i ? GL_NEAREST : GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, i ? GL_NEAREST : GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, clampEdge);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, clampEdge);
        FramebufferTexture2D(framebuffer, i ? 0x8D00 : 0x8CE0, GL_TEXTURE_2D, screen[i], 0);
    }
    if (CheckFramebufferStatus(framebuffer) != 0x8CD5)
        throw std::runtime_error("Unable to create view target");
}
void Renderer::reset(const Planet& p, const Body& body, const Blocks& blocks) {
    if (job.valid())
        job.get();
    planet = p;
    editing = {};
    modelNormals = smoothModel(model);
    whileBuilding.clear();
    accept(buildLandscape(planet, {body.axes, body.foot}, {}, *cleared), blocks);
}
void Renderer::reloadModels(const Planet& p, const Blocks& blocks) {
    environment(p);
    modelNormals = smoothModel(model);
    changed(blocks);
}
bool Renderer::removePlant(uint64_t id, bool live) {
    if (!id || cleared->size()>=maxClearedPlants) return false;
    // A terrain worker may still be using the pre-edit snapshot.
    if (cleared.use_count()!=1) cleared=std::make_shared<ClearedPlants>(*cleared);
    if (!cleared->insert(id).second) return false;
    if (live) {
        if (job.valid()) whileBuilding.push_back(id);
        for (const auto& range : plantRanges) {
            if (range.id!=id) continue;
            terrain.hide(range);
            dirty=true;
            break;
        }
    }
    return true;
}
void Renderer::accept(Landscape&& result, const Blocks& blocks) {
    chart = result.chart;
    lastCenter = result.center;
    plantRanges=std::move(result.plants);
    // A server edit can arrive after this worker started and before upload.
    for (auto id : whileBuilding)
        for (const auto& range : plantRanges)
            if (range.id==id)
                std::fill_n(result.terrain.indices.begin()+range.first,range.count,0u);
    whileBuilding.clear();
    terrain.upload(result.terrain);
    changed(blocks);
}
void Renderer::changed(const Blocks& blocks) {
    Mesh other;
    std::array<Mesh, materialCount> sets;
    std::vector<const Block*> lights;
    for (const auto& item : blocks) {
        const auto& b = editing.id == item.id ? editing : item;
        double d = (chart.toLocal(b.center) - lastCenter).length2();
        // A long wall can extend into view while its center is well beyond it.
        const double range = b.prop() ? 180. : 600.;
        if (d > range*range && !b.withinReach(chart.toWorld(lastCenter), range))
            continue;
        int type = b.finish / 2;
        auto& m = display(type) && assets[type].ready ? sets[type] : other;
        auto first = m.vertices.size();
        if (b.finish / 2 == 3) {
            addLight(m, chart, b);
            if (d < 26. * 26.)
                lights.push_back(&b);
        } else if (type >= tv && (!building(type) || structural(type))) {
            furniture.add(m, chart, b, sqrt(d));
            if (b.furniture() && assets[type].ready && b.finish % 2 == 0 && d < 26. * 26.)
                lights.push_back(&b);
        } else if (b.finish / 2 == 4 && !model.empty())
            addImported(m, chart, b, model, modelNormals);
        else
            addBlock(m, chart, b);
        if (b.paint)
            for (size_t i = first; i < m.vertices.size(); ++i)
                m.vertices[i].paint = paints[b.paint];
    }
    std::sort(lights.begin(), lights.end(), [&](auto a, auto b) {
        return (chart.toLocal(a->center) - lastCenter).length2() <
               (chart.toLocal(b->center) - lastCenter).length2();
    });
    scene.use();
    int count = std::min(8, int(lights.size()));
    screenLights.fill(0);
    scene.set("lampCount", count);
    for (int i = 0; i < count; ++i) {
        auto& b = *lights[i];
        auto slot = "[" + std::to_string(i) + "]";
        bool screenLight = display(b.finish / 2);
        if (screenLight)
            screenLights[i] = b.finish / 2;
        Vec offset = screenLight                ? Vec{-.083, .045, .37}
                     : diffuser(b.finish / 2) ? Vec{0, .17, 0}
                                                : Vec{0, .265, 0};
        scene.set(("lampPos" + slot).c_str(), chart.toLocal(b.center + b.axes.world(offset) * b.size));
        scene.set(("lampDir" + slot).c_str(), screenLight ? chart.axes.local(b.axes.z) : Vec{});
        Vec tint = diffuser(b.finish / 2) ? Vec{1.12, .448, .162}
                                            : (b.finish % 2 ? Vec{.34, .68, 1.} : Vec{1., .516, .172});
        scene.set(("lampRGB" + slot).c_str(), tint);
    }
    objects.upload(other);
    for (int i = tv; i < materialCount; ++i)
        screens[i].upload(sets[i]);
    dirty = true;
}
void Renderer::lighting(const Program& p) {
    p.set("lightX", lightX);
    p.set("lightY", lightY);
    p.set("sun", sun);
    p.set("center", shadowFocus);
    p.set("phase", clock);
    p.set("climate", air);
    p.set("weather", weather);
    p.set("radius", planet.ocean ? planet.radius : 0.);
}
void Renderer::project(const Program& p, const View& v, double aspect) {
    Vec front = chart.axes.local(v.body.axes.forward(v.yaw, v.pitch));
    Vec right = chart.axes.local(v.body.axes.world({cos(v.yaw), 0, sin(v.yaw)}));
    p.set("front", front);
    p.set("rightDir", right);
    p.set("upDir", cross(right, front));
    p.set("eye", chart.toLocal(v.eye()));
    p.set("scale", viewScale);
    p.set("aspect", aspect);
    lighting(p);
}
// Channel positions depend only on the shared strike, not the camera.
// Extrude toward the viewer after shifting into the local floating origin.
static void lightning(Mesh& mesh, const Chart& chart, Vec eye, const Strike& strike, double energy) {
    scenery::Random random{strike.seed};
    Frame frame = northFrame(unit(strike.ground));
    auto scatter = [&](double span) {
        return frame.world({random.get()-.5,0,random.get()-.5})*span;
    };
    auto channel = [&](Vec bottom, Vec top, int count, double width, double glow) {
        std::vector<Vec> points(count+1);
        points[0] = bottom;
        points[count] = top;
        for (int step=count; step>1; step/=2)
            for (int j=0; j<count; j+=step)
                points[j+step/2] = (points[j]+points[j+step])*.5 +
                                  scatter((points[j+step]-points[j]).length()*.32);
        Vec previous{};
        for (int j=0; j<=count; ++j) {
            Vec p = points[j];
            Vec tangent = points[std::min(count,j+1)]-points[std::max(0,j-1)];
            Vec side = unit(cross(tangent,eye-p));
            if (dot(side,previous)<0) side = side*(-1.);
            previous = side;
            Vec extent = side * (width*(1.2+.012*(eye-p).length()));
            double intensity = glow*(width<1 ? smooth(0.,.45,double(j)/count) : 1.);
            uint32_t k = uint32_t(mesh.vertices.size());
            mesh.vertices.push_back({chart.toLocal(p-extent),{},{},{-1,intensity}});
            mesh.vertices.push_back({chart.toLocal(p+extent),{},{},{1,intensity}});
            if (j) mesh.indices.insert(mesh.indices.end(),{k-2,k-1,k,k,k-1,k+1});
        }
        return points;
    };
    Vec base = strike.ground - frame.y*3;
    auto main = channel(base,base+frame.y*620+scatter(260),128,1.,energy);
    for (int i=0; i<8; ++i) {
        int at = 19+int(random.get()*100);
        Vec root = main[at];
        double drop = std::min(at*4.,45.+random.get()*146.);
        channel(root-frame.y*drop+scatter(drop*1.95),root,32,.52,energy*.43);
    }
}
void Renderer::draw(const View& v, const Blocks& blocks, int w, int h, const UiState& state) {
    clock = v.seconds;
    double hour = hourAt(planet, clock);
    if (job.valid() && job.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
        accept(job.get(), blocks);
    Vec solar = sunlight(hour);
    double elevation = dot(solar,unit(v.body.foot));
    double daylight = smooth(-.22,.07,elevation), noon = smooth(.13,.63,elevation);
    weather = weatherAt(planet,v.fronts,v.body.foot,clock);
    double rain = weather.x, flash = 0;
    Mesh channels;
    Vec impact;
    for (auto& strike : v.flashes) {
        double pulse = strike.energy(clock);
        if (pulse < .005) continue;
        double distance = strike.distance(v.eye());
        double intensity = pulse / (1.+distance/650.);
        if (intensity>flash) {
            flash=intensity;
            impact=chart.toLocal(strike.ground);
        }
        lightning(channels,chart,v.eye(),strike,pulse*1.65/(1.+distance/1550.));
    }
    float alpineAir = planet.ocean ? float(smooth(.60,.81,fabs(unit(v.body.foot).y))) : 0.f;
    // Low polar sun still produces a broad, cool skylight at midday.
    noon = mix(noon,smooth(.045,.36,elevation),alpineAir);
    air = {daylight, noon, .56*flash};
    // Direct light moves continuously. Cache adjacent shadow snapshots
    // and blend their visibility, not the nonlinear depth values.
    sun = chart.axes.local(solar);
    lightX = unit(cross(sun, fabs(sun.y)>.99999 ? Vec{0,0,1} : Vec{0,1,0}));
    lightY = cross(lightX, sun);
    double interval = std::clamp(planet.dayMinutes / 280., .05, .18);
    Vec center = chart.toLocal(v.body.foot);
    if (!job.valid() && (center - lastCenter).length() > 9.) {
        bool recenter = center.length() > std::min(850., planet.radius * .072);
        Chart next = recenter ? Chart{v.body.axes, v.body.foot} : chart;
        job = std::async(std::launch::async,
            [p=planet, next, focus=recenter ? Vec{} : center, removals=cleared] {
                return buildLandscape(p, next, focus, *removals);
            });
    }
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    texture(3, foliageMap);
    if (dirty || (planet.dayMinutes > 0 && clock - lastLight >= interval)) {
        bool reset = dirty || clock - lastLight > interval * 3.;
        shadowIndex = 1 - shadowIndex;
        shadowDirs[shadowIndex] = sun;
        shadowBlend = !reset;
        lastLight = reset ? clock : std::max(lastLight + interval, clock - .3 * interval);
        shadowFocus = lastCenter;
        depth.use();
        lighting(depth);
        depth.set("leaves", 3);
        for (int i = 0; i < 2; ++i) {
            auto& map = shadows[shadowIndex][i];
            BindFramebuffer(framebuffer, map.fbo);
            glViewport(0, 0, map.res, map.res);
            glClear(GL_DEPTH_BUFFER_BIT);
            depth.set("span", i == 0 ? 48. : 590.);
            terrain.draw();
            objects.draw();
            for (auto& screenMesh : screens)
                if (screenMesh.count) screenMesh.draw();
        }
    }
    if (dirty) {
        // Cache the overhead silhouette on terrain/object changes only.
        // The same field shades both the woods and the inside of buildings.
        BindFramebuffer(framebuffer,canopy.fbo);
        glViewport(0,0,canopy.res,canopy.res);
        glClear(GL_DEPTH_BUFFER_BIT);
        depth.set("lightX", Vec{1,0,0});
        depth.set("lightY", Vec{0,0,1});
        depth.set("sun", Vec{0,1,0});
        depth.set("span",80.);
        terrain.draw();
        objects.draw();
        for (auto& screenMesh : screens)
            if (screenMesh.count) screenMesh.draw();
        // Rain shelter uses a small orthographic depth map along the
        // direction of travel. Rebuild only with object or chart changes.
        BindFramebuffer(framebuffer, shelter.fbo);
        glViewport(0, 0, shelter.res, shelter.res);
        glClear(GL_DEPTH_BUFFER_BIT);
        depth.set("lightX", Vec{1, .117, 0});
        depth.set("lightY", Vec{0, .047, 1});
        depth.set("sun", Vec{0, 1, 0});
        depth.set("span", 40.);
        objects.draw();
        for (auto& screenMesh : screens)
            if (screenMesh.count) screenMesh.draw();
        dirty = false;
    }
    const bool thirdPerson = v.cameraOffset.length2() > 0;
    const bool drawPeople = thirdPerson || v.self.drawLight>0. || (planet.avatars && !v.visitors.empty());
    // Keep the local beam plus the two nearest lamps, independently of how
    // many users are connected. A distant player still has a glowing lens.
    HandLight hand{}, nearby[2]{};
    double distance[2]={38.*38.,38.*38.};
    if (drawPeople) {
        avatars.vertices.clear();
        avatars.indices.clear();
        if (thirdPerson) hand=traveler(avatars, chart, v.self);
        else if (v.self.drawLight>0.) {
            Vec right=chart.axes.local(v.body.axes.world({cos(v.yaw),0,sin(v.yaw)}));
            hand=firstPersonLight(avatars,v.self,chart.toLocal(v.eye()),right,
                                  chart.axes.local(v.body.axes.forward(v.yaw,v.pitch)));
        }
        GLsizei localCount = GLsizei(avatars.indices.size());
        for (auto& peer : v.visitors) {
            double d=(peer.foot-v.eye()).length2();
            auto light=traveler(avatars, chart, peer,d>22.*22.);
            if (light.power<=0. || d>=distance[1]) continue;
            int idx=d<distance[0] ? 0 : 1;
            if (!idx) { nearby[1]=nearby[0]; distance[1]=distance[0]; }
            nearby[idx]=light;
            distance[idx]=d;
        }
        people.upload(avatars);
        // The walker changes pose every frame. Only her own triangles are
        // redrawn here, keeping the two static landscape cascades cached.
        if (thirdPerson && sun.y > .01) {
            BindFramebuffer(framebuffer, travelerShadow.fbo);
            glViewport(0,0,travelerShadow.res,travelerShadow.res);
            glClear(GL_DEPTH_BUFFER_BIT);
            depth.use();
            lighting(depth);
            depth.set("center",center+Vec{0,.94,0});
            depth.set("span",1.24);
            BindVertexArray(people.vao);
            glDrawElements(GL_TRIANGLES,localCount,GL_UNSIGNED_INT,nullptr);
        }
    }
    BindFramebuffer(framebuffer, target);
    int rw = state.aa == 2 ? w * 3 / 2 : w, rh = state.aa == 2 ? h * 3 / 2 : h;
    if (rw != width || rh != height)
        resize(rw, rh);
    glViewport(0, 0, rw, rh);
    glClear(GL_DEPTH_BUFFER_BIT | GL_COLOR_BUFFER_BIT);
    double aspect = double(w) / h;
    glDisable(GL_DEPTH_TEST);
    sky.use();
    project(sky, v, aspect);
    double rotation = hour*solarRad;
    sky.set("celestialX",chart.axes.local({cos(rotation),0,sin(rotation)}));
    sky.set("celestialY",chart.axes.local({0,1,0}));
    sky.set("celestialZ",chart.axes.local({-sin(rotation),0,cos(rotation)}));
    sky.set("planetDir",chart.axes.local(eveningPlanet(hour,clock)));
    auto meteor=meteorAt(planet,unit(v.body.foot),clock);
    sky.set("meteorHead",chart.axes.local(meteor.head));
    sky.set("meteorTrail",chart.axes.local(meteor.trail));
    sky.set("meteorPower",meteor.energy);
    Vec airMass=unit(v.body.foot)*(planet.radius/4900.)+Vec{.0023*clock,.0003*clock,.00066*clock};
    sky.set("convection",smooth(-.46,.35,noise(airMass,planet.seed+774)));
    texture(0, noiseMap);
    // A storm is a bank above its ground footprint, visible from outside
    // the rain. Avoid changing the whole sky when the player crosses it.
    Forecasts background;
    const double radius = forecastRadius(planet);
    int bankCount = 0;
    for (const auto& front : v.fronts) {
        if (!front.moving()) {
            background.push_back(front);
            continue;
        }
        const double strength = frontStrength(front,clock);
        Vec delta = (frontCenter(planet,front,clock)-unit(v.body.foot))*(planet.radius/radius);
        if (strength<=0 || delta.length2()>16.) continue;
        Vec local = chart.axes.local(delta);
        sky.set(("rainBanks["+std::to_string(bankCount++)+"]").c_str(),
                Vec{local.x,local.z,strength*(front.kind==3 ? 1. : .65)});
    }
    sky.set("bankCount",bankCount);
    sky.set("baseRain",weatherAt(planet,background,v.body.foot,clock).x);
    sky.set("coverage",cloudCover(planet,background,v.body.foot,clock));
    sky.set("grain", 0);
    texture(4, cloudMap);
    sky.set("cloudMap", 4);
    BindVertexArray(emptyVAO);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glEnable(GL_DEPTH_TEST);
    scene.use();
    project(scene, v, aspect);
    int prior = shadowBlend ? 1 - shadowIndex : shadowIndex;
    texture(1, shadows[shadowIndex][0].depth);
    texture(2, shadows[shadowIndex][1].depth);
    texture(7, shadows[prior][0].depth);
    texture(8, shadows[prior][1].depth);
    scene.set("oldNearMap", 7);
    scene.set("oldFarMap", 8);
    scene.set("shadowMix", shadowBlend ? std::clamp((clock - lastLight) / interval, 0., 1.) : 1.);
    for (int j = 0; j < 2; ++j) {
        Vec direction = shadowDirs[j ? shadowIndex : prior], right = unit(cross(direction, {0, 1, 0}));
        scene.set(j ? "currentSun" : "previousSun", direction);
        scene.set(j ? "currentX" : "previousX", right);
        scene.set(j ? "currentY" : "previousY", cross(right, direction));
    }
    furniture.bind(scene, clock);
    for (int i = 0; i < 8; ++i)
        if (screenLights[i])
            scene.set(("lampRGB[" + std::to_string(i) + "]").c_str(),
                      furniture.lightAt(screenLights[i], clock));
    scene.set("grain", 0);
    scene.set("alpineAir",double(alpineAir));
    scene.set("eyeHeight",v.eye().length()-planet.radius);
    int beams=0;
    for (auto lamp : {hand, nearby[0], nearby[1]}) {
        if (lamp.power<=0.) continue;
        auto slot="["+std::to_string(beams++)+"]";
        scene.set(("torchOrigin"+slot).c_str(),lamp.lens);
        scene.set(("torchAxis"+slot).c_str(),lamp.axis);
        scene.set(("torchPower"+slot).c_str(),lamp.power);
    }
    scene.set("beamCount", beams);
    scene.set("localFoot", chart.toLocal(v.body.foot));
    scene.set("thirdPerson", int(thirdPerson));
    texture(6,travelerShadow.depth);
    scene.set("travelerMap",6);
    texture(12,canopy.depth);
    scene.set("canopyMap",12);
    texture(5, groundMap);
    scene.set("groundMap", 5);
    texture(11,rockMap);
    scene.set("rockMap",11);
    scene.set("tileColor", planet.tile);
    scene.set("leaves", 3);
    scene.set("nearMap", 1);
    scene.set("farMap", 2);
    auto& b = v.hit.preview;
    scene.set("propAlpha", 0.);
    terrain.draw();
    objects.draw();
    for (int i = tv; i < materialCount; ++i) {
        if (!screens[i].count)
            continue;
        furniture.bind(scene, clock, i);
        screens[i].draw();
    }
    if (drawPeople) people.draw();
    glEnable(GL_BLEND);
    if (v.fade > .002 && v.hit.valid && b.center.length2()>1.) {
        // Only the local view owns this mesh. Use the real material, paint
        // and animated screen, even before the server receives a placement.
        Mesh m;
        int type = b.finish/2;
        if (type >= tv && (!building(type) || structural(type))) {
            furniture.add(m, chart, b);
            if (display(type)) furniture.bind(scene,clock,type);
        } else if (type == 3) addLight(m,chart,b);
        else if (type == 4 && !model.empty()) addImported(m,chart,b,model,modelNormals);
        else addBlock(m,chart,b);
        if (b.paint)
            for (auto& vertex : m.vertices) vertex.paint = paints[b.paint];
        preview.upload(m);
        // A depth prepass prevents back faces and internal parts from
        // stacking opacity on a translucent preview.
        glColorMask(GL_FALSE,GL_FALSE,GL_FALSE,GL_FALSE);
        preview.draw();
        glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
        scene.set("propAlpha", v.fade*(v.hit.canPlace ? .72 : -.52));
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDepthFunc(GL_EQUAL);
        preview.draw();
        glDepthFunc(GL_LESS);
    }
    BindFramebuffer(framebuffer, 0);
    glViewport(0, 0, w, h);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    finish.use();
    finish.set("aa", state.aa);
    project(finish, v, aspect);
    texture(2, noiseMap);
    finish.set("grain", 2);
    finish.set("altitude", v.eye().length() - planet.radius);
    finish.set("radial", chart.axes.local(unit(v.eye())));
    texture(0, screen[0]);
    texture(1, screen[1]);
    finish.set("sceneTex", 0);
    finish.set("depthTex", 1);
    finish.set("impact",impact);
    BindVertexArray(emptyVAO);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glEnable(GL_BLEND);
    // A flake a metre from the eye is in front of distant fog, even
    // when the pixel behind it is sky. Compare against resolved scene
    // depth after aerial perspective, then blend at output resolution.
    double level = v.eye().length() - planet.radius;
    if (rain > .01 || (planet.ocean && level < .25)) {
        particles.use();
        project(particles, v, aspect);
        texture(6, shelter.depth);
        particles.set("shelter", 6);
        particles.set("pixelScale", 2. * viewScale / h);
        particles.set("altitude", level);
        particles.set("radial", chart.axes.local(unit(v.eye())));
        BindVertexArray(emptyVAO);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        particles.set("viewport",Vec{double(w),double(h),0.});
        particles.set("depthTex",1);
        if (rain > .01 && (!planet.ocean || level > -.25)) {
            // Match the cold and melt-line masks in scene.frag. Use the
            // terrain beneath the player so jumping, roofs and individual
            // patches of exposed rock don't change the precipitation.
            double snowFraction = 0.;
            if (planet.ocean) {
                const Sample ground = sample(planet, unit(v.body.foot));
                const double cold = 1. - smooth(.302, .414, ground.heat);
                const double meltLine = 42. + 169. * ground.heat;
                const double cover = cold * smooth(meltLine - 13., meltLine + 28., ground.height);
                snowFraction = smooth(.05, .50, cover);
            }
            particles.set("snowFraction", snowFraction);
            particles.set("water", 0);
            glDrawArrays(GL_TRIANGLES, 0, 6 * 33400);
        }
        if (planet.ocean && level < .25) {
            particles.set("water", 1);
            glDrawArrays(GL_TRIANGLES, 0, 6 * 5940);
        }
    }
    if (!channels.indices.empty() && (!planet.ocean || level>0)) {
        glBlendFunc(GL_ONE,GL_ONE);
        bolt.use();
        project(bolt,v,aspect);
        bolt.set("viewport",Vec{double(w),double(h),0});
        bolt.set("depthTex",1);
        arcs.upload(channels);
        arcs.draw();
    }
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    ActiveTexture(texture0);
    if (state.page == Page::Play && state.showTags && planet.avatars && !v.visitors.empty())
    {
        Body camera = v.body;
        camera.foot = camera.foot + v.cameraOffset;
        ui.drawTags(w, h, camera, v.yaw, v.pitch, v.visitors, tags);
    }
    ui.draw(w, h, state);
    overlay.use();
    overlay.set("atlas", 0);
    BindVertexArray(emptyVAO);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glDisable(GL_BLEND);
}
} // namespace skybox
