#pragma once

/*!
 * @file static_strips.h
 * Changes the triangles of a level so that the PS Vita can draw them without any work for the CPU.
 */

#include "common/custom_data/Tfrag3Data.h"

/*!
 * The GPU of the PS Vita has no primitive restart. Change the indices of a tree, so that all strips
 * are connected with triangles that have no area. Any range of vis groups can then be drawn as one
 * strip. This can turn around triangles, but the renderer always draws both sides.
 */
void connect_strips(std::vector<u32>& indices, std::vector<tfrag3::StripDraw>& draws);

/*!
 * The same for shrubs. They have no vis groups, so this also sorts the strips of a draw by where
 * they are, and divides the draw into ShrubDraw::chunks.
 */
void connect_strips(tfrag3::ShrubTree& tree);

/*!
 * Turn off the alpha test of draws where it can't fail, because the texture and the vertex colors
 * are solid. The GPU can then skip what's behind them. This needs the pixels of the textures.
 */
void remove_alpha_tests(tfrag3::Level& level);
