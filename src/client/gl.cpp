#include "gl.hpp"
#include <fstream>
#include <stdexcept>
namespace skybox::gl {
static void* find(const char* name) {
    auto p = wglGetProcAddress(name);
    if (!p || uintptr_t(p) <= 3 || uintptr_t(p) == uintptr_t(-1))
        throw std::runtime_error(std::string("OpenGL 3.3 required. Missing ") + name);
    return reinterpret_cast<void*>(p);
}
void start() {
#define LOAD(ret, fn, ...) fn = reinterpret_cast<decltype(fn)>(find("gl" #fn));
    SKYBOX_GL_FUNCTIONS(LOAD)
#undef LOAD
    if (auto vsync = wglGetProcAddress("wglSwapIntervalEXT")) {
        using Swap = BOOL(WINAPI*)(int);
        Swap f;
        memcpy(&f, &vsync, sizeof f);
        f(1);
    }
}

static GLuint compile(const char* path, GLenum type) {
    std::ifstream file(home() / L"shaders" / path);
    if (!file)
        throw std::runtime_error(std::string("Cannot find shaders/") + path);
    std::ostringstream ss;
    ss << file.rdbuf();
    auto source = ss.str();
    for (const char* name : {"vegetation.glsl", "swell.glsl", "architecture.glsl"}) {
        auto tag = std::string("#include \"") + name + "\"";
        auto pos = source.find(tag);
        if (pos == std::string::npos)
            continue;
        std::ifstream shared(home() / L"shaders" / name);
        if (!shared)
            throw std::runtime_error(std::string("Missing shader ") + name);
        std::ostringstream functions;
        functions << shared.rdbuf();
        source.replace(pos, tag.size(), functions.str());
    }
    const char* text = source.c_str();
    GLuint shader = CreateShader(type);
    ShaderSource(shader, 1, &text, nullptr);
    CompileShader(shader);
    int ok = 0;
    GetShaderiv(shader, 0x8B81, &ok);
    if (!ok) {
        char log[4096]{};
        GetShaderInfoLog(shader, sizeof log, nullptr, log);
        throw std::runtime_error(std::string(path) + "\n" + log);
    }
    return shader;
}
void Program::init(const char* vertex, const char* fragment) {
    id = CreateProgram();
    GLuint vs = compile(vertex, 0x8B31), fs = compile(fragment, 0x8B30);
    AttachShader(id, vs);
    AttachShader(id, fs);
    LinkProgram(id);
    DeleteShader(vs);
    DeleteShader(fs);
    int ok = 0;
    GetProgramiv(id, 0x8B82, &ok);
    if (!ok) {
        char log[4096]{};
        GetProgramInfoLog(id, sizeof log, nullptr, log);
        throw std::runtime_error(std::string("Link: ") + log);
    }
}
constexpr GLenum arrayBuffer = 0x8892, elementBuffer = 0x8893;

void Geometry::bind() {
    const bool init = !vao;
    if (init) {
        GenVertexArrays(1, &vao);
        GenBuffers(2, buffers);
    }
    BindVertexArray(vao);
    BindBuffer(arrayBuffer, buffers[0]);
    if (!init) return;
    BindBuffer(elementBuffer, buffers[1]);
    for (int i = 0; i < 4; ++i) {
        EnableVertexAttribArray(i);
        VertexAttribPointer(i, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                            reinterpret_cast<void*>(sizeof(Float3) * i));
    }
    EnableVertexAttribArray(4);
    VertexAttribPointer(4, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(Vertex),
                        reinterpret_cast<void*>(offsetof(Vertex, paint)));
}

void Geometry::upload(const Mesh& mesh) {
    count = GLsizei(mesh.indices.size());
    if (!count) return;
    bind();
    capacity[0] = mesh.vertices.size() * sizeof(Vertex);
    capacity[1] = mesh.indices.size() * sizeof(uint32_t);
    BufferData(arrayBuffer, capacity[0], mesh.vertices.data(), 0x88E4);
    BufferData(elementBuffer, capacity[1], mesh.indices.data(), 0x88E4);
    BindVertexArray(0);
}

bool Geometry::stream(const Mesh& mesh, size_t& offset, size_t budget) {
    const size_t vertices = mesh.vertices.size() * sizeof(Vertex);
    const size_t indices = mesh.indices.size() * sizeof(uint32_t);
    bind();
    // Keep both allocations across terrain rings. Grow with headroom so small
    // changes in the number of leaves don't cause repeated driver allocations.
    auto write = [&](unsigned i, GLenum target, const void* src, size_t bytes, size_t base) {
        if (offset < base || offset >= base + bytes || !budget) return;
        if (capacity[i] < bytes) {
            capacity[i] = bytes + bytes/4;
            BufferData(target, capacity[i], nullptr, 0x88E8); // GL_DYNAMIC_DRAW
        }
        size_t pos = offset - base, n = std::min(bytes-pos, budget);
        BufferSubData(target, pos, n, static_cast<const unsigned char*>(src)+pos);
        offset += n;
        budget -= n;
    };
    write(0, arrayBuffer, mesh.vertices.data(), vertices, 0);
    write(1, elementBuffer, mesh.indices.data(), indices, vertices);
    BindVertexArray(0);
    if (offset != vertices + indices) return false;
    count = GLsizei(mesh.indices.size());
    return true;
}
void Geometry::hide(const PlantRange& range) {
    // Degenerate just this plant's triangles. No vertex re-upload, GPU readback
    // or extra draw calls. The next moving terrain ring drops the root entirely.
    if (!vao || size_t(range.first)+range.count>size_t(count)) return;
    std::vector<uint32_t> empty(range.count,0);
    BindVertexArray(vao);
    BufferSubData(elementBuffer,range.first*sizeof(uint32_t),empty.size()*sizeof(uint32_t),empty.data());
    BindVertexArray(0);
}
void Geometry::draw() const {
    if (!count)
        return;
    BindVertexArray(vao);
    glDrawElements(GL_TRIANGLES, count, GL_UNSIGNED_INT, nullptr);
}
Geometry::~Geometry() {
    if (vao) {
        DeleteVertexArrays(1, &vao);
        DeleteBuffers(2, buffers);
    }
}
void Shadow::init(int resolution) {
    res = resolution;
    glGenTextures(1, &depth);
    glBindTexture(GL_TEXTURE_2D, depth);
    glTexImage2D(GL_TEXTURE_2D, 0, 0x81A6, res, res, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, clampEdge);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, clampEdge);
    glTexParameteri(GL_TEXTURE_2D, 0x884C, 0x884E);
    glTexParameteri(GL_TEXTURE_2D, 0x884D, GL_LEQUAL);
    GenFramebuffers(1, &fbo);
    BindFramebuffer(framebuffer, fbo);
    FramebufferTexture2D(framebuffer, 0x8D00, GL_TEXTURE_2D, depth, 0);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);
    if (CheckFramebufferStatus(framebuffer) != 0x8CD5)
        throw std::runtime_error("No depth target");
    BindFramebuffer(framebuffer, 0);
}
Shadow::~Shadow() {
    if (fbo) {
        DeleteFramebuffers(1, &fbo);
        glDeleteTextures(1, &depth);
    }
}
} // namespace skybox::gl
