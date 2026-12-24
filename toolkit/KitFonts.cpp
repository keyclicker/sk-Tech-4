// SPDX-License-Identifier: GPL-3.0-or-later

#include "KitFonts.h"

#include <cassert>
#include <functional>

#include <stb_truetype.h>

#include "KitIcons.h"
#include "KitUtf8.h"

// fonts/fonts.c
extern "C" {
extern const unsigned char kitFontText[];
extern const unsigned char kitFontStrong[];
extern const unsigned char kitFontMono[];
}

constexpr int PHASES = 4; // pictures of a letter for parts of a pixel

// how much the outline may be off, in pixels
constexpr float FLATNESS = 0.25f;

namespace {

struct freeShape_t {
	const stbtt_fontinfo *info;

	void operator()( stbtt_vertex *shape ) const {
		stbtt_FreeShape( info, shape );
	}
};

/*
==============================================================================

    Pictures of outlines

==============================================================================
*/

struct picture_t {
	std::vector<uint8_t> pixels;
	kitRect_t            box; // from the start on the base line
};

/*
================
Rasterize

The outline is in units of a scale, with y up if it is a letter
================
*/
picture_t Rasterize(
	std::span<stbtt_vertex> outline, float scale, float phase, bool yUp ) {
	picture_t picture;
	if ( outline.empty() ) {
		return picture;
	}

	float      left = 1e9f;
	float      right = -1e9f;
	float      top = 1e9f;
	float      bottom = -1e9f;
	const auto grow = [&]( float x, float y ) {
		x = x * scale + phase;
		y = ( yUp ? -y : y ) * scale;
		left = std::min( left, x );
		right = std::max( right, x );
		top = std::min( top, y );
		bottom = std::max( bottom, y );
	};
	for ( const stbtt_vertex &vertex : outline ) {
		grow( vertex.x, vertex.y );
		if ( vertex.type == STBTT_vcurve ) {
			grow( vertex.cx, vertex.cy );
		}
	}

	const float x = std::floor( left );
	const float y = std::floor( top );
	const int   width = static_cast<int>( std::ceil( right ) - x );
	const int   height = static_cast<int>( std::ceil( bottom ) - y );
	if ( width <= 0 || height <= 0 ) {
		return picture;
	}
	picture.box = { x, y, static_cast<float>( width ),
		static_cast<float>( height ) };
	picture.pixels.resize( static_cast<size_t>( width ) * height );

	stbtt__bitmap bitmap = {};
	bitmap.w = bitmap.stride = width;
	bitmap.h = height;
	bitmap.pixels = picture.pixels.data();
	stbtt_Rasterize( &bitmap, FLATNESS, outline.data(),
		static_cast<int>( outline.size() ), scale, scale, phase, 0.0f,
		static_cast<int>( x ), static_cast<int>( y ), yUp, nullptr );
	return picture;
}

} // namespace

/*
==============================================================================

    idKitFonts::idFace

    One font file

==============================================================================
*/

class idKitFonts::idFace {
public:
	explicit idFace( const unsigned char *file );

	int Index( char32_t character ) const;
	float Advance( int index, float size ) const;
	float Kerning( int left, int right, float size ) const;
	float LineHeight( float size ) const;
	float CapHeight( float size ) const;

	picture_t Picture( int index, float size, float phase ) const;

private:
	stbtt_fontinfo info = {};

	// in units of the font, y is up
	struct heights_t {
		float line = 0.0f; // from one line to the next
		float descender = 0.0f;
		float small = 0.0f; // of an x
		float capital = 0.0f;
		float ascender = 0.0f;
		float over = 0.0f; // how far an o goes beyond the line it stands on
	} heights;

	float Scale( float size ) const {
		return stbtt_ScaleForMappingEmToPixels( &info, size );
	}
	float FitToPixels( float y, float scale ) const;
};

idKitFonts::idFace::idFace( const unsigned char *file ) {
	const int found = stbtt_InitFont( &info, file, 0 );
	assert( found );
	static_cast<void>( found );

	const auto box = [&]( char letter ) {
		int left, bottom, right, top;
		stbtt_GetCodepointBox( &info, letter, &left, &bottom, &right, &top );
		return std::pair(
			static_cast<float>( bottom ), static_cast<float>( top ) );
	};
	heights.descender = box( 'p' ).first;
	heights.small = box( 'x' ).second;
	heights.capital = box( 'H' ).second;
	heights.ascender = box( 'd' ).second;
	heights.over = -box( 'o' ).first;

	int ascent, descent, gap;
	stbtt_GetFontVMetrics( &info, &ascent, &descent, &gap );
	heights.line = static_cast<float>( ascent - descent + gap );
}

int idKitFonts::idFace::Index( char32_t character ) const {
	return stbtt_FindGlyphIndex( &info, static_cast<int>( character ) );
}

