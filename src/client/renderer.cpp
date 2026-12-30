#include "renderer.hpp"
#include "orbit.hpp"
#include <thread>
#include "basin.hpp"
#include "doors.hpp"
#include "forms.hpp"
#include "ground_cover.hpp"
#include "ocean.hpp"
#include "plants.hpp"
#include "textures.hpp"
#include "wheels.hpp"
#include "rabbit_mesh.hpp"
#include "mammal_mesh.hpp"
#include "fish_mesh.hpp"
#include "fauna_mesh.hpp"
#include "wildlife_view.hpp"
#include <chrono>

namespace skybox {
using namespace gl;
namespace {
constexpr int forecastSize=21;
constexpr double forecastSpacing=.34, forecastInterval=8.;
// The rain forecast spans the sky. Dust only needs the 3.8 km view ray
// plus camera travel inside one chart. Resolve its ground at 204 m
// intervals instead of interpolating across 612 m of mixed habitat.
constexpr int dustSize=49;
constexpr double dustSpacing=204.;
#include "entrance.inl"
void texture(int i, GLuint tex) {
    ActiveTexture(texture0 + i);
    glBindTexture(GL_TEXTURE_2D, tex);
}
// Match the cold and melt-line masks in scene.frag. Use the terrain beneath
// each avatar so jumping and individual patches of rock don't change climate.
double snowAt(const Planet& planet, Vec foot) {
    if (!planet.ocean) return 0.;
    const Sample ground = sample(planet, unit(foot));
    const double cover = groundCover::snow(ground);
    return ground.latitude >= 0. ? smooth(.10,.66,cover) : smooth(.05,.50,cover);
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
    GenFramebuffers(1, &eyeTarget);
    GenFramebuffers(1, &glowTarget);
    GenFramebuffers(1, &resolveTarget);
    glGenTextures(1,&resolved);
    glGenTextures(1,&glow);
    irradiance.init("screen.vert","irradiance.frag");
    glGenTextures(2, screen);
    bolt.init("bolt.vert","bolt.frag");
    finish.init("screen.vert", "finish.frag");
    orbit.init("screen.vert","orbit.frag");
    edges.init("screen.vert", "edges.frag");
    sky.init("screen.vert", "sky.frag");
    scene.init("scene.vert", "scene.frag");
    occlusion.init("occlusion.vert","occlusion.frag");
    plantDepth.init("scene.vert","plant_depth.frag");
    GenQueries(GLsizei(occlusionQueries.size()),occlusionQueries.data());
    depth.init("depth.vert", "depth.frag");
    overlay.init("ui.vert", "ui.frag");
    tags.init("tags.vert", "tags.frag");
    particles.init("particles.vert", "particles.frag");
    shelter.init(512);
    travelerShadow.init(768);
    canopy.init(1024);
    for (auto& map : shadows[0].maps) map.init(2048);
    for (auto& map : shadows[1].maps) map.init(3072);
    GenVertexArrays(1, &emptyVAO);
    glGenTextures(1, &foliageMap);
    texture(3, foliageMap);
    const auto& leaves = plants::foliageAtlas();
    glTexImage2D(GL_TEXTURE_2D, 0, 0x822B, plants::atlasWidth, plants::atlasHeight, 0, 0x8227,
                 GL_UNSIGNED_BYTE, nullptr);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, plants::textureSize, plants::textureSize, 0x8227,
                    GL_UNSIGNED_BYTE, leaves.data());
    glTexSubImage2D(GL_TEXTURE_2D, 0, plants::textureSize, 0, plants::textureSize, plants::textureSize,
                    0x8227, GL_UNSIGNED_BYTE, plants::crownAtlas().data());
    GenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, 0x813D, 5);
    detailTexture(cloudMap, 4, 0x8227, textures::clouds());
    detailTexture(groundMap, 5, GL_RGBA, textures::ground());
    detailTexture(rockMap, 11, GL_RGBA, textures::strata());
    ActiveTexture(texture0+4);
    mossMap=loadGroundMaps();
    glGenTextures(1,&forecastMap);
    glGenTextures(1,&dustMap);
    for (GLuint tex:{forecastMap,dustMap}) {
        texture(1,tex);
        const int size=tex==dustMap ? dustSize : forecastSize;
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,size,size,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,clampEdge);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,clampEdge);
    }
    glGenTextures(1,&riverMap);
    texture(4,riverMap);
    glTexImage2D(GL_TEXTURE_2D,0,0x822B,RiverMask::size,RiverMask::size,0,0x8227,GL_UNSIGNED_BYTE,nullptr);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,clampEdge);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,clampEdge);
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
    if (stopGlobe) stopGlobe->store(true);
    if(stopAtlas) stopAtlas->store(true);
    glDeleteTextures(1,&solarAtlas);
    glDeleteTextures(1,&orbitMap);
    for (auto& tile:region) glDeleteTextures(1,&tile.texture);
    DeleteQueries(GLsizei(occlusionQueries.size()),occlusionQueries.data());
    DeleteFramebuffers(1, &target);
    DeleteFramebuffers(1, &eyeTarget);
    DeleteFramebuffers(1, &glowTarget);
    DeleteFramebuffers(1, &resolveTarget);
    glDeleteTextures(1,&resolved);
    DeleteFramebuffers(1,&skyAirTarget);
    glDeleteTextures(1,&skyAir);
    glDeleteTextures(1,&glow);
    glDeleteTextures(2, screen);
    DeleteVertexArrays(1, &emptyVAO);
    glDeleteTextures(1, &noiseMap);
    glDeleteTextures(1, &foliageMap);
    glDeleteTextures(1, &cloudMap);
    glDeleteTextures(1, &forecastMap);
    glDeleteTextures(1, &dustMap);
    glDeleteTextures(1, &groundMap);
    glDeleteTextures(1, &rockMap);
    glDeleteTextures(1, &mossMap);
    glDeleteTextures(1, &riverMap);
    glDeleteTextures(1, &coatMaps);
    glDeleteTextures(1, &fishMaps);
}
void Renderer::resize(int w, int h) {
    width = w;
    height = h;
    // Reversed depth needs floating point spacing near zero to retain distant detail.
    const GLint depthFormat = reversedZ() ? 0x8CAC : 0x81A6; // DEPTH_COMPONENT32F / DEPTH_COMPONENT24
    const GLenum depthType = reversedZ() ? GL_FLOAT : GL_UNSIGNED_INT;
    for (int i = 0; i < 2; ++i) {
        texture(0, screen[i]);
        glTexImage2D(GL_TEXTURE_2D, 0, i ? depthFormat : GL_RGBA, w, h, 0, i ? GL_DEPTH_COMPONENT : GL_RGBA,
                     i ? depthType : GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, i ? GL_NEAREST : GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, i ? GL_NEAREST : GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, clampEdge);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, clampEdge);
        FramebufferTexture2D(framebuffer, i ? 0x8D00 : 0x8CE0, GL_TEXTURE_2D, screen[i], 0);
    }
    if (CheckFramebufferStatus(framebuffer) != 0x8CD5)
        throw std::runtime_error("Unable to create view target");
    BindFramebuffer(framebuffer,glowTarget);
    texture(0,glow);
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,std::max(1,w/4),std::max(1,h/4),0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,clampEdge);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,clampEdge);
    glTexParameteri(GL_TEXTURE_2D,0x813D,5);
    FramebufferTexture2D(framebuffer,0x8CE0,GL_TEXTURE_2D,glow,0);
    BindFramebuffer(framebuffer,target);
}
static std::vector<CabinFootprint> cabinFootprints(const Blocks& blocks,Vec focus) {
    std::vector<CabinFootprint> result;
    // Low plants are only generated within the near landscape ring.
    for (const auto& b : blocks) if (aFrameCabin(b.finish/2) && b.withinReach(focus,120.)) {
        const Vec half=b.halfExtents();
        result.push_back({b.center-b.axes.y*half.y,half,b.axes});
    }
    return result;
}
void Renderer::reset(const Planet& p, const Body& body, const Blocks& blocks) {
    if (job.valid())
        job.get();
    if (stopGlobe) stopGlobe->store(true);
    const auto before=systemSpec(planet).bodies[0], after=systemSpec(p).bodies[0];
    if(before.seed!=after.seed || before.radius!=after.radius || planet.allBiomes!=p.allBiomes) {
        if(stopAtlas) stopAtlas->store(true);
        solarPixels.clear();
        atlasWidth=0;
    }
    globeWidth=0;
    terrainFallback=0.;
    for (auto& tile:region) tile.ready=false;
    planet = p;
    editing = {};
    modelNormals = smoothModel(model);
    stream=makeLandscapeStream();
    landscapeFocus = body.foot;
    refreshLandscape = refreshCards = false;
    stagedCards=plants::packAtlas(planet.foliageRules,true);
    incoming.reset();
    staged.clear();
    drivers.clear();
    lastDoors.clear();
    tracks.reset();
    windscreens.upload({});
    boatCache.clear();
    boats.upload({});
    rebasing = true;
    frameSeconds = 1./60.;
    pendingVegetation=vegetation;
    pendingVegetation.cabins=cabinFootprints(blocks,landscapeFocus);
    auto initial = buildLandscape(planet, {body.axes, body.foot}, {}, *cleared,pendingVegetation,stream.get());
    terrain[active].upload(initial.terrain);
    cardBytes=0;
    sprays[active].stream(initial.cards,cardBytes,initial.cards.size()*sizeof(PlantCard));
    movingRing=false;
    accept(std::move(initial), blocks);
    for (auto& entry : batches) buildBatch(entry.second, chart);
    activePending = false;
}
void Renderer::reloadModels(const Planet& p, const Blocks& blocks) {
    environment(p);
    modelNormals = smoothModel(model);
    changed(blocks, 4);
}
ClearedPlants& Renderer::editGarden() {
    // A terrain worker may still be using the pre-edit snapshot.
    if (cleared.use_count()!=1) cleared=std::make_shared<ClearedPlants>(*cleared);
    return *cleared;
}
bool Renderer::removePlant(uint64_t id, bool live) {
    if (!id || cleared->size()>=maxClearedPlants || !editGarden().insert(id).second) return false;
    // Only older servers send individual updates. Rebuild a snapshot
    // instead of carrying a per-root GPU index for every seeded plant.
    if (live) refreshLandscape=true;
    return true;
}
bool Renderer::restorePlant(uint64_t id, Vec) {
    if (!id || !editGarden().erase(id)) return false;
    refreshLandscape=true;
    return true;
}
void Renderer::accept(Landscape&& result, const Blocks& blocks) {
    // Publish the masks with the matching mesh. A pack reload may reorder
    // the layer IDs while the previous ring is still being drawn.
    if (!stagedCards.empty()) {
        texture(3,foliageMap);
        int rows=int(stagedCards.size()/(2*plants::atlasWidth));
        glTexSubImage2D(GL_TEXTURE_2D,0,0,plants::textureSize,plants::atlasWidth,rows,0x8227,
                        GL_UNSIGNED_BYTE,stagedCards.data());
        GenerateMipmap(GL_TEXTURE_2D);
        stagedCards.clear();
        dirty=true;
    }
    if(rebasing) {
        forecastTime=-1.;
        dustSources.clear();
    }
    chart = result.chart;
    if(auto site=basin::region(planet,chart.origin)) basinAxes=*site;
    if (result.basinDetail) {
        basinSurface.upload(*result.basinDetail);
        basinEdits=result.basinEdits;
    } else if (rebasing) {
        basinEdits=planet.terrain;
        if (basinMeshActive(planet,chart)) basinSurface.upload(basinMesh(planet,chart));
        else {
            basinSurface.release();
            sandShadow.reset();
        }
    }
    lastCenter = result.center;
    riverRegion=result.rivers.region;
    texture(4,riverMap);
    std::array<uint8_t,2*RiverMask::size*RiverMask::size> waterMask;
    for (size_t i=0;i<result.rivers.values.size();++i) {
        waterMask[2*i]=result.rivers.values[i];
        waterMask[2*i+1]=result.rivers.shelf[i];
    }
    glTexSubImage2D(GL_TEXTURE_2D,0,0,0,RiverMask::size,RiverMask::size,0x8227,GL_UNSIGNED_BYTE,
                    waterMask.data());
    patches[active]={std::move(result.plantPatches),std::move(result.cardPatches)};
    handover=movingRing && !refreshLandscape ? clock : -1.;
    stats.cards=result.cards.size();
    stats.sampled=result.samplesBuilt;
    stats.reused=result.samplesReused;
    ridges=std::move(result.ridges);
    if (rebasing) { batches.clear(); boatCache.clear(); boats.upload({}); }
    // Carry over the last good meshes for deferred updates in the same chart.
    for (auto it = staged.begin(); it != staged.end();) {
        if (!it->second.next.empty()) {
            it = staged.erase(it);
        } else {
            batches.erase(it->first);
            ++it;
        }
    }
    batches.merge(staged);
    ++stats.landscapes;
    changed(blocks);
}

bool Renderer::Instance::operator==(const Instance& other) const {
    const auto& a = block;
    const auto& b = other.block;
    auto equal = [](Vec x, Vec y) { return x.x == y.x && x.y == y.y && x.z == y.z; };
    return a.id == b.id && a.finish == b.finish && a.loftOpen == b.loftOpen && a.paint == b.paint && a.size == b.size &&
           headlights == other.headlights && distant == other.distant && entrance==other.entrance &&
           cockpit==other.cockpit &&
           equal(a.center,b.center) && equal(a.stretch,b.stretch) &&
           equal(a.axes.x,b.axes.x) && equal(a.axes.y,b.axes.y) && equal(a.axes.z,b.axes.z);
}

void Renderer::Bounds::include(Vec p, double margin) {
    lo = {std::min(lo.x,p.x-margin),std::min(lo.y,p.y-margin),std::min(lo.z,p.z-margin)};
    hi = {std::max(hi.x,p.x+margin),std::max(hi.y,p.y+margin),std::max(hi.z,p.z+margin)};
}

double Renderer::Bounds::distance2(Vec p) const {
    Vec nearest{std::clamp(p.x,lo.x,hi.x),std::clamp(p.y,lo.y,hi.y),std::clamp(p.z,lo.z,hi.z)};
    return (nearest-p).length2();
}

Renderer::Clip Renderer::Clip::camera(const View& v, const Chart& basis, double aspect) {
    if (v.stereo) {
        const Frame rig=rigAxes(v.body.axes,v.stereo->turn);
        const auto head=onPlanet(v.stereo->head,v.eye(),rig);
        // A conservative common frustum also covers IPD, canted displays
        // and cockpit suspension while streaming the next set of pages.
        return {basis.toLocal(head.offset+head.axes.z*.50),basis.axes.local(head.axes.z*-1.),
                basis.axes.local(head.axes.x),basis.axes.local(head.axes.y),1.,0.,3./viewScale};
    }
    Vec front = basis.axes.local(v.body.axes.forward(v.yaw,v.pitch));
    Vec right = basis.axes.local(v.body.axes.world({cos(v.yaw),0,sin(v.yaw)}));
    return {basis.toLocal(v.eye()),front,right,cross(right,front),aspect,0.,v.lens};
}

