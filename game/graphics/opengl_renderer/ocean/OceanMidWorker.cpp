#include "OceanMidWorker.h"

OceanMidWorker::OceanMidWorker(OceanMid& ocean) : m_ocean(ocean) {
  m_thread = std::thread(&OceanMidWorker::run, this);
}

OceanMidWorker::~OceanMidWorker() {
  {
    std::unique_lock<std::mutex> lock(m_mutex);
    m_exit = true;
    m_cv.notify_all();
  }
  m_thread.join();
}

void OceanMidWorker::start(const DmaFollower& dma, u32 next_bucket, u64 chain_idx) {
  std::unique_lock<std::mutex> lock(m_mutex);
  auto& job = m_jobs[chain_idx % m_jobs.size()];
  if (job.chain_idx == chain_idx || job.state == Job::State::QUEUED ||
      job.state == Job::State::RUNNING) {
    return;
  }
  job.state = Job::State::QUEUED;
  job.chain_idx = chain_idx;
  job.dma = dma;
  job.next_bucket = next_bucket;
  m_cv.notify_all();
}

CommonOceanRenderer& OceanMidWorker::finish(DmaFollower& dma, u64 chain_idx) {
  auto& job = m_jobs[chain_idx % m_jobs.size()];
  {
    OG_VITA_TIME("ocean mid wait");
    std::unique_lock<std::mutex> lock(m_mutex);
    m_cv.wait(lock, [&] { return job.state == Job::State::IDLE || job.state == Job::State::DONE; });
    if (job.state == Job::State::DONE && job.chain_idx == chain_idx && job.found_ocean &&
        job.ocean_offset == dma.current_tag_offset()) {
      dma = job.end;
      return job.result;
    }
    // the worker only uses this job again after another call to start
    job.chain_idx = chain_idx;
  }

  OG_VITA_TIME("ocean mid without worker");
  std::unique_lock<std::mutex> lock(m_ocean_mutex);
  m_ocean.compute(dma, job.result);
  return job.result;
}

OceanMidWorker::Job* OceanMidWorker::next_job() {
  Job* result = nullptr;
  for (auto& job : m_jobs) {
    if (job.state == Job::State::QUEUED && (!result || job.chain_idx < result->chain_idx)) {
      result = &job;
    }
  }
  return result;
}

void OceanMidWorker::run() {
#ifdef __vita__
  vita_gl::add_this_thread("ocean");
#endif
  std::unique_lock<std::mutex> lock(m_mutex);
  while (true) {
    Job* job = nullptr;
    m_cv.wait(lock, [&] {
      job = next_job();
      return m_exit || job;
    });
    if (m_exit) {
      return;
    }
    job->state = Job::State::RUNNING;
    lock.unlock();
    {
      std::unique_lock<std::mutex> ocean_lock(m_ocean_mutex);
      run_job(*job);
    }
    lock.lock();
    job->state = Job::State::DONE;
    m_cv.notify_all();
  }
}

/*!
 * Find the mid ocean in the bucket, and compute it.
 */
void OceanMidWorker::run_job(Job& job) {
  OG_VITA_TIME("(ocean mid on worker)");
  job.found_ocean = false;
  auto& dma = job.dma;
  // The game may not have connected the end of this bucket to the next one yet.
  while (dma.current_tag_offset() != 0 && dma.current_tag_offset() != job.next_bucket) {
    if (OceanMid::is_start(dma)) {
      job.found_ocean = true;
      job.ocean_offset = dma.current_tag_offset();
      m_ocean.compute(dma, job.result);
      job.end = dma;
      return;
    }
    const auto kind = dma.current_tag().kind;
    if (kind != DmaTag::Kind::NEXT && kind != DmaTag::Kind::CNT && kind != DmaTag::Kind::REF) {
      return;
    }
    dma.read_and_advance();
  }
}
