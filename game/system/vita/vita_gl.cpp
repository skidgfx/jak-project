/*!
 * @file vita_gl.cpp
 * The parts of OpenGL that the renderer needs, and vitaGL doesn't have.
 *
 * The biggest difference is in index buffers. The GPU has no primitive restart, so triangle strips
 * are converted to lists of triangles for every draw. The CPU can't read quickly from memory of
 * the GPU, so index buffers are never uploaded. They stay in normal memory, and vitaGL copies the
 * indices of every draw.
 */

#include "vita_gl.h"

#include <cstring>
#include <malloc.h>
#include <unordered_map>
#include <vector>

#include "common/goal_constants.h"
#include "common/log/log.h"
#include "common/util/Assert.h"
#include "common/util/Timer.h"

#include "game/system/vita/vita_main.h"

#include <psp2/kernel/sysmem.h>
#include <psp2/io/stat.h>

// use the original functions here
#undef glEnable
#undef glDisable
#undef glGetIntegerv
#undef glGetFloatv
#undef glTexParameteri
#undef glTexParameterf
#undef glActiveTexture
#undef glBindVertexArray
#undef glBindBuffer
#undef glDeleteBuffers
#undef glDeleteVertexArrays
#undef glBufferData
#undef glBufferSubData
#undef glDrawElements
#undef glDrawElementsInstanced
#undef glDrawArrays
#undef glDrawArraysInstanced
#undef glGetUniformLocation
#undef glUseProgram
#undef glBlendFuncSeparate

