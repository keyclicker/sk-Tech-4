// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <memory>
#include <string>
#include <vector>

#include "../../toolkit/webgpu/KitDevice.h"

/*
==============================================================================

    A page with many pictures

    In rows, each with its folder, its name and a line about it below. The
    toolkit lays it out and draws it.

==============================================================================
*/

struct previewTile_t {
	std::unique_ptr<idKitPicture> picture;
	std::string                   name; // with its folder, or without
	std::string                   note;
};

struct previewSheet_t {
	std::string                title;
	std::vector<previewTile_t> tiles;
	int                        columns = 1;
	int                        size = 0; // of a picture on the page
};

// Pictures are best twice as large as on the page: that smooths their edges
std::unique_ptr<idKitPicture> PreviewSheet_Draw(
	const idKitDevice &device, const previewSheet_t &sheet );

// One picture alone, without a word
std::unique_ptr<idKitPicture> PreviewSheet_Shrink(
	const idKitDevice &device, const idKitPicture &picture, int size );
