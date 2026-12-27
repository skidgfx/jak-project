#include "RenderWorker.h"

#include <algorithm>

#include "game/graphics/opengl_renderer/gl_api.h"

RenderWorker::RenderWorker(const std::string& thread_name) : m_thread_name(thread_name) {
  m_thread = std::thread(&RenderWorker::run, this);
}

RenderWorker::~RenderWorker() {
  {
    std::unique_lock<std::mutex> lock(m_mutex);
    m_exit = true;
    m_cv.notify_all();
  }
  m_thread.join();
}

void RenderWorker::start(Job& job, std::function<void()> function) {
  finish(job);  // only if the last result wasn't used
  std::unique_lock<std::mutex> lock(m_mutex);
  job.state = Job::State::QUEUED;
  job.function = std::move(function);
  m_queue.push_back(&job);
  m_cv.notify_all();
}

bool RenderWorker::finish(Job& job) {
  std::unique_lock<std::mutex> lock(m_mutex);
  if (job.state == Job::State::IDLE) {
    return false;
  }
  if (job.state == Job::State::QUEUED) {
    m_queue.erase(std::find(m_queue.begin(), m_queue.end(), &job));
    lock.unlock();
    OG_VITA_TIME("worker was too late");
    job.function();
    lock.lock();
  } else {
    OG_VITA_TIME("wait for worker");
    m_cv.wait(lock, [&] { return job.state == Job::State::DONE; });
  }
  job.state = Job::State::IDLE;
  return true;
}

bool RenderWorker::help() {
  std::unique_lock<std::mutex> lock(m_mutex);
  if (m_queue.empty()) {
    return false;
  }
  OG_VITA_TIME("helped the worker");
  run_next_job(lock);
  return true;
}

void RenderWorker::run() {
#ifdef __vita__
  vita_gl::add_this_thread(m_thread_name);
#endif
  std::unique_lock<std::mutex> lock(m_mutex);
  while (true) {
    m_cv.wait(lock, [&] { return m_exit || !m_queue.empty(); });
    if (m_exit) {
      return;
    }
    run_next_job(lock);
  }
}

void RenderWorker::run_next_job(std::unique_lock<std::mutex>& lock) {
  Job* job = m_queue.front();
  m_queue.erase(m_queue.begin());
  job->state = Job::State::RUNNING;
  lock.unlock();
  job->function();
  lock.lock();
  job->state = Job::State::DONE;
  m_cv.notify_all();
}
