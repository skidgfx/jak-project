#include "static_strips.h"

#include <algorithm>
#include <cmath>
#include <map>

#include "common/log/log.h"
#include "common/util/Assert.h"

namespace {
constexpr u32 kRestartIndex = UINT32_MAX;

/*!
 * Call func(first, last) for every strip in the range.
 */
template <typename Func>
void for_each_strip(const u32* begin, const u32* end, Func func) {
  while (begin < end) {
    const u32* strip_end = std::find(begin, end, kRestartIndex);
    if (strip_end - begin >= 3) {
      func(begin, strip_end);
    }
    begin = strip_end + 1;
  }
}

/*!
 * With the first and the last index twice, strips can follow each other.
 */
void add_strip(std::vector<u32>& out, const u32* begin, const u32* end) {
  out.push_back(*begin);
  out.insert(out.end(), begin, end);
  out.push_back(end[-1]);
}
}  // namespace

void connect_strips(std::vector<u32>& indices, std::vector<tfrag3::StripDraw>& draws) {
  std::vector<u32> result;
  result.reserve(indices.size() + indices.size() / 4);
  for (auto& draw : draws) {
    const u32* group = indices.data() + draw.unpacked.idx_of_first_idx_in_full_buffer;
    draw.unpacked.idx_of_first_idx_in_full_buffer = result.size();
    for (auto& vis_group : draw.vis_groups) {
      const size_t start = result.size();
      for_each_strip(group, group + vis_group.num_inds,
                     [&](const u32* begin, const u32* end) { add_strip(result, begin, end); });
      group += vis_group.num_inds;
      vis_group.num_inds = result.size() - start;
    }
    ASSERT(group <= indices.data() + indices.size());
  }
  result.shrink_to_fit();
  indices = std::move(result);
}

void connect_strips(tfrag3::ShrubTree& tree) {
  constexpr float kCellSize = 4096 * 25;  // 25 meters
  struct Strip {
    const u32* begin;
    const u32* end;
  };

  std::vector<u32> result;
  result.reserve(tree.indices.size() + tree.indices.size() / 4);
  for (auto& draw : tree.static_draws) {
    std::map<std::pair<int, int>, std::vector<Strip>> cells;
    const u32* first = tree.indices.data() + draw.first_index_index;
    for_each_strip(first, first + draw.num_indices, [&](const u32* begin, const u32* end) {
      const auto& vertex = tree.unpacked.vertices.at(*begin);
      cells[{(int)std::floor(vertex.x / kCellSize), (int)std::floor(vertex.z / kCellSize)}]
          .push_back({begin, end});
    });

    draw.first_index_index = result.size();
    draw.chunks.clear();
    for (const auto& [cell, strips] : cells) {
      auto& chunk = draw.chunks.emplace_back();
      chunk.first_index = result.size();
      math::Vector3f min, max;
      min.fill(INFINITY);
      max.fill(-INFINITY);
      for (const auto& strip : strips) {
        add_strip(result, strip.begin, strip.end);
        for (const u32* index = strip.begin; index < strip.end; index++) {
          const auto& vertex = tree.unpacked.vertices.at(*index);
          const math::Vector3f pos(vertex.x, vertex.y, vertex.z);
          min.min_in_place(pos);
          max.max_in_place(pos);
        }
      }
      chunk.num_indices = result.size() - chunk.first_index;
      const auto center = (min + max) * 0.5f;
      chunk.bsphere = math::Vector4f(center.x(), center.y(), center.z(), (max - center).length());
    }
    draw.num_indices = result.size() - draw.first_index_index;
  }
  result.shrink_to_fit();
  tree.indices = std::move(result);
}

void remove_alpha_tests(tfrag3::Level& level) {
  // lowest alpha of each texture
  std::vector<u8> texture_alpha;
  for (const auto& tex : level.textures) {
    u8 min_alpha = UINT8_MAX;
    for (const u32 pixel : tex.data) {
      min_alpha = std::min<u8>(min_alpha, pixel >> 24);
    }
    texture_alpha.push_back(min_alpha);
  }

  u32 num_solid_draws = 0;
  u32 num_draws = 0;
  auto process_tree = [&](std::vector<tfrag3::StripDraw>& draws,
                          const tfrag3::PackedTimeOfDay& colors) {
    u8 min_color = UINT8_MAX;
    for (u32 color = 0; color < colors.color_count; color++) {
      for (int palette = 0; palette < 8; palette++) {
        min_color = std::min(min_color, colors.read(color, palette, 3));
      }
    }
    // for mixing the palettes, which isn't exact
    constexpr float kMargin = 1.5f;
    for (auto& draw : draws) {
      if (draw.mode.get_at_enable() && !draw.mode.get_ab_enable() && draw.tree_tex_id >= 0 &&
          draw.mode.get_alpha_test() == DrawMode::AlphaTest::GEQUAL) {
        // the same calculation as in the shader, and in setup_opengl_from_draw_mode
        const float alpha =
            (min_color / 255.f * 4.f) * (texture_alpha.at(draw.tree_tex_id) / 255.f);
        if (alpha >= kMargin * draw.mode.get_aref() / 127.f) {
          draw.mode.disable_at();
        }
      }
      num_draws++;
      num_solid_draws += !draw.mode.get_at_enable() && !draw.mode.get_ab_enable();
    }
  };
  for (auto& geo : level.tfrag_trees) {
    for (auto& tree : geo) {
      process_tree(tree.draws, tree.colors);
    }
  }
  for (auto& geo : level.tie_trees) {
    for (auto& tree : geo) {
      process_tree(tree.static_draws, tree.colors);
    }
  }
  lg::info("{}: {} of {} draws are solid", level.level_name, num_solid_draws, num_draws);
}