float idKitFonts::idFace::Advance( int index, float size ) const {
	int advance, left;
	stbtt_GetGlyphHMetrics( &info, index, &advance, &left );
	return static_cast<float>( advance ) * Scale( size );
}

float idKitFonts::idFace::Kerning( int left, int right, float size ) const {
	return static_cast<float>( stbtt_GetGlyphKernAdvance( &info, left, right ) )
		* Scale( size );
}

float idKitFonts::idFace::LineHeight( float size ) const {
	return std::round( heights.line * Scale( size ) );
}

float idKitFonts::idFace::CapHeight( float size ) const {
	return std::round( heights.capital * Scale( size ) );
}

/*
================
idKitFonts::idFace::FitToPixels

A height in the font as one in pixels, with the lines that letters stand on
and reach up to on whole pixels, and everything between them stretched
================
*/
float idKitFonts::idFace::FitToPixels( float y, float scale ) const {
	// a round letter goes beyond the line, but by less than half a pixel it is
	// only a blur
	const float over = std::round( heights.over * scale );

	const std::pair<float, float> lines[] = {
		{ heights.descender, std::round( heights.descender * scale ) },
		{ -heights.over, -over },
		{ 0.0f, 0.0f },
		{ heights.small, std::round( heights.small * scale ) },
		{ heights.small + heights.over,
			std::round( heights.small * scale ) + over },
		{ heights.capital, std::round( heights.capital * scale ) },
		{ heights.capital + heights.over,
			std::round( heights.capital * scale ) + over },
		{ heights.ascender, std::round( heights.ascender * scale ) },
	};

	if ( y <= lines[0].first ) {
		return lines[0].second + ( y - lines[0].first ) * scale;
	}
	for ( size_t i = 1; i < std::size( lines ); i++ ) {
		const auto &[below, belowPixels] = lines[i - 1];
		const auto &[above, abovePixels] = lines[i];

		if ( y <= above ) {
			const float part = ( y - below ) / ( above - below );
			return belowPixels + ( abovePixels - belowPixels ) * part;
		}
	}
	const auto &[last, lastPixels] = lines[std::size( lines ) - 1];
	return lastPixels + ( y - last ) * scale;
}

picture_t idKitFonts::idFace::Picture(
	int index, float size, float phase ) const {
	stbtt_vertex *shape = nullptr;
	const int     num = stbtt_GetGlyphShape( &info, index, &shape );
	const std::unique_ptr<stbtt_vertex[], freeShape_t> owner(
		shape, { &info } );
	const std::span outline( shape, static_cast<size_t>( num ) );

	const float scale = Scale( size );
	const auto  fit = [&]( stbtt_vertex_type &y ) {
        y = static_cast<stbtt_vertex_type>(
            std::lround( FitToPixels( y, scale ) / scale ) );
	};
	for ( stbtt_vertex &vertex : outline ) {
		fit( vertex.y );
		fit( vertex.cy );
	}
	return Rasterize( outline, scale, phase, true );
}

/*
==============================================================================

    Texts

==============================================================================
*/

idKitFonts::idKitFonts()
	: faces{ std::make_unique<idFace>( kitFontText ),
		  std::make_unique<idFace>( kitFontStrong ),
		  std::make_unique<idFace>( kitFontMono ) } {}

idKitFonts::~idKitFonts() = default;

idKitFonts::run_t &idKitFonts::Run(
	std::string_view text, kitTextStyle_t style ) {
	uint64_t key = std::hash<std::string_view>()( text );
	key = key * 31 + std::hash<float>()( style.size );
	key = key * 31 + static_cast<uint64_t>( style.face );

	run_t &run = runs[key];
	if ( run.carets.empty() || run.text != text || run.style != style ) {
		run = { .text = std::string( text ), .style = style };
		Measure( run );
	}
	run.lastUse = numPictures;
	return run;
}

void idKitFonts::Measure( run_t &run ) {
	const float size = run.style.size;
	float       x = 0.0f;

	run.carets.reserve( run.text.size() + 1 );
	for ( size_t at = 0; at < run.text.size(); ) {
		size_t         next = at;
		const char32_t character = KitUtf8_Decode( run.text, next );

		// if no font has it, its own one shows a box
		letter_t letter = { .face = run.style.face };
		for ( const kitFace_t face :
			{ run.style.face, kitFace_t::TEXT, kitFace_t::MONO } ) {
			letter.index = Face( face ).Index( character );
			if ( letter.index != 0 ) {
				letter.face = face;
				break;
			}
		}

		if ( !run.letters.empty() && run.letters.back().face == letter.face ) {
			x += Face( letter.face )
					 .Kerning( run.letters.back().index, letter.index, size );
		}
		letter.x = x;
		run.letters.push_back( letter );

		run.carets.resize( next, x );
		x += Face( letter.face ).Advance( letter.index, size );
		at = next;
	}
	run.carets.push_back( x );
}

float idKitFonts::Width( std::string_view text, kitTextStyle_t style ) {
	return Run( text, style ).carets.back();
}