bool Renderer::Clip::sees(const Bounds& box) const {
    Vec d = (box.lo+box.hi)*.5-origin, half = (box.hi-box.lo)*.5;
    auto radius = [&](Vec n) {
        return fabs(n.x)*half.x + fabs(n.y)*half.y + fabs(n.z)*half.z;
    };
    if (span > 0) // Orthographic light, canopy or rain pass, independent of the camera.
        return fabs(dot(d,right)) <= span+radius(right) && fabs(dot(d,up)) <= span+radius(up);
    auto inside = [&](Vec n) { return dot(d,n) >= -radius(n); };
    Vec x = front*(viewScale*aspect*lens), y = front*(viewScale*lens);
    return inside(front) && inside(x+right) && inside(x-right) && inside(y+up) && inside(y-up);
}

// Glazing follows the authored outward normal after stretching and hinge
// rotation. Keep the preview and committed building on the same material.
static void buildingPanes(Mesh& mesh,size_t first,const Chart& basis,const Block& b,bool preview=false) {
    int type=b.finish/2;
    if (!architecture(type) && !door(type)) return;
    const bool cabin=aFrameCabin(type);
    const bool rotunda=assets[type].name=="Rotunda Storey";
    const Vec center=basis.toLocal(b.center);
    for (size_t i=first;i<mesh.vertices.size();++i) {
        auto& v=mesh.vertices[i];
        auto& mat=v.material;
        if (mat.x<=4.5 || mat.x>=4.7 || (mat.y!=0 && mat.y!=60)) continue;
        // The rotunda pack models each lite as a thick box. Its inward
        // wall would otherwise put an opaque mirror behind the clear face.
        if (rotunda && dot(Vec(v.pos)-center,v.normal)<0.) mat.y=-3;
        else if (cabin || preview) { // Single blended sheet, visible from both sides.
            mat.y=0;
            mat.z=1.25f;
        }
        else {
            if (mat.y==60) mat.z=0; // Architectural privacy glass, no room texture.
            mat.y=-1;
        }
    }
}
static void splitGlass(Mesh& m, Mesh& glass) {
    size_t solid=0;
    for (size_t i=0;i<m.indices.size();i+=3) {
        auto mat=m.vertices[m.indices[i]].material;
        if (mat.x>4.5 && mat.x<4.7 && mat.y<.5) {
            if (mat.y< -2.5) continue;
            for (int j=0;j<3;++j) {
                glass.indices.push_back(uint32_t(glass.vertices.size()));
                auto vertex=m.vertices[m.indices[i+j]];
                // -1 is the depth-writing outer face, -2 the clear return.
                // Windshields remain transparent from both directions.
                if (mat.y<-.5) {
                    vertex.material.y=-2;
                    m.indices[solid++]=m.indices[i+j];
                }
                glass.vertices.push_back(vertex);
            }
        } else {
            for (int j=0;j<3;++j) m.indices[solid++]=m.indices[i+j];
        }
    }
    m.indices.resize(solid);
}

// A pitched panel supports a drift with a rounded lip along the verge.
// Emit it into the same static batch so it casts a matching shadow.
static void snowCap(Mesh& m,const Planet& p,const Chart& chart,const Block& b) {
    Vec r=b.halfExtents();
    if (r.y>.32 || std::min(r.x,r.z)<.72 || !p.ocean) return;
    Vec normal=b.axes.y;
    double slope=dot(normal,unit(b.center));
    if (fabs(slope)<.55 || fabs(slope)>.97) return;
    const double load=snowAt(p,b.center)*smooth(.55,.72,fabs(slope));
    if (load<.15) return;
    if (slope<0) normal=normal*-1.;
    Vec a=chart.axes.local(b.axes.x),n=chart.axes.local(normal),c=cross(n,a);
    Vec top=chart.toLocal(b.center)+n*r.y;
    int nx=std::clamp(int(r.x*1.4),3,14),nz=std::clamp(int(r.z*1.4),3,14);
    double seed=double(hash32(b.id)%4096);
    auto span=[&](int i,int count,double half) {
        double sign=i<0 ? -1. : 1.;
        if (i==-1 || i==count+1) return sign*(half+.012*load);
        if (i==-2 || i==count+2) return sign*(half-.021);
        return (half-.083)*(2.*i/count-1.);
    };
    for (int j=-2;j<=nz+2;++j) for (int i=-2;i<=nx+2;++i) {
        double x=span(i,nx,r.x),z=span(j,nz,r.z);
        double wave=.016*sin(x*2.1+seed)+.019*cos(z*2.4+.86*x+seed);
        int edge=std::max({0,-i,i-nx,-j,j-nz});
        double h=edge==2 ? -.008 : (.104+wave)*load*(edge==1?.43:1.);
        Vec out=a*double((i>nx)-(i<0))+c*double((j>nz)-(j<0));
        Vec dir=unit(n*(edge==2?-.5:edge==1?.60:1.)+out-a*(.034*cos(x*2.1+seed))+c*(.046*sin(z*2.4+.86*x+seed)));
        auto k=uint32_t(m.vertices.size());
        m.vertices.push_back({top+a*x+c*z+n*h,dir,{1.46,0,0},{x,z,h}});
        if (i>-2 && j>-2) {
            uint32_t prev=k-nx-5;
            m.indices.insert(m.indices.end(),{prev-1,prev,k,k,k-1,prev-1});
        }
    }
}
void Renderer::buildBatch(Batch& batch, const Chart& basis) {
    Mesh m;
    // A single kit part can be much larger than a chamfered block. Avoid
    // copying the accumulated mesh on every capacity change during streaming.
    size_t vertices=0,indices=0;
    for (const auto& instance : batch.next) {
        const int type=instance.block.finish/2;
        if (type>=tv && (!building(type) || structural(type)) && !tower(type)) {
            const auto size=furniture.meshSize(type,instance.distant);
            vertices+=size.first;
            indices+=size.second;
        } else {
            vertices+=96;
            indices+=324;
        }
    }
    m.vertices.reserve(vertices);
    m.indices.reserve(indices);
    for (auto& instance : batch.next) {
        const auto& b = instance.block;
        const auto first = m.vertices.size();
        const int type = b.finish / 2;
        if (instance.entrance) {
            // Match collision on the first frame of the server update.
            const double turn=doorOpen(b) ? doorArc : 0.;
            if (tower(type)) towerEntrance(m,basis,b,turn);
            else furniture.add(m,basis,b,false,0.,0.,nullptr,turn);
        } else if (type == 3)
            addLight(m, basis, b);
        else if (type >= tv && (!building(type) || structural(type)))
            furniture.add(m, basis, b, instance.distant);
        else if (type == 4 && !model.empty())
            addImported(m, basis, b, model, modelNormals);
        else
            addBlock(m, basis, b);
        if (foliage(type) && !b.paint)
            plants::settleSnow(m,first,snowAt(planet,b.center));
        buildingPanes(m,first,basis,b);
        if (b.paint && !automobile(type))
            for (size_t i=first;i<m.vertices.size();++i) m.vertices[i].paint=paints[b.paint];
        if (building(type) && !structural(type)) snowCap(m,planet,basis,b);
    }
    // Actual vertex bounds include stretched beams, imported models and
    // overhanging foliage. Allow for the vertex shader's wind displacement.
    batch.bounds = {};
    bool hasGlass=false;
    for (const auto& v : m.vertices) {
        batch.bounds.include(v.pos, v.material.x >= 10 ? .02+fabs(v.uv.z)*1.4 : .02);
        // Detect the actual material while visiting the batch. A glazed
        // prop may be the only source of transparent faces in its cell.
        hasGlass |= v.material.x>4.5 && v.material.x<4.7 && v.material.y<.5;
    }
    // The clear side is blended after opaque geometry. An exterior
    // reflection needs depth so other panes and water stay behind it.
    Mesh glass;
    if (hasGlass) splitGlass(m,glass);
    batch.glass.upload(glass);
    batch.geometry.upload(m);
    batch.visible.swap(batch.next);
    batch.next.clear();
    ++stats.batches;
    stats.objects += batch.visible.size();
}

void Renderer::drawLandscape(const Clip& clip) {
    const bool camera=clip.span==0.;
    const auto& program=camera ? scene : depth;
    auto append=[&](uint32_t first,uint32_t count) {
        landscapeCounts.push_back(GLsizei(count));
        landscapeOffsets.push_back(reinterpret_cast<const void*>(size_t(first)*sizeof(uint32_t)));
    };
    auto submit=[&](int page) {
        if (landscapeCounts.empty()) return;
        BindVertexArray(terrain[page].vao);
        MultiDrawElements(GL_TRIANGLES,landscapeCounts.data(),GL_UNSIGNED_INT,
                          landscapeOffsets.data(),GLsizei(landscapeCounts.size()));
        landscapeCounts.clear();
        landscapeOffsets.clear();
    };
    // Opaque ground first. The camera's actual depth buffer is now a
    // conservative occluder, including when the player turns or teleports.
    landscapeRanges(patches[active].mesh,uint32_t(terrain[active].count),
        [](const PlantPatch&) {return false;},append);
    submit(active);
    auto foliage=[&](int page,bool test,double weight) {
        stands.clear();
        projectedStands.clear();
        unsigned queries=0;
        auto collect=[&](const std::vector<PlantPatch>& groups,std::vector<Stand>& visible,
                         uint32_t threshold) {
            for (auto& group:groups) {
                Bounds box{group.lo,group.hi};
                if (!clip.sees(box)) continue;
                GLuint query=0;
                if (test && group.count>=threshold && queries<occlusionQueries.size() &&
                    box.distance2(clip.origin)>18.*18.) {
                    if (!queries) {
                        occlusion.use();
                        glDepthMask(GL_FALSE);
                        glColorMask(GL_FALSE,GL_FALSE,GL_FALSE,GL_FALSE);
                        BindVertexArray(emptyVAO);
                    }
                    query=occlusionQueries[queries++];
                    occlusion.set("boxLow",box.lo);
                    occlusion.set("boxHigh",box.hi);
                    constexpr GLenum anySamplesPassed=0x8C2F;
                    BeginQuery(anySamplesPassed,query);
                    glDrawArrays(GL_TRIANGLE_STRIP,0,14);
                    EndQuery(anySamplesPassed);
                }
                if (!query && !visible.empty() && !visible.back().query &&
                    visible.back().first+visible.back().count==group.first)
                    visible.back().count+=group.count;
                else visible.push_back({group.first,group.count,query});
            }
        };
        collect(patches[page].mesh,stands,4200);
        collect(patches[page].cards,projectedStands,400);
        if (queries) {
            glDepthMask(GL_TRUE);
            glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
            program.use();
        }
        if (test) stats.queries=queries;
        // No readback, no stale previous-frame decisions. Busy GPUs can
        // conservatively draw a patch whose query is still in flight.
        auto drawPatches=[&](const Program& pass) {
            constexpr GLenum queryNoWait=0x8E14;
            for (auto& s:stands) if (!s.query) append(s.first,s.count);
            submit(page);
            if (queries) {
                BindVertexArray(terrain[page].vao);
                for (auto& s:stands) if (s.query) {
                    BeginConditionalRender(s.query,queryNoWait);
                    glDrawElements(GL_TRIANGLES,s.count,GL_UNSIGNED_INT,
                                   reinterpret_cast<const void*>(size_t(s.first)*sizeof(uint32_t)));
                    EndConditionalRender();
                }
            }
            if (projectedStands.empty()) return;
            pass.set("instanced",1);
            for (auto& s:projectedStands) {
                if (s.query) BeginConditionalRender(s.query,queryNoWait);
                sprays[page].draw(s.first,s.count);
                if (s.query) EndConditionalRender();
            }
            pass.set("instanced",0);
        };
        // At high density, reject overlapping branches with a cheap
        // coverage-only pass before running the full lighting shader.
        const bool prepass=camera && stats.cards>5000;
        if (prepass) {
            glColorMask(GL_FALSE,GL_FALSE,GL_FALSE,GL_FALSE);
            plantDepth.use();
            plantDepth.set("plantBlend",weight);
            drawPatches(plantDepth);
            glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
            glDepthFunc(GL_EQUAL);
            glDepthMask(GL_FALSE);
            program.use();
        }
        if (camera) program.set("plantBlend",weight);
        drawPatches(program);
        if (prepass) {
            glDepthMask(GL_TRUE);
            glDepthFunc(reversedZ() ? GL_GREATER : GL_LESS);
        }
    };
    // Only blend ordinary movement in one chart. Never show stale plants
    // after clearing, a pack change or a new coordinate frame.
    if (camera && handover>=0. && clock>=handover && clock-handover<.30) {
        const double weight=std::max(.00001,smooth(0.,.30,clock-handover));
        foliage(1-active,false,-weight);
        foliage(active,true,weight);
        scene.set("plantBlend",0.);
    } else foliage(active,camera,0.);
}

void Renderer::drawObjects(const Clip& clip) {
    // Mobile geometry is never stamped into a cached sun or shelter map.
    if (!clip.span) boats.draw();
    // Keep TV bindings grouped, but shade near walls before the blocks behind
    // them. Shadow draws use their existing order and need no scratch list.
    struct Draw { int screen; double distance; const Batch* batch; };
    std::vector<Draw> visible;
    if (!clip.span) visible.reserve(batches.size());
    for (const auto& [key,batch] : batches) {
        if (!batch.geometry.count || !clip.sees(batch.bounds)) continue;
        if (clip.span) batch.geometry.draw();
        else visible.push_back({std::get<0>(key),batch.bounds.distance2(clip.origin),&batch});
    }
    std::sort(visible.begin(),visible.end(),[](const Draw& a,const Draw& b) {
        return a.screen==b.screen ? a.distance<b.distance : a.screen<b.screen;
    });
    int bound = 0;
    for (const auto& draw : visible) {
        stats.drawn += draw.batch->visible.size();
        if (draw.screen != bound) {
            bound = draw.screen;
            furniture.bind(scene, clock, bound);
        }
        draw.batch->geometry.draw();
    }
}

