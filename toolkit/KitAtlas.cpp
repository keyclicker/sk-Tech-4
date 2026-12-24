// SPDX-License-Identifier: GPL-3.0-or-later

#include "KitAtlas.h"

#include <algorithm>
#include <utility>

/*
================
idKitAtlas::FindShelf
================
*/
idKitAtlas::shelf_t *idKitAtlas::FindShelf( int width, int height ) {
	shelf_t *best = nullptr;
	for ( shelf_t &shelf : shelves ) {
		if ( shelf.height >= height && size - shelf.used >= width
			&& ( !best || shelf.height < best->height ) ) {
			best = &shelf;
		}
	}

	// a letter doesn't take the row of a much larger one
	const int top =
		shelves.empty() ? 0 : shelves.back().y + shelves.back().height;
	const bool hasRoom = top + height <= size && width <= size;
	if ( hasRoom && ( !best || best->height > height + height / 4 + 1 ) ) {
		return &shelves.emplace_back( shelf_t{ top, height, 0 } );
	}
	return best;
}

bool idKitAtlas::Grow() {
	if ( size == LAST_SIZE ) {
		return false;
	}

	const int            newSize = size * 2;
	std::vector<uint8_t> larger( static_cast<size_t>( newSize ) * newSize );
	for ( int y = 0; y < size; y++ ) {
		std::ranges::copy(
			Pixels().subspan( static_cast<size_t>( y ) * size, size ),
			larger.begin() + static_cast<ptrdiff_t>( y ) * newSize );
	}

	pixels = std::move( larger );
	size = newSize;
	changed = { 0, size };
	return true;
}

std::optional<idKitAtlas::place_t> idKitAtlas::Add(
	int width, int height, std::span<const uint8_t> picture ) {
	// a pixel between them, for whoever filters
	shelf_t *shelf = FindShelf( width + 1, height + 1 );
	while ( !shelf ) {
		if ( !Grow() ) {
			return std::nullopt;
		}
		shelf = FindShelf( width + 1, height + 1 );
	}

	const place_t place = { static_cast<uint16_t>( shelf->used ),
		static_cast<uint16_t>( shelf->y ) };
	shelf->used += width + 1;

	for ( int y = 0; y < height; y++ ) {
		std::ranges::copy(
			picture.subspan( static_cast<size_t>( y ) * width, width ),
			pixels.begin() + static_cast<ptrdiff_t>( place.y + y ) * size
				+ place.x );
	}

	if ( changed.begin == changed.end ) {
		changed = { place.y, place.y + height };
	} else {
		changed.begin = std::min<int>( changed.begin, place.y );
		changed.end = std::max( changed.end, place.y + height );
	}
	return place;
}

void idKitAtlas::Clear() {
	shelves.clear();
	std::ranges::fill( pixels, uint8_t{ 0 } );
	changed = { 0, size };
	generation++;
}

idKitAtlas::rows_t idKitAtlas::TakeChanged() {
	return std::exchange( changed, {} );
}
