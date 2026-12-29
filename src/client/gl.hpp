#pragma once
#include "net.hpp"
#include <GL/gl.h>
#include "mesh.hpp"

namespace skybox::gl {
// Minimal Windows loader for the shader, buffer and depth-target APIs we use.
#define SKYBOX_GL_FUNCTIONS(X)                                                                           \
    X(const GLubyte*, GetStringi, GLenum, GLuint)                                                        \
    X(GLuint, CreateShader, GLenum)                                                                      \
    X(void, ShaderSource, GLuint, GLsizei, const char* const*, const GLint*)                             \
    X(void, CompileShader, GLuint)                                                                       \
    X(void, GetShaderiv, GLuint, GLenum, GLint*)                                                         \
    X(void, GetShaderInfoLog, GLuint, GLsizei, GLsizei*, char*)                                          \
    X(void, DeleteShader, GLuint)                                                                        \
    X(GLuint, CreateProgram, void)                                                                       \
    X(void, AttachShader, GLuint, GLuint)                                                                \
    X(void, LinkProgram, GLuint)                                                                         \
    X(void, GetProgramiv, GLuint, GLenum, GLint*)                                                        \
    X(void, GetProgramInfoLog, GLuint, GLsizei, GLsizei*, char*)                                         \
    X(void, DeleteProgram, GLuint)                                                                       \
    X(void, UseProgram, GLuint)                                                                          \
    X(GLint, GetUniformLocation, GLuint, const char*)                                                    \
    X(void, Uniform1i, GLint, GLint)                                                                     \
    X(void, Uniform1f, GLint, GLfloat)                                                                   \
    X(void, Uniform3f, GLint, GLfloat, GLfloat, GLfloat)                                                 \
    X(void, GenVertexArrays, GLsizei, GLuint*)                                                           \
    X(void, BindVertexArray, GLuint)                                                                     \
    X(void, MultiDrawElements, GLenum, const GLsizei*, GLenum, const void* const*, GLsizei)              \
    X(void, DeleteVertexArrays, GLsizei, const GLuint*)                                                  \
    X(void, EnableVertexAttribArray, GLuint)                                                             \
    X(void, VertexAttribPointer, GLuint, GLint, GLenum, GLboolean, GLsizei, const void*)                 \
    X(void, VertexAttribDivisor, GLuint, GLuint)                                                         \
    X(void, DrawArraysInstanced, GLenum, GLint, GLsizei, GLsizei)                                        \
    X(void, GetQueryObjectuiv, GLuint, GLenum, GLuint*)                                                  \
    X(void, GenQueries, GLsizei, GLuint*)                                                                \
    X(void, DeleteQueries, GLsizei, const GLuint*)                                                       \
    X(void, BeginQuery, GLenum, GLuint)                                                                  \
    X(void, EndQuery, GLenum)                                                                            \
    X(void, BeginConditionalRender, GLuint, GLenum)                                                      \
    X(void, EndConditionalRender)                                                                        \
    X(void, GenBuffers, GLsizei, GLuint*)                                                                \
    X(void, BindBuffer, GLenum, GLuint)                                                                  \
    X(void, BufferData, GLenum, ptrdiff_t, const void*, GLenum)                                          \
    X(void, BufferSubData, GLenum, ptrdiff_t, ptrdiff_t, const void*)                                   \
    X(void, DeleteBuffers, GLsizei, const GLuint*)                                                       \
    X(void, TexImage3D, GLenum, GLint, GLint, GLsizei, GLsizei, GLsizei, GLint, GLenum, GLenum,          \
      const void*)                                                                                       \
    X(void, GenerateMipmap, GLenum)                                                                      \
    X(void, ActiveTexture, GLenum)                                                                       \
    X(void, GenFramebuffers, GLsizei, GLuint*)                                                           \
    X(void, BindFramebuffer, GLenum, GLuint)                                                             \
    X(void, BlitFramebuffer, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLbitfield, GLenum) \
    X(void, FramebufferTexture2D, GLenum, GLenum, GLenum, GLuint, GLint)                                 \
    X(GLenum, CheckFramebufferStatus, GLenum)                                                            \
    X(void, DeleteFramebuffers, GLsizei, const GLuint*)
#define DECLARE(ret, fn, ...) inline ret(APIENTRY* fn)(__VA_ARGS__) = nullptr;
SKYBOX_GL_FUNCTIONS(DECLARE)
#undef DECLARE
inline constexpr GLenum texture0 = 0x84C0, framebuffer = 0x8D40, clampEdge = 0x812F;
void start();
void swapInterval(int interval);
bool reversedZ();
void cameraDepth(bool enable);
struct Program {
    GLuint id = 0;
    void init(const char* vertex, const char* fragment);
    ~Program() {
        if (id)
            DeleteProgram(id);
    }
    void use() const { UseProgram(id); }
    void set(const char* key, int value) const { Uniform1i(GetUniformLocation(id, key), value); }
    void set(const char* key, double value) const {
        Uniform1f(GetUniformLocation(id, key), float(value));
    }
    void set(const char* key, Vec v) const {
        Uniform3f(GetUniformLocation(id, key), float(v.x), float(v.y), float(v.z));
    }
};
struct Geometry {
    GLuint vao = 0, buffers[2]{};
    GLsizei count = 0;
    Geometry() = default;
    Geometry(const Geometry&) = delete;
    Geometry& operator=(const Geometry&) = delete;
    void upload(const Mesh&);
    // Write only to an inactive terrain buffer. The caller publishes it when complete.
    bool stream(const Mesh&, size_t& offset, size_t budget);
    void draw() const;
    void release();
    ~Geometry();
private:
    size_t capacity[2]{};
    void bind();
};
struct Sprays {
    GLuint vao=0, buffer=0;
    size_t capacity=0;
    bool stream(const std::vector<PlantCard>&,size_t& offset,size_t budget);
    void draw(uint32_t first,uint32_t count) const;
    ~Sprays();
};
struct Shadow {
    GLuint fbo = 0, depth = 0;
    int res = 0;
    void init(int resolution);
    ~Shadow();
};
} // namespace skybox::gl
