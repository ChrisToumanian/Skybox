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
void Geometry::upload(const Mesh& mesh) {
    count = GLsizei(mesh.indices.size());
    if (!count)
        return;
    if (!vao) {
        GenVertexArrays(1, &vao);
        GenBuffers(2, buffers);
    }
    BindVertexArray(vao);
    BindBuffer(0x8892, buffers[0]);
    BindBuffer(0x8893, buffers[1]);
    BufferData(0x8892, mesh.vertices.size() * sizeof(Vertex), mesh.vertices.data(), 0x88E4);
    BufferData(0x8893, mesh.indices.size() * 4, mesh.indices.data(), 0x88E4);
    for (int i = 0; i < 4; ++i) {
        EnableVertexAttribArray(i);
        VertexAttribPointer(i, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex),
                            reinterpret_cast<void*>(sizeof(Float3) * i));
    }
    EnableVertexAttribArray(4);
    VertexAttribPointer(4, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(Vertex),
                        reinterpret_cast<void*>(offsetof(Vertex, paint)));
    BindVertexArray(0);
}
void Geometry::hide(const PlantRange& range) {
    // Degenerate just this plant's triangles. No vertex re-upload, GPU readback
    // or extra draw calls. The next moving terrain ring drops the root entirely.
    if (!vao || size_t(range.first)+range.count>size_t(count)) return;
    std::vector<uint32_t> empty(range.count,0);
    BindVertexArray(vao);
    BufferSubData(0x8893,range.first*sizeof(uint32_t),empty.size()*sizeof(uint32_t),empty.data());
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
