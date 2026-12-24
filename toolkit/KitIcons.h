// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <vector>

#include <stb_truetype.h>

#include "KitTree.h"

/*
==============================================================================

    Icons are outlines like letters, so they are sharp at every size. They
    are lines on a square of 14 units, a hundred steps each.

==============================================================================
*/

constexpr float KIT_ICON_UNITS = 1400.0f;

// For a size in pixels: what is upright and level ends between two of them
std::vector<stbtt_vertex> KitIcon_Outline( kitIcon_t icon, int size );