void Renderer::group(Batches& pages, const Chart& basis, Vec center, const Blocks& blocks,
                     int refreshedSlot, std::vector<const Block*>* lights) {
    // Visibility, plant detail and nearest lights depend on the moving
    // landscape center. Geometry itself is in the much longer-lived chart.
    for (auto& entry : pages) entry.second.next.clear();
    const Vec focus = basis.toWorld(center);
    double skyline = 0.;
    for (const auto& item : blocks) {
        const auto& b = editing.id == item.id ? editing : item;
        if (canoe(b.finish/2) || (automobile(b.finish/2) && inMotion(b.id))) continue;
        const Vec local = basis.toLocal(b.center);
        const double d = (local - center).length2();
        // The skyline and broad park crowns stay visible across the park.
        // Small street props drop out before the distant buildings.
        const auto& asset = assets[b.finish / 2];
        if (asset.city && architecture(b.finish/2) && d<1600000.)
            skyline += smooth(8.,36.,b.halfExtents().y)*(1.-smooth(250000.,1600000.,d));
        const double range = asset.city ? (b.prop() ? (asset.kind==22 ? 1120. : 805.) : 2400.)
                                        : (b.prop() ? 180. : 600.);
        if (d > range*range && !b.withinReach(focus, range))
            continue;
        const int type = b.finish / 2;
        const int screenSlot = display(type) && assets[type].ready ? type : 0;
        // Group by stable ID, never list index. Deleting a piece leaves
        // later batches intact. Plants can switch LOD independently.
        // Trees carry many more triangles and change detail at close range.
        const uint32_t page = foliage(type) ? (b.id / 8) * 8 + 1 : (b.id / 128) * 128;
        auto cell = [](double v) { return int(floor(v/32.)); };
        const bool entry=hasDoor(b);
        if (entry) {
            // A separate, small page for each group of moving doors.
            // The skyscraper shell itself is never uploaded on interaction.
            Vec at=local;
            if (tower(type)) {
                const auto dims=doorway(b);
                at=basis.toLocal(b.center+b.axes.world({0,dims.bottom()+dims.height*.5,dims.z}));
            }
            auto& units=pages[{0,(b.id/8)*8+2,cell(at.x),cell(at.y),cell(at.z)}];
            units.next.push_back({b,false,{},true});
            if (type==refreshedSlot) units.visible.clear();
            if (door(type)) continue;
        }
        auto& batch = pages[{screenSlot,page,cell(local.x),cell(local.y),cell(local.z)}];
        // Choose detail by apparent size. Keep the unscaled skyline's
        // world-space range unchanged for stretched structural pieces.
        batch.next.push_back({b, Furniture::distant(type,sqrt(d)/(b.prop() ? b.size : 1.))});
        if (entry) batch.next.back().block.finish&=~1;
        if (type == refreshedSlot) batch.visible.clear();
        if (lights && d < 26.*26.) {
            const bool fixture=furniture.emitter(type)!=nullptr;
            if (type==3 || fixture || (b.furniture() && assets[type].ready && b.finish%2==0))
                lights->push_back(&b);
        }
    }
    if (lights) cityCover = smooth(3.,30.,skyline);
    for (auto it = pages.begin(); it != pages.end();) {
        auto& batch = it->second;
        if (batch.next.empty()) {
            it = pages.erase(it);
            continue;
        }
        if (batch.visible == batch.next) {
            batch.next.clear();
        } else {
            batch.desired = {};
            for (const auto& item : batch.next)
                batch.desired.include(basis.toLocal(item.block.center), item.block.halfExtents().length());
        }
        ++it;
    }
}

bool Renderer::stageObjects(const Blocks& blocks, const View& v, double aspect) {
    if (stageDirty) {
        // Keep drawing the current scene, including any live edits. A chart
        // change requires new coordinates even for otherwise identical objects.
        group(staged, incoming->chart, incoming->center, blocks, -1, nullptr);
        if (!rebasing) {
            for (auto i = staged.begin(); i != staged.end();) {
                const auto current = batches.find(i->first);
                const auto& batch = i->second;
                const auto& desired = batch.next.empty() ? batch.visible : batch.next;
                if (current != batches.end() && current->second.visible == desired)
                    i = staged.erase(i);
                else
                    ++i;
            }
        }
        stageDirty = false;
    }
    return service(staged, incoming->chart, v, aspect, true);
}

bool Renderer::service(Batches& pages, const Chart& basis, const View& v, double aspect, bool staging) {
    // Re-evaluate against the current view every frame, including while the
    // player turns during an upload. Distant background work never holds up
    // the terrain swap under load. It remains queued for a turn or spare time.
    const auto camera = Clip::camera(v,basis,aspect);
    const auto foot = basis.toLocal(v.body.foot);
    const bool busy = frameSeconds > .020;
    struct Work { Batch* batch; int tier; double dist; };
    std::vector<Work> work;
    for (auto& entry : pages) {
        auto& batch = entry.second;
        if (batch.next.empty()) continue;
        double d = batch.desired.distance2(foot);
        bool visible = camera.sees(batch.desired);
        // Moving a piece out of view must also refresh its old visible location.
        if (batch.geometry.count) {
            d = std::min(d,batch.bounds.distance2(foot));
            visible |= camera.sees(batch.bounds);
        }
        int tier = d < 24.*24. ? (visible ? 0 : 1) : (visible ? 2 : 3);
        work.push_back({&batch,tier,d});
    }
    std::sort(work.begin(),work.end(),[](const Work& a, const Work& b) {
        return a.tier != b.tier ? a.tier < b.tier : a.dist < b.dist;
    });
    using Clock = std::chrono::steady_clock;
    const auto deadline = Clock::now() + std::chrono::microseconds(busy ? 900 : 2000);
    for (size_t i = 0; i < work.size(); ++i) {
        const auto& item = work[i];
        if ((busy && item.tier == 3) || (i && Clock::now() >= deadline)) {
            if (staging) return item.tier == 3 && busy;
            stats.deferred = work.size()-i;
            return false;
        }
        buildBatch(*item.batch,basis);
        if (!staging) dirty = true;
    }
    return true;
}

void Renderer::changed(const Blocks& blocks, int refreshedSlot) {
    ++ui.buildRevision;
    // Edits can arrive mid-build or while the viewer is standing still.
    if (cabinFootprints(blocks,landscapeFocus)!=pendingVegetation.cabins) refreshLandscape=true;
    if (refreshedSlot >= 0) {
        boatCache.clear();
        boats.upload({});
    }
    // Reconcile edits and pack reloads with a pending transfer before publication.
    stageDirty = true;
    if (refreshedSlot >= 0) staged.clear();
    std::vector<const Block*> lights;
    group(batches, chart, lastCenter, blocks, refreshedSlot, &lights);
    activePending = true;
    int count = std::min(8, int(lights.size()));
    std::partial_sort(lights.begin(),lights.begin()+count,lights.end(),[&](auto a,auto b) {
        const double x=(chart.toLocal(a->center)-lastCenter).length2();
        const double y=(chart.toLocal(b->center)-lastCenter).length2();
        return x==y ? a->id<b->id : x<y;
    });
    scene.use();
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
                                                : b.finish/2==3 ? Vec{0, .265, 0} : Vec{};
        if (auto* source=furniture.emitter(b.finish/2)) offset=*source;
        scene.set(("lampPos" + slot).c_str(), chart.toLocal(b.center + b.axes.world(offset) * b.size));
        scene.set(("lampDir" + slot).c_str(), screenLight ? chart.axes.local(b.axes.z) : Vec{});
        Vec tint = diffuser(b.finish / 2) ? Vec{1.12, .448, .162}
                                            : (b.finish % 2 ? Vec{.34, .68, 1.} : Vec{1., .516, .172});
        if (b.finish/2!=3 && !b.furniture()) tint=Vec{1.24,.685,.29};
        scene.set(("lampRGB" + slot).c_str(), tint);
    }
    dirty = true;
}
void Renderer::lighting(const Program& p) {
    p.set("airless",int(planet.lunar));
    p.set("lightX", lightX);
    p.set("lightY", lightY);
    p.set("sun", sun);
    p.set("center", shadowFocus);
    p.set("phase", clock);
    p.set("climate", air);
    p.set("cityCover",cityCover);
    if (p.id==scene.id || p.id==sky.id) {
        p.set("reliefWorld",planet.basin ? 1 : 0);
        if(planet.basin) p.set("cloudSeed",double(hash32(planet.seed+1381u)%8192u)/8192.);
    }
    p.set("weather", weather);
    if (weather.z>.01 && (p.id==particles.id || p.id==scene.id || p.id==depth.id || p.id==plantDepth.id)) {
        // Follow the wall's noise advection in finish.frag, projected onto
        // the planet's tangent plane, independently of camera yaw and roll.
        const Vec flow=chart.axes.local({-4.6,0.,-6.81});
        Vec tangent{flow.x,0.,flow.z};
        if(tangent.length2()<.01) tangent={1,0,0};
        p.set("sandWind",unit(tangent)*(.46+.54*dustGust(clock)));
    }
    p.set("radius", planet.ocean ? planet.radius : 0.);
    if (p.id==sky.id || p.id==finish.id) {
        double range=basinSurface.count ? (projected.offset-basinAxes.y*(planet.radius+basin::datum)).length() : 3000.;
        double atmosphere=1.-smooth(610.,1990.,range);
        if (planet.basin && !planet.regional) {
            auto ground=sample(planet,unit(projected.offset));
            double clear=(1.-smooth(.21,.49,ground.moisture))*smooth(1.,20.,ground.height);
            atmosphere=.12+.69*std::max({clear,ground.dune,smooth(69.,212.,ground.height)});
        }
        p.set("basinAir",atmosphere);
    }
    if (p.id==scene.id || p.id==sky.id) {
        p.set("highBasin",basinSurface.count!=0 ? 1 : 0);
        if (basinSurface.count) {
            p.set("basinOrigin",chart.toLocal(basinAxes.y*(planet.radius+basin::datum)));
            p.set("eastB",chart.axes.local(basinAxes.x));
            p.set("upB",chart.axes.local(basinAxes.y));
            p.set("southB",chart.axes.local(basinAxes.z*-1.));
        } else if (planet.basin) {
            auto axes=northFrame(unit(chart.origin));
            p.set("eastB",chart.axes.local(axes.x));
            p.set("upB",chart.axes.local(axes.y));
            p.set("southB",chart.axes.local(axes.z*-1.));
        }
        if(p.id==scene.id) {
            p.set("worldOrigin",chart.origin);
            // Keep fractional metres before converting to GPU floats. The
            // grain volume repeats every 256 samples (1000 m per unit).
            p.set("strataOrigin",planet.largeWorld() ?
                  Vec{remainder(chart.origin.x,256000.),remainder(chart.origin.y,256000.),
                      remainder(chart.origin.z,256000.)} : chart.origin);
            p.set("worldX",chart.axes.x);
            p.set("worldY",chart.axes.y);
            p.set("worldZ",chart.axes.z);
            p.set("groundOrigin",Vec{fmod(chart.origin.x,256.),fmod(chart.origin.y,256.),fmod(chart.origin.z,256.)});
        }
    }
    if (p.id==finish.id || p.id==particles.id) {
        const ocean::Sea sea(planet,clock);
        const Vec origin=chart.axes.y*planet.radius;
        p.set("windA",sea.a.local(chart.axes,origin));
        p.set("windB",sea.b.local(chart.axes,origin));
        p.set("windC",sea.c.local(chart.axes,origin));
        p.set("windY",Vec{dot(chart.axes.y,sea.a.k),dot(chart.axes.y,sea.b.k),dot(chart.axes.y,sea.c.k)});
        p.set("seaEnergy",sea.energy);
        p.set("riverMap",4);
        p.set("riverRegion",riverRegion);
    }
}
// Cache the same weather seen by travellers ahead of the camera. The two
// forecast times share one bilinear texture lookup. No sampling the planet
// per pixel or per frame, and both headset eyes see the same storm.
void Renderer::projectForecast(const View& v) {
    texture(1,forecastMap);
    sky.set("forecastMap",1);
    if (planet.weather!=0 && v.fronts.empty()) {
        forecastTime=-1.;
        dustNearby=planet.weather==5;
        sky.set("forecastMix",-1.);
        return;
    }
    const double radius=forecastRadius(planet);
    // Keep the new dry or wet edge at full weight from its start time.
    double created=0.;
    for(const auto& f:v.fronts)
        if(f.started<=clock) created=std::max(created,f.started);
    const double start=created+floor((clock-created)/forecastInterval)*forecastInterval;
    if (forecastTime!=start || forecastMode!=planet.weather ||
        !std::equal(v.fronts.begin(),v.fronts.end(),forecastCells.begin(),forecastCells.end(),
            [](const Forecast& a,const Forecast& b){
                return a.started==b.started && a.kind==b.kind && (a.center-b.center).length2()<1.e-18;
            })) {
        std::array<uint8_t,forecastSize*forecastSize*4> cells{};
        auto pixel=cells.begin();
        dustNearby=weather.z>.01;
        for(int j=0;j<forecastSize;++j) for(int i=0;i<forecastSize;++i) {
            Vec cell{double(i-forecastSize/2),0.,double(j-forecastSize/2)};
            auto n=unit(chart.toWorld(cell*(radius*forecastSpacing)));
            DustSource source;
            for(double t:{start,start+forecastInterval}) {
                auto skyHere=weatherAt(planet,v.fronts,n,t,source);
                dustNearby|=skyHere.z>.01;
                *pixel++=uint8_t(255.*skyHere.x+.5);
                *pixel++=uint8_t(255.*cloudCover(planet,v.fronts,n,t)+.5);
            }
        }
        glTexSubImage2D(GL_TEXTURE_2D,0,0,0,forecastSize,forecastSize,GL_RGBA,GL_UNSIGNED_BYTE,cells.data());
        if(dustNearby) {
            // Only survey ground under an active front. Cache the land
            // mask between forecast updates until the chart or land changes.
            dustSources.resize(dustSize*dustSize);
            std::array<uint8_t,dustSize*dustSize*4> sand{};
            dustNearby=false;
            for(int j=0;j<dustSize;++j) for(int i=0;i<dustSize;++i) {
                Vec cell{double(i-dustSize/2),0.,double(j-dustSize/2)};
                if(cell.length2()>double(dustSize/2)*(dustSize/2)) continue;
                auto n=unit(chart.toWorld(cell*dustSpacing));
                auto& source=dustSources[j*dustSize+i];
                auto mass=sand.begin()+4*(j*dustSize+i);
                for(double t:{start,start+forecastInterval}) {
                    const double dust=weatherAt(planet,v.fronts,n,t,source).z;
                    // Premultiply height so clear cells cannot pull a
                    // partially occupied wall down through the ground.
                    *mass++=uint8_t(255.*dust+.5);
                    *mass++=uint8_t(dust*std::clamp(source.height,0.,255.)+.5);
                    dustNearby|=dust>.01;
                }
            }
            texture(7,dustMap);
            glTexSubImage2D(GL_TEXTURE_2D,0,0,0,dustSize,dustSize,GL_RGBA,GL_UNSIGNED_BYTE,sand.data());
        }
        forecastCells=v.fronts;
        forecastMode=planet.weather;
        forecastTime=start;
    }
    // Forecast cells lie on the surface. Project the eye back to the
    // ground before entering the tangent chart, even when far above it.
    Vec origin=chart.toLocal(unit(v.eye())*planet.radius)/radius;
    sky.set("forecastGrid",Vec{origin.x,origin.z,1./(forecastSpacing*forecastSize)});
    sky.set("forecastMix",(clock-start)/forecastInterval);
}
void Renderer::project(const Program& p, const View& v, double aspect) {
    p.set("cameraFar",planet.cameraFar());
    Vec eye=v.eye();
    Frame frame=v.body.axes;
    // In stereo the tracked hands and both eyes share the predicted,
    // unbanked rig and seat offset. A second suspension transform here
    // would move the visible controls away from their hit tests.
    if (v.cockpit && !lensEye) {
        auto it=drivers.find(v.self.seatId);
        if (it!=drivers.end() && it->second.suspension.chassis.id) {
            const auto& car=it->second.suspension.chassis;
            frame={car.axes.x*-1.,car.axes.y,car.axes.z*-1.};
            eye=driverEye(car,v.self.vehicleSeat);
        }
    }
    double slope=viewScale*v.lens;
    if (lensEye) {
        projected=onPlanet(*lensEye,eye,rigAxes(frame,v.stereo->turn));
        slope=(lensEye->top-lensEye->bottom)*.5;
        aspect=(lensEye->right-lensEye->left)*.5/slope;
    } else {
        const Vec front=frame.forward(v.yaw,v.pitch);
        const Vec right=frame.world({cos(v.yaw),0,sin(v.yaw)});
        projected={eye,{right,cross(right,front),front*-1.}};
        if(v.viewAxes) projected.axes=*v.viewAxes;
    }
    const Vec front=chart.axes.local(projected.axes.z*-1.);
    const Vec right=chart.axes.local(projected.axes.x);
    p.set("principal",lensEye ? lensEye->projection() : Vec{});
    p.set("front", front);
    p.set("rightDir", right);
    p.set("upDir", cross(right, front));
    p.set("eye", chart.toLocal(projected.offset));
    p.set("scale", slope);
    p.set("aspect", aspect);
    if (p.id!=occlusion.id) lighting(p);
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
// Build an equirectangular albedo + elevation atlas from the same height
// sampler used for walking. No server requests, plant generation or disk
// cache while travelling through space. Pole rows run from south to north.
// Keep the central view resolved through the terrain handoff on both
// compact moons and large planets. The same span drives sampling and UVs.
static double regionSpan(const Planet& p) {
    return std::clamp(1.8*orbitBand(p).end/p.radius,.0625,.16);
}
static constexpr int regionPixels=512;
static std::vector<uint8_t> sampleGlobe(const Planet& p,int w,const std::atomic_bool& stop,
                                        const std::optional<Frame>& local) {
    const int h=local ? w : w/2;
    const double span=regionSpan(p);
    constexpr double pi=3.141592653589793;
    std::vector<uint8_t> pixels(w*h*4);
    std::vector<Vec> columns(w);
    for (int x=0;x<w;++x) {
        const double lon=((x+.5)/w-.5)*(2.*pi);
        columns[x]={cos(lon),0.,sin(lon)};
    }
    auto channel=[](double v){return uint8_t(std::clamp(v,0.,255.));};
    const int count=std::clamp(int(std::thread::hardware_concurrency()/4),1,3);
    auto stripe=[&](int first) {
        for (int y=first;y<h && !stop.load(std::memory_order_relaxed);y+=count) {
            const double lat=((y+.5)/h-.5)*pi;
            const double scale=cos(lat);
            const Vec north{0.,sin(lat),0.};
            for (int x=0;x<w;++x) {
                Vec n=columns[x]*scale+north;
                if (local) {
                    double u=((x+.5)/w-.5)*span, v=((y+.5)/h-.5)*span;
                    n=local->world({u,sqrt(1.-u*u-v*v),v});
                }
                const Sample s=sample(p,n);
                const double elevation=s.height;
                auto* texel=&pixels[(y*w+x)*4];
                Vec paint;
                if (elevation<=0.) {
                    paint=Vec{14,46,96}+Vec{23,92,63}*(1.-smooth(0.,49.,-elevation));
                    texel[3]=0;
                } else {
                    if (p.lunar) paint=groundCover::lunarTint(s);
                    else if (s.latitude>=0.) {
                        const auto land=groundCover::surfaceAt<true>(s);
                        paint=land.color*.82;
                        paint=paint+(Vec{217,229,245}-paint)*land.snow;
                    } else {
                        paint=Vec{190,146,99}+Vec{-140,-47,-37}*smooth(.25,.7,s.moisture);
                        paint=paint+(Vec{217,229,245}-paint)*groundCover::snow(s);
                    }
                    texel[3]=channel(32.+223.*sqrt(std::clamp(elevation/(p.largeWorld()?9200.:395.),0.,1.)));
                }
                texel[0]=channel(paint.x);
                texel[1]=channel(paint.y);
                texel[2]=channel(paint.z);
            }
        }
    };
    std::array<std::future<void>,2> jobs;
    for (int i=1;i<count;++i) jobs[i-1]=std::async(std::launch::async,stripe,i);
    stripe(0);
    for (auto& j:jobs) if(j.valid()) j.get();
    if (local && !stop.load()) {
        // A regional pixel can cover hundreds of metres of mixed shoreline.
        // Filter fractional coverage before shading so isolated samples of
        // surf or dry sand don't turn into a field of freestanding islands.
        const auto source=pixels;
        constexpr int weight[]={1,4,7,9,7,4,1};
        for(int y=3;y<h-3;++y) for(int x=3;x<w-3;++x) {
            const auto* at=source.data()+(y*w+x)*4;
            if(at[3]>68) continue;
            int wet=0,dry=0,land[4]{},sea[4]{};
            for(int j=-3;j<=3;++j) for(int i=-3;i<=3;++i) {
                auto sample=at+(j*w+i)*4;
                int k=weight[i+3]*weight[j+3];
                (sample[3] ? dry : wet)+=k;
                auto* total=sample[3]?land:sea;
                for(int m=0;m<4;++m) total[m]+=k*sample[m];
            }
            if(!wet || !dry) continue;
            auto* out=pixels.data()+(y*w+x)*4;
            double coverage=smooth(.38,.63,double(dry)/(dry+wet));
            for(int m=0;m<4;++m)
                out[m]=channel(mix(double(sea[m])/wet,double(land[m])/dry,coverage));
        }
    }
    return pixels;
}

void Renderer::prepareGlobe(Vec eye) {
    // Reuse the destination's exact sky texture during a survey handoff.
    // This also avoids exposing an empty sky while high detail is pending.
    if (!globeWidth && (atlasWidth || eye.length()-planet.radius>orbitBand(planet).start)) {
        const int mapWidth=atlasWidth ? atlasWidth : 128;
        const auto offset=size_t(planet.bodyIndex)*mapWidth*mapWidth*2;
        std::vector<uint8_t> fallback;
        if (!atlasWidth) fallback=sampleGlobe(planet,mapWidth,std::atomic_bool(false),{});
        if (!orbitMap) glGenTextures(1,&orbitMap);
        texture(0,orbitMap);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,mapWidth,mapWidth/2,0,GL_RGBA,GL_UNSIGNED_BYTE,
                     atlasWidth ? solarPixels.data()+offset : fallback.data());
        GenerateMipmap(GL_TEXTURE_2D);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,clampEdge);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_REPEAT);
        globeWidth=mapWidth;
    }
    tileBlend=std::min(1.,tileBlend+frameSeconds*2.5);
    constexpr int detail=2048;
    if (globeJob.valid()) {
        if (globeJob.wait_for(std::chrono::seconds(0))!=std::future_status::ready) return;
        auto pixels=globeJob.get();
        if (!stopGlobe->load()) {
            if (surveying) {
                std::swap(region[0],region[1]);
                region[0].axes=*surveying;
                region[0].ready=true;
                tileBlend=0.;
            } else globeWidth=int(sqrt(double(pixels.size()/2)));
            auto& id=surveying ? region[0].texture : orbitMap;
            if (!id) glGenTextures(1,&id);
            texture(0,id);
            const int w=surveying ? regionPixels : globeWidth;
            glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,w,surveying ? w : w/2,0,GL_RGBA,
                         GL_UNSIGNED_BYTE,pixels.data());
            GenerateMipmap(GL_TEXTURE_2D);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,clampEdge);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,surveying ? clampEdge : GL_REPEAT);
        }
        surveying.reset();
    }
    int resolution=globeWidth ? detail : 384;
    // The small local tile can be ready long before the full globe.
    // Prioritize one when approaching, then let the atlas catch up before
    // scheduling the next tile. Keep two overlapping tiles for panning.
    const double span=regionSpan(planet);
    const bool close=planet.radius>=18000. && eye.length()<planet.radius*(1.+std::max(.12,span));
    const bool moved=!region[0].ready ||
        (tileBlend>=1. && (region[0].axes.y-unit(eye)).length()>=span*.22);
    if (close && moved && globeWidth>=384 && (!region[0].ready || globeWidth>=detail)) {
        surveying=northFrame(unit(eye));
        resolution=regionPixels;
    } else if (globeWidth>=detail) return;
    stopGlobe=std::make_shared<std::atomic_bool>(false);
    globeJob=std::async(std::launch::async,[p=planet,resolution,stop=stopGlobe,local=surveying]{
        return sampleGlobe(p,resolution,*stop,local);
    });
}

