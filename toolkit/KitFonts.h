// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <array>
#include <memory>
#include <unordered_map>

#include "KitAtlas.h"
#include "KitDrawList.h"
#include "KitText.h"
#include "KitTree.h"

/*
==============================================================================

    Fonts and icons

    Letters are drawn once into the atlas, for each of the sizes in use, and
    copied from there pixel by pixel.

    To be sharp at a small size they are fitted to the pixels vertically: the
    base line, the height of an x and that of an H end between two pixels.
    Horizontally they keep their shape and distance, and there are four
    pictures of each for the four quarters of a pixel that it can start at.

    Only the scripts that go from left to right without joining their letters:
    Latin, Cyrillic, Greek. No Arabic, no Indic ones, no Chinese as long as
    the fonts have none.

==============================================================================
*/

class idKitFonts final : public idKitTextSource {
public:
	idKitFonts();
	~idKitFonts() override;

	float Width( std::string_view text, kitTextStyle_t style ) override;
	float LineHeight( kitTextStyle_t style ) override;
	std::span<const float> Carets(
		std::string_view text, kitTextStyle_t style ) override;

	// Whole pixels from the base line to the top of an H, to center a text by
	// what the eye takes for its height
	float CapHeight( kitTextStyle_t style );

	// The base line starts at a point, in whole pixels
	void Draw( idKitDrawList &list, std::string_view text, kitTextStyle_t style,
		kitVec_t start, kitColor_t color );

	// Size is the width and height, in whole pixels
	void DrawIcon( idKitDrawList &list, kitIcon_t icon, kitVec_t start,
		int size, kitColor_t color );

	idKitAtlas &Atlas() { return atlas; }
	const idKitAtlas &Atlas() const { return atlas; }

	// Between two pictures: forget texts that were not drawn for long
	void EndPicture();

private:
	class idFace;

	// a letter or an icon in the atlas
	struct glyph_t {
		uint16_t x = 0;
		uint16_t y = 0;
		uint16_t width = 0; // 0 for a space
		uint16_t height = 0;
		int16_t  left = 0; // from the start on the base line
		int16_t  top = 0;
	};

	struct letter_t {
		kitFace_t face = kitFace_t::TEXT; // another one if that lacks it
		int       index = 0;
		float     x = 0.0f; // from the start of the text
	};

	// a text that was measured, and drawn if it has pictures
	struct run_t {
		std::string           text;
		kitTextStyle_t        style;
		std::vector<letter_t> letters;
		std::vector<float>    carets;
		std::vector<glyph_t>  glyphs;
		int                   generation = -1; // of the atlas, for glyphs
		int                   lastUse = 0;
	};

	std::array<std::unique_ptr<idFace>, static_cast<size_t>( kitFace_t::COUNT )>
										  faces;
	std::unordered_map<uint64_t, run_t>   runs;
	std::unordered_map<uint64_t, glyph_t> glyphs;
	idKitAtlas                            atlas;
	int                                   numPictures = 0;

	idFace &Face( kitFace_t face ) {
		return *faces[static_cast<size_t>( face )];
	}
	run_t &Run( std::string_view text, kitTextStyle_t style );
	void Measure( run_t &run );
	void FindGlyphs( run_t &run );
	glyph_t LetterGlyph( const letter_t &letter, float size );
	glyph_t AddGlyph(
		const std::vector<uint8_t> &pixels, const kitRect_t &box );
};
