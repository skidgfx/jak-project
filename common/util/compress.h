#pragma once

#include <cstddef>
#include <cstdio>
#include <vector>

#include "common/common_types.h"
#include "common/util/FileUtil.h"

struct ZSTD_DCtx_s;

namespace compression {
// compress and decompress data with zstd
std::vector<u8> compress_zstd(const void* data, size_t size);
std::vector<u8> decompress_zstd(const void* data, size_t size);
std::vector<u8> compress_zstd_no_header(const void* data, size_t size);

/*!
 * Reads a file made with compress_zstd in small parts, without having the whole file or all of the
 * decompressed data in memory.
 */
class ZstdFileReader {
 public:
  explicit ZstdFileReader(const fs::path& path);
  ~ZstdFileReader();
  ZstdFileReader(const ZstdFileReader&) = delete;
  ZstdFileReader& operator=(const ZstdFileReader&) = delete;

  // get the next bytes. It's an error to read more than there is.
  void read(void* dst, size_t size);
  // free the memory early. Nothing can be read after this.
  void close();

 private:
  FILE* m_file = nullptr;
  ZSTD_DCtx_s* m_context = nullptr;
  std::vector<u8> m_input;
  size_t m_input_size = 0;
  size_t m_input_offset = 0;
};
}  // namespace compression
