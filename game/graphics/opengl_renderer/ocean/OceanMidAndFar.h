#pragma once

#include "game/graphics/opengl_renderer/BucketRenderer.h"
#include "game/graphics/opengl_renderer/DirectRenderer.h"
#include "game/graphics/opengl_renderer/RenderWorker.h"
#include "game/graphics/opengl_renderer/ocean/OceanEnvmap.h"
#include "game/graphics/opengl_renderer/ocean/OceanMid.h"
#include "game/graphics/opengl_renderer/ocean/OceanMidWorker.h"
#include "game/graphics/opengl_renderer/ocean/OceanTexture.h"
#include "game/graphics/opengl_renderer/opengl_utils.h"

/*!
 * OceanMidAndFar is the handler for the first ocean bucket.
 * This bucket runs three renderers:
 * - ocean-texture (handled by the OceanTexture C++ class)
 * - ocean-far (handled by this class, it's very simple)
 * - ocean-mid (handled by the C++ OceanMid class)
 */
class OceanMidAndFar : public BucketRenderer {
 public:
  OceanMidAndFar(const std::string& name, int my_id);
  void render(DmaFollower& dma, SharedRenderState* render_state, ScopedProfilerNode& prof) override;
  void render_jak1(DmaFollower& dma, SharedRenderState* render_state, ScopedProfilerNode& prof);
  void render_jak2(DmaFollower& dma, SharedRenderState* render_state, ScopedProfilerNode& prof);
  void render_jakx(DmaFollower& dma, SharedRenderState* render_state, ScopedProfilerNode& prof);
  void render_jakx_viewport(DmaFollower& dma,
                            SharedRenderState* render_state,
                            ScopedProfilerNode& prof);
  /*!
   * Start with a frame that will be rendered later. See OceanMidWorker::start.
   */
  void prepare_jak1(const DmaFollower& dma, u32 next_bucket, u64 chain_idx);
  /*!
   * Do work of this worker while the ocean isn't ready.
   */
  void set_render_worker(RenderWorker* worker) { m_render_worker = worker; }
  void draw_debug_window() override;
  void init_textures(TexturePool& pool, GameVersion version) override;

 private:
  void help_worker(u64 chain_idx);
  void handle_ocean_far(DmaFollower& dma,
                        SharedRenderState* render_state,
                        ScopedProfilerNode& prof);
  void handle_ocean_mid(DmaFollower& dma,
                        SharedRenderState* render_state,
                        ScopedProfilerNode& prof);

  DirectRenderer m_direct;
  OceanEnvmap m_envmap_renderer;
  OceanTexture m_texture_renderer;
  OceanMid m_mid_renderer;
  std::unique_ptr<OceanMidWorker> m_mid_worker;  // only jak 1
  RenderWorker* m_render_worker = nullptr;
};
