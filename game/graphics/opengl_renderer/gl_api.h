#pragma once

/*!
 * @file gl_api.h
 * Includes the OpenGL functions.
 *
 * With OG_GLES_SHADERS, the renderer uses the shaders in shaders/vita. These only use features of
 * OpenGL ES 2 (no integer attributes, no 1D textures), for GPUs that can't run the normal shaders.
 * The option also works on PC, to compare the two sets of shaders.
 */

#ifdef __vita__
#include "game/system/vita/vita_gl.h"
#else
#include "third-party/glad/include/glad/glad.h"
#endif

// Measure how long the rest of the block takes, for the log.
#ifdef __vita__
#define OG_VITA_TIME(name) const vita_gl::ScopedTime vita_timer(name)
#else
#define OG_VITA_TIME(name)
#endif

#ifdef OG_GLES_SHADERS

// Integer attributes are converted to floats. There are no 32-bit integers, but they are only used
// for small numbers, so the lower half is enough.
#undef glVertexAttribIPointer
#define glVertexAttribIPointer(index, size, type, stride, pointer) \
  glVertexAttribPointer(index, size, (type) == GL_INT ? GL_SHORT : (type), GL_FALSE, stride, pointer)

#undef glUniform1ui
#define glUniform1ui(location, value) glUniform1i(location, value)

// 1D textures (only used for time of day colors) are 2D textures with 128 colors per row.
constexpr int kColorTextureWidth = 128;

inline void gles_tex_image_1d(int width, const void* data) {
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, kColorTextureWidth, width / kColorTextureWidth, 0, GL_RGBA,
               GL_UNSIGNED_BYTE, data);
}

// note: this always reads full rows from data.
inline void gles_tex_sub_image_1d(int width, const void* data) {
#ifdef __vita__
  vita_gl::update_dynamic_texture(width * 4, data);
#else
  glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, kColorTextureWidth,
                  (width + kColorTextureWidth - 1) / kColorTextureWidth, GL_RGBA, GL_UNSIGNED_BYTE,
                  data);
#endif
}

#undef GL_TEXTURE_1D
#define GL_TEXTURE_1D GL_TEXTURE_2D
#undef glTexImage1D
#define glTexImage1D(target, level, internal_format, width, border, format, type, data) \
  gles_tex_image_1d(width, data)
#undef glTexSubImage1D
#define glTexSubImage1D(target, level, x, width, format, type, data) \
  gles_tex_sub_image_1d(width, data)

#endif
