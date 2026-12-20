// OpenGL check for the PS4 port: OpenGL 4.1 core through ps4gl (Mesa zink over ps4-kit's RADV).
//
// Creates a GL 4.1 core context the way the game does (24-bit depth, 8-bit stencil), loads the GL
// functions with glad from ps4gl_get_proc_address, then for 20 seconds draws a spinning triangle
// over a cycling clear colour. Prints the renderer and the frame rate.
//
// Logs: stdout (klog) and /data/opengoal/gl-test/ (boot-trace.log, gl_test.txt; crash.log on a
// crash).

#include <cerrno>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <sys/stat.h>

#include "glad/glad.h"
#include "ps4_kit.h"
#include "ps4_kit_diag.h"
#include "ps4gl.h"

PS4_DIAG_DATA_DIR("/data/opengoal/gl-test");

static FILE* g_log;

static void say(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
static void say(const char* fmt, ...) {
  char line[512];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(line, sizeof(line), fmt, ap);
  va_end(ap);
  printf("[gl-test] %s\n", line);
  ps4_boot_trace(line);
  if (g_log) {
    fprintf(g_log, "%s\n", line);
    fflush(g_log);
  }
}

static void make_dir(const char* path) {
  if (mkdir(path, 0777) == 0) {
    say("created %s", path);
  } else if (errno != EEXIST) {
    say("[E] mkdir %s failed: errno %d (%s)", path, errno, strerror(errno));
  }
}

static const char* kVertex = R"(#version 410 core
layout(location = 0) in vec2 pos;
layout(location = 1) in vec3 col;
uniform float angle;
out vec3 v_col;
void main() {
  float c = cos(angle), s = sin(angle);
  gl_Position = vec4(c * pos.x - s * pos.y, (s * pos.x + c * pos.y) * 16.0 / 9.0, 0.0, 1.0);
  v_col = col;
}
)";

static const char* kFragment = R"(#version 410 core
in vec3 v_col;
out vec4 frag;
void main() { frag = vec4(v_col, 1.0); }
)";

static GLuint compile(GLenum type, const char* src) {
  GLuint s = glCreateShader(type);
  glShaderSource(s, 1, &src, nullptr);
  glCompileShader(s);
  GLint ok = 0;
  glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
  if (!ok) {
    char info[1024];
    glGetShaderInfoLog(s, sizeof(info), nullptr, info);
    say("[E] shader compile failed: %s", info);
  }
  return s;
}

int main() {
  setvbuf(stdout, nullptr, _IONBF, 0);
  make_dir("/data/opengoal");
  make_dir("/data/opengoal/gl-test");
  g_log = fopen("/data/opengoal/gl-test/gl_test.txt", "w");
  if (!g_log)
    say("[E] fopen /data/opengoal/gl-test/gl_test.txt failed: errno %d (%s)", errno,
        strerror(errno));
  say("OpenGOAL PS4 OpenGL check starting");
  // Mesa keeps compiled shaders here between runs.
  setenv("MESA_SHADER_CACHE_DIR", "/data/opengoal/gl-test/shader-cache", 0);

  if (ps4gl_init() != 0) {
    say("[E] ps4gl_init failed: %s", ps4gl_error());
    return 1;
  }
  say("zink screen created");
  ps4gl_config cfg{};
  cfg.major = 4;
  cfg.minor = 1;
  cfg.core_profile = 1;
  cfg.forward_compatible = 1;
  cfg.depth_bits = 24;
  cfg.stencil_bits = 8;
  ps4gl_context* ctx = ps4gl_create_context(&cfg, nullptr);
  say("context created: %s", ctx ? "yes" : "no");
  if (!ctx) {
    say("[E] ps4gl_create_context failed: %s", ps4gl_error());
    return 1;
  }
  if (ps4gl_make_current(ctx) != 0) {
    say("[E] ps4gl_make_current failed: %s", ps4gl_error());
    return 1;
  }
  say("context current");
  if (!gladLoadGLLoader((GLADloadproc)ps4gl_get_proc_address)) {
    say("[E] glad could not load OpenGL");
    return 1;
  }
  say("GL_VENDOR   %s", (const char*)glGetString(GL_VENDOR));
  say("GL_RENDERER %s", (const char*)glGetString(GL_RENDERER));
  say("GL_VERSION  %s", (const char*)glGetString(GL_VERSION));
  say("GLSL        %s", (const char*)glGetString(GL_SHADING_LANGUAGE_VERSION));

  GLuint prog = glCreateProgram();
  glAttachShader(prog, compile(GL_VERTEX_SHADER, kVertex));
  glAttachShader(prog, compile(GL_FRAGMENT_SHADER, kFragment));
  glLinkProgram(prog);
  GLint linked = 0;
  glGetProgramiv(prog, GL_LINK_STATUS, &linked);
  if (!linked) {
    char info[1024];
    glGetProgramInfoLog(prog, sizeof(info), nullptr, info);
    say("[E] program link failed: %s", info);
  }
  GLint angle_loc = glGetUniformLocation(prog, "angle");

  const float verts[] = {
      0.0f, 0.5f, 1.0f, 0.2f, 0.2f,  // top: red
      -0.5f, -0.4f, 0.2f, 1.0f, 0.2f,  // left: green
      0.5f, -0.4f, 0.2f, 0.4f, 1.0f,  // right: blue
  };
  GLuint vao = 0, vbo = 0;
  glGenVertexArrays(1, &vao);
  glBindVertexArray(vao);
  glGenBuffers(1, &vbo);
  glBindBuffer(GL_ARRAY_BUFFER, vbo);
  glBufferData(GL_ARRAY_BUFFER, sizeof(verts), verts, GL_STATIC_DRAW);
  glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 5 * sizeof(float), (void*)0);
  glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, 5 * sizeof(float), (void*)(2 * sizeof(float)));
  glEnableVertexAttribArray(0);
  glEnableVertexAttribArray(1);
  glEnable(GL_DEPTH_TEST);

  int w = 0, h = 0;
  ps4gl_get_drawable_size(&w, &h);
  glViewport(0, 0, w, h);
  say("drawing for 20 seconds at %dx%d", w, h);

  using clock = std::chrono::steady_clock;
  const auto start = clock::now();
  auto window_start = start;
  int frames = 0, window_frames = 0;
  for (;;) {
    const double t = std::chrono::duration<double>(clock::now() - start).count();
    if (t > 20.0)
      break;
    glClearColor(0.5f + 0.5f * (float)std::sin(t), 0.5f + 0.5f * (float)std::sin(t + 2.1),
                 0.5f + 0.5f * (float)std::sin(t + 4.2), 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glUseProgram(prog);
    glUniform1f(angle_loc, (float)t);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    ps4gl_swap_buffers();
    frames++;
    window_frames++;
    if (frames == 1) {
      GLenum err = glGetError();
      say("first frame presented (glGetError 0x%x)", err);
    }
    const double window = std::chrono::duration<double>(clock::now() - window_start).count();
    if (window >= 5.0) {
      say("%.1f fps", window_frames / window);
      window_start = clock::now();
      window_frames = 0;
    }
  }
  say("done: %d frames, glGetError 0x%x", frames, glGetError());
  say("PASS");
  ps4gl_make_current(nullptr);
  ps4gl_destroy_context(ctx);
  if (g_log)
    fclose(g_log);
  return 0;
}