// Bake each system on a background worker. A 1 px neutral placeholder
// makes the orbital shader fall back to seeded colours until the job finishes.
void Renderer::prepareSolar() {
    if (atlasWidth==1024) return;
    if (solarJob.valid()) {
        if(solarJob.wait_for(std::chrono::seconds(0))!=std::future_status::ready) return;
        auto data=solarJob.get();
        if(!stopAtlas->load() && !data.empty()) {
            texture(0,solarAtlas);
            solarPixels=std::move(data);
            atlasWidth=int(std::sqrt(double(solarPixels.size()/14)));
            glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,atlasWidth,7*atlasWidth/2,0,GL_RGBA,GL_UNSIGNED_BYTE,solarPixels.data());
            glTexParameteri(GL_TEXTURE_2D,0x813D,5); // GL_TEXTURE_MAX_LEVEL
            GenerateMipmap(GL_TEXTURE_2D);
            if(atlasWidth==1024) return;
        }
    }
    if(!solarAtlas) glGenTextures(1,&solarAtlas);
    texture(0,solarAtlas);
    unsigned blank=0;
    if (!atlasWidth) glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,1,1,0,GL_RGBA,GL_UNSIGNED_BYTE,&blank);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,clampEdge);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_REPEAT);
    stopAtlas=std::make_shared<std::atomic_bool>(false);
    solarJob=std::async(std::launch::async,[p=planet,stop=stopAtlas,width=atlasWidth ? 1024 : 128] {
        const auto system=systemSpec(p);
        const size_t stride=width*width*2;
        std::vector<uint8_t> data(7*stride);
        for(int row=0;row<system.count && !stop->load();++row) {
            if(system.bodies[row].kind==2) continue;
            auto target=bodyPlanet(p,row);
            auto pixels=sampleGlobe(target,width,*stop,{});
            std::copy(pixels.begin(),pixels.end(),data.begin()+stride*row);
        }
        return data;
    });
}
void Renderer::bindSolar(const Program& program,Vec origin,Frame frame) {
    const auto system=solarSystem(planet,clock);
    const auto spec=systemSpec(planet);
    auto direction=[&](Vec position) {return frame.local(position-origin);};
    program.set("orbitSun",direction(system.sun.center));
    program.set("celestialX",frame.local(system.celestial.x));
    program.set("celestialY",frame.local(system.celestial.y));
    program.set("celestialZ",frame.local(system.celestial.z));
    program.set("orbitSizes",Vec{system.sun.radius,system.moon.radius,system.giant.radius});
    program.set("solarCount",system.count+1);
    program.set("activeClimate",climateProfile(planet).clouds());
    program.set("solarPaired",int(planet.bodyIndex<=1));
    program.set("activeInfo",Vec{1.,double(planet.lunar),planet.seed/4294967296.});
    texture(5,solarAtlas);
    program.set("solarAtlas",5);
    double gasDepth=0.;
    for(int i=0;i<=system.count;++i) {
        const auto& body=system.other(i);
        const auto& b=spec.bodies[body.index];
        auto vector=[&](std::string key,Vec xyz) {
            program.set((key+"["+char('0'+i)+"]").c_str(),xyz);
        };
        program.set(("solarRow["+std::to_string(i)+"]").c_str(),body.index);
        vector("solarCenter",direction(body.center));
        vector("solarInfo",{body.radius,double(b.kind),b.seed/4294967296.});
        vector("solarTint",b.tint);
        vector("solarClimate",climateProfile(b.seed,b.biomes,b.kind==1).clouds());
        vector("solarX",frame.local(body.axes.x));
        vector("solarY",frame.local(body.axes.y));
        vector("solarZ",frame.local(body.axes.z));
        if(b.kind==2) gasDepth=gasCloudDepth((body.center-origin).length()/body.radius);
    }
    program.set("gasDepth",gasDepth);
}
void Renderer::drawOrbit(const View& v,double aspect,double blend) {
    orbit.use();
    const auto band=orbitBand(planet);
    orbit.set("flightBand",Vec{band.start/planet.radius,band.end/planet.radius,blend});
    const Vec origin=projected.offset/planet.radius;
    // Subtract the camera before converting to shader floats. In particular
    // don't reconstruct a small moon from two large absolute coordinates.
    orbit.set("orbitHome",origin*-1.);
    bindSolar(orbit,origin,{});
    orbit.set("phase",clock);
    orbit.set("orbitBlend",blend);
    // Keep the cloud column tied to the rain front through the ascent
    // even after the near-camera precipitation particles have faded.
    Vec column{};
    if (blend<1. && !planet.lunar) column=weatherAt(planet,v.fronts,projected.offset,clock);
    orbit.set("flightWeather",column);
    const double cover=blend<1. && !planet.lunar ? cloudCover(planet,v.fronts,projected.offset,clock) : 0.;
    orbit.set("flightCover",cover);
    orbit.set("orbitReach",(planet.largeWorld()?98000.:4096.)/planet.radius);
    texture(2,skyAir);
    orbit.set("orbitSkyAir",2);
    // Only the mixed pass has a current landscape depth buffer.
    texture(6,blend<1. ? screen[1] : 0);
    orbit.set("surfaceDepth",6);
    orbit.set("cameraFar",planet.cameraFar());
    orbit.set("inverseRadius",1./planet.radius);
    orbit.set("terrainFallback",terrainFallback);
    // An airless world's mean surface sits well above the nominal
    // radius. Match that limb while close, then converge on the same
    // reference sphere as the system atlas before switching frames.
    const double relief=planet.lunar ? lunarRelief(planet)*.57/planet.radius : 0.;
    const double altitude=origin.length()-1.;
    orbit.set("surfaceRadius",1.+std::min(relief,.95*std::max(0.,altitude))*(1.-smooth(.7,2.,altitude)));
    orbit.set("reliefScale",(planet.largeWorld()?9200.:395.)/planet.radius);
    orbit.set("front",projected.axes.z*-1.);
    orbit.set("rightDir",projected.axes.x);
    orbit.set("upDir",projected.axes.y);
    orbit.set("principal",lensEye ? lensEye->projection() : Vec{});
    orbit.set("scale",lensEye ? (lensEye->top-lensEye->bottom)*.5 : viewScale*v.lens);
    orbit.set("aspect",lensEye ? (lensEye->right-lensEye->left)/(lensEye->top-lensEye->bottom) : aspect);
    for (int i=0;i<2;++i) {
        const auto& tile=region[i];
        texture(i+3,tile.ready ? tile.texture : orbitMap);
        orbit.set(i?"oldRegion":"newRegion",i+3);
        orbit.set(i?"oldNorth":"newNorth",tile.ready ? tile.axes.y : Vec{});
        orbit.set(i?"oldEast":"newEast",tile.axes.x/regionSpan(planet));
    }
    orbit.set("regionMix",smooth(0.,1.,tileBlend));
    texture(1,noiseMap);
    texture(0,orbitMap);
    orbit.set("grain",1);
    orbit.set("orbitMap",0);
    glDisable(GL_DEPTH_TEST);
    if (blend<1.) {
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    } else glDisable(GL_BLEND);
    BindVertexArray(emptyVAO);
    glDrawArrays(GL_TRIANGLES,0,3);
}