float idKitFonts::LineHeight( kitTextStyle_t style ) {
	return Face( style.face ).LineHeight( style.size );
}

float idKitFonts::CapHeight( kitTextStyle_t style ) {
	return Face( style.face ).CapHeight( style.size );
}

std::span<const float> idKitFonts::Carets(
	std::string_view text, kitTextStyle_t style ) {
	return Run( text, style ).carets;
}

void idKitFonts::EndPicture() {
	constexpr size_t MAX_RUNS = 8192;
	constexpr int    MAX_AGE = 60; // pictures

	numPictures++;
	if ( runs.size() > MAX_RUNS ) {
		std::erase_if( runs, [&]( const auto &entry ) {
			return numPictures - entry.second.lastUse > MAX_AGE;
		} );
	}
}

/*
==============================================================================

    Drawing

==============================================================================
*/

idKitFonts::glyph_t idKitFonts::AddGlyph(
	const std::vector<uint8_t> &pixels, const kitRect_t &box ) {
	if ( box.IsEmpty() ) {
		return {};
	}
	const int width = static_cast<int>( box.w );
	const int height = static_cast<int>( box.h );

	std::optional<idKitAtlas::place_t> place =
		atlas.Add( width, height, pixels );
	if ( !place ) {
		// the painter sees that and starts again
		atlas.Clear();
		glyphs.clear();
		place = atlas.Add( width, height, pixels );
	}
	if ( !place ) {
		return {}; // larger than the atlas
	}
	return { place->x, place->y, static_cast<uint16_t>( width ),
		static_cast<uint16_t>( height ), static_cast<int16_t>( box.x ),
		static_cast<int16_t>( box.y ) };
}

idKitFonts::glyph_t idKitFonts::LetterGlyph(
	const letter_t &letter, float size ) {
	const int phase = static_cast<int>( letter.x * PHASES + 0.5f ) % PHASES;

	// sizes are told apart by a 64th of a pixel
	uint64_t key = static_cast<uint64_t>( std::lround( size * 64.0f ) );
	key = key << 24 | static_cast<uint64_t>( letter.index );
	key = key << 4 | static_cast<uint64_t>( phase );
	key = key << 4 | static_cast<uint64_t>( letter.face );

	const auto known = glyphs.find( key );
	if ( known != glyphs.end() ) {
		return known->second;
	}

	const picture_t picture = Face( letter.face )
								  .Picture( letter.index, size,
									  static_cast<float>( phase ) / PHASES );
	const glyph_t glyph = AddGlyph( picture.pixels, picture.box );
	glyphs[key] = glyph;
	return glyph;
}

void idKitFonts::FindGlyphs( run_t &run ) {
	do {
		run.generation = atlas.Generation();
		run.glyphs.clear();
		for ( const letter_t &letter : run.letters ) {
			glyph_t glyph = LetterGlyph( letter, run.style.size );
			glyph.left = static_cast<int16_t>(
				glyph.left + std::floor( letter.x + 0.5f / PHASES ) );
			run.glyphs.push_back( glyph );
		}
	} while ( run.generation != atlas.Generation() );
}

void idKitFonts::Draw( idKitDrawList &list, std::string_view text,
	kitTextStyle_t style, kitVec_t start, kitColor_t color ) {
	if ( text.empty() ) {
		return;
	}
	run_t &run = Run( text, style );
	if ( run.generation != atlas.Generation() ) {
		FindGlyphs( run );
	}

	for ( const glyph_t &glyph : run.glyphs ) {
		if ( glyph.width > 0 ) {
			const kitRect_t rect = { start.x + glyph.left, start.y + glyph.top,
				static_cast<float>( glyph.width ),
				static_cast<float>( glyph.height ) };
			list.Glyph( rect, glyph.x, glyph.y, color );
		}
	}
}

/*
================
idKitFonts::DrawIcon
================
*/
void idKitFonts::DrawIcon( idKitDrawList &list, kitIcon_t icon, kitVec_t start,
	int size, kitColor_t color ) {
	const uint64_t key = uint64_t{ 1 } << 63
		| static_cast<uint64_t>( size ) << 8 | static_cast<uint64_t>( icon );

	if ( !glyphs.contains( key ) ) {
		std::vector<stbtt_vertex> outline = KitIcon_Outline( icon, size );
		const float     scale = static_cast<float>( size ) / KIT_ICON_UNITS;
		const picture_t picture = Rasterize( outline, scale, 0.0f, false );
		const glyph_t   glyph = AddGlyph( picture.pixels, picture.box );
		glyphs[key] = glyph;
	}

	const glyph_t &glyph = glyphs[key];
	if ( glyph.width > 0 ) {
		const kitRect_t rect = { start.x + glyph.left, start.y + glyph.top,
			static_cast<float>( glyph.width ),
			static_cast<float>( glyph.height ) };
		list.Glyph( rect, glyph.x, glyph.y, color );
	}
}
