// SPDX-License-Identifier: GPL-3.0-or-later

#include "KitIcons.h"

#include <initializer_list>

namespace {

constexpr float LINE = 1.5f; // units, how wide

// Puts lines together to an outline. Where they overlap is filled once
class idIconPen {
public:
	idIconPen( std::vector<stbtt_vertex> &outline, int size )
		: outline( outline ),
		  pixel( KIT_ICON_UNITS / 100.0f / static_cast<float>( size ) ) {}

	// each line goes a bit beyond its ends, so that corners are closed
	void Lines( std::initializer_list<kitVec_t> points, float width = LINE ) {
		const kitVec_t *from = points.begin();
		for ( const kitVec_t *to = from + 1; to != points.end(); from = to++ ) {
			const kitVec_t along = *to - *from;
			const float    half = width * 0.5f / along.Length();
			const kitVec_t end = { along.x * half, along.y * half };
			const kitVec_t side = { -end.y, end.x };

			Polygon( { *from - end - side, *to + end - side, *to + end + side,
				*from - end + side } );
		}
	}

	// on whole pixels, and at least one wide
	void Rect( float left, float top, float right, float bottom ) {
		const auto fit = [&]( float &begin, float &end ) {
			const float length =
				std::max( 1.0f, std::round( ( end - begin ) / pixel ) );
			begin = std::round( begin / pixel ) * pixel;
			end = begin + length * pixel;
		};
		fit( left, right );
		fit( top, bottom );

		Polygon( { { left, top }, { right, top }, { right, bottom },
			{ left, bottom } } );
	}

	void Circle( kitVec_t center, float radius, float width ) {
		constexpr int NUM_SIDES = 24;

		const auto point = [&]( int i ) {
			const float angle = 6.2831853f * static_cast<float>( i )
				/ static_cast<float>( NUM_SIDES );
			return kitVec_t{ center.x + std::cos( angle ) * radius,
				center.y + std::sin( angle ) * radius };
		};
		for ( int i = 0; i < NUM_SIDES; i++ ) {
			Lines( { point( i ), point( i + 1 ) }, width );
		}
	}

private:
	std::vector<stbtt_vertex> &outline;
	float                      pixel; // units

	void Polygon( std::initializer_list<kitVec_t> points ) {
		const auto add = [&]( unsigned char type, kitVec_t point ) {
			stbtt_vertex vertex = {};
			vertex.type = type;
			vertex.x = static_cast<stbtt_vertex_type>(
				std::lround( point.x * 100.0f ) );
			vertex.y = static_cast<stbtt_vertex_type>(
				std::lround( point.y * 100.0f ) );
			outline.push_back( vertex );
		};

		add( STBTT_vmove, *points.begin() );
		for ( const kitVec_t *point = points.begin() + 1; point != points.end();
			point++ ) {
			add( STBTT_vline, *point );
		}
		add( STBTT_vline, *points.begin() );
	}
};

} // namespace

/*
================
KitIcon_Outline
================
*/
std::vector<stbtt_vertex> KitIcon_Outline( kitIcon_t icon, int size ) {
	std::vector<stbtt_vertex> outline;
	idIconPen                 pen( outline, size );

	switch ( icon ) {
		case kitIcon_t::CHECK:
			pen.Lines(
				{ { 3.0f, 7.5f }, { 5.8f, 10.2f }, { 11.0f, 4.2f } }, 2.0f );
			break;
		case kitIcon_t::DASH: pen.Rect( 3.0f, 6.0f, 11.0f, 8.0f ); break;

		case kitIcon_t::CHEVRON_DOWN:
			pen.Lines( { { 3.5f, 5.3f }, { 7.0f, 8.8f }, { 10.5f, 5.3f } } );
			break;
		case kitIcon_t::CHEVRON_RIGHT:
			pen.Lines( { { 5.3f, 3.5f }, { 8.8f, 7.0f }, { 5.3f, 10.5f } } );
			break;
		case kitIcon_t::CHEVRON_LEFT:
			pen.Lines( { { 8.7f, 3.5f }, { 5.2f, 7.0f }, { 8.7f, 10.5f } } );
			break;

		case kitIcon_t::CLOSE:
			pen.Lines( { { 3.8f, 3.8f }, { 10.2f, 10.2f } } );
			pen.Lines( { { 3.8f, 10.2f }, { 10.2f, 3.8f } } );
			break;
		case kitIcon_t::PLUS:
			pen.Rect( 3.0f, 6.0f, 11.0f, 8.0f );
			pen.Rect( 6.0f, 3.0f, 8.0f, 11.0f );
			break;
		case kitIcon_t::SEARCH:
			pen.Circle( { 6.0f, 6.0f }, 3.5f, LINE );
			pen.Lines( { { 8.7f, 8.7f }, { 11.7f, 11.7f } }, 2.0f );
			break;
		case kitIcon_t::MENU:
			for ( const float y : { 3.0f, 6.0f, 9.0f } ) {
				pen.Rect( 2.0f, y, 12.0f, y + 1.0f );
			}
			break;

		// a frame with a line where it is split
		case kitIcon_t::SPLIT_X:
		case kitIcon_t::SPLIT_Y:
			pen.Rect( 1.0f, 2.0f, 13.0f, 3.0f );
			pen.Rect( 1.0f, 11.0f, 13.0f, 12.0f );
			pen.Rect( 1.0f, 2.0f, 2.0f, 12.0f );
			pen.Rect( 12.0f, 2.0f, 13.0f, 12.0f );
			if ( icon == kitIcon_t::SPLIT_X ) {
				pen.Rect( 6.5f, 2.0f, 7.5f, 12.0f );
			} else {
				pen.Rect( 1.0f, 6.5f, 13.0f, 7.5f );
			}
			break;

		case kitIcon_t::DOT: pen.Circle( { 7.0f, 7.0f }, 1.2f, 2.4f ); break;

		case kitIcon_t::NONE:
		case kitIcon_t::COUNT: break;
	}
	return outline;
}