void Renderer::draw(const View& v, const Blocks& blocks, int w, int h, const UiState& state,
                    const fs::path* scenePhoto) {
    const double dt = v.seconds-clock;
    if (dt > 0 && dt < .25) frameSeconds = mix(frameSeconds,dt,.15);
    clock = v.seconds;
    const double aspect = double(w) / h;
    stats.drawn = stats.deferred = 0;
    const auto band=orbitBand(planet);
    const double altitude=v.eye().length()-planet.radius;
    const bool globe=planet.ocean && !v.studio && (v.skew || altitude>band.start*.65);
    if (wasSkew && !v.skew) {
        // Y can span a hemisphere in one frame. Do not draw a partial
        // remote upload or apply its floating origin to the player.
        const double radius=std::min(planet.radius*.075,300.);
        auto remote=[&](Vec point){
            return (unit(point)-unit(v.body.foot)).length()*planet.radius>radius;
        };
        if (remote(chart.toWorld(lastCenter)) || ((incoming || job.valid()) && remote(landscapeFocus)))
            reset(planet,v.body,blocks);
    }
    wasSkew=v.skew;
    if(!v.studio) prepareSolar();
    if (globe) prepareGlobe(v.eye());
    double space=globe && globeWidth ? smooth(band.start,band.end,altitude) : 0.;
    // Keep parked traffic in the ordinary static batches. Only a change of
    // occupants migrates geometry between those batches and the dynamic pass.
    bool migrated=false;
    for (auto i=drivers.begin(); i!=drivers.end();) {
        auto seated=[&](const Visitor& who){return who.driving && who.seatId==i->first;};
        if (clock<i->second.coastUntil || v.carDoors.count(i->first) || v.vehicleLights.count(i->first) || seated(v.self) ||
            std::any_of(v.visitors.begin(),v.visitors.end(),seated))
            ++i;
        else { i=drivers.erase(i); migrated=true; }
    }
    auto registerDriver=[&](const Visitor& who) {
        if (who.driving && who.seatId && drivers.try_emplace(who.seatId).second) migrated=true;
    };
    for (const auto& door:v.carDoors)
        if (drivers.try_emplace(door.first).second) migrated=true;
    // Light updates can precede the next passenger snapshot, or arrive
    // with player rendering disabled. Resolve them by vehicle ID.
    for (const auto& value : v.vehicleLights)
        if (drivers.try_emplace(value.first).second) migrated=true;
    registerDriver(v.self);
    for (const auto& rider : v.visitors) registerDriver(rider);
    if (migrated) changed(blocks);
    if (activePending) activePending = !service(batches,chart,v,aspect,false);
    double hour = hourAt(planet, clock);
    if (job.valid() && job.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        incoming = job.get();
        stageDirty = true;
        uploaded = cardBytes = 0;
    }
    // Keep drawing the old ring during transfer. Only the render thread
    // owns the GL context, and only a complete ring can replace it.
    constexpr size_t uploadBudget = 4 * 1024 * 1024;
    const bool objectsReady = incoming && stageObjects(blocks,v,aspect);
    if (incoming) handover=-1.; // the old buffer is about to be reused
    const auto previousUpload=uploaded;
    if (incoming && terrain[1-active].stream(incoming->terrain, uploaded, uploadBudget) &&
        sprays[1-active].stream(incoming->cards,cardBytes,uploadBudget-(uploaded-previousUpload)) && objectsReady) {
        active = 1-active;
        accept(std::move(*incoming), blocks);
        // Drop the vectors in the worker body. Merely capturing them would
        // leave the memory owned by the future until the next replacement.
        retired = std::async(std::launch::async, [mesh=std::move(incoming->terrain)]() mutable {
            mesh = {};
        });
        incoming.reset();
    }
    // Anchor the streaming chart to the sub-camera surface in Skew.
    // A vertical ascent should not repeatedly rebuild identical ground.
    const Vec focusPoint=v.skew ? unit(v.eye())*planet.radius : v.body.foot;
    const Vec focusLocal = chart.toLocal(focusPoint);
    if (altitude<band.end*3. && state.page!=Page::Connecting && !job.valid() && !incoming &&
        (refreshLandscape || (focusLocal - lastCenter).length() > 9.)) {
        movingRing=!refreshLandscape && (focusLocal-lastCenter).length()<32.;
        landscapeFocus = focusPoint;
        refreshLandscape = false;
        if (refreshCards) {
            stagedCards=plants::packAtlas(planet.foliageRules,true);
            refreshCards=false;
        }
        rebasing = focusLocal.length() > std::min(850., planet.radius * .072);
        movingRing=movingRing && !rebasing;
        Chart next = rebasing ? Chart{v.body.axes, focusPoint} : chart;
        // Ordinary movement reuses the large stationary mesh. If the
        // floating origin or a brush changes, prepare a matching snapshot
        // off the render thread and swap both surfaces on the same frame.
        bool detail=basinMeshActive(planet,next) && (rebasing || !sameElevation(basinEdits,planet.terrain));
        pendingVegetation=vegetation;
        pendingVegetation.cabins=cabinFootprints(blocks,landscapeFocus);
        job = std::async(std::launch::async,
            [p=planet, next, focus=rebasing ? Vec{} : focusLocal, removals=cleared,detail,settings=pendingVegetation,cache=stream] {
                auto result=buildLandscape(p, next, focus, *removals,settings,cache.get());
                if(detail) {
                    result.basinDetail=basinMesh(p,next);
                    result.basinEdits=p.terrain;
                }
                return result;
            });
    }
    // A rapid crossing can outrun the local mesh, even below the cloud
    // deck. Fill only the missing ground from the globe while retaining
    // the camera's own sky and weather, then blend in the arriving chart.
    if (v.skew && globeWidth && altitude>0.) {
        const double gap=(unit(chart.toWorld(lastCenter))-unit(v.eye())).length()*planet.radius;
        const double reach=std::min(planet.radius*.33,planet.cameraFar()*.45);
        terrainFallback=std::max(smooth(.56*reach,reach,gap),terrainFallback-6.*frameSeconds);
    } else terrainFallback=0.;
    if (v.skew && space>=1. && !v.stereo) {
        const Vec front=v.body.axes.forward(v.yaw,v.pitch);
        const Vec right=v.body.axes.world({cos(v.yaw),0,sin(v.yaw)});
        projected={v.eye(),{right,cross(right,front),front*-1.}};
        if(v.viewAxes) projected.axes=*v.viewAxes;
        BindFramebuffer(framebuffer,0);
        glViewport(0,0,w,h);
        drawOrbit(v,aspect,1.);
        if (scenePhoto) ui.screenshot(w,h,*scenePhoto);
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE,GL_ONE_MINUS_SRC_ALPHA);
        ActiveTexture(texture0);
        ui.draw(w,h,state,blocks);
        overlay.use();
        overlay.set("atlas",0);
        overlay.set("stereo",0);
        overlay.set("pointerState",Vec{-2,0,0});
        BindVertexArray(emptyVAO);
        glDrawArrays(GL_TRIANGLES,0,3);
        glDisable(GL_BLEND);
        return;
    }
    // Boat poses are replicated separately from the static build catalogue.
    // A moving hull never invalidates a neighbouring house or an entire dock.
    const Vec solar=unit(solarSystem(planet,clock).sun.center);
    std::vector<Instance> afloat;
    for (const auto& item : blocks) {
        if (!canoe(item.finish/2) && !(automobile(item.finish/2) && inMotion(item.id))) continue;
        const auto& boat = editing.id == item.id ? editing : item;
        bool distant=(boat.center-v.eye()).length2() >= 180.*180.;
        auto setting=v.vehicleLights.find(boat.id);
        if (distant && setting==v.vehicleLights.end()) continue;
        Instance instance{boat,distant};
        instance.cockpit=v.cockpit && boat.id==v.self.seatId;
        if (automobile(boat.finish/2))
            instance.headlights=setting!=v.vehicleLights.end() ? setting->second :
                automaticHeadlights(dot(solar,unit(boat.center)));
        afloat.push_back(instance);
    }
    // Derive tyre spray from the same rendered transforms for local and
    // remote drivers. Low-pass the impulses of sparse network snapshots.
    std::array<const Block*,8> sprayCars{};
    size_t sprayCount=0;
    if (planet.ocean) for (const auto& item : afloat) {
        const auto& car=item.block;
        if (!automobile(car.finish/2) || sprayCount==sprayCars.size() ||
            (car.center-v.eye()).length2()>40.*40.) continue;
        auto& speed=drivers.at(car.id).sprayVelocity;
        const double level=car.center.length()-planet.radius;
        if (dt<0. || dt>.25 || level< -1.5*car.size || level>3.*car.size) {
            speed={};
            continue;
        }
        auto prev=std::find_if(boatCache.begin(),boatCache.end(),
            [&](const auto& last) {return last.block.id==car.id;});
        if (prev==boatCache.end()) continue;
        const Vec delta=car.center-prev->block.center;
        if (dt>0.) {
            const double gain=1.-exp(-dt*13.);
            speed=delta.length2()>25. ? Vec{} : speed*(1.-gain)+delta*(gain/dt);
        }
        if (speed.length2()>.35) sprayCars[sprayCount++]=&item.block;
    }
    // A slipping tyre can turn forward even as the chassis slides backwards.
    // Only the driver has throttle input. Replicas still roll from actual travel.
    const auto& motion=v.body.carMotion;
    const double slip=v.throttle && !motion.airTicks && !motion.tipTicks && dt>0. && dt<.25
        ? wheelSlip(motion.pitch,motion.roll) : 0.;
    // Use actual steering input for the local driver. Curvature alone
    // cannot tell us where the front wheels point when stopped or sliding.
    const uint32_t driver=v.self.driving && !v.self.vehicleSeat ? v.self.seatId : 0;
    bool steeringChanged=false;
    if (auto it=drivers.find(driver); it!=drivers.end() && dt>0.) {
        double& lock=it->second.steer;
        const double desiredLock=frontLock(v.steeringInput,dot(v.body.velocity,v.body.axes.forward(0.)));
        if (desiredLock!=lock) {
            lock=mix(lock,desiredLock,1.-exp(-15.*dt));
            if (fabs(lock-desiredLock)<.001) lock=desiredLock;
            steeringChanged=true;
        }
    }
    // Keep boatCache on the authoritative wheel plane. Never feed the
    // sprung pose back into steering, distance measurement or prediction.
    bool springsChanged=false;
    unsigned nearbyProbes=0;
    for (const auto& item : afloat) {
        const auto& car=item.block;
        if (!automobile(car.finish/2)) continue;
        auto& ride=drivers.at(car.id).suspension;
        const bool local=car.id==v.self.seatId;
        const double range=(car.center-v.eye()).length2();
        if (!local && range>45.*45.) {
            springsChanged|=ride.chassis.id!=0;
            ride={};
            continue;
        }
        const auto before=std::find_if(boatCache.begin(),boatCache.end(),
            [&](const auto& i) { return i.block.id==car.id; });
        const bool probe=local || (range<24.*24. && nearbyProbes++<3);
        springsChanged|=ride.step(car,planet,blocks,before==boatCache.end()?nullptr:&before->block,
                                  car.id==driver?&v.body:nullptr,clock,dt,probe);
    }
    if (afloat != boatCache || lastDoors!=v.carDoors || slip>0. || steeringChanged || springsChanged) {
        lastDoors=v.carDoors;
        Mesh hulls, glass;
        for (const auto& i : afloat) {
            const auto& car=i.block;
            if (!automobile(car.finish/2)) { furniture.add(hulls,chart,car); continue; }
            auto& wheels=drivers.at(car.id);
            for (const auto& prev : boatCache) if (prev.block.id==car.id) {
                Vec delta=car.center-prev.block.center;
                double travel=dot(delta,car.axes.z);
                if (fabs(travel)<5.) {
                    double spin=travel;
                    if (slip>0. && car.id==v.self.seatId && !flooded(planet,car)) {
                        const double tread=v.throttle*(v.throttle>0 ? 9. : 5.)*dt*car.size;
                        if (v.throttle*(tread-travel)>0.) spin=mix(travel,tread,slip);
                    }
                    wheels.distance+=spin;
                }
                if (car.id!=driver && fabs(travel)>.001) {
                    const double lock=rollingLock(prev.block.axes,car.axes,travel,car.halfExtents().z*1.28);
                    wheels.steer=mix(wheels.steer,lock,.45);
                }
                break;
            }
            const auto first=hulls.vertices.size();
            auto doors=v.carDoors.find(car.id);
            const auto& ride=wheels.suspension;
            furniture.add(hulls,chart,ride.chassis.id?ride.chassis:car,i.distant,wheels.distance,wheels.steer,
                          doors==v.carDoors.end() ? nullptr : &doors->second,-1.,
                          i.cockpit?v.body.velocity.length():-1.,ride.chassis.id?&ride.travel:nullptr);
            // Keep the instance's fractional paint seed. The two higher
            // ranges distinguish unlit and lit optics from parked lamps.
            for (size_t j=first;j<hulls.vertices.size();++j) {
                auto& part=hulls.vertices[j].material;
                if (part.y==58.f || part.y==59.f) part.z+=*i.headlights ? 4.f : 2.f;
            }
        }
        splitGlass(hulls,glass);
        windscreens.upload(glass);
        boats.upload(hulls);
        boatCache.swap(afloat);
    }
    // All atmospheric passes follow the detached eye. A high mountain
    // viewpoint should retain its local haze until we leave the ground.
    const Vec observer=unit(v.eye());
    const auto localClimate=planet.continents && planet.ocean ? sample(planet,observer) : Sample{};
    const double clearance=altitude-std::max(0.,localClimate.height);
    const double aerialView=v.skew ? smooth(.16*band.start,band.start,clearance) : 0.;
    double elevation = dot(solar,observer);
    double daylight = smooth(-.22,.07,elevation), noon = smooth(.13,.63,elevation);
    weather = planet.lunar ? Vec{} : weatherAt(planet,v.fronts,observer,clock);
    if (globe) weather=weather*(1.-smooth(.90*band.start,band.start+.24*(band.end-band.start),altitude));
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
    float alpineAir = planet.ocean ? float(smooth(.60,.81,fabs(observer.y))) : 0.f;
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
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    texture(3, foliageMap);
    // The distant map covers hundreds of metres per side. Reuse it until
    // the sun has moved about 0.04 to 0.10 degrees. Grazing rays and the
    // compressed vertical projection need the tighter end of that range.
    const auto& nearCascade=shadows[0];
    const auto& farCascade=shadows[1];
    const double tolerance=mix(.00068,.00174,smooth(.04,.52,fabs(sun.y)));
    const double drift=(sun-farCascade.axes[farCascade.current].z).length2();
    const bool resetMaps=dirty || clock<nearCascade.captured || clock<farCascade.captured;
    const bool updateClose=resetMaps || (planet.dayMinutes>0. && clock-nearCascade.captured>=interval);
    // Even an accelerated day should not redraw the larger atlas more
    // often than the contact map.
    const bool updateFar=resetMaps || (planet.dayMinutes>0. && clock-farCascade.captured>=interval &&
                                       drift>=tolerance*tolerance);
    if (updateClose || updateFar) {
        shadowFocus = lastCenter;
        depth.use();
        lighting(depth);
        depth.set("leaves", 3);
        for (int i = 0; i < 2; ++i) {
            if (!(i ? updateFar : updateClose)) continue;
            auto& cascade=shadows[i];
            const double elapsed=clock-cascade.captured;
            const bool reset=resetMaps || (elapsed>3.*interval && (!i || drift>9.*tolerance*tolerance));
            cascade.current=1-cascade.current;
            // Record the exact projection, including the alternate axis
            // under a vertical sun. Never blend across edits or a rebase.
            cascade.axes[cascade.current]={lightX,lightY,sun};
            cascade.captured=(i || reset) ? clock : std::max(cascade.captured+interval,clock-.3*interval);
            cascade.blend=reset ? 0. : i ? std::min(.32,.67*elapsed) : interval;
            auto& map = cascade.maps[cascade.current];
            BindFramebuffer(framebuffer, map.fbo);
            glViewport(0, 0, map.res, map.res);
            glClear(GL_DEPTH_BUFFER_BIT);
            // The far shadow covers the entire valley from the plain to
            // the divide. Keep the contact cascade anchored to the player.
            bool valley=i==1 && basinSurface.count;
            Vec focus=valley ? chart.toLocal(basinAxes.y*(planet.radius+basin::datum+96.)-basinAxes.z*1110.) : shadowFocus;
            cascade.focus=focus;
            // Reuse the far cascade across ordinary mountain ranges. The
            // vertical span contracts as the sun drops towards the horizon.
            bool broad=i==1 && planet.basin && !planet.regional;
            double span=i==0 ? 48. : valley ? 1320. : broad ? 1770. : 590.;
            depth.set("center",focus);
            depth.set("span",span);
            depth.set("valley",valley ? 1 : broad ? 3 : 0);
            drawLandscape({focus,sun,lightX,lightY,0,span});
            if (basinSurface.count) basinSurface.draw();
            drawObjects({focus,sun,lightX,lightY,0,span});
        }
        if (basinSurface.count && updateClose) {
            // A shallow third projection resolves the sun's grazing angle
            // on the dune faces without expanding the planet-wide maps.
            if (!sandShadow) {
                sandShadow=std::make_unique<gl::Shadow>();
                ActiveTexture(texture0);
                sandShadow->init(3072);
            }
            BindFramebuffer(framebuffer,sandShadow->fbo);
            glViewport(0,0,sandShadow->res,sandShadow->res);
            glClear(GL_DEPTH_BUFFER_BIT);
            Vec focus=chart.toLocal(basinAxes.y*(planet.radius+basin::datum+16.)-basinAxes.z*548.);
            depth.set("center",focus);
            depth.set("span",352.);
            depth.set("valley",2);
            basinSurface.draw();
            drawLandscape({focus,sun,lightX,lightY,0,352.});
            drawObjects({focus,sun,lightX,lightY,0,352.});
        }
        depth.set("center",shadowFocus);
        depth.set("valley",0);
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
        drawLandscape({shadowFocus,{},{1,0,0},{0,0,1},0,80.});
        if (basinSurface.count) basinSurface.draw();
        drawObjects({shadowFocus,{},{1,0,0},{0,0,1},0,80.});
        // Rain shelter uses a small orthographic depth map along the
        // direction of travel. Rebuild only with object or chart changes.
        BindFramebuffer(framebuffer, shelter.fbo);
        glViewport(0, 0, shelter.res, shelter.res);
        glClear(GL_DEPTH_BUFFER_BIT);
        depth.set("lightX", Vec{1, .117, 0});
        depth.set("lightY", Vec{0, .047, 1});
        depth.set("sun", Vec{0, 1, 0});
        depth.set("span", 40.);
        drawObjects({shadowFocus,{},{1,.117,0},{0,.047,1},0,40.});
        dirty = false;
    }
    const double eyeToPlayer=(v.eye()-v.self.foot).length2();
    const bool thirdPerson = !v.remoteCamera && !v.cockpit && (v.skew ? eyeToPlayer>4. && eyeToPlayer<220.*220. :
                                                        v.cameraOffset.length2()>0.);
    double mobileSpan=v.self.driving ? std::max(1.24,4.2*v.self.vehicleScale) :
        drivers.empty() ? 1.24*std::max(1.,v.self.vehicleScale) : 12.;
    const bool mobileShadow=thirdPerson || !drivers.empty();
    struct AnimalFootprint { Vec origin, axis; double d; };
    std::array<AnimalFootprint,6> pads{};
    int padCount=0;
    bool castWild=false;
    const bool wildlife = !planet.lunar && v.wildlife && !v.wildlife->animals.empty() && !v.studio;
    const show::Stage concert(blocks,v.eye());
    const bool drawPeople = v.self.ownEyes || !concert.bears.empty() || wildlife || mobileShadow || v.self.drawLight>0. || (planet.avatars && !v.visitors.empty());
    // Keep the local beam plus the two nearest lamps, independently of how
    // many users are connected. A distant player still has a glowing lens.
    HandLight hand{}, nearby[2]{};
    double distance[2]={38.*38.,38.*38.};
    struct Puff { BreathSource source; Vec phase; };
    std::array<Puff, 16> breath;
    size_t puffCount = 0;
    const double snowFraction = rain > .01 ? snowAt(planet,v.body.foot) : 0.;
    liquidRain = rain * (1.-snowFraction);
    if (drawPeople) {
        avatars.vertices.clear();
        avatars.indices.clear();
        auto drawTraveler = [&](const Visitor& who, bool distant=false) {
            BreathSource lips;
            auto wheel=drivers.find(who.seatId);
            Visitor seated;
            const Visitor* rider=&who;
            if (who.driving && wheel!=drivers.end() && wheel->second.suspension.chassis.id) {
                const auto& car=wheel->second.suspension.chassis;
                seated=who;
                seated.foot=car.center;
                seated.seat=car.axes.world(seatOffset(car,who.vehicleSeat));
                seated.seatUp=car.axes.y;
                seated.seatFront=car.axes.z;
                rider=&seated;
            }
            auto light=traveler(avatars,chart,*rider,distant,&lips,wheel!=drivers.end()?wheel->second.steer:0.);
            // Follow the chest's idle cycle, just after maximum inhalation.
            const double age=fmod(clock+who.id*.827,6.28318530718/1.59)-1.20;
            if (v.studio || planet.lunar || !planet.ocean || distant || who.enclosed || who.swim>.05 ||
                age<0. || age>1.35 || puffCount==breath.size()) return light;
            const Vec mouth=chart.toWorld(lips.mouth);
            const double range=(mouth-v.eye()).length2();
            if (range>=14.*14. || mouth.length()<planet.radius+.09) return light;
            const double snow=(&who==&v.self && rain>.01) ? snowFraction : snowAt(planet,who.foot);
            if (snow>.01)
                breath[puffCount++]={lips,{age,snow*(1.-smooth(49.,196.,range)),who.movement}};
            return light;
        };
        if (v.studio && v.studioGear) avatars=*v.studioGear;
        else if (v.self.ownEyes || (thirdPerson && !v.self.enclosed)) hand=drawTraveler(v.self);
        else if (v.cockpit && driver) {
            for (const auto& i:boatCache) if (i.block.id==driver) {
                const auto& wheels=drivers.at(driver);
                const auto& sprung=wheels.suspension.chassis;
                firstPersonDriver(avatars,chart,v.self,sprung.id?sprung:i.block,wheels.steer);
                break;
            }
        }
        else if (v.self.drawLight>0.) {
            Vec right=chart.axes.local(v.body.axes.world({cos(v.yaw),0,sin(v.yaw)}));
            hand=firstPersonLight(avatars,v.self,chart.toLocal(v.eye()),right,
                                  chart.axes.local(v.body.axes.forward(v.yaw,v.pitch)));
        }
        GLsizei localCount = GLsizei(avatars.indices.size());
        for (auto& peer : v.visitors) {
            if (peer.enclosed) continue;
            double d=(peer.foot-v.eye()).length2();
            auto light=drawTraveler(peer,d>22.*22.);
            if (light.power<=0. || d>=distance[1]) continue;
            int idx=d<distance[0] ? 0 : 1;
            if (!idx) { nearby[1]=nearby[0]; distance[1]=distance[0]; }
            nearby[idx]=light;
            distance[idx]=d;
        }
        const GLsizei wildFirst=GLsizei(avatars.indices.size());
        if (wildlife) {
            const auto camera=Clip::camera(v,chart,aspect);
            auto color=[](unsigned c){return Vec{double(c>>16),double(c>>8&255),double(c&255)}/255.;};
            for (const auto& [id,a]:v.wildlife->animals) {
                const auto& species=v.wildlife->models[a.type];
                double t=a.duration>0 ? std::clamp((v.seconds-a.start)/a.duration,0.,1.) : 1.;
                const bool fish=aquatic::fish(species.kind);
                Vec pos=fish ? aquatic::position(a.from,a.to,a.bend,t) : a.from+(a.to-a.from)*t;
                if (a.lift>0.) pos=pos+unit(pos)*(a.lift*4.*t*(1.-t));
                Vec foot=chart.toLocal(pos);
                Bounds box;
                box.include(foot,(!species.parts.empty() ? 4. : aquatic::landMammal(species.kind) ?
                                  3.26 : species.kind ? 2.5 : .55)*a.size);
                if (!camera.sees(box)) continue;
                Vec vertical=unit(pos);
                auto basis=northFrame(vertical);
                const double yaw=a.facing(v.seconds);
                Vec forward=chart.axes.local(basis.x*sin(yaw)+basis.z*cos(yaw));
                Vec up=chart.axes.local(vertical);
                if (a.startNormal.length2()>.5) {
                    up=chart.axes.local(unit(a.startNormal*(1.-t)+a.endNormal*t));
                    forward=unit(forward-up*dot(forward,up));
                }
                const double range2=(pos-v.eye()).length2();
                bool distant=range2>13.*13.;
                const double distance2=(pos-v.body.foot).length2();
                if (distance2<10.*10.) {
                    castWild=true;
                    mobileSpan=std::max(mobileSpan,distance2<16. ? 6. : 12.);
                }
                if (range2<11.*11. && (species.kind<7 || aquatic::landMammal(species.kind))) {
                    static constexpr double radius[]={.24,1.28,.86,.97,.59,.148,.78,
                        .401,1.34,1.46,.56,.743,1.08,.81,.434,.376,1.32};
                    static_assert(std::size(radius)==1+std::size(wildlifeArt::species));
                    const double span=radius[species.kind==0 ? 0 : wildlifeArt::indexOf(species.kind)+1]*a.size;
                    const int slot=padCount<6 ? padCount++ : int(std::max_element(pads.begin(),pads.end(),
                        [](const auto& a,const auto& b){return a.d<b.d;})-pads.begin());
                    if (pads[slot].d==0. || range2<pads[slot].d)
                        pads[slot]={foot,forward*span,range2};
                }
                double speed=(fish || t<1) && a.duration>0 ? (a.to-a.from).length()/a.duration : 0.;
                double idle=v.seconds+id*1.61;
                if (fish) {
                    Vec tangent=aquatic::tangent(a.from,a.to,a.bend,t);
                    if (tangent.length2()>1.e-8) {
                        forward=chart.axes.local(unit(tangent));
                        up=unit(up-forward*dot(up,forward));
                    }
                    drawFish(avatars,species.kind,foot,forward,up,color(a.coat),speed,idle,a.size,sqrt(range2));
                } else if (species.kind>=7 && species.kind<aquatic::first) {
                    double flight=a.lift>0. ? smooth(0.,.12,t)*(1.-smooth(.82,1.,t)) : 0.;
                    drawFauna(avatars,species.kind,foot,forward,up,color(a.coat),t,speed,idle,distant,a.size,flight,a.groundBird && (!a.lift || t>=1.));
                } else if (species.kind) {
                    drawMammal(avatars,species.kind,foot,forward,up,color(a.coat),t,speed,idle,distant,a.size,(pos-v.eye()).length()/a.size);
                } else if (species.parts.empty()) {
                    drawRabbit(avatars,foot,forward,up,color(a.coat),t,speed,idle,distant,a.size,
                               species.ears,species.tail,sqrt(range2)/a.size);
                } else {
                    auto right=cross(forward,up);
                    for (auto& part:species.parts) {
                        Vec c=part.center;
                        double lift=4.*t*(1.-t);
                        if (part.bone) c.y+=lift*.09;
                        if (part.bone>=2) c.z+=lift*(part.bone==2 ? .075 : -.075);
                        auto at=foot+(right*c.x+up*c.y+forward*c.z)*a.size;
                        drawCritterPart(avatars,at,right,up,forward,part.halfSize*a.size,
                                        color(part.color ? part.color : a.coat),distant);
                    }
                }
            }
        }
        concert.animate<Bounds>(avatars,chart,Clip::camera(v,chart,aspect),clock,dancePoses,castWild);
        people.upload(avatars);
        // The car moves even while the sun is paused. Reuse the local
        // character map to ground the wheels without refreshing the city.
        if ((mobileShadow || castWild) && sun.y > .01) {
            BindFramebuffer(framebuffer, travelerShadow.fbo);
            glViewport(0,0,travelerShadow.res,travelerShadow.res);
            glClear(GL_DEPTH_BUFFER_BIT);
            depth.use();
            lighting(depth);
            depth.set("center",center+Vec{0,.94,0});
            depth.set("span",mobileSpan);
            if (!drivers.empty()) boats.draw();
            if (castWild) {
                BindVertexArray(people.vao);
                glDrawElements(GL_TRIANGLES,GLsizei(avatars.indices.size())-wildFirst,GL_UNSIGNED_INT,
                               reinterpret_cast<void*>(size_t(wildFirst)*sizeof(uint32_t)));
            }
            if (thirdPerson && localCount) {
                BindVertexArray(people.vao);
                glDrawElements(GL_TRIANGLES,localCount,GL_UNSIGNED_INT,nullptr);
            }
        }
    }
    // Advance animation, mesh streaming, vehicle suspension and shadows just
    // once per display time. Reuse intermediate color/depth between the eyes.
    const int mirrorW=w,mirrorH=h;
    if (v.stereo) { w=v.stereo->width; h=v.stereo->height; }
    for (int side=0;side<(v.stereo ? 2 : 1);++side) {
    lensEye=v.stereo ? &v.stereo->eyes[side] : nullptr;
    BindFramebuffer(framebuffer, target);
    // Optional per-launch cap. Keep the edge pass and saved AA preference
    // while avoiding the 2.25x scene pixel cost on high-resolution displays.
    static const bool nativeResolution=GetEnvironmentVariableW(L"SKYBOX_NATIVE_RESOLUTION",nullptr,0)!=0;
    const bool supersample=state.aa==2 && !lensEye && !nativeResolution;
    int rw = supersample ? w * 3 / 2 : w, rh = supersample ? h * 3 / 2 : h;
    if (rw != width || rh != height)
        resize(rw, rh);
    glViewport(0, 0, rw, rh);
    // Orthographic shadows above always use the default OpenGL depth convention.
    cameraDepth(true);
    glClear(GL_DEPTH_BUFFER_BIT | GL_COLOR_BUFFER_BIT);
    sky.use();
    project(sky, v, aspect);
    const Vec optical= lensEye ? projected.offset : v.eye();
    const double seaRatio=std::min(1.,planet.radius/std::max(1.,optical.length()));
    sky.set("skyUp",chart.axes.local(unit(optical)));
    bindSolar(sky,optical/planet.radius,chart.axes);
    sky.set("flightBand",Vec{band.start/planet.radius,band.end/planet.radius,space});
    sky.set("horizonDip",planet.ocean ? std::sqrt(1.-seaRatio*seaRatio) : 0.);
    sky.set("planetDir",chart.axes.local(eveningPlanet(hour,clock)));
    auto meteor=meteorAt(planet,observer,clock);
    sky.set("meteorHead",chart.axes.local(meteor.head));
    sky.set("meteorTrail",chart.axes.local(meteor.trail));
    sky.set("meteorPower",meteor.energy);
    Vec airMass=observer*(planet.radius/4900.)+Vec{.0023*clock,.0003*clock,.00066*clock};
    sky.set("convection",smooth(-.46,.35,noise(airMass,planet.seed+774)));
    texture(0, noiseMap);
    projectForecast(v);
    sky.set("baseRain",weather.x);
    const double sandAir=localClimate.dune;
    const double humidAir=smooth(.39,.68,localClimate.heat)*smooth(.51,.78,localClimate.moisture);
    sky.set("sandAir",sandAir);
    sky.set("coverage",cloudCover(planet,v.fronts,observer,clock));
    sky.set("grain", 0);
    texture(4, cloudMap);
    sky.set("cloudMap", 4);
    // Sample the unobstructed sky for terrain and water. A small, unoccluded
    // view per eye shares the projection, sunlight, cloud field and clock.
    // No depth buffer, readback or full-resolution overdraw.
    if (planet.ocean && !v.studio && !planet.lunar) {
        constexpr int airW=256, airH=144;
        if (!skyAirTarget) {
            GenFramebuffers(1,&skyAirTarget);
            BindFramebuffer(framebuffer,skyAirTarget);
            glGenTextures(1,&skyAir);
            texture(8,skyAir);
            glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,airW,airH,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,clampEdge);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,clampEdge);
            FramebufferTexture2D(framebuffer,0x8CE0,GL_TEXTURE_2D,skyAir,0);
            if (CheckFramebufferStatus(framebuffer)!=0x8CD5)
                throw std::runtime_error("Unable to create sky lighting target");
        } else BindFramebuffer(framebuffer,skyAirTarget);
        glViewport(0,0,airW,airH);
        sky.set("diffuseOnly",1);
        BindVertexArray(emptyVAO);
        glDrawArrays(GL_TRIANGLES,0,3);
        sky.set("diffuseOnly",0);
        BindFramebuffer(framebuffer,target);
        glViewport(0,0,rw,rh);
    }
    glEnable(GL_DEPTH_TEST);
    occlusion.use();
    project(occlusion,v,aspect);
    plantDepth.use();
    project(plantDepth,v,aspect);
    plantDepth.set("leaves",3);
    plantDepth.set("localFoot",chart.toLocal(v.body.foot));
    plantDepth.set("thirdPerson",int(thirdPerson));
    scene.use();
    project(scene, v, aspect);
    texture(1, nearCascade.maps[nearCascade.current].depth);
    texture(2, farCascade.maps[farCascade.current].depth);
    texture(7, nearCascade.maps[nearCascade.previous()].depth);
    texture(8, farCascade.maps[farCascade.previous()].depth);
    scene.set("oldNearMap", 7);
    scene.set("oldFarMap", 8);
    const double shadowWeight=nearCascade.weight(clock);
    const double farWeight=farCascade.weight(clock);
    scene.set("shadowMix",shadowWeight);
    scene.set("farShadowMix",farWeight);
    scene.set("farCenter",farCascade.focus);
    for (int j = 0; j < 2; ++j) {
        const Frame& closeAxes=nearCascade.axes[j ? nearCascade.current : nearCascade.previous()];
        scene.set(j ? "currentSun" : "previousSun", closeAxes.z);
        scene.set(j ? "currentX" : "previousX", closeAxes.x);
        scene.set(j ? "currentY" : "previousY", closeAxes.y);
        const Frame& farAxes=farCascade.axes[j ? farCascade.current : farCascade.previous()];
        scene.set(j ? "farSun" : "oldFarSun", farAxes.z);
        scene.set(j ? "farX" : "oldFarX", farAxes.x);
        scene.set(j ? "farY" : "oldFarY", farAxes.y);
    }
    concert.bind(scene,chart,clock,v.studio);
    furniture.bind(scene, clock);
    for (int i = 0; i < 8; ++i)
        if (screenLights[i])
            scene.set(("lampRGB[" + std::to_string(i) + "]").c_str(),
                      furniture.lightAt(screenLights[i], clock));
    scene.set("grain", 0);
    scene.set("alpineAir",double(alpineAir));
    scene.set("broadShadows",planet.basin && !planet.regional ? 1 : 0);
    scene.set("sandAir",sandAir);
    scene.set("humidAir",humidAir);
    scene.set("snowFraction",snowFraction);
    scene.set("eyeHeight",optical.length()-planet.radius);
    scene.set("aerialView",aerialView);
    // Linearize longitude and northing in the current tangent chart. Use
    // doubles for the planet-scale offset, retaining mm detail on the GPU.
    Vec radial=unit(chart.origin);
    double len=std::max(.1,hypot(radial.x,radial.z));
    double lon=atan2(radial.z,radial.x);
    Vec east=chart.axes.local(unit(Vec{-radial.z,0,radial.x}));
    Vec north=chart.axes.local(Vec{0,1,0});
    double x0=planet.radius*(lon+.19*radial.y);
    scene.set("sandU",Vec{east.x/len+.19*north.x,east.z/len+.19*north.z,fmod(x0,256.)});
    scene.set("sandV",Vec{north.x,north.z,fmod(planet.radius*radial.y,256.)});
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
    scene.set("mobileSpan", mobileSpan);
    scene.set("mobileCars", int(!drivers.empty() || castWild));
    scene.set("padCount",padCount);
    for (int i=0;i<padCount;++i) {
        auto slot="["+std::to_string(i)+"]";
        scene.set(("padOrigin"+slot).c_str(),pads[i].origin);
        scene.set(("padAxis"+slot).c_str(),pads[i].axis);
    }
    // A small soft contact under each chassis keeps the parked cars
    // grounded in deep shade. Keep only the nearest footprints.
    std::vector<std::pair<double,const Block*>> footprints;
    for (const auto& car : blocks) if (automobile(car.finish/2)) {
        double d=(car.center-v.eye()).length2();
        if (d<22.*22.) footprints.emplace_back(d,&car);
    }
    int contacts=std::min(8,int(footprints.size()));
    std::partial_sort(footprints.begin(),footprints.begin()+contacts,footprints.end());
    scene.set("carCount",contacts);
    for (int i=0;i<contacts;++i) {
        const auto& car=*footprints[i].second;
        auto slot="["+std::to_string(i)+"]";
        Vec r=car.halfExtents();
        Vec centerPoint=chart.toLocal(car.center-car.axes.y*r.y);
        scene.set(("carBase"+slot).c_str(),centerPoint);
        scene.set(("carLong"+slot).c_str(),chart.axes.local(car.axes.z)/r.z);
        scene.set(("carSide"+slot).c_str(),chart.axes.local(car.axes.x)/r.x);
        scene.set(("carUp"+slot).c_str(),chart.axes.local(car.axes.y)/car.size);
        scene.set(("carFade"+slot).c_str(),1.-smooth(256.,484.,footprints[i].first));
    }
    // Illuminate the road from the same interpolated chassis pose used
    // to draw each driver. Limit the per-pixel cost for busy intersections.
    std::vector<std::pair<double,const Block*>> headlights;
    for (const auto& item : boatCache) if (item.headlights.value_or(false)) {
        const auto& sprung=drivers.at(item.block.id).suspension.chassis;
        const auto& car=sprung.id?sprung:item.block;
        double d=car.id==v.self.seatId ? 0. : (car.center-v.eye()).length2();
        double reach=20.+45.*car.size;
        if (d<reach*reach) headlights.emplace_back(d,&car);
    }
    const int pairs=std::min(4,int(headlights.size()));
    std::partial_sort(headlights.begin(),headlights.begin()+pairs,headlights.end());
    scene.set("headCount",pairs);
    for (int i=0;i<pairs;++i) {
        const auto& car=*headlights[i].second;
        const auto slot="["+std::to_string(i)+"]";
        const auto r=car.halfExtents();
        // Align the two projectors to the optics in each factory mesh.
        // Pass the uniform scale in the forward vector's length.
        const auto slotId=car.finish/2;
        const bool trail=openCar(slotId), suv=assets[slotId].color==0x20232B;
        const double lensHeight=trail ? .846 : suv ? .992 : .763;
        const Vec origin=car.center+car.axes.z*(r.z+.03*car.size)+car.axes.y*(lensHeight*car.size-r.y);
        scene.set(("headOrigin"+slot).c_str(),chart.toLocal(origin));
        const Vec rear=car.center-car.axes.z*(r.z+.015*car.size)+car.axes.y*(lensHeight*car.size-r.y);
        scene.set(("tailOrigin"+slot).c_str(),chart.toLocal(rear));
        scene.set(("headAxis"+slot).c_str(),chart.axes.local(car.axes.z)*car.size);
        scene.set(("headSide"+slot).c_str(),chart.axes.local(car.axes.x)*(trail ? .596 : .64));
    }
    if (!side) {
        for (const auto& item:boatCache)
            if (automobile(item.block.finish/2) && editing.id!=item.block.id)
                tracks.follow(item.block,planet,blocks,v.body.foot,clock);
        if (!v.studio && !state.flying && v.body.velocity.length2()<.001)
            tracks.walk(v.self,planet,blocks,v.body.foot,clock);
        for (const auto& peer : v.visitors)
            tracks.walk(peer,planet,blocks,v.body.foot,clock);
    }
    tracks.bind(scene,chart,v.body.foot,clock);
    texture(6,travelerShadow.depth);
    scene.set("travelerMap",6);
    texture(12,canopy.depth);
    scene.set("canopyMap",12);
    texture(5, groundMap);
    scene.set("groundMap", 5);
    // Unit 4 holds the sky's 2D cloud map and the terrain's 2D array.
    ActiveTexture(texture0+4);
    glBindTexture(0x8C1A,mossMap);
    scene.set("mossMap",4);
    texture(11,rockMap);
    scene.set("rockMap",11);
    ActiveTexture(texture0+14);
    if (!coatMaps) coatMaps=loadCoatMaps();
    glBindTexture(0x8C1A,coatMaps);
    scene.set("coatMaps",14);
    ActiveTexture(texture0+15);
    if (!fishMaps) fishMaps=loadCoatMaps(true);
    glBindTexture(0x8C1A,fishMaps);
    scene.set("fishMaps",15);
    scene.set("tileColor", planet.tile);
    scene.set("leaves", 3);
    scene.set("nearMap", 1);
    scene.set("farMap", 2);
    auto& b = v.hit.preview;
    scene.set("propAlpha", 0.);
    if (v.studio) {
        glClearColor(1,1,1,1);
        glClear(GL_COLOR_BUFFER_BIT);
    }
    // At a busy venue the crowd and deck cover much of the frame. Fill
    // depth from the foreground first so hidden terrain skips stage lighting.
    const bool crowdFirst=!v.studio && !concert.fixtures.empty() && !concert.bears.empty();
    // Use the pose actually projected, including cockpit suspension.
    // Expand to the wider tangent on each axis for asymmetric VR lenses.
    const Vec ahead=chart.axes.local(projected.axes.z*-1.);
    const Vec across=chart.axes.local(projected.axes.x);
    const double halfY=lensEye ? std::max(fabs(lensEye->top),fabs(lensEye->bottom)) : viewScale*v.lens;
    const double halfX=lensEye ? std::max(fabs(lensEye->left),fabs(lensEye->right)) : aspect*halfY;
    const Clip landscapeClip{chart.toLocal(projected.offset),ahead,across,cross(across,ahead),
                             halfX/halfY,0.,halfY/viewScale};
    const bool objectsFirst=crowdFirst || (!v.studio && batches.size()>=32);
    if (!v.studio && !objectsFirst) drawLandscape(landscapeClip);
    if (!v.studio && basinSurface.count) {
        // Reuse the prior sun map for one pass on 16-sampler hardware.
        // Moving shadows remain available when driving into the dunes.
        texture(8,sandShadow->depth);
        scene.set("shadowMix",1.);
        scene.set("farShadowMix",1.);
        scene.set("detailPass",1);
        basinSurface.draw();
        scene.set("detailPass",0);
        texture(8,farCascade.maps[farCascade.previous()].depth);
        scene.set("shadowMix",shadowWeight);
        scene.set("farShadowMix",farWeight);
    }
    if (crowdFirst) people.draw();
    drawObjects(Clip::camera(v,chart,aspect));
    if (objectsFirst) drawLandscape(landscapeClip);
    if (drawPeople && !crowdFirst) {
        if (v.studio && v.studioMask) {
            // Write solid black at exactly the shaded fragments, independent
            // of fabric color or highlights. Use the normal resolve pass.
            glEnable(GL_BLEND);
            glBlendFunc(GL_ZERO,GL_ZERO);
            people.draw();
            glDisable(GL_BLEND);
        } else people.draw();
    }
    if (!v.studio) {
        // Only uncovered pixels need cloud integration. Keep the background
        // at the depth clear value for fog, glass and the later resolve.
        sky.use();
        // Opaque terrain temporarily shared the paired planet's unit.
        texture(5,solarAtlas);
        texture(1,forecastMap);
        const double clearZ=reversedZ() ? 0. : 1.;
        glDepthMask(GL_FALSE);
        glDepthRange(clearZ,clearZ);
        glDepthFunc(GL_EQUAL);
        BindVertexArray(emptyVAO);
        glDrawArrays(GL_TRIANGLES,0,3);
        glDepthRange(0.,1.);
        glDepthFunc(reversedZ() ? GL_GREATER : GL_LESS);
        glDepthMask(GL_TRUE);
        texture(1,nearCascade.maps[nearCascade.current].depth);
        texture(5,groundMap);
        scene.use();
    }
    glEnable(GL_BLEND);
    const auto clip = Clip::camera(v,chart,aspect);
    std::vector<std::pair<double,const Batch*>> panes;
    for (const auto& entry : batches) {
        const auto& batch = entry.second;
        if (batch.glass.count && clip.sees(batch.bounds))
            panes.emplace_back(batch.bounds.distance2(clip.origin),&batch);
    }
    if (!panes.empty() || windscreens.count) {
        std::sort(panes.begin(),panes.end(),[](auto a,auto other){return a.first>other.first;});
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_FALSE);
        for (const auto& pane : panes) pane.second->glass.draw();
        windscreens.draw();
        glDepthMask(GL_TRUE);
    }
    if (v.fade > .002 && v.hit.valid && b.center.length2()>1.) {
        // Only the local view owns this mesh. Use the real material, paint
        // and animated screen, even before the server receives a placement.
        Mesh m;
        int type = b.finish/2;
        if (type >= tv && (!building(type) || structural(type))) {
            furniture.add(m, chart, b);
            if (tower(type) && hasDoor(b)) towerEntrance(m,chart,b,doorOpen(b) ? doorArc : 0.);
            buildingPanes(m,0,chart,b,true);
            if (display(type)) furniture.bind(scene,clock,type);
        } else if (type == 3) addLight(m,chart,b);
        else if (type == 4 && !model.empty()) addImported(m,chart,b,model,modelNormals);
        else addBlock(m,chart,b);
        if (b.paint && !automobile(b.finish/2))
            for (auto& vertex : m.vertices) vertex.paint = paints[b.paint];
        preview.upload(m);
        // A depth prepass prevents back faces and internal parts from
        // stacking opacity on a translucent preview.
        glColorMask(GL_FALSE,GL_FALSE,GL_FALSE,GL_FALSE);
        preview.draw();
        glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
        scene.set("propAlpha", v.fade*(v.hit.canPlace ? .72 : .36));
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDepthFunc(GL_EQUAL);
        preview.draw();
        glDepthFunc(reversedZ() ? GL_GREATER : GL_LESS);
    }
    if (planet.ocean && !v.studio && !planet.lunar) {
        BindFramebuffer(framebuffer,glowTarget);
        glViewport(0,0,std::max(1,rw/4),std::max(1,rh/4));
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_BLEND);
        irradiance.use();
        texture(0,screen[0]);
        irradiance.set("sceneTex",0);
        irradiance.set("daylight",air.x);
        BindVertexArray(emptyVAO);
        glDrawArrays(GL_TRIANGLES,0,3);
        texture(0,glow);
        GenerateMipmap(GL_TEXTURE_2D);
    }
    BindFramebuffer(framebuffer, lensEye ? eyeTarget : 0);
    if (lensEye) {
        FramebufferTexture2D(framebuffer,0x8CE0,GL_TEXTURE_2D,lensEye->texture,0);
        if (CheckFramebufferStatus(framebuffer)!=0x8CD5)
            throw std::runtime_error("Incomplete OpenXR eye framebuffer");
    }
    // Shorelines are constructed by finish, after the scene depth pass.
    // Resolve at display resolution, once per eye, before drawing the UI.
    if (state.aa==2) {
        BindFramebuffer(framebuffer,resolveTarget);
        if (w!=resolveWidth || h!=resolveHeight) {
            texture(0,resolved);
            glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,nullptr);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,clampEdge);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,clampEdge);
            FramebufferTexture2D(framebuffer,0x8CE0,GL_TEXTURE_2D,resolved,0);
            if (CheckFramebufferStatus(framebuffer)!=0x8CD5)
                throw std::runtime_error("Unable to create anti-aliasing target");
            resolveWidth=w;
            resolveHeight=h;
        }
    }
    glViewport(0, 0, w, h);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    finish.use();
    texture(3,glow);
    finish.set("glow",3);
    texture(4,riverMap);
    finish.set("aa", state.aa);
    finish.set("supersample",supersample ? 1 : 0);
    project(finish, v, aspect);
    if (v.studio) finish.set("radius",0.);
    texture(2, noiseMap);
    finish.set("grain", 2);
    finish.set("altitude", optical.length() - planet.radius);
    finish.set("aerialView",aerialView);
    finish.set("radial", chart.axes.local(unit(optical)));
    // Rank the condensation sites independently of the view direction.
    // Feather the last plume out as another becomes more prominent.
    struct Plume { double amount=0.; const RidgeSite* site=nullptr; };
    std::array<Plume,9> banks{};
    if(!v.studio && !planet.lunar && planet.ocean && (planet.weather!=1 || !v.fronts.empty())) {
        for(const auto& ridge:ridges) {
            const double moisture=cloudCover(planet,v.fronts,ridge.peak,clock);
            if(moisture<.31) continue;
            const double ridgeDistance=(v.body.foot-ridge.peak).length();
            double passing=noise(unit(ridge.peak)*(planet.radius/503.)+
                                 Vec{.007*clock,0.,.0027*clock},planet.seed+1827);
            double supply=.72*moisture+.36*ridge.moisture+.26*passing-.09*ridge.variation;
            double amount=smooth(.42,.89,supply)*(.29+.71*ridge.lift)*(.76+.24*ridge.variation)*
                          (1.-smooth(2140.,3290.,ridgeDistance))*smooth(.31,.59,moisture);
            if(amount<=banks.back().amount) continue;
            size_t index=banks.size()-1;
            while(index && amount>banks[index-1].amount) {
                banks[index]=banks[index-1];
                --index;
            }
            banks[index]={amount,&ridge};
        }
    }
    int plumes=0;
    for(size_t i=0;i+1<banks.size() && banks[i].site;++i) {
        auto& ridge=*banks[i].site;
        double amount=banks[i].amount*smooth(0.,.095,banks[i].amount-banks.back().amount);
        if(amount<.004) continue;
        auto slot="["+std::to_string(plumes++)+"]";
        const auto axes=northFrame(unit(ridge.peak));
        finish.set(("peakSite"+slot).c_str(),chart.toLocal(ridge.peak));
        finish.set(("peakWind"+slot).c_str(),chart.axes.local(axes.x*(-.922)-axes.z*.387));
        finish.set(("peakAir"+slot).c_str(),Vec{amount,ridge.variation,ridge.lift});
    }
    finish.set("peakCount",plumes);
    texture(5,cloudMap);
    finish.set("peakNoise",5);
    texture(6,forecastMap);
    finish.set("weatherCells",6);
    texture(7,dustMap);
    finish.set("dustCells",7);
    texture(8,skyAir);
    finish.set("skyAir",8);
    finish.set("hasDust",dustNearby && !v.studio ? 1 : 0);
    if(dustNearby) {
        finish.set("dustOrigin",optical);
        finish.set("dustX",chart.axes.x);
        finish.set("dustY",chart.axes.y);
        finish.set("dustZ",chart.axes.z);
    }
    finish.set("frontMap",Vec{1./(forecastRadius(planet)*forecastSpacing*forecastSize),
                               forecastTime<0. ? -1. : (clock-forecastTime)/forecastInterval,1./(dustSpacing*dustSize)});
    texture(0, screen[0]);
    texture(1, screen[1]);
    finish.set("sceneTex", 0);
    finish.set("depthTex", 1);
    finish.set("impact",impact);
    const bool brush=state.sculpting() && v.brushCenter.has_value();
    finish.set("brushRadius",brush ? state.brushRadius : 0.);
    if (brush) {
        const auto point=*v.brushCenter;
        const unsigned tint=state.terrainColors[state.terrainTool];
        finish.set("brushCenter",chart.toLocal(point));
        finish.set("brushUp",chart.axes.local(unit(point)));
        finish.set("brushScale",planet.radius/point.length());
        finish.set("brushTint",Vec{double(tint>>16&255),double(tint>>8&255),double(tint&255)}/255.);
    }
    const bool grid=state.page==Page::Build && state.tool && state.gridSnap &&
                    v.hit.valid && v.hit.gridStep>0. && v.fade>.002;
    finish.set("gridStep",grid ? v.hit.gridStep : 0.);
    if (grid) {
        const auto& hit=v.hit;
        const bool water=planet.ocean && canoe(state.material) && fabs(hit.gridCenter.length()-planet.radius)<.001;
        finish.set("gridSurface",hit.target ? 1 : water ? 2 : 0);
        finish.set("gridFade",v.fade);
        finish.set("gridCenter",chart.toLocal(hit.gridCenter));
        finish.set("gridNormal",chart.axes.local(hit.normal));
        finish.set("gridX",chart.axes.local(hit.gridX));
        finish.set("gridZ",chart.axes.local(hit.gridZ));
    }
    BindVertexArray(emptyVAO);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    if (state.aa==2) {
        BindFramebuffer(framebuffer,lensEye ? eyeTarget : 0);
        edges.use();
        texture(0,resolved);
        edges.set("composite",0);
        glDrawArrays(GL_TRIANGLES,0,3);
    }
    texture(3,foliageMap);
    glEnable(GL_BLEND);
    // A flake a metre from the eye is in front of distant fog, even
    // when the pixel behind it is sky. Compare against resolved scene
    // depth after aerial perspective, then blend at output resolution.
    double level = optical.length() - planet.radius;
    double immersion=level;
    if(planet.ocean && std::abs(level)<3.5)
        immersion-=ocean::Sea(planet,clock).height(optical,sample(planet,unit(optical)));
    const bool sand=weather.z>.01 && (!planet.ocean || level>0.) && !v.insideCabin();
    if (!planet.lunar && !v.studio && (sand || rain > .01 || sprayCount || puffCount || (planet.ocean && immersion < .25))) {
        particles.use();
        project(particles, v, aspect);
        texture(4,riverMap);
        texture(6, shelter.depth);
        particles.set("shelter", 6);
        particles.set("pixelScale", (lensEye ? lensEye->top-lensEye->bottom : 2.*viewScale*v.lens)/h);
        particles.set("altitude", level);
        particles.set("radial", chart.axes.local(unit(optical)));
        BindVertexArray(emptyVAO);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        particles.set("viewport",Vec{double(w),double(h),0.});
        particles.set("depthTex",1);
        if (sand) {
            // A repeating world-space volume. Both eyes see the same grains,
            // even across a change of the terrain mesh's floating origin.
            particles.set("water",4);
            particles.set("sandEye",Vec{remainder(optical.x,22.),remainder(optical.y,22.),remainder(optical.z,22.)});
            particles.set("sandX",chart.axes.x);
            particles.set("sandY",chart.axes.y);
            particles.set("sandZ",chart.axes.z);
            particles.set("sandLift",level-sample(planet,unit(optical)).height);
            glDrawArrays(GL_TRIANGLES,0,6*10800);
        }
        if (rain > .01 && (!planet.ocean || immersion > -.25)) {
            particles.set("snowFraction", snowFraction);
            particles.set("water", 0);
            glDrawArrays(GL_TRIANGLES, 0, 6 * 33400);
        }
        if (planet.ocean && immersion < .25) {
            particles.set("water", 1);
            glDrawArrays(GL_TRIANGLES, 0, 6 * 5940);
        }
        for (size_t i=0;i<sprayCount;++i) {
            const auto& car=*sprayCars[i];
            const Vec r=car.halfExtents();
            particles.set("water",2);
            particles.set("tyreOrigin",chart.toLocal(car.center-car.axes.y*r.y));
            particles.set("tyreSide",chart.axes.local(car.axes.x)*(.78*r.x));
            particles.set("tyreAxle",chart.axes.local(car.axes.z)*(.63*r.z));
            particles.set("tyreSpeed",chart.axes.local(drivers.at(car.id).sprayVelocity));
            glDrawArrays(GL_TRIANGLES,0,6*4*256);
        }
        if (puffCount && level>0.) {
            particles.set("water",3);
            particles.set("breathNoise",2); // noiseMap still bound from the finish pass
            for (size_t i=0;i<puffCount;++i) {
                particles.set("mouth",breath[i].source.mouth);
                particles.set("exhale",breath[i].source.forward);
                particles.set("breathPhase",breath[i].phase);
                glDrawArrays(GL_TRIANGLES,0,6*8);
            }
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
    // Particles and bolts still project in camera space despite their manual
    // depth tests. Restore the default clip volume for UI and the next frame.
    cameraDepth(false);
    if (space>0. || terrainFallback>0.) drawOrbit(v,aspect,space);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    ActiveTexture(texture0);
    // Read the same frame before drawing names and menus. The player still
    // sees the normal interface and we do not need another scene pass.
    if (scenePhoto && !lensEye) ui.screenshot(w,h,*scenePhoto);
    const bool desktopTags = !v.skew && !lensEye && ((state.showTags && !v.visitors.empty()) ||
                                         !state.speech.empty() || !ui.bubbles.empty());
    if (state.page == Page::Play && planet.avatars && (desktopTags || !state.speaking.empty()))
    {
        ui.drawTags(w, h, projected, lensEye, v.lens, planet.cameraFar(), v.visitors, thirdPerson ? &v.self : nullptr,
                    state, tags);
    }
    ui.draw(mirrorW, mirrorH, state, blocks);
    overlay.use();
    overlay.set("atlas", 0);
    BindVertexArray(emptyVAO);
    overlay.set("pointerState",Vec{-2,0,0});
    if (!lensEye) {
        overlay.set("stereo",0);
        glDrawArrays(GL_TRIANGLES,0,3);
    } else {
        const auto& e=*lensEye;
        const auto& axes=projected.axes;
        overlay.set("stereo",1);
        overlay.set("principal",e.projection());
        overlay.set("focal",Vec{2./(e.right-e.left),2./(e.top-e.bottom),0.});
        auto quad=[&](Vec center,Vec x,Vec y) {
            overlay.set("center",axes.local(center-projected.offset));
            overlay.set("basisX",axes.local(x));
            overlay.set("basisY",axes.local(y));
            glDrawArrays(GL_TRIANGLE_STRIP,0,4);
        };
        const auto& desk=state.space;
        std::array<int,paneCount> order{};
        int count=0;
        auto panelDistance=[&](int i){return (desk.panels[i].center-projected.offset).length2();};
        for (int i=1;i<paneCount;++i) {
            const auto& p=desk.panels[i];
            if (p.open && dot(projected.offset-p.center,p.axes.z)>.015 && panelDistance(i)<40000.)
                order[count++]=i;
        }
        std::sort(order.begin(),order.begin()+count,[&](int a,int b) {return panelDistance(a)>panelDistance(b);});
        for (int j=0;j<count;++j) {
            int i=order[j];
            const auto& p=desk.panels[i];
            glBindTexture(GL_TEXTURE_2D,ui.panelTextures[i]);
            quad(p.center,p.axes.x*(p.w*p.pixel),p.axes.y*(p.h*p.pixel));
        }
        if (state.vrPointer) {
            const double size=(desk.cursor-projected.offset).length()*.052;
            overlay.set("stereo",2);
            overlay.set("panelAspect",1.);
            overlay.set("pointerState",Vec{.5,.5,state.vrDelete>0 ? 2.+state.vrDelete :
                         state.vrPressed || desk.canGrab ? 1. :
                         desk.target!=Pane::None || state.crosshairAction!=CursorGlyph::Count ? .5 : 0.});
            quad(desk.cursor,axes.x*size,axes.y*size);
            if (state.crosshairAction!=CursorGlyph::Count) {
                // Both eyes see the same physical quad at the ray hit depth.
                const auto head=onPlanet(v.stereo->head,v.eye(),rigAxes(v.body.axes,v.stereo->turn));
                const double span=(desk.cursor-head.offset).length()*.044;
                const auto right=head.axes.x*span, up=head.axes.y*span;
                overlay.set("pointerState",Vec{-2,0,0});
                overlay.set("stereo",1);
                glBindTexture(GL_TEXTURE_2D,ui.actionTexture(state.crosshairAction));
                quad(desk.cursor+right*(state.vrDelete>0 ? 1. : .84)-up*.14,right,up);
            }
        }
        if (side==0) {
            BindFramebuffer(0x8CA9,0);
            const int span=std::min(h,int(w/aspect));
            const int wide=std::min(w,int(h*aspect));
            BlitFramebuffer((w-wide)/2,(h-span)/2,(w+wide)/2,(h+span)/2,
                            0,0,mirrorW,mirrorH,GL_COLOR_BUFFER_BIT,GL_LINEAR);
            BindFramebuffer(framebuffer,eyeTarget);
        }
    }
    glDisable(GL_BLEND);
    if (lensEye) {
        FramebufferTexture2D(framebuffer,0x8CE0,GL_TEXTURE_2D,0,0);
        BindFramebuffer(framebuffer,0);
    }
    }
    lensEye=nullptr;
}
} // namespace skybox
