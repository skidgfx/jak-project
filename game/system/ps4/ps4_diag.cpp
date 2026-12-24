// PS4: where ps4-kit writes its boot trace and crash log (boot-trace.log, crash.log).
#include "ps4_kit.h"
#include "ps4_kit_diag.h"

PS4_DIAG_DATA_DIR("/data/opengoal/diag");

// Building a game (ps4_game_builder.cpp) takes about 2.5 GB. The heap grows in blocks of up to
// 512 MB of direct memory: allow eight of them instead of six, as some space in each is lost.
void ps4_kit_configure_heap(ps4_kit_heap_options* options) {
  options->max_overflow_heaps = 8;
}

// --- sync object counts ------------------------------------------------------------------------
// The PS4 takes every pthread mutex, condition variable and rwlock from a small kernel pool, and
// the whole system slows down when it runs low ("[ScePthread/System] Internal Memory is running
// out", v00.03). gk links with --wrap for their init and destroy functions (game/CMakeLists.txt),
// and a thread writes how many are alive to diag/sync.log every ten seconds, so a leak shows up
// as a count that keeps growing.
#include <atomic>
#include <cstdio>
#include <pthread.h>
#include <semaphore.h>
#include <thread>
#include <unistd.h>

namespace {
std::atomic<long> g_mutexes{0}, g_conds{0}, g_rwlocks{0}, g_sems{0};
}

extern "C" {
int __real_pthread_mutex_init(pthread_mutex_t*, const pthread_mutexattr_t*);
int __real_pthread_mutex_destroy(pthread_mutex_t*);
int __real_pthread_cond_init(pthread_cond_t*, const pthread_condattr_t*);
int __real_pthread_cond_destroy(pthread_cond_t*);
int __real_pthread_rwlock_init(pthread_rwlock_t*, const pthread_rwlockattr_t*);
int __real_pthread_rwlock_destroy(pthread_rwlock_t*);
int __real_sem_init(sem_t*, int, unsigned);
int __real_sem_destroy(sem_t*);

int __wrap_pthread_mutex_init(pthread_mutex_t* m, const pthread_mutexattr_t* a) {
  int r = __real_pthread_mutex_init(m, a);
  if (r == 0)
    g_mutexes++;
  return r;
}
int __wrap_pthread_mutex_destroy(pthread_mutex_t* m) {
  int r = __real_pthread_mutex_destroy(m);
  if (r == 0)
    g_mutexes--;
  return r;
}
int __wrap_pthread_cond_init(pthread_cond_t* c, const pthread_condattr_t* a) {
  int r = __real_pthread_cond_init(c, a);
  if (r == 0)
    g_conds++;
  return r;
}
int __wrap_pthread_cond_destroy(pthread_cond_t* c) {
  int r = __real_pthread_cond_destroy(c);
  if (r == 0)
    g_conds--;
  return r;
}
int __wrap_pthread_rwlock_init(pthread_rwlock_t* l, const pthread_rwlockattr_t* a) {
  int r = __real_pthread_rwlock_init(l, a);
  if (r == 0)
    g_rwlocks++;
  return r;
}
int __wrap_pthread_rwlock_destroy(pthread_rwlock_t* l) {
  int r = __real_pthread_rwlock_destroy(l);
  if (r == 0)
    g_rwlocks--;
  return r;
}
int __wrap_sem_init(sem_t* s, int shared, unsigned value) {
  int r = __real_sem_init(s, shared, value);
  if (r == 0)
    g_sems++;
  return r;
}
int __wrap_sem_destroy(sem_t* s) {
  int r = __real_sem_destroy(s);
  if (r == 0)
    g_sems--;
  return r;
}
}

void ps4_sync_stats_start() {
  std::thread([] {
    for (long seconds = 0;; seconds += 10) {
      if (FILE* f = fopen("/data/opengoal/diag/sync.log", "a")) {
        fprintf(f, "%5lds: mutexes %ld, condition variables %ld, rwlocks %ld, semaphores %ld\n",
                seconds, g_mutexes.load(), g_conds.load(), g_rwlocks.load(), g_sems.load());
        fclose(f);
      }
      sleep(10);
    }
  }).detach();
}
