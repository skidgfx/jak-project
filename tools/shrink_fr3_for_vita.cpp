/*!
 * @file shrink_fr3_for_vita.cpp
 * Makes smaller copies of the jak 1 level files (.fr3) for the PlayStation Vita. They don't have
 * the parts that the Vita version doesn't draw, and they are compressed more. This saves memory
 * while a level is loaded.
 */

#include <cstdio>
#include <cstring>

#include "common/custom_data/Tfrag3Data.h"
#include "common/util/Assert.h"
#include "common/util/FileUtil.h"
#include "common/util/Serializer.h"
#include "common/util/compress.h"

#include "third-party/zstd/lib/zstd.h"

namespace {
std::vector<u8> compress(const void* data, size_t size) {
  constexpr int kLevel = 19;
  // same format as compression::compress_zstd
  std::vector<u8> result(sizeof(u64) + ZSTD_compressBound(size));
  const u64 header = size;
  memcpy(result.data(), &header, sizeof(u64));
  const size_t compressed_size = ZSTD_compress(
      result.data() + sizeof(u64), result.size() - sizeof(u64), data, size, kLevel);
  ASSERT(!ZSTD_isError(compressed_size));
  result.resize(sizeof(u64) + compressed_size);
  return result;
}
}  // namespace

int main(int argc, char** argv) {
  if (argc != 3) {
    printf("usage: shrink_fr3_for_vita <input folder> <output folder>\n");
    return 1;
  }

  fs::create_directories(argv[2]);
  for (const auto& entry : fs::directory_iterator(argv[1])) {
    if (entry.path().extension() != ".fr3") {
      continue;
    }
    const auto file = file_util::read_binary_file(entry.path());
    tfrag3::Level level;
    {
      Serializer ser(compression::decompress_zstd(file.data(), file.size()));
      level.serialize(ser);
    }

    // only for debugging
    level.collision.vertices.clear();
    // the Vita version only uses the first level of detail, and the last one of ties
    for (size_t geo = 1; geo < level.tfrag_trees.size(); geo++) {
      level.tfrag_trees[geo].clear();
    }
    for (size_t geo = 1; geo + 1 < level.tie_trees.size(); geo++) {
      level.tie_trees[geo].clear();
    }

    Serializer ser;
    level.serialize(ser);
    const auto [data, size] = ser.get_save_result();
    const auto result = compress(data, size);
    const auto name = entry.path().filename();
    file_util::write_binary_file(fs::path(argv[2]) / name, result.data(), result.size());
    printf("%s: %.1f MB, loaded %.1f MB\n", name.string().c_str(), result.size() / 1e6, size / 1e6);
  }
  return 0;
}
