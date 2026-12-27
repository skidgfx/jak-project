#pragma once

#include <array>
#include <condition_variable>
#include <mutex>
#include <thread>

#include "game/graphics/opengl_renderer/ocean/CommonOceanRenderer.h"
#include "game/graphics/opengl_renderer/ocean/OceanMid.h"

/*!
 * Computes the vertices of the mid ocean on another thread.
 *
 * This is the most expensive part of the ocean. When the renderer is slower than the game, the game
 * has the data of the next frame long before the renderer needs it, so it can be done in advance.
 * Only for jak 1.
 */
class OceanMidWorker {
 public:
  explicit OceanMidWorker(OceanMid& ocean);
  ~OceanMidWorker();

  /*!
   * Start with the ocean in the given bucket. This can be called from any thread, when the game has
   * finished drawing the ocean of this frame.
   * @param dma: the start of the bucket
   * @param chain_idx: the number of the DMA chain that this bucket will be sent in
   */
  void start(const DmaFollower& dma, u32 next_bucket, u64 chain_idx);

  /*!
   * Get the vertices of the mid ocean that starts at dma, and skip its data. Waits if they are
   * being made. Without a call to start for this chain, this makes them.
   */
  CommonOceanRenderer& finish(DmaFollower& dma, u64 chain_idx);

 private:
  struct Job {
    enum class State { IDLE, QUEUED, RUNNING, DONE } state = State::IDLE;
    u64 chain_idx = 0;
    DmaFollower dma;
    u32 next_bucket = 0;

    bool found_ocean = false;
    u32 ocean_offset = 0;  // where the data of the mid ocean starts
    DmaFollower end;       // and what's after it
    CommonOceanRenderer result;
  };

  void run();
  void run_job(Job& job);
  Job* next_job();

  OceanMid& m_ocean;
  std::mutex m_ocean_mutex;  // for m_ocean

  std::mutex m_mutex;  // for everything below
  std::condition_variable m_cv;
  // one for the frame that's being rendered, and one for the next frame
  std::array<Job, 2> m_jobs;
  bool m_exit = false;

  std::thread m_thread;
};
