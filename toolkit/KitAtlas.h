// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "KitTypes.h"

/*
==============================================================================

    One picture with all letters and icons that are in use

    A byte for each pixel, how much of it is covered. It is made on the CPU,
    the renderer copies what is new.

==============================================================================
*/

class idKitAtlas {
public:
	struct place_t {
		uint16_t x = 0;
		uint16_t y = 0;
	};

	// Room for a picture. Nothing if the atlas is full: Clear it then, and
	// make everything again that is still in use
	std::optional<place_t> Add(
		int width, int height, std::span<const uint8_t> pixels );
	void Clear();

	int Size() const { return size; }
	std::span<const uint8_t> Pixels() const { return pixels; }

	// It has another number after each Clear
	int Generation() const { return generation; }

	// The rows that are new since the last call, all after a change of size
	struct rows_t {
		int begin = 0;
		int end = 0;
	};
	rows_t TakeChanged();

private:
	static constexpr int FIRST_SIZE = 512;
	static constexpr int LAST_SIZE = 4096;

	// pictures stand in rows, a new one goes where it wastes the least
	struct shelf_t {
		int y = 0;
		int height = 0;
		int used = 0;
	};

	int                  size = FIRST_SIZE;
	std::vector<uint8_t> pixels =
		std::vector<uint8_t>( static_cast<size_t>( FIRST_SIZE ) * FIRST_SIZE );
	std::vector<shelf_t> shelves;
	int                  generation = 0;
	rows_t               changed;

	shelf_t *FindShelf( int width, int height );
	bool Grow();
};
