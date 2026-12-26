#include "compress.h"

#include <cstdio>
#include <cstring>

#include "common/util/Assert.h"

#include "fmt/format.h"
#include "third-party/zstd/lib/zstd.h"

namespace compression {

/*!
 * Compress data with zstd.  There is an 8-byte header containing the decompressed data's size.
 * It's also 8 bytes on 32-bit systems, so files can be shared.
 */
std::vector<u8> compress_zstd(const void* data, size_t size) {
  auto max_compressed = ZSTD_compressBound(size);
  std::vector<u8> result(sizeof(u64) + max_compressed);
  const u64 header = size;
  memcpy(result.data(), &header, sizeof(u64));
  auto compressed_size =
      ZSTD_compress(result.data() + sizeof(u64), max_compressed, data, size, 1);
  if (ZSTD_isError(compressed_size)) {
    ASSERT_MSG(false, fmt::format("ZSTD error: {}", ZSTD_getErrorName(compressed_size)));
  }
  result.resize(sizeof(u64) + compressed_size);
  return result;
}

/*!
 * Decompress data with zstd.  The first 8-bytes of the data should be a header containing the
 * decompressed data's size.
 */
std::vector<u8> decompress_zstd(const void* data, size_t size) {
  ASSERT(size >= sizeof(u64));
  u64 decompressed_size;
  memcpy(&decompressed_size, data, sizeof(u64));
  size_t compressed_size = size - sizeof(u64);

  std::vector<u8> result(decompressed_size);
  auto decomp_size = ZSTD_decompress(result.data(), decompressed_size,
                                     (const u8*)data + sizeof(u64), compressed_size);
  if (ZSTD_isError(decomp_size)) {
    ASSERT_MSG(false, fmt::format("ZSTD error: {}", ZSTD_getErrorName(decomp_size)));
  }

  ASSERT(decomp_size == decompressed_size);
  return result;
}

std::vector<u8> compress_zstd_no_header(const void* data, size_t size) {
  size_t max_compressed = ZSTD_compressBound(size);
  std::vector<u8> result(max_compressed);

  size_t compressed_size = ZSTD_compress(result.data(), max_compressed, data, size, 1);
  if (ZSTD_isError(compressed_size)) {
    ASSERT_MSG(false, fmt::format("ZSTD error: {}", ZSTD_getErrorName(compressed_size)));
  }

  result.resize(compressed_size);
  return result;
}

ZstdFileReader::ZstdFileReader(const fs::path& path) : m_input(64 * 1024) {
  m_file = file_util::open_file(path, "rb");
  ASSERT_MSG(m_file, fmt::format("Failed to open {}", path.string()));
  // skip the header with the size
  u64 decompressed_size;
  ASSERT(fread(&decompressed_size, sizeof(u64), 1, m_file) == 1);
  m_context = ZSTD_createDCtx();
  ASSERT(m_context);
}

ZstdFileReader::~ZstdFileReader() {
  close();
}

void ZstdFileReader::close() {
  if (m_file) {
    fclose(m_file);
    m_file = nullptr;
  }
  ZSTD_freeDCtx(m_context);
  m_context = nullptr;
  m_input = std::vector<u8>();
}

void ZstdFileReader::read(void* dst, size_t size) {
  ZSTD_outBuffer out = {dst, size, 0};
  while (out.pos < out.size) {
    if (m_input_offset == m_input_size) {
      m_input_size = fread(m_input.data(), 1, m_input.size(), m_file);
      m_input_offset = 0;
    }
    ZSTD_inBuffer in = {m_input.data(), m_input_size, m_input_offset};
    const size_t old_output = out.pos;
    const size_t status = ZSTD_decompressStream(m_context, &out, &in);
    ASSERT_MSG(!ZSTD_isError(status), fmt::format("ZSTD error: {}", ZSTD_getErrorName(status)));
    // there can still be decompressed data when the end of the file has been reached
    ASSERT_MSG(m_input_size > 0 || out.pos > old_output, "The compressed file is too short");
    m_input_offset = in.pos;
  }
}
}  // namespace compression
