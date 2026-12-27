#pragma once

/*!
 * @file vita_gl.h
 * OpenGL functions for the PS Vita, from vitaGL.
 * This is included instead of glad (see gl_api.h). It adds what the renderer needs and vitaGL
 * doesn't have. Functions of vitaGL that need changes are replaced with a macro.
 */

#include <string>
#include <vector>
#include <vitaGL.h>

#include "common/common_types.h"
#include "common/util/Timer.h"

#ifndef GLAPIENTRY
#define GLAPIENTRY
#endif

// Constants that are missing in vitaGL.
#define VITA_GL_CONSTANT(name, value) constexpr GLenum name = value
VITA_GL_CONSTANT(GL_COLOR, 0x1800);
VITA_GL_CONSTANT(GL_CONSTANT_COLOR, 0x8001);
VITA_GL_CONSTANT(GL_CONSTANT_ALPHA, 0x8003);
VITA_GL_CONSTANT(GL_ONE_MINUS_CONSTANT_ALPHA, 0x8004);
VITA_GL_CONSTANT(GL_DEPTH_STENCIL, 0x84F9);
VITA_GL_CONSTANT(GL_FRAMEBUFFER_INCOMPLETE_ATTACHMENT, 0x8CD6);
VITA_GL_CONSTANT(GL_FRAMEBUFFER_INCOMPLETE_DRAW_BUFFER, 0x8CDB);
VITA_GL_CONSTANT(GL_FRAMEBUFFER_INCOMPLETE_READ_BUFFER, 0x8CDC);
VITA_GL_CONSTANT(GL_FRAMEBUFFER_UNSUPPORTED, 0x8CDD);
VITA_GL_CONSTANT(GL_FRAMEBUFFER_INCOMPLETE_MULTISAMPLE, 0x8D56);
VITA_GL_CONSTANT(GL_FRAMEBUFFER_INCOMPLETE_LAYER_TARGETS, 0x8DA8);
VITA_GL_CONSTANT(GL_FRAMEBUFFER_UNDEFINED, 0x8219);
VITA_GL_CONSTANT(GL_INT_2_10_10_10_REV, 0x8D9F);
VITA_GL_CONSTANT(GL_MAX_SAMPLES, 0x8D57);
VITA_GL_CONSTANT(GL_MAX_TEXTURE_MAX_ANISOTROPY, 0x84FF);
VITA_GL_CONSTANT(GL_TEXTURE_MAX_ANISOTROPY, 0x84FE);
VITA_GL_CONSTANT(GL_PRIMITIVE_RESTART, 0x8F9D);
VITA_GL_CONSTANT(GL_READ_BUFFER, 0x0C02);
VITA_GL_CONSTANT(GL_TEXTURE20, 0x84D4);
VITA_GL_CONSTANT(GL_TEXTURE_2D_MULTISAMPLE, 0x9100);
VITA_GL_CONSTANT(GL_TEXTURE_WIDTH, 0x1000);
VITA_GL_CONSTANT(GL_TEXTURE_HEIGHT, 0x1001);
VITA_GL_CONSTANT(GL_TEXTURE_MAX_LEVEL, 0x813D);
VITA_GL_CONSTANT(GL_UNIFORM_BUFFER_OFFSET_ALIGNMENT, 0x8A34);
VITA_GL_CONSTANT(GL_UNSIGNED_INT_24_8, 0x84FA);
#undef VITA_GL_CONSTANT

namespace vita_gl {

// Starts vitaGL. This stops with a message if the shader compiler of the console isn't installed.
void init(int width, int height);
// False only when testing in an emulator, which can't run the shader compiler. Nothing is drawn.
bool can_draw();
// half_rate: show this frame for at least 1/30 s
void swap_buffers(bool half_rate);

/*!
 * Measure what the time is spent on. The averages are written to the log.
 */
void add_time(const std::string& name, double seconds);

/*!
 * Measure how long the rest of the block takes.
 */
class ScopedTime {
 public:
  explicit ScopedTime(const char* name) : m_name(name) {}
  ScopedTime(const ScopedTime&) = delete;
  ScopedTime& operator=(const ScopedTime&) = delete;
  ~ScopedTime() { add_time(m_name, m_timer.getSeconds()); }

