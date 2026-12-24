// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "Kit.h"
#include "KitFonts.h"

/*
==============================================================================

    From the tree to a picture

    All that a widget looks like is decided here, by its look, its flags and
    the theme. The widgets say only what they are.

==============================================================================
*/

class idKitPainter {
public:
	idKitPainter( idKitFonts &fonts, idKitDrawList &list )
		: fonts( fonts ), list( list ) {}

	void Paint(
		const idKitTree &newTree, const kitTheme_t &newTheme, float newScale );

private:
	idKitFonts       &fonts;
	idKitDrawList    &list;
	const idKitTree  *tree = nullptr;
	const kitTheme_t *theme = nullptr;
	float             scale = 1.0f;

	float Pixels( float units ) const { return KitPixels( units, scale ); }
	kitRect_t Clip( const kitNode_t &node ) const;

	void PaintNode( const kitNode_t &node );
	void PaintSurface( const kitNode_t &node );
	void PaintWidget( const kitNode_t &node );
	void PaintNumber( const kitNode_t &node );
	void PaintCheckbox( const kitNode_t &node );
	void PaintScrollBar( const kitNode_t &node );
	void PaintFocus( const kitNode_t &node );
	void PaintContent( const kitNode_t &node );
	void PaintLines( const kitNode_t &node, const kitRect_t &inner );
	void PaintTyped( const kitNode_t &node, const kitRect_t &inner );
	void PaintText( const kitNode_t &node, std::string_view text,
		kitRect_t room, kitAlign_t align, kitColor_t color );
	kitColor_t Ink( const kitNode_t &node ) const;
	kitColor_t ButtonColor( const kitNode_t &node ) const;
};