namespace vita_gl {
namespace {
constexpr u32 kRestartIndex = UINT32_MAX;

struct IndexBuffer {
  std::vector<u32> storage;
  // these point to storage, or to the data of a level (see set_static_indices)
  const u32* data = nullptr;
  size_t count = 0;
};

std::unordered_map<GLuint, IndexBuffer> g_index_buffers;
std::unordered_map<GLuint, GLuint> g_index_buffer_of_vao;
GLuint g_vao = 0;
std::vector<u32> g_triangles;
bool g_can_draw = true;
GLuint g_program = 0;

// Without a program nothing is drawn, see Shader::activate.
bool has_program() {
  return g_can_draw && g_program;
}

bool file_exists(const char* path) {
  SceIoStat stat;
  return sceIoGetstat(path, &stat) >= 0;
}

IndexBuffer& current_index_buffer() {
  const GLuint buffer = g_index_buffer_of_vao[g_vao];
  ASSERT(buffer);
  return g_index_buffers[buffer];
}

/*!
 * Add the triangles of a draw to g_triangles.
 */
void add_triangles(GLenum mode, const u32* indices, size_t count) {
  size_t out = g_triangles.size();
  if (mode == GL_TRIANGLES) {
    g_triangles.insert(g_triangles.end(), indices, indices + count);
    return;
  }
  ASSERT(mode == GL_TRIANGLE_STRIP);

  g_triangles.resize(out + count * 3);
  u32* dst = g_triangles.data() + out;
  u32 a = 0, b = 0;
  int in_strip = 0;
  for (size_t i = 0; i < count; i++) {
    const u32 c = indices[i];
    if (c == kRestartIndex) {
      in_strip = 0;
      continue;
    }
    if (in_strip >= 2 && a != b && b != c && a != c) {
      // every second triangle has the opposite order
      const bool odd = in_strip & 1;
      dst[0] = odd ? b : a;
      dst[1] = odd ? a : b;
      dst[2] = c;
      dst += 3;
    }
    a = b;
    b = c;
    in_strip++;
  }
  g_triangles.resize(dst - g_triangles.data());
}

void add_triangles_from_buffer(GLenum mode, GLsizei count, GLenum type, const void* offset) {
  ASSERT(type == GL_UNSIGNED_INT);
  const auto& buffer = current_index_buffer();
  const size_t first = (uintptr_t)offset / sizeof(u32);
  ASSERT(first + count <= buffer.count);
  add_triangles(mode, buffer.data + first, count);
}

void draw_triangles() {
  if (has_program() && !g_triangles.empty()) {
    glDrawElements(GL_TRIANGLES, g_triangles.size(), GL_UNSIGNED_INT, g_triangles.data());
  }
}

}  // namespace

void init(int width, int height) {
  if (file_exists(OG_CONSOLE_DATA_ROOT "/no-shaders.txt")) {
    lg::warn("Nothing is drawn, because of the file no-shaders.txt");
    g_can_draw = false;
  } else if (!file_exists("ur0:data/libshacccg.suprx") &&
             !file_exists("ur0:data/external/libshacccg.suprx")) {
    vita_show_error(
        "The game needs the shader compiler of the PS Vita, and it isn't installed.\n"
        "Install and start the app ShaRKF00D (it's on VitaDB), then start the game again.\n"
        "It creates the file ur0:data/libshacccg.suprx");
  }

  // the renderer changes the framebuffer often: for the sky, the ocean, eyes and more.
  vglSetupRenderTargetScenesNum(4, 8);
  // Leave memory for the game: vitaGL takes everything else now. The game still allocates the main
  // memory of the PS2, and some memory for its threads.
  constexpr int kRamForGame = EE_MAIN_MEM_SIZE + 24 * 1024 * 1024;
  vglSetShaderCachePath(OG_CONSOLE_DATA_ROOT "/shader_cache");
  SceKernelFreeMemorySizeInfo info = {};
  info.size = sizeof(info);
  const int error = sceKernelGetFreeMemorySize(&info);
  lg::info("Free memory: main {} kB, video {} kB, contiguous {} kB ({:x})", info.size_user / 1024,
           info.size_cdram / 1024, info.size_phycont / 1024, (u32)error);
  if (info.size_cdram > 0) {
    vglInitExtended(0, width, height, kRamForGame, SCE_GXM_MULTISAMPLE_NONE);
  } else {
    // Emulators may not know this. These are the sizes on a real Vita.
    vglInitWithCustomSizes(0, width, height, 64 * 1024 * 1024, 94 * 1024 * 1024, 26 * 1024 * 1024,
                           0, SCE_GXM_MULTISAMPLE_NONE);
  }
  u32 vram, ram;
  get_free_memory(&vram, &ram);
  lg::info("vitaGL has {} kB of video memory and {} kB of main memory", vram / 1024, ram / 1024);
}

bool can_draw() {
  return g_can_draw;
}

void swap_buffers() {
  static bool first = true;
  if (first) {
    // until now the screen showed the progress of the shaders
    first = false;
    vita_stop_screen_log();
  }
  vglSwapBuffers(GL_FALSE);

  // there's no other way to measure this on the console
  constexpr int kFramesPerMessage = 600;
  static Timer timer;
  static int frame = 0;
  if (++frame % kFramesPerMessage == 0) {
    u32 vram, ram;
    get_free_memory(&vram, &ram);
    const auto heap = mallinfo();
    lg::info("{:.1f} fps, heap {} kB used, {} kB free, vitaGL {} + {} kB free",
             kFramesPerMessage / timer.getSeconds(), heap.uordblks / 1024, heap.fordblks / 1024,
             vram / 1024, ram / 1024);
    timer.start();
  }
}

void get_free_memory(u32* vram, u32* ram) {
  *vram = vglMemFree(VGL_MEM_VRAM);
  *ram = vglMemFree(VGL_MEM_RAM);
}

void enable(GLenum cap) {
  if (cap != GL_PRIMITIVE_RESTART) {
    glEnable(cap);
  }
}

void disable(GLenum cap) {
  if (cap != GL_PRIMITIVE_RESTART) {
    glDisable(cap);
  }
}

void get_integer(GLenum name, GLint* value) {
  switch (name) {
    case GL_MAX_SAMPLES:
      *value = 1;
      break;
    case GL_UNIFORM_BUFFER_OFFSET_ALIGNMENT:
      *value = 64;
      break;
    default:
      glGetIntegerv(name, value);
  }
}

void get_float(GLenum name, GLfloat* value) {
  if (name == GL_MAX_TEXTURE_MAX_ANISOTROPY) {
    *value = 1;
  } else {
    glGetFloatv(name, value);
  }
}

void tex_parameter_i(GLenum target, GLenum name, GLint value) {
  if (name != GL_TEXTURE_MAX_LEVEL) {
    glTexParameteri(target, name, value);
  }
}

void tex_parameter_f(GLenum target, GLenum name, GLfloat value) {
  if (name != GL_TEXTURE_MAX_ANISOTROPY) {
    glTexParameterf(target, name, value);
  }
}

void active_texture(GLenum unit) {
  // There are only 16 units. Unit 20 is the texture of the direct renderer, see also Shader.cpp.
  const u32 index = unit - GL_TEXTURE0;
  glActiveTexture(GL_TEXTURE0 + (index >= 16 ? index - 9 : index));
}

void bind_vertex_array(GLuint vao) {
  g_vao = vao;
  glBindVertexArray(vao);
}

void bind_buffer(GLenum target, GLuint buffer) {
  if (target == GL_ELEMENT_ARRAY_BUFFER) {
    // vitaGL never knows about index buffers.
    g_index_buffer_of_vao[g_vao] = buffer;
  } else {
    glBindBuffer(target, buffer);
  }
}

void delete_buffers(GLsizei count, const GLuint* buffers) {
  for (GLsizei i = 0; i < count; i++) {
    g_index_buffers.erase(buffers[i]);
  }
  glDeleteBuffers(count, buffers);
}

void delete_vertex_arrays(GLsizei count, const GLuint* vaos) {
  for (GLsizei i = 0; i < count; i++) {
    g_index_buffer_of_vao.erase(vaos[i]);
  }
  glDeleteVertexArrays(count, vaos);
}

void buffer_data(GLenum target, GLsizeiptr size, const void* data, GLenum usage) {
  if (target == GL_ELEMENT_ARRAY_BUFFER) {
    auto& buffer = current_index_buffer();
    buffer.storage.resize(size / sizeof(u32));
    if (data) {
      memcpy(buffer.storage.data(), data, size);
    }
    buffer.data = buffer.storage.data();
    buffer.count = buffer.storage.size();
  } else if (size > 0) {
    glBufferData(target, size, data, usage);
  }
}

void buffer_sub_data(GLenum target, GLintptr offset, GLsizeiptr size, const void* data) {
  if (target == GL_ELEMENT_ARRAY_BUFFER) {
    auto& buffer = current_index_buffer();
    ASSERT((size_t)(offset + size) <= buffer.storage.size() * sizeof(u32));
    memcpy((u8*)buffer.storage.data() + offset, data, size);
  } else if (size > 0) {
    glBufferSubData(target, offset, size, data);
  }
}

void set_static_indices(const std::vector<u32>& indices) {
  auto& buffer = current_index_buffer();
  buffer.storage = std::vector<u32>();
  buffer.data = indices.data();
  buffer.count = indices.size();
}

void draw_elements(GLenum mode, GLsizei count, GLenum type, const void* offset) {
  g_triangles.clear();
  add_triangles_from_buffer(mode, count, type, offset);
  draw_triangles();
}

void draw_arrays(GLenum mode, GLint first, GLsizei count) {
  if (has_program() && count > 0) {
    glDrawArrays(mode, first, count);
  }
}

void draw_arrays_instanced(GLenum mode, GLint first, GLsizei count, GLsizei instances) {
  if (has_program() && count > 0 && instances > 0) {
    glDrawArraysInstanced(mode, first, count, instances);
  }
}

GLint get_uniform_location(GLuint program, const char* name) {
  return g_can_draw && program ? glGetUniformLocation(program, name) : -1;
}

void use_program(GLuint program) {
  g_program = program;
  if (has_program()) {
    glUseProgram(program);
  }
}

void draw_elements_instanced(GLenum mode,
                             GLsizei count,
                             GLenum type,
                             const void* offset,
                             GLsizei instances) {
  g_triangles.clear();
  add_triangles_from_buffer(mode, count, type, offset);
  if (has_program() && !g_triangles.empty() && instances > 0) {
    glDrawElementsInstanced(GL_TRIANGLES, g_triangles.size(), GL_UNSIGNED_INT, g_triangles.data(),
                            instances);
  }
}

void multi_draw_elements(GLenum mode,
                         const GLsizei* counts,
                         GLenum type,
                         const void* const* offsets,
                         GLsizei draw_count) {
  g_triangles.clear();
  for (GLsizei i = 0; i < draw_count; i++) {
    add_triangles_from_buffer(mode, counts[i], type, offsets[i]);
  }
  draw_triangles();
}

void blend_func_separate(GLenum src_rgb, GLenum dst_rgb, GLenum src_a, GLenum dst_a) {
  // The GPU has no constant blend color. The game only uses it to mix half of both colors.
  // TODO: this is only right if the alpha is 0.5
  auto convert = [](GLenum factor, GLenum replacement) {
    return factor == GL_CONSTANT_COLOR || factor == GL_CONSTANT_ALPHA ||
                   factor == GL_ONE_MINUS_CONSTANT_ALPHA
               ? replacement
               : factor;
  };
  glBlendFuncSeparate(convert(src_rgb, GL_SRC_ALPHA), convert(dst_rgb, GL_ONE_MINUS_SRC_ALPHA),
                      convert(src_a, GL_SRC_ALPHA), convert(dst_a, GL_ONE_MINUS_SRC_ALPHA));
}

void clear_color_buffer(const float* color) {
  glClearColor(color[0], color[1], color[2], color[3]);
  glClear(GL_COLOR_BUFFER_BIT);
}

void unsupported(const char* name) {
  lg::error("{} is not supported on the PS Vita", name);
  ASSERT_NOT_REACHED();
}

}  // namespace vita_gl
