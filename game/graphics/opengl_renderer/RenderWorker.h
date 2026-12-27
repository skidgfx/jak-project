#pragma once

#include <condition_variable>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

/*!
 * Does work for the bucket renderers on another thread, before it's their turn.
 *
 * This is for work that only needs the DMA data. Only the thread of the renderer can use OpenGL.
 */
class RenderWorker {
 public:
  /*!
   * Something to do in every frame. Whatever it writes belongs to the worker between the calls to
   * start and finish.
   */
  struct Job {
    enum class State { IDLE, QUEUED, RUNNING, DONE } state = State::IDLE;
    std::function<void()> function;
  };

  explicit RenderWorker(const std::string& thread_name);
  ~RenderWorker();

  /*!
   * Run the function on the worker, after everything that was started before it.
   */
  void start(Job& job, std::function<void()> function);

  /*!
   * Wait for the job. If the worker didn't start with it yet, it runs on this thread instead.
   * Returns false if there was no call to start.
   */
  bool finish(Job& job);

  /*!
   * Do the next job on this thread, if the worker didn't start with it yet. This is for a thread
   * that has to wait for something else. Returns false if there is nothing to do.
   */
  bool help();

 private:
  void run_next_job(std::unique_lock<std::mutex>& lock);
  void run();

  const std::string m_thread_name;
  std::mutex m_mutex;  // for everything below, and the state of the jobs
  std::condition_variable m_cv;
  std::vector<Job*> m_queue;
  bool m_exit = false;

  std::thread m_thread;
};