 private:
  const char* m_name;
  Timer m_timer;
};

/*!
 * Also write to the log how much time the thread that calls this uses.
 */
void add_this_thread(const std::string& name);
// Number of bytes that are free in the video memory and in the main memory of vitaGL.
void get_free_memory(u32* vram, u32* ram);

void enable(GLenum cap);
void disable(GLenum cap);
void get_integer(GLenum name, GLint* value);
void get_float(GLenum name, GLfloat* value);
void tex_parameter_i(GLenum target, GLenum name, GLint value);
void tex_parameter_f(GLenum target, GLenum name, GLfloat value);
void active_texture(GLenum unit);
void bind_vertex_array(GLuint vao);
void bind_buffer(GLenum target, GLuint buffer);
void delete_buffers(GLsizei count, const GLuint* buffers);
void delete_vertex_arrays(GLsizei count, const GLuint* vaos);
void buffer_data(GLenum target, GLsizeiptr size, const void* data, GLenum usage);

/*!
 * Like glBufferData with GL_ELEMENT_ARRAY_BUFFER, but the GPU reads the indices directly, which
 * makes glMultiDrawElements a lot faster. Other draws can't use this buffer. The indices can't have
 * the restart index, see static_strips.h.
 */
void set_static_indices(const std::vector<u32>& indices);
void buffer_sub_data(GLenum target, GLintptr offset, GLsizeiptr size, const void* data);
void draw_elements(GLenum mode, GLsizei count, GLenum type, const void* offset);
void draw_elements_instanced(GLenum mode,
                             GLsizei count,
                             GLenum type,
                             const void* offset,
                             GLsizei instances);
void multi_draw_elements(GLenum mode,
                         const GLsizei* counts,
                         GLenum type,
                         const void* const* offsets,
                         GLsizei draw_count);
void draw_arrays(GLenum mode, GLint first, GLsizei count);
void draw_arrays_instanced(GLenum mode, GLint first, GLsizei count, GLsizei instances);
void bind_texture(GLenum target, GLuint texture);
void delete_textures(GLsizei count, const GLuint* textures);

/*!
 * Replace the first bytes of the texture that was bound last. The rest of the texture becomes
 * undefined. This is a lot faster than glTexSubImage2D for textures that change every frame.
 */
void update_dynamic_texture(size_t size, const void* pixels);
GLint get_uniform_location(GLuint program, const char* name);
void bind_framebuffer(GLenum target, GLuint framebuffer);
void uniform_1i(GLint location, GLint value);
void uniform_1f(GLint location, GLfloat value);
void use_program(GLuint program);
void blend_func_separate(GLenum src_rgb, GLenum dst_rgb, GLenum src_a, GLenum dst_a);
void clear_color_buffer(const float* color);
// Called for functions that jak 1 doesn't use.
[[noreturn]] void unsupported(const char* name);

}  // namespace vita_gl

#define glEnable vita_gl::enable
#define glDisable vita_gl::disable
#define glGetIntegerv vita_gl::get_integer
#define glGetFloatv vita_gl::get_float
#define glTexParameteri vita_gl::tex_parameter_i
#define glTexParameterf vita_gl::tex_parameter_f
#define glActiveTexture vita_gl::active_texture
#define glBindVertexArray vita_gl::bind_vertex_array
#define glBindBuffer vita_gl::bind_buffer
#define glDeleteBuffers vita_gl::delete_buffers
#define glDeleteVertexArrays vita_gl::delete_vertex_arrays
#define glBufferData vita_gl::buffer_data
#define glBufferSubData vita_gl::buffer_sub_data
#define glDrawElements vita_gl::draw_elements
#define glDrawElementsInstanced vita_gl::draw_elements_instanced
#define glMultiDrawElements vita_gl::multi_draw_elements
#define glDrawArrays vita_gl::draw_arrays
#define glDrawArraysInstanced vita_gl::draw_arrays_instanced
#define glBindTexture vita_gl::bind_texture
#define glDeleteTextures vita_gl::delete_textures
#define glGetUniformLocation vita_gl::get_uniform_location
#define glBindFramebuffer vita_gl::bind_framebuffer
#define glUniform1i vita_gl::uniform_1i
#define glUniform1f vita_gl::uniform_1f
#define glUseProgram vita_gl::use_program
#define glBlendFuncSeparate vita_gl::blend_func_separate
#define glBlendFunc(src, dst) vita_gl::blend_func_separate(src, dst, src, dst)

// The same as four bytes on a little endian CPU, and vitaGL only knows the bytes.
#undef GL_UNSIGNED_INT_8_8_8_8_REV
#define GL_UNSIGNED_INT_8_8_8_8_REV GL_UNSIGNED_BYTE

// The renderer only uses UINT32_MAX, see draw_elements.
#define glPrimitiveRestartIndex(index) ((void)(index))
// The only constant color is 0.5, see blend_func_separate.
#define glBlendColor(r, g, b, a) ((void)0)
#define glColorMaski(buffer, r, g, b, a) glColorMask(r, g, b, a)
#define glClearBufferfv(buffer, index, value) vita_gl::clear_color_buffer(value)
// There is only one color buffer
#define glDrawBuffers(count, buffers) ((void)(buffers))
#define glRenderbufferStorageMultisample(target, samples, format, w, h) \
  glRenderbufferStorage(target, format, w, h)
#define glTexImage2DMultisample(...) vita_gl::unsupported("glTexImage2DMultisample")
#define glGetTexImage(...) vita_gl::unsupported("glGetTexImage")
#define glGetTexLevelParameteriv(...) vita_gl::unsupported("glGetTexLevelParameteriv")
#define glUniform1uiv(...) vita_gl::unsupported("glUniform1uiv")
#define glVertexAttribIPointer
#define glUniform1ui
