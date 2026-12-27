/*!
 * @file vita_gl.cpp
 * The parts of OpenGL that the renderer needs, and vitaGL doesn't have.
 *
 * The biggest difference is in index buffers. The GPU has no primitive restart, so the triangle
 * strips of every draw are joined to a single one. The CPU can't read quickly from memory of
 * the GPU, so most index buffers are never uploaded. They stay in normal memory, and vitaGL copies
 * the indices of every draw. The exception are the triangles of levels, see set_static_indices.
 */

#include "vita_gl.h"

#include <algorithm>
#include <array>
#include <cstring>
#include <malloc.h>
#include <map>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <vector>

#include "common/goal_constants.h"
#include "common/log/log.h"
#include "common/util/Assert.h"
#include "common/util/Timer.h"

#include "game/system/vita/vita_main.h"
#include <psp2/display.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>

#include "fmt/format.h"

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
#undef glBindTexture
#undef glDeleteTextures
#undef glGetUniformLocation
#undef glBindFramebuffer
#undef glUniform1i
#undef glUniform1f
#undef glUseProgram
#undef glBlendFuncSeparate

// the context of vitaGL
extern "C" SceGxmContext* gxm_context;

namespace vita_gl {
namespace {
constexpr u32 kRestartIndex = UINT32_MAX;

struct IndexBuffer {
  std::vector<u32> data;
  // Only for the triangles of a level, see set_static_indices. The GPU can read this.
  const u32* gpu_data = nullptr;
  size_t gpu_count = 0;
};

std::unordered_map<GLuint, IndexBuffer> g_index_buffers;
std::unordered_map<GLuint, GLuint> g_index_buffer_of_vao;
GLuint g_vao = 0;
// Indices for the next draw. A vector would first fill the memory with zeros, which is slow.
struct IndexList {
  std::unique_ptr<u32[]> data;
  size_t size = 0;
  size_t capacity = 0;

