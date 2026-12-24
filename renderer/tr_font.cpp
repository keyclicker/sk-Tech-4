/*
===========================================================================

Doom 3 GPL Source Code
Copyright (C) 1999-2011 id Software LLC, a ZeniMax Media company.

This file is part of the Doom 3 GPL Source Code (?Doom 3 Source Code?).

Doom 3 Source Code is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

Doom 3 Source Code is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Doom 3 Source Code.  If not, see <http://www.gnu.org/licenses/>.

In addition, the Doom 3 Source Code is also subject to certain additional terms.
You should have received a copy of these additional terms immediately following
the terms and conditions of the GNU General Public License which accompanied the
Doom 3 Source Code.  If not, please request a copy in writing from id Software
at the address below.

If you have questions concerning this license or the applicable additional
terms, you may contact in writing id Software LLC, c/o ZeniMax Media Inc., Suite
120, Rockville, Maryland 20850 USA.

===========================================================================
*/

// 64-bit and portability fixes from dhewm3, https://github.com/dhewm/dhewm3

#include "../idlib/precompiled.h"

#include <bit>

#include "ByteReader.h"
#include "tr_local.h"

// a fontImage_*.dat is a fontInfo_t with 32 bit pointers
const int FONT_FILE_SIZE = 20548;

/*
============
R_LoadFont

The images of a font are named fonts/<image>, they live in its own directory
============
*/
static bool R_LoadFont( const char *fontName, int pointSize, fontInfo_t &font,
	int &maxWidth, int &maxHeight ) {
	const idStr name = va( "%s/fontImage_%i.dat", fontName, pointSize );
	idStr::Copynz( font.name, name, sizeof( font.name ) );

	void     *file = nullptr;
	const int length = fileSystem->ReadFile( name, &file, nullptr );
	if ( length != FONT_FILE_SIZE ) {
		common->Warning(
			"RegisterFont: couldn't find font: '%s'", name.c_str() );
		if ( file ) {
			fileSystem->FreeFile( file );
		}
		return false;
	}

	idByteReader in( { static_cast<const byte *>( file ), FONT_FILE_SIZE } );
	const auto readFloat = [&in] { return std::bit_cast<float>( in.Long() ); };

	for ( glyphInfo_t &glyph : font.glyphs ) {
		glyph.height = in.Long();
		glyph.top = in.Long();
		glyph.bottom = in.Long();
		glyph.pitch = in.Long();
		glyph.xSkip = in.Long();
		glyph.imageWidth = in.Long();
		glyph.imageHeight = in.Long();
		glyph.s = readFloat();
		glyph.t = readFloat();
		glyph.s2 = readFloat();
		glyph.t2 = readFloat();
		in.Skip( 4 ); // the pointer to the material

		const int prefix = idStr::Length( "fonts/" );
		const int nameLength = sizeof( glyph.shaderName ) - prefix;
		in.Skip( prefix );
		memcpy( glyph.shaderName, in.Left().data(), nameLength );
		glyph.shaderName[nameLength] = '\0';
		in.Skip( nameLength );
	}
	font.glyphScale = readFloat();

	fileSystem->FreeFile( file );

	for ( int i = GLYPH_START; i < GLYPH_END; i++ ) {
		glyphInfo_t &glyph = font.glyphs[i];

		glyph.glyph = declManager->FindMaterial(
			va( "%s/%s", fontName, glyph.shaderName ) );
		glyph.glyph->SetSort( SS_GUI );

		maxWidth = Max( maxWidth, glyph.xSkip );
		maxHeight = Max( maxHeight, glyph.height );
	}

	return true;
}

/*
============
RegisterFont

Loads 3 point sizes, 12, 24, and 48
============
*/
bool idRenderSystemLocal::RegisterFont(
	const char *fontName, fontInfoEx_t &font ) {
	memset( &font, 0, sizeof( font ) );

	return R_LoadFont( fontName, 12, font.fontInfoSmall, font.maxWidthSmall,
			   font.maxHeightSmall )
		&& R_LoadFont( fontName, 24, font.fontInfoMedium, font.maxWidthMedium,
			font.maxHeightMedium )
		&& R_LoadFont( fontName, 48, font.fontInfoLarge, font.maxWidthLarge,
			font.maxHeightLarge );
}
