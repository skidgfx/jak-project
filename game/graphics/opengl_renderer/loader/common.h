#pragma once

#include "common/common_types.h"
#include "common/custom_data/Tfrag3Data.h"
#include "common/util/Timer.h"

#include "game/graphics/texture/TexturePool.h"

#include "game/graphics/opengl_renderer/gl_api.h"

/*!
 * Free the memory of a vector, or of an object with vectors. "vec = {}" doesn't do that: it picks
 * the assignment from an initializer list, which keeps the capacity.
 */
template <typename T>
void free_memory(T& object) {
  object = T();
}

/*!
 * Free the pixels of a texture that was uploaded, if nothing else reads them. The sky textures are
 * blended on the CPU (SkyBlendCPU), so small textures which are in the texture pool have to stay.
 */
inline void free_texture_data(tfrag3::Texture& tex) {
  constexpr int MAX_SKY_PIXELS = 64 * 64;
  if (!tex.load_to_pool || tex.w * tex.h > MAX_SKY_PIXELS) {
    free_memory(tex.data);
  }
}

struct LevelData {
  std::unique_ptr<tfrag3::Level> level;
  std::vector<GLuint> textures;
  u64 load_id = UINT64_MAX;

  struct TieOpenGL {
    GLuint vertex_buffer = 0;
    GLuint index_buffer = 0;
    bool has_wind = false;
    GLuint wind_indices = 0;
  };
  std::array<std::vector<TieOpenGL>, tfrag3::TIE_GEOS> tie_data;
  std::array<std::vector<GLuint>, tfrag3::TIE_GEOS> tfrag_vertex_data;
  std::vector<GLuint> shrub_vertex_data;
  GLuint collide_vertices = 0;

  GLuint merc_vertices = 0;
  GLuint merc_indices = 0;
  std::unordered_map<std::string, const tfrag3::MercModel*> merc_model_lookup;

  GLuint hfrag_vertices = 0;
  GLuint hfrag_indices = 0;

  int frames_since_last_used = 0;
};

struct MercRef {
  const tfrag3::MercModel* model = nullptr;
  u64 load_id = 0;
  const LevelData* level = nullptr;
  bool operator==(const MercRef& other) const {
    return model == other.model && load_id == other.load_id;
  }
};

struct LoaderInput {
  float time_budget = 4.5f;  // milliseconds per frame
  LevelData* lev_data;
  TexturePool* tex_pool;
  std::unordered_map<std::string, std::vector<MercRef>>* mercs;
};

class LoaderStage {
 public:
  LoaderStage(const std::string& name) : m_name(name) {}
  virtual bool run(Timer& timer, LoaderInput& data) = 0;
  virtual void reset() = 0;
  virtual ~LoaderStage() = default;
  const std::string& name() const { return m_name; }

 protected:
  std::string m_name;
};
