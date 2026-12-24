// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

/*
==============================================================================

    What every part of the toolkit is made of

    Sizes that a program asks for are in units: a unit is a pixel at scale 1.
    What comes back, rectangles and positions of the mouse, is in pixels of
    what is drawn to, from its top left corner.

==============================================================================
*/

struct kitVec_t {
	float x = 0.0f;
	float y = 0.0f;

	kitVec_t operator+( kitVec_t other ) const {
		return { x + other.x, y + other.y };
	}
	kitVec_t operator*( float factor ) const {
		return { x * factor, y * factor };
	}
	kitVec_t operator-( kitVec_t other ) const {
		return { x - other.x, y - other.y };
	}
	float Length() const { return std::hypot( x, y ); }

	friend bool operator==( kitVec_t, kitVec_t ) = default;
};

struct kitRect_t {
	float x = 0.0f;
	float y = 0.0f;
	float w = 0.0f;
	float h = 0.0f;

	float Right() const { return x + w; }
	float Bottom() const { return y + h; }
	bool IsEmpty() const { return w <= 0.0f || h <= 0.0f; }

	kitVec_t Center() const { return { x + w * 0.5f, y + h * 0.5f }; }

	bool Contains( kitVec_t point ) const {
		return point.x >= x && point.x < Right() && point.y >= y
			&& point.y < Bottom();
	}

	// smaller on every side, or larger if by is negative
	kitRect_t Inset( float by ) const {
		return { x + by, y + by, w - 2.0f * by, h - 2.0f * by };
	}

	// what both have, empty if they don't touch
	kitRect_t Intersect( const kitRect_t &other ) const {
		const float left = std::max( x, other.x );
		const float top = std::max( y, other.y );

		return { left, top,
			std::max( 0.0f, std::min( Right(), other.Right() ) - left ),
			std::max( 0.0f, std::min( Bottom(), other.Bottom() ) - top ) };
	}

	friend bool operator==( const kitRect_t &, const kitRect_t & ) = default;
};

// sRGB, as in a paint program
struct kitColor_t {
	uint8_t r = 0;
	uint8_t g = 0;
	uint8_t b = 0;
	uint8_t a = 0; // 0 is nothing to see

	// 0xRRGGBB
	static constexpr kitColor_t Hex( uint32_t rgb ) {
		return { static_cast<uint8_t>( rgb >> 16 ),
			static_cast<uint8_t>( rgb >> 8 ), static_cast<uint8_t>( rgb ),
			255 };
	}

	constexpr kitColor_t WithAlpha( uint8_t alpha ) const {
		return { r, g, b, alpha };
	}

	friend bool operator==( kitColor_t, kitColor_t ) = default;
};

enum kitCorner_t : uint8_t {
	KIT_TOP_LEFT = 1 << 0,
	KIT_TOP_RIGHT = 1 << 1,
	KIT_BOTTOM_RIGHT = 1 << 2,
	KIT_BOTTOM_LEFT = 1 << 3,

	KIT_TOP = KIT_TOP_LEFT | KIT_TOP_RIGHT,
	KIT_BOTTOM = KIT_BOTTOM_LEFT | KIT_BOTTOM_RIGHT,
	KIT_CORNERS = KIT_TOP | KIT_BOTTOM
};

// A picture that the renderer knows, see idKitRenderer::SetImage
using kitImage_t = int;
constexpr kitImage_t KIT_NO_IMAGE = 0;
