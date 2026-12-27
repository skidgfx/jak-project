#pragma once

/*!
 * @file vita_pad.h
 * The PS Vita has no L2 and R2, but its rear touchpad can do what they are for in Jak 1, like in
 * the official version for the PS Vita.
 */

#include "common/common_types.h"

namespace vita_pad {

/*!
 * Use the d-pad as the left stick, if the stick isn't used. The d-pad also keeps its own buttons.
 */
void dpad_to_stick(u32 buttons, u8* x, u8* y);

/*!
 * Get the buttons of the rear touchpad, one bit for each like in PadData::ButtonIndex:
 *  - Holding a finger on the left half is L2, which shows the HUD.
 *  - A tap on the right half is triangle, which starts and ends the first-person view.
 */
u32 read_rear_touchpad();

}  // namespace vita_pad