  // Get a pointer to the end of the list, with space for more indices.
  u32* reserve(size_t count) {
    if (size + count > capacity) {
      capacity = std::max(size + count, capacity * 2);
      auto new_data = std::make_unique_for_overwrite<u32[]>(capacity);
      std::copy(data.get(), data.get() + size, new_data.get());
      data = std::move(new_data);
    }
    return data.get() + size;
  }
} g_indices;

// The last values of uniform_1i and uniform_1f
struct CachedUniform {
  GLint location = 0;
  u32 value = 0;
};
std::array<CachedUniform, 512> g_uniform_cache;

// The memory of a texture that changes every frame. The GPU may still read the last ones.
struct DynamicTexture {
  static constexpr int kNumBuffers = 4;
  std::array<void*, kNumBuffers> buffers = {};
  size_t size = 0;
  int next = 0;
};
std::unordered_map<GLuint, DynamicTexture> g_dynamic_textures;
GLuint g_last_bound_texture = 0;

struct UniformLocation {
  std::string name;
  GLint location;
};
// By program and address of the name. The names are nearly always literals.
std::unordered_map<u64, UniformLocation> g_uniform_locations;

bool g_can_draw = true;
GLuint g_program = 0;

struct ThreadTime {
  std::string name;
  SceUID id;
  u64 last_clocks;
};

std::mutex g_times_mutex;
std::vector<ThreadTime> g_threads;
std::map<std::string, double> g_times;
u64 g_index_count = 0;
u64 g_draw_count = 0;
double g_draw_seconds = 0;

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
 * Add the triangles of a draw to g_indices. All the strips become a single one: repeating the
 * last index of a strip and the first index of the next makes triangles without an area in between.
 * That can turn around the triangles of a strip, but the renderer always draws both sides.
 */
void add_indices(GLenum mode, const u32* indices, size_t count) {
  if (mode == GL_TRIANGLES) {
    memcpy(g_indices.reserve(count), indices, count * sizeof(u32));
    g_indices.size += count;
    return;
  }
  ASSERT(mode == GL_TRIANGLE_STRIP);

  // The shortest strip has 3 indices and a restart, and becomes 5 indices.
  u32* dst = g_indices.reserve(count * 2 + 2);
  const u32* const list_begin = g_indices.data.get();
  const u32* const end = indices + count;
  while (indices < end) {
    const u32* strip_end = indices;
    while (strip_end < end && *strip_end != kRestartIndex) {
      strip_end++;
    }
    if (strip_end - indices >= 3) {
      if (dst != list_begin) {
        dst[0] = dst[-1];
        dst[1] = indices[0];
        dst += 2;
      }
      memcpy(dst, indices, (strip_end - indices) * sizeof(u32));
      dst += strip_end - indices;
    }
    indices = strip_end + 1;
  }
  g_indices.size = dst - list_begin;
}

void add_indices_from_buffer(GLenum mode, GLsizei count, GLenum type, const void* offset) {
  ASSERT(type == GL_UNSIGNED_INT);
  const auto& buffer = current_index_buffer();
  const size_t first = (uintptr_t)offset / sizeof(u32);
  ASSERT(first + count <= buffer.data.size());
  add_indices(mode, buffer.data.data() + first, count);
}

void draw_indices(GLenum mode) {
  if (has_program() && g_indices.size > 0) {
    g_index_count += g_indices.size;
    g_draw_count++;
    Timer timer;
    glDrawElements(mode, g_indices.size, GL_UNSIGNED_INT, g_indices.data.get());
    g_draw_seconds += timer.getSeconds();
  }
}

/*!
 * Draw from a buffer that the GPU can read. Only the first draw needs vitaGL, which sets everything
 * up. The next ones have the same state, so all that they need is a command for the GPU.
 */
void multi_draw_static(GLenum mode,
                       const GLsizei* counts,
                       const void* const* offsets,
                       GLsizei draw_count) {
  if (!has_program()) {
    return;
  }
  // Drawing a few invisible triangles is faster than another draw.
  constexpr size_t kMaxGap = 96;

  const auto& buffer = current_index_buffer();
  const auto primitive =
      mode == GL_TRIANGLES ? SCE_GXM_PRIMITIVE_TRIANGLES : SCE_GXM_PRIMITIVE_TRIANGLE_STRIP;
  Timer timer;
  bool first_draw = true;
  for (GLsizei i = 0; i < draw_count;) {
    const size_t begin = (uintptr_t)offsets[i] / sizeof(u32);
    size_t end = begin + counts[i];
    for (i++; i < draw_count; i++) {
      const size_t next = (uintptr_t)offsets[i] / sizeof(u32);
      if (next < end || next - end > kMaxGap) {
        break;
      }
      end = next + counts[i];
    }
    ASSERT(end <= buffer.gpu_count);
    if (end == begin) {
      continue;
    }

    if (first_draw) {
      first_draw = false;
      glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g_index_buffer_of_vao[g_vao]);
      glDrawElements(mode, end - begin, GL_UNSIGNED_INT, (void*)(begin * sizeof(u32)));
      glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    } else {
      sceGxmDraw(gxm_context, primitive, SCE_GXM_INDEX_FORMAT_U32, buffer.gpu_data + begin,
                 end - begin);
    }
    g_index_count += end - begin;
    g_draw_count++;
  }
  g_draw_seconds += timer.getSeconds();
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
  add_this_thread("renderer");
  u32 vram, ram;
  get_free_memory(&vram, &ram);
  lg::info("vitaGL has {} kB of video memory and {} kB of main memory", vram / 1024, ram / 1024);
}

bool can_draw() {
  return g_can_draw;
}

void add_time(const std::string& name, double seconds) {
  std::lock_guard<std::mutex> lock(g_times_mutex);
  g_times[name] += seconds;
}

void add_this_thread(const std::string& name) {
  std::lock_guard<std::mutex> lock(g_times_mutex);
  g_threads.push_back({name, sceKernelGetThreadId(), 0});
}

/*!
 * Log how much of a processor core every thread used in the last seconds.
 */
void log_threads(double seconds) {
  std::lock_guard<std::mutex> lock(g_times_mutex);
  std::string text;
  for (auto& thread : g_threads) {
    SceKernelThreadInfo info = {};
    info.size = sizeof(info);
    if (sceKernelGetThreadInfo(thread.id, &info) >= 0) {
      // microseconds
      const u64 clocks = info.runClocks;
      text +=
          fmt::format(" {} {:.0f}%,", thread.name, (clocks - thread.last_clocks) / seconds / 1e4);
      thread.last_clocks = clocks;
    }
  }
  lg::info("threads:{}", text);
}

void log_times(int frames) {
  std::vector<std::pair<double, std::string>> times;
  {
    std::lock_guard<std::mutex> lock(g_times_mutex);
    for (const auto& [name, seconds] : g_times) {
      times.emplace_back(seconds * 1000 / frames, name);
    }
    g_times.clear();
  }
  std::sort(times.rbegin(), times.rend());

  constexpr double kMinTime = 0.3;
  std::string text;
  for (const auto& [ms, name] : times) {
    if (ms >= kMinTime) {
      text += fmt::format(" {} {:.1f},", name, ms);
    }
  }
  lg::info("ms per frame:{} indices {}, draws {}", text, g_index_count / frames,
           g_draw_count / frames);
  g_index_count = 0;
  g_draw_count = 0;
}

void swap_buffers(bool half_rate) {
  static bool first = true;
  if (first) {
    // until now the screen showed the progress of the shaders
    first = false;
    vita_stop_screen_log();
  }

  constexpr int kFramesPerMessage = 200;
  static Timer timer;
  static int frame = 0;
  frame++;

  if (frame % kFramesPerMessage == kFramesPerMessage / 2) {
    // This is slow, so only do it once in a while: if it takes long, the GPU is what's slow.
    Timer gpu_timer;
    glFinish();
    lg::info("The GPU needed {:.1f} ms more than the CPU", gpu_timer.getMs());
  }

  Timer swap_timer;
  static int last_vcount = 0;
  while (half_rate && (u32)(sceDisplayGetVcount() - last_vcount) < 2) {
    sceDisplayWaitVblankStart();
  }
  last_vcount = sceDisplayGetVcount();
  vglSwapBuffers(GL_FALSE);
  // don't depend on what the GPU keeps between scenes
  g_uniform_cache.fill({});
  add_time("swap", swap_timer.getSeconds());
  add_time("(all glDrawElements)", g_draw_seconds);
  g_draw_seconds = 0;

  // there's no other way to measure this on the console
  if (frame % kFramesPerMessage == 0) {
    u32 vram, ram;
    get_free_memory(&vram, &ram);
    const auto heap = mallinfo();
    lg::info("{:.1f} fps, heap {} kB used, {} kB free, vitaGL {} + {} kB free",
             kFramesPerMessage / timer.getSeconds(), heap.uordblks / 1024, heap.fordblks / 1024,
             vram / 1024, ram / 1024);
    log_times(kFramesPerMessage);
    log_threads(timer.getSeconds());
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
    ASSERT(!buffer.gpu_data);
    buffer.data.resize(size / sizeof(u32));
    if (data) {
      memcpy(buffer.data.data(), data, size);
    }
  } else if (size > 0) {
    glBufferData(target, size, data, usage);
  }
}

void buffer_sub_data(GLenum target, GLintptr offset, GLsizeiptr size, const void* data) {
  if (target == GL_ELEMENT_ARRAY_BUFFER) {
    auto& buffer = current_index_buffer();
    ASSERT((size_t)(offset + size) <= buffer.data.size() * sizeof(u32));
    memcpy((u8*)buffer.data.data() + offset, data, size);
  } else if (size > 0) {
    glBufferSubData(target, offset, size, data);
  }
}

void set_static_indices(const std::vector<u32>& indices) {
  if (indices.empty()) {
    return;
  }
  const GLuint id = g_index_buffer_of_vao[g_vao];
  auto& buffer = current_index_buffer();
  glNamedBufferData(id, indices.size() * sizeof(u32), indices.data(), GL_STATIC_DRAW);
  buffer.gpu_data = (const u32*)glMapNamedBuffer(id, GL_WRITE_ONLY);
  glUnmapNamedBuffer(id);
  ASSERT(buffer.gpu_data);
  buffer.gpu_count = indices.size();
}

void draw_elements(GLenum mode, GLsizei count, GLenum type, const void* offset) {
  g_indices.size = 0;
  add_indices_from_buffer(mode, count, type, offset);
  draw_indices(mode);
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
  if (!g_can_draw || !program) {
    return -1;
  }
  // The renderers do this for every draw, and it's slow in vitaGL: it compares lots of strings.
  auto& cached = g_uniform_locations[((u64)program << 32) | (uintptr_t)name];
  if (cached.name != name) {
    cached.name = name;
    cached.location = glGetUniformLocation(program, name);
  }
  return cached.location;
}

/*!
 * Returns false if the uniform already has this value. The renderers set the same values for every
 * draw, and after each change vitaGL copies all uniforms of the shader for the next draw.
 */
static bool update_uniform(GLint location, u32 value) {
  if (location == -1 || location == 0) {
    return false;
  }
  // locations are addresses
  auto& cached = g_uniform_cache[((u32)location * 2654435761u) >> 23];
  if (cached.location == location && cached.value == value) {
    return false;
  }
  cached.location = location;
  cached.value = value;
  return true;
}

void bind_framebuffer(GLenum target, GLuint framebuffer) {
  glBindFramebuffer(target, framebuffer);
  g_uniform_cache.fill({});
}

void uniform_1i(GLint location, GLint value) {
  if (update_uniform(location, value)) {
    glUniform1i(location, value);
  }
}

void uniform_1f(GLint location, GLfloat value) {
  u32 bits;
  memcpy(&bits, &value, sizeof(bits));
  if (update_uniform(location, bits)) {
    glUniform1f(location, value);
  }
}

void bind_texture(GLenum target, GLuint texture) {
  g_last_bound_texture = texture;
  glBindTexture(target, texture);
}

void delete_textures(GLsizei count, const GLuint* textures) {
  for (GLsizei i = 0; i < count; i++) {
    const auto it = g_dynamic_textures.find(textures[i]);
    if (it != g_dynamic_textures.end()) {
      for (void* buffer : it->second.buffers) {
        vglLazyFree(buffer);
      }
      g_dynamic_textures.erase(it);
    }
  }
  glDeleteTextures(count, textures);
}

void update_dynamic_texture(size_t size, const void* pixels) {
  // In vitaGL this makes a copy of the texture, by reading from memory that's slow to read. There
  // is no need for the old colors, so switch between a few buffers instead.
  ASSERT(g_last_bound_texture);
  auto& texture = g_dynamic_textures[g_last_bound_texture];
  if (texture.size < size) {
    for (auto& buffer : texture.buffers) {
      if (buffer) {
        vglLazyFree(buffer);
      }
      buffer = vglForceAlloc(size, GL_TRUE);
      ASSERT(buffer);
    }
    texture.size = size;
  }
  void* buffer = texture.buffers[texture.next];
  texture.next = (texture.next + 1) % DynamicTexture::kNumBuffers;
  memcpy(buffer, pixels, size);
  sceGxmTextureSetData(vglGetGxmTexture(GL_TEXTURE_2D), buffer);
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
  g_indices.size = 0;
  add_indices_from_buffer(mode, count, type, offset);
  if (has_program() && g_indices.size > 0 && instances > 0) {
    glDrawElementsInstanced(mode, g_indices.size, GL_UNSIGNED_INT, g_indices.data.get(), instances);
  }
}

void multi_draw_elements(GLenum mode,
                         const GLsizei* counts,
                         GLenum type,
                         const void* const* offsets,
                         GLsizei draw_count) {
  if (current_index_buffer().gpu_data) {
    multi_draw_static(mode, counts, offsets, draw_count);
    return;
  }
  g_indices.size = 0;
  for (GLsizei i = 0; i < draw_count; i++) {
    add_indices_from_buffer(mode, counts[i], type, offsets[i]);
  }
  draw_indices(mode);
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
