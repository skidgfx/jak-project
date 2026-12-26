/*!
 * @file aot_link.cpp
 * Linking of GOAL objects to their code which was compiled ahead of time through C.
 */

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unordered_map>

#include "common/log/log.h"
#include "common/util/Assert.h"

#include "game/kernel/aot/aot.h"
#include "game/kernel/common/klink.h"

#include "fmt/format.h"

namespace aot {

static const GoalAotFile* find_file(const std::string& name) {
  static const auto files = []() {
    std::unordered_map<std::string, const GoalAotFile*> result;
    for (auto file = goal_aot_files; *file; file++) {
      result[(*file)->name] = *file;
    }
    return result;
  }();
  const auto it = files.find(name);
  return it == files.end() ? nullptr : it->second;
}

void link_object(const char* name, const ObjectFileHeader* ofh, u32 (*intern)(const char*)) {
  const GoalAotFile* file = find_file(name);
  ASSERT_MSG(file, fmt::format("The code of {} is not part of this build of gk", name));

  for (u32 i = 0; i < N_SEG; i++) {
    file->segments[i] = i < ofh->segment_count ? ofh->code_infos[i].offset : 0;
  }

  for (u32 i = 0; i < file->symbol_count; i++) {
    file->symbols[i] = intern(file->symbol_names[i]);
  }

  for (u32 i = 0; i < file->function_count; i++) {
    const auto& func = file->functions[i];
    const u32 segment = file->segments[func.seg];
    if (!segment) {
      continue;
    }
    auto* desc = (GoalFunctionDescriptor*)(g_ee_main_mem + segment + func.offset);
    ASSERT_MSG((u32)desc->func == file->hash && desc->index == i,
               fmt::format("{} was compiled from a different version than the code in gk (function "
                           "{}: {:x} {}, expected {:x})",
                           name, i, (u32)desc->func, desc->index, file->hash));
    desc->func = func.func;
  }

  if (!strcmp(name, "gkernel")) {
    goal_sym_running = intern("running");
    goal_sym_suspended = intern("suspended");
  }
}

}  // namespace aot

extern "C" [[noreturn]] void goal_suspend_overflow(u32 used, u32 size) {
  fprintf(stderr, "A thread used too much stack to suspend: %d bytes, but it can only save %d\n",
          (int)used, (int)size);
  fflush(stderr);
  abort();
}
