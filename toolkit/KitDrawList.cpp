// SPDX-License-Identifier: GPL-3.0-or-later

#include "KitDrawList.h"

static uint8_t ToByte( float pixels ) {
	return static_cast<uint8_t>( std::clamp( pixels, 0.0f, 255.0f ) );
}

void idKitDrawList::Clear() {
	quads.clear();
	batches.clear();
}

void idKitDrawList::SetClip( const kitRect_t &rect ) {
	clip = rect;
}

/*
================
idKitDrawList::Add

Returns null if nothing of it can be seen
================
*/
kitQuad_t *idKitDrawList::Add(
	const kitRect_t &rect, kitShape_t shape, kitImage_t image ) {
	if ( clip.Intersect( rect ).IsEmpty() ) {
		return nullptr;
	}

	// an image doesn't disturb those that need none
	const bool fits = !batches.empty()
		&& ( image == KIT_NO_IMAGE || batches.back().image == image
			|| batches.back().image == KIT_NO_IMAGE );
	if ( !fits ) {
		batches.push_back( { image, static_cast<int>( quads.size() ), 0 } );
	} else if ( image != KIT_NO_IMAGE ) {
		batches.back().image = image;
	}
	batches.back().num++;

	const auto edge = []( float value ) {
		return static_cast<int16_t>( std::clamp( value, -32768.0f, 32767.0f ) );
	};

	kitQuad_t &quad = quads.emplace_back();
	quad.rect = rect;
	quad.shape = shape;
	quad.clip[0] = edge( clip.x );
	quad.clip[1] = edge( clip.y );
	quad.clip[2] = edge( clip.Right() );
	quad.clip[3] = edge( clip.Bottom() );
	return &quad;
}

void idKitDrawList::Box( const kitRect_t &rect, const kitBox_t &box ) {
	if ( box.fill.a == 0 && ( box.line.a == 0 || box.lineWidth <= 0.0f ) ) {
		return;
	}
	kitQuad_t *quad = Add( rect, kitShape_t::BOX );
	if ( !quad ) {
		return;
	}

	quad->fill = box.fill;
	quad->line = box.line;
	quad->lineWidth = ToByte( box.lineWidth );
	quad->cuts = box.cuts;
	for ( int i = 0; i < 4; i++ ) {
		quad->corner[i] =
			( box.corners | box.cuts ) & 1 << i ? ToByte( box.corner ) : 0;
	}
}

void idKitDrawList::Shadow(
	const kitRect_t &rect, kitColor_t color, float softness, float corner ) {
	kitQuad_t *quad = Add( rect.Inset( -softness ), kitShape_t::SHADOW );
	if ( quad ) {
		quad->fill = color;
		quad->softness = ToByte( softness );
		std::ranges::fill( quad->corner, ToByte( corner ) );
	}
}

void idKitDrawList::Glyph(
	const kitRect_t &rect, uint16_t x, uint16_t y, kitColor_t color ) {
	kitQuad_t *quad = Add( rect, kitShape_t::GLYPH );
	if ( quad ) {
		quad->fill = color;
		quad->source[0] = x;
		quad->source[1] = y;
		quad->source[2] = static_cast<uint16_t>( rect.w );
		quad->source[3] = static_cast<uint16_t>( rect.h );
	}
}

void idKitDrawList::Image(
	const kitRect_t &rect, kitImage_t image, float corner ) {
	kitQuad_t *quad = Add( rect, kitShape_t::IMAGE, image );
	if ( quad ) {
		quad->fill = kitColor_t::Hex( 0xffffff );
		std::ranges::fill( quad->corner, ToByte( corner ) );
	}
}
