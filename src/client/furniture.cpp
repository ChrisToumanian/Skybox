#include "furniture.hpp"
#include "textures.hpp"
#include "mammal_mesh.hpp"
#if defined(SKYBOX_RABBIT_ART) || defined(SKYBOX_CABIN_ART)
#include "packed_art.hpp"
#endif
#ifdef SKYBOX_CABIN_ART
#include "visuals.hpp"
#endif
#include "fish.hpp"
#include "model_shade.hpp"
#include "model_edges.hpp"
#include "wheels.hpp"
#include "doors.hpp"
#include "plants.hpp"
#include <unordered_map>
#include <objidl.h>
#include <shlwapi.h>
#include <wrl/client.h>
using std::max;
using std::min;
#ifdef _MSC_VER
#pragma warning(push)
#pragma warning(disable : 4458)
#endif
#include <gdiplus.h>
#ifdef _MSC_VER
#pragma warning(pop)
#endif

namespace skybox {
namespace {
#include "city_lod.inl"
#include "cockpit.inl"
#include "vehicle_mesh.inl"
#include "tower_shell.inl"
using namespace gl;
constexpr GLenum array2D = 0x8C1A, bgra = 0x80E1;

bool readModel(Mesh& mesh, const Asset& asset, std::istream& file, uint32_t length) {
    uint32_t header[3]{};
    if (!file.read(reinterpret_cast<char*>(header), sizeof header))
        return false;
    auto [magic, nv, ni] = header;
    const bool car = asset.kind == 24;
    if (magic != 0x314d574f || !nv || nv > (car ? 65535u : 16384u) || !ni || ni % 3 ||
        ni > (car ? 196608u : 49152u) ||
        length != 12 + nv * 36 + ni * 2)
        return false;
    mesh.vertices.resize(nv);
    for (auto& v : mesh.vertices) {
        uint32_t part = 0;
        file.read(reinterpret_cast<char*>(&v.pos), 12);
        file.read(reinterpret_cast<char*>(&v.normal), 12);
        file.read(reinterpret_cast<char*>(&v.uv), 8);
        file.read(reinterpret_cast<char*>(&part), 4);
        const double limit = asset.kind>=19 ? 6. : 1.;
        if (!file || (!car && part > (asset.kind>=19 ? 65535u : 4u)) ||
            !(fabs(v.pos.x) <= limit && fabs(v.pos.y) <= limit && fabs(v.pos.z) <= limit &&
            Vec(v.normal).length2() > .24 && Vec(v.normal).length2() < 2 &&
            fabs(v.uv.x) < 1e6 && fabs(v.uv.y) < 1e6))
            return false;
        if (car && part>255) {
            coach::unpack(v,part);
        } else if (asset.kind>=19) {
            // The low byte selects a finish. The upper byte specifies the
            // protected moulding at both ends, in centimetres.
            v.material={4.6,double(part&255),0.};
            v.uv.z = float((part>>8)*.01);
        } else if (asset.kind>=13) {
            v.material={4.75,double(part),0.};
        } else if (asset.kind == 0) {
            auto rgb = asset.color;
            v.material = {5. + ((rgb >> 16) & 255) / 256., ((rgb >> 8) & 255) / 255., (rgb & 255) / 255.};
        } else {
            if (asset.kind == 2)
                part = part==3 ? 5 : part==2 ? 6 : 4;
            if (part == 0 && v.pos.x > .225f && v.pos.y < 0 && v.pos.z > .30f)
                v.uv.z = 1;
            if (part >= 4)
                v.uv = v.pos;
            v.material = {9.3, double(part), 0};
        }
    }
    mesh.indices.resize(ni);
    for (auto& index : mesh.indices) {
        uint16_t i;
        if (!file.read(reinterpret_cast<char*>(&i), 2) || i >= nv)
            return false;
        index = i;
    }
    return true;
}

bool texture(GLuint id, const char* data, uint32_t length,
             std::vector<Vec>* colors = nullptr, std::vector<double>* ends = nullptr) {
    using namespace Gdiplus;
    Microsoft::WRL::ComPtr<IStream> stream;
    stream.Attach(SHCreateMemStream(reinterpret_cast<const BYTE*>(data), length));
    if (!stream)
        return false;
    Bitmap image(stream.Get());
    int w = int(image.GetWidth()), h = int(image.GetHeight());
    if (w <= 0 || h <= 0 || w > 2048 || h > 2048)
        return false;
    UINT count = colors ? image.GetFrameCount(&FrameDimensionTime) : 1;
    if (!count || count > 256 || size_t(w) * h * count > 18000000)
        return false;
    std::vector<UINT> delay(count, 4);
    if (colors) {
        UINT size = image.GetPropertyItemSize(PropertyTagFrameDelay);
        if (size >= sizeof(PropertyItem) && size <= 65536) {
            std::vector<BYTE> storage(size);
            auto prop = reinterpret_cast<PropertyItem*>(storage.data());
            if (image.GetPropertyItem(PropertyTagFrameDelay, size, prop) == Ok &&
                prop->type == PropertyTagTypeLong && prop->length >= count * sizeof(UINT))
                memcpy(delay.data(), prop->value, count * sizeof(UINT));
        }
    }
    // Decode once. Separate texture-array layers keep adjacent frames from
    // bleeding together through mipmaps. GIF timing follows the server clock.
    std::vector<uint32_t> pixels(size_t(w) * h * count);
    Rect rect(0, 0, w, h);
    double elapsed = 0;
    for (UINT i = 0; i < count; ++i) {
        if (count > 1 && image.SelectActiveFrame(&FrameDimensionTime, i) != Ok)
            return false;
        BitmapData bits{};
        if (image.LockBits(&rect, ImageLockModeRead, PixelFormat32bppARGB, &bits) != Ok)
            return false;
        Vec mean;
        for (int y = 0; y < h; y++) {
            auto row = static_cast<const BYTE*>(bits.Scan0) + y * bits.Stride;
            memcpy(pixels.data() + (i * h + y) * w, row, w * 4);
            if (colors)
                for (int x = 0; x < w; x++) {
                    auto p = row + 4 * x;
                    mean = mean + Vec{double(p[2]*p[2]), double(p[1]*p[1]), double(p[0]*p[0])};
                }
        }
        image.UnlockBits(&bits);
        if (colors) {
            colors->push_back(mean / (w * h * 255. * 255.));
            elapsed += .01 * std::clamp(delay[i], 1u, 6000u);
            ends->push_back(elapsed);
        }
    }
    GLenum target = colors ? array2D : GL_TEXTURE_2D;
    glBindTexture(target, id);
    if (colors)
        TexImage3D(target, 0, GL_RGBA8, w, h, count, 0, bgra, GL_UNSIGNED_BYTE, pixels.data());
    else
        glTexImage2D(target, 0, GL_RGBA8, w, h, 0, bgra, GL_UNSIGNED_BYTE, pixels.data());
    GenerateMipmap(target);
    glTexParameteri(target, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(target, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(target, GL_TEXTURE_WRAP_S, clampEdge);
    glTexParameteri(target, GL_TEXTURE_WRAP_T, clampEdge);
    return true;
}
} // namespace

bool Furniture::load(int slot, const std::string& bytes) {
    if (foliage(slot)) {
        if (bytes.size()>40 || bytes.compare(0,4,"OWF1")!=0) return false;
        auto model = std::make_unique<Model>();
        double height = 2 * assets[slot].half.y;
        if (!plants::specimen(model->mesh,bytes.substr(4),height,0.) ||
            !plants::specimen(model->distant,bytes.substr(4),height,80.)) return false;
        models[slot]=std::move(model);
        return true;
    }
    uint32_t lengths[3]{};
    std::istringstream file(bytes, std::ios::binary);
    if (!file.read(reinterpret_cast<char*>(lengths), sizeof lengths))
        return false;
    auto [mesh, jpg, gif] = lengths;
    if (size_t(12) + mesh + jpg + gif != bytes.size())
        return false;
    auto model = std::make_unique<Model>();
#ifdef SKYBOX_CABIN_ART
    // Keep the original server payload in the cache. Substitute the local
    // artwork only for our standard cabin, including the backpack preview.
    if (aFrameCabin(slot) && !jpg && !gif &&
        assetDigest(std::string_view(bytes).substr(sizeof lengths))==SKYBOX_CABIN_ART) {
        const auto art=packedArt(321);
        std::istringstream local(art,std::ios::binary);
        if (!readModel(model->mesh, assets[slot], local, uint32_t(art.size())))
            return false;
    } else
#endif
    if (!readModel(model->mesh, assets[slot], file, mesh))
        return false;
    assets[slot].city = assets[slot].kind >= 19 && std::any_of(
        model->mesh.vertices.begin(),model->mesh.vertices.end(),[](const Vertex& v) {
            return v.material.y >= 46 && v.material.y <= 70;
        });
    model->authoredIndices=model->mesh.indices.size();
    // Lamps are a property of the mesh, independent of its name or pack.
    // Use the luminous volume's centre, so a hanging shade spills light
    // from its bowl and an offset street fixture from the end of its arm.
    if (assets[slot].kind==21) {
        Vec low{6.,6.,6.},high{-6.,-6.,-6.};
        for (const auto& v:model->mesh.vertices) {
            if (v.material.y!=35 && !(v.material.y==58 && v.pos.y>2.f)) continue;
            Vec p=v.pos;
            low={min(low.x,p.x),min(low.y,p.y),min(low.z,p.z)};
            high={max(high.x,p.x),max(high.y,p.y),max(high.z,p.z)};
            model->fixture=true;
        }
        model->emitter=(low+high)*.5;
    }
    if (assets[slot].kind>=19 && !assets[slot].city && assets[slot].kind!=22)
        easeJoinery(model->mesh);
    model->baked = automobile(slot) && coach::baked(model->mesh);
    // Baked coachwork is already welded with its authored normals.
    if (assets[slot].kind>=13 && assets[slot].kind!=22 && !model->baked)
        blendModelSeams(model->mesh);
    if (!assets[slot].city && assets[slot].kind>=13 && assets[slot].kind!=22)
        shadeModel(model->mesh);
    // Bake once per streamed model. The renderer switches cached meshes
    // only when a parked car or tree crosses its distance threshold.
    if (assets[slot].city && (automobile(slot) || assets[slot].kind==22))
        model->distant = cityLod(model->mesh, assets[slot]);
    if (automobile(slot)) model->steeringIndices=
        model->baked ? coach::steering(model->mesh) : prepareSteering(model->mesh,slot);
    if (display(slot)) {
        const auto* data = bytes.data() + 12 + mesh;
        if (jpg < 2 || gif < 10 || memcmp(data, "\xff\xd8", 2) || memcmp(data + jpg, "GIF8", 4))
            return false;
        glGenTextures(2, model->maps);
        gl::ActiveTexture(gl::texture0 + 9);
        if (!texture(model->maps[0], data, jpg) ||
            !texture(model->maps[1], data + jpg, gif, &model->light, &model->ends))
            return false;
    }
    models[slot] = std::move(model);
    return true;
}
// Array unit 4 is shared by terrain detail and the existing moss tile.
// Material pairs store albedo + elevation and tangent-space OpenGL normals.
// Keep the original JPGs on disk and pack the fourth channel at load time.
GLuint loadGroundMaps() {
    using namespace Gdiplus;
    constexpr const char* names[]={"forrest_ground_01","grass_path_2","forest_leaves_03",
                                   "rocky_trail","sandy_gravel_02","snow_02"};
    constexpr int side=1024, pixels=side*side, count=1+2*int(std::size(names));
    std::vector<uint32_t> atlas(count*pixels);
    auto moss=textures::moss();
    static_assert(side==2*textures::size);
    for(int y=0;y<side;++y) for(int x=0;x<side;++x) {
        auto p=moss.data()+4*((y/2)*textures::size+x/2);
        atlas[y*side+x]=(uint32_t(p[3])<<24)|(p[0]<<16)|(p[1]<<8)|p[2];
    }
    size_t offset=pixels;
    for(auto name:names) {
        for(auto suffix:{"_diff.jpg","_disp.jpg","_nor_gl.jpg"}) {
            const auto path=home()/"assets"/"ground"/(std::string(name)+suffix);
            Bitmap source(path.c_str());
            BitmapData bits{};
            Rect rect(0,0,side,side);
            if(source.GetWidth()!=side || source.GetHeight()!=side ||
                source.LockBits(&rect,ImageLockModeRead,PixelFormat32bppARGB,&bits)!=Ok)
                throw std::runtime_error("Invalid ground texture "+path.filename().string());
            bool height=std::string_view(suffix)=="_disp.jpg";
            bool normal=std::string_view(suffix)=="_nor_gl.jpg";
            for(int y=0;y<side;++y) {
                auto src=reinterpret_cast<const uint32_t*>(static_cast<BYTE*>(bits.Scan0)+y*bits.Stride);
                // JPEG starts on the top scanline. OpenGL normals use +V up.
                auto dst=atlas.data()+offset+(side-1-y)*side+(normal ? pixels : 0);
                if(!height) memcpy(dst,src,side*4);
                else for(int x=0;x<side;++x) dst[x]=(dst[x]&0xffffffu)|(src[x]<<24);
            }
            source.UnlockBits(&bits);
        }
        offset+=2*pixels;
    }
    GLuint id=0;
    glGenTextures(1,&id);
    glBindTexture(array2D,id);
    gl::TexImage3D(array2D,0,GL_RGBA8,side,side,count,0,bgra,GL_UNSIGNED_BYTE,atlas.data());
    gl::GenerateMipmap(array2D);
    glTexParameteri(array2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(array2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    return id;
}

// Decode the bundled maps once into mipmapped layers. The same binding
// covers every species in the animated character draw call.
GLuint loadCoatMaps(bool fish) {
    using namespace Gdiplus;
    const int side=fish ? 512 : 768;
    const size_t pixels=side*side;
    constexpr size_t mammalLayers=2*std::size(wildlifeArt::species)+1;
    std::vector<uint32_t> atlas((fish ? std::size(aquatic::models) : mammalLayers)*pixels);
    size_t offset=0;
    auto decode=[&](const char* species,const char* file) {
        Bitmap source((home()/"assets"/"wildlife"/species/file).c_str());
        if (source.GetLastStatus()!=Ok) throw std::runtime_error("Missing wildlife material");
        Bitmap layer(side,side,side*4,PixelFormat32bppARGB,
                     reinterpret_cast<BYTE*>(atlas.data()+offset));
        Graphics draw(&layer);
        draw.SetInterpolationMode(InterpolationModeHighQualityBicubic);
        if (draw.DrawImage(&source,0,0,side,side)!=Ok)
            throw std::runtime_error("Could not create wildlife texture layer");
        offset+=pixels;
    };
    if (fish) {
        for (auto model:aquatic::models) decode(model.name,"coat.png");
    } else {
        for (auto species:wildlifeArt::species) for (auto file:{"coat.jpg","normal.jpg"}) decode(species,file);
#ifdef SKYBOX_RABBIT_ART
        const auto rabbit=packedArt(312);
        if (rabbit.size()!=pixels*4) throw std::runtime_error("Invalid rabbit albedo layer");
        memcpy(atlas.data()+offset,rabbit.data(),rabbit.size());
        offset+=pixels;
#endif
    }
    GLuint id=0;
    glGenTextures(1,&id);
    glBindTexture(array2D,id);
    gl::TexImage3D(array2D,0,GL_RGBA8,side,side,GLsizei(offset/pixels),0,bgra,GL_UNSIGNED_BYTE,atlas.data());
    gl::GenerateMipmap(array2D);
    glTexParameteri(array2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(array2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
    glTexParameteri(array2D,GL_TEXTURE_WRAP_S,gl::clampEdge);
    glTexParameteri(array2D,GL_TEXTURE_WRAP_T,gl::clampEdge);
    return id;
}

Furniture::Model::~Model() {
    glDeleteTextures(2, maps);
}
int Furniture::Model::frame(double seconds) const {
    double time = fmod(std::max(0., seconds), ends.back());
    return int(std::upper_bound(ends.begin(), ends.end(), time) - ends.begin());
}
Vec Furniture::lightAt(int slot, double seconds) const {
    const auto& m = *models[slot];
    size_t i = m.frame(seconds);
    return m.light[i] * .72 + m.light[i ? i-1 : m.light.size()-1] * .28;
}
void Furniture::bind(const gl::Program& program, double seconds, int slot) const {
    // Samplers of different types must use different units even without TVs.
    program.set("cabinetTex", 9);
    program.set("screenFrames", 10);
    if (slot < tv || !models[slot])
        return;
    const auto& model = *models[slot];
    program.set("screenFrame", model.frame(seconds));
    program.set("screenLight", lightAt(slot, seconds));
    for (int i = 0; i < 2; i++) {
        gl::ActiveTexture(gl::texture0 + 9 + i);
        glBindTexture(i == 1 ? array2D : GL_TEXTURE_2D, model.maps[i]);
    }
}
void Furniture::add(Mesh& into, const Chart& chart, const Block& b, bool distantPlant, double rollDistance,
                    double steering, const std::array<double,4>* doors, double opening,double cockpitSpeed,
                    const std::array<double,4>* travel) const {
    int slot = b.finish / 2;
    if (!models[slot]) {
        // Preserve the saved object and its bounds when the pack is offline.
        Block placeholder = b;
        placeholder.finish = 0;
        placeholder.stretch = b.halfExtents() * (2 / b.size);
        addBlock(into, chart, placeholder);
        return;
    }
    if (tower(slot) && hasDoor(b)) {
        addTowerShell(into,chart,b,models[slot]->mesh);
        return;
    }
    const auto& model = distantPlant
                      ? models[slot]->distant : models[slot]->mesh;
    const auto wheelCount=distantPlant?0:models[slot]->steeringIndices;
    const bool cockpit=cockpitSpeed>=0. && wheelCount;
    const auto wheel=wheelCount?steeringColumn(slot):SteeringColumn{};
    const Vec wheelCenter=wheel.hub-Vec{0.,assets[slot].half.y,0.};
    const double wheelAngle=steeringAngle(steering);
    const double wheelSin=sin(wheelAngle),wheelCos=cos(wheelAngle);
    auto turnWheel=[&](Vec p) {
        double y=dot(p,wheel.up);
        return p+wheel.up*(y*(wheelCos-1.)-p.x*wheelSin)+Vec{p.x*(wheelCos-1.)+y*wheelSin,0.,0.};
    };
    if (models[slot]->baked) {
        coach::add(into,chart,b,model,rollDistance,steering,doors,travel,turnWheel,wheelCenter,
                   cockpitSpeed>=0.);
        const auto shown=model.indices.size()-(cockpit?wheelCount:0);
        const auto base=uint32_t(into.vertices.size()-model.vertices.size());
        into.indices.reserve(into.indices.size()+shown);
        for (size_t i=0;i<shown;++i) into.indices.push_back(base+model.indices[i]);
        if (cockpit) addCockpit(into,chart,b,wheel,wheelAngle,cockpitSpeed);
        return;
    }
    uint32_t start = uint32_t(into.vertices.size());
    Vec s=b.stretch;
    auto resize=[&](const Vertex& v,double* derivative=nullptr){
        Vec p = v.pos;
        double y = p.y*s.y;
        if (architecture(slot) && v.uv.z>0) {
            double extent=assets[slot].half.y, scaled=extent*s.y;
            double cap=std::min(double(v.uv.z),extent*.95);
            double end=std::min(cap,scaled*.95);
            double h=fabs(p.y);
            if (derivative) *derivative=h<extent-cap ? (scaled-end)/(extent-cap) : end/cap;
            y=std::copysign(h<extent-cap ? h*(scaled-end)/(extent-cap)
                                        : scaled-(extent-h)*end/cap,p.y);
        }
        return Vec{p.x*s.x,y,p.z*s.z};
    };
    // Paint only the original enamel. Leave glazing, optics, trim and wheels intact.
    const unsigned factory=assets[slot].color;
    const bool movingDoor=skybox::door(slot);
    const auto frame=movingDoor ? doorway(b) : Doorway{};
    const bool balcony=doorOpen(b,true);
    const auto loftFrame=balcony ? doorway(b,true) : Doorway{};
    if (movingDoor && opening<0.) opening=doorOpen(b) ? doorArc : 0.;
    const int enamel=factory==0x79AA74 ? 70 : factory==0x20232B ? 69 : factory==0xFFB01C ? 63 : 65;
    const bool window=(architecture(slot) || door(slot)) && !assets[slot].city;
    for (auto v : model.vertices) {
        if (wheelCount && !cockpit && steering && v.uv.x==45.f) {
            v.pos=wheelCenter+turnWheel(Vec(v.pos)-wheelCenter);
            v.normal=turnWheel(v.normal);
        }
        // Use the local derivative of the piecewise stretch. A carved
        // capital keeps its original light response when the shaft grows.
        // In a car mesh the wheel tag encodes radius and axle position.
        // Rotate the normal with the rim, then steer around its local kingpin.
        if (automobile(slot) && (rollDistance || steering || travel) && v.uv.x < -20.f) {
            double radius=std::clamp(-20.-v.uv.x,.05,2.);
            double axle=std::clamp(double(v.uv.y),-6.,6.);
            double angle=rollDistance/(radius*b.size);
            double lock=axle>0. ? steering : 0.;
            Vec pivot{copysign(assets[slot].half.x-.19,v.pos.x),radius-assets[slot].half.y,axle};
            v.pos=pivot+tyreRotation(Vec(v.pos)-pivot,angle,lock);
            if (travel) v.pos.y+=float((*travel)[(axle>0.?2:0)+(pivot.x>0.?1:0)]);
            v.normal=tyreRotation(v.normal,angle,lock);
        }
        if (automobile(slot) && doors && v.uv.x>20.f && v.uv.x<44.f && fabs(v.uv.y)<6.) {
            // Four disjoint hinge bands. Right-side panels swing in the
            // opposite direction. The driver stays in the original band.
            const int seat=int((double(v.uv.x)-20.)/6.);
            const double sign=seat%2 ? -1. : 1.;
            const double angle=sign*(*doors)[seat];
            if (angle) {
                const Vec hinge{sign*(v.uv.x-20.-6.*seat),0.,v.uv.y};
                const double c=cos(angle),sn=sin(angle);
                auto swing=[&](Vec p) {return Vec{p.x*c-p.z*sn,p.y,p.z*c+p.x*sn};};
                v.pos=hinge+swing(Vec(v.pos)-hinge);
                v.normal=swing(v.normal);
            }
        }
        if (automobile(slot) && v.material.y==enamel && v.uv.x>=-20.f) v.paint=paints[b.paint];
        double sy=s.y;
        auto point=resize(v,&sy)*b.size;
        // The wind channel is a displacement in metres, not a UV.
        if (foliage(slot)) v.uv.z*=float(b.size);
        Vec n{v.normal.x/s.x,v.normal.y/sy,v.normal.z/s.z};
        // Door meshes reserve the cap byte for the left/right leaf.
        // Stretch in the closed frame first so a rotated panel stays rigid.
        const bool upper=balcony && v.uv.z>2.525f && v.uv.z<2.545f;
        if (upper || (movingDoor && opening>0. && v.uv.z>2.505f && v.uv.z<2.525f)) {
            const double side=v.uv.z<(upper ? 2.535f : 2.515f) ? -1. : 1.;
            const Doorway& entry=upper ? loftFrame : frame;
            const Vec hinge=entry.pivot(side);
            const Frame swing=entry.swing(side,upper ? doorArc : opening);
            point=hinge+swing.world(point-hinge);
            n=swing.world(n);
        }
        if (window && v.material.y==0.f) {
            // An aperture is one room irrespective of how far it stretches.
            // Use model coordinates so the shade follows a moving door.
            const Vec h=assets[slot].half;
            v.uv={v.pos.x/std::max(.001,h.x),v.pos.y/std::max(.001,h.y),v.uv.z};
            v.material.z=float(.01+.98*((b.id*2654435761u)>>16)/65536.);
        }
        v.pos=chart.toLocal(b.center+b.axes.world(point));
        v.normal = chart.axes.local(b.axes.world(unit(n)));
        if (canoe(slot)) v.material.z+=1.f;
        // Event lenses, LED panels and the illuminated dance tiles have
        // local UVs. Keep the role and signal channel in the spare field.
        if (int role=eventRole(slot); role && v.material.y==26.f) {
            v.uv.z=float(10+role+64*((assets[slot].color>>8)&15));
            if (b.finish&1) v.uv.z=-v.uv.z;
        }
        if (b.furniture())
            v.material.z = b.finish % 2 ? 0.f : 1.f;
        into.vertices.push_back(v);
    }
    // Measure the stretch along the plank grain and across it separately.
    // The UV basis can be oblique, e.g. on the X braces of the rail.
    if (structural(slot) && b.stretched()) {
        // The added bevels bridge different texture bases. Only the
        // original faces may set the grain scale for shared vertices.
        for (size_t j=0;j<std::min(model.indices.size(),models[slot]->authoredIndices);j+=3) {
            const Vertex& a=model.vertices[model.indices[j]];
            if (window && a.material.y==0.f) continue;
            const Vertex& c=model.vertices[model.indices[j+1]];
            const Vertex& d=model.vertices[model.indices[j+2]];
            Vec e1=Vec(c.pos)-a.pos,e2=Vec(d.pos)-a.pos;
            Vec u1=Vec(c.uv)-a.uv,u2=Vec(d.uv)-a.uv;
            Vec r1=resize(c)-resize(a),r2=resize(d)-resize(a);
            auto factor=[](Vec t, Vec r) {
                return t.length2()>1.e-18 ? sqrt(r.length2()/t.length2()) : 1.;
            };
            double along=factor(e1*u2.y-e2*u1.y,r1*u2.y-r2*u1.y);
            double across=factor(e2*u1.x-e1*u2.x,r2*u1.x-r1*u2.x);
            for (size_t i=j;i<j+3;++i) {
                auto id=model.indices[i];
                auto uv=model.vertices[id].uv;
                into.vertices[start+id].uv={uv.x*along,uv.y*across,0};
            }
        }
    }
    // Keep adjoining wall fragments in the same plaster and brick courses,
    // independent of camera-relative origin changes. Work in metres here.
    if (architecture(slot) && !model.vertices.empty() &&
        model.vertices.front().material.y>=16 && model.vertices.front().material.y<=19) {
        Vec anchor=b.axes.local(b.center);
        anchor.y=std::remainder(anchor.y,256.);
        anchor.x=std::remainder(anchor.x,256.);
        anchor.z=std::remainder(anchor.z,256.);
        for (size_t i=0;i<model.vertices.size();++i) {
            const auto& v=model.vertices[i];
            Vec p=anchor+resize(v)*b.size;
            into.vertices[start+i].uv={fabs(v.normal.x)>.5 ? p.z : p.x,
                                        fabs(v.normal.y)>.5 ? p.z : p.y,0};
        }
    }
    if (assets[slot].city) {
        // Project storeys in building space after stretching. Re-align window
        // rows on returns and setbacks. The frame has six bays per side.
        const double half = assets[slot].half.y*s.y*b.size;
        const double salt = ((b.id*2654435761u)>>16)/65536.;
        const bool roadVehicle=automobile(slot) || (assets[slot].kind==21 &&
            (assets[slot].name=="Crosstown Bus" || assets[slot].name=="Silver SUV"));
        for (size_t i=0;i<model.vertices.size();++i) {
            const auto& v=model.vertices[i];
            auto& out=into.vertices[start+i];
            int part=int(v.material.y);
            // Keep paint grain, rocker shadows and lamp optics in unscaled
            // vehicle space so none of the finish slides as the car moves.
            if (roadVehicle && (part==0 || part==7 || (part>=58 && part<=70))) {
                if (part==7) out.material.y=71;
                out.material.z=float(2.+salt);
                if (part==0 && cockpitSpeed>=0.) out.material.z=11.f;
                out.uv={v.pos.x,v.pos.y+assets[slot].half.y,v.pos.z};
                // Measure tread around the axle in the original bind pose.
                // Unlike a world projection it spins and steers with the tyre.
                // Reserve [8,10] above the existing light-state range [2,7].
                if (v.uv.x < -20.f) {
                    out.material.z=float(8.+std::clamp(-20.-v.uv.x,.05,2.));
                    out.uv.z-=v.uv.y;
                }
                continue;
            }
            if (part<46 || part>70) continue;
            out.material.z=float(salt);
            Vec p=resize(v)*b.size;
            if (part<=52) {
                double along=fabs(v.normal.x)>.5 ? p.z : p.x;
                out.uv={part==46 ? v.uv.x*6. : along, p.y+half, (p.y+half)/(2*half)};
            } else if (part==61 || part>=66) {
                out.uv={p.x,p.z,0.};
            } else if (part>=53 && part<=56) {
                out.uv={v.uv.x,v.uv.y,(p.y+half)/(2*half)};
            }
        }
    }
    const auto count=model.indices.size()-(cockpit?wheelCount:0);
    for (size_t i=0;i<count;++i)
        into.indices.push_back(start+model.indices[i]);
    if (cockpit) addCockpit(into,chart,b,wheel,wheelAngle,cockpitSpeed);
}
} // namespace skybox
