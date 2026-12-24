#include "ps4_game_data.h"

#include <cerrno>
#include <cstdio>
#include <cstring>

#include "common/log/log.h"

#include <sys/stat.h>

namespace {

// The setup app sends KERNEL.CGO last, so a transfer that is still running isn't taken for an
// installed game.
bool has_game(const std::string& data_dir, const std::string& game, std::string* missing) {
  for (const char* file : {"KERNEL.CGO", "GAME.CGO"}) {
    const std::string path = data_dir + "/out/" + game + "/iso/" + file;
    if (FILE* f = fopen(path.c_str(), "rb")) {
      fclose(f);
    } else {
      if (missing) {
        *missing = path;
      }
      return false;
    }
  }
  return true;
}

std::string own_dir(const std::string& root, const std::string& game) {
  return root + "/" + game + "/data";
}

std::string legacy_dir(const std::string& root) {
  return root + "/data";
}

}  // namespace

void ps4_migrate_legacy_data(const std::string& root) {
  const std::string from = legacy_dir(root);
  const std::string to = own_dir(root, "jak1");
  if (!has_game(from, "jak1", nullptr) || has_game(to, "jak1", nullptr)) {
    return;
  }
  mkdir((root + "/jak1").c_str(), 0777);
  // One rename on the same drive: instant, and it either happens completely or not at all. It
  // refuses to replace a folder that isn't empty, so nothing can be overwritten.
  if (rename(from.c_str(), to.c_str()) == 0) {
    lg::info("moved the Jak 1 data from {} to {}", from, to);
  } else {
    lg::warn("couldn't move the Jak 1 data from {} to {} ({}), using it where it is", from, to,
             strerror(errno));
  }
}

std::string ps4_game_data_dir(const std::string& root, const std::string& game) {
  const std::string own = own_dir(root, game);
  if (game == "jak1" && !has_game(own, game, nullptr) &&
      has_game(legacy_dir(root), game, nullptr)) {
    return legacy_dir(root);
  }
  return own;
}

bool ps4_game_installed(const std::string& root, const std::string& game, std::string* missing) {
  return has_game(ps4_game_data_dir(root, game), game, missing);
}
