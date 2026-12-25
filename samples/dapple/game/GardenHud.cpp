// SPDX-License-Identifier: GPL-3.0-or-later

#include "../../../idlib/precompiled.h"

#include <cmath>

#include "GardenHud.h"

static const idVec4 INK( 0.29f, 0.21f, 0.25f, 1.0f );
static const idVec4 CREAM( 1.0f, 0.97f, 0.92f, 0.94f );
static const idVec4 CORAL( 1.0f, 0.47f, 0.42f, 1.0f );
static const idVec4 SUNNY( 1.0f, 0.70f, 0.18f, 1.0f );
static const idVec4 SHADY( 0.47f, 0.56f, 0.82f, 1.0f );

static constexpr float BUTTON_RADIUS = 17.0f;
static constexpr float MARGIN = 14.0f;
static constexpr float BUTTONS_WIDTH = 160.0f; // what those in the corner take

static idVec4 Faded( const idVec4 &color, float alpha ) {
	return idVec4( color.x, color.y, color.z, color.w * alpha );
}

static idVec2 Square( float size ) {
	return idVec2( size, size );
}

// fast at first, a little too far, and back
static float Pop( float part ) {
	const float left = 1.0f - idMath::ClampFloat( 0.0f, 1.0f, part );
	return 1.0f - left * left * left * idMath::Cos( left * 5.0f );
}

void idGardenHud::Init() {
	renderSystem->RegisterFont( "fonts", font );

	const auto icon = []( const char *name ) {
		return declManager->FindMaterial( va( "dapple/icons/%s", name ) );
	};
	sunIcon = icon( "sun" );
	shadeIcon = icon( "shade" );
	undoIcon = icon( "undo" );
	restartIcon = icon( "restart" );
	soundIcon = icon( "sound" );
	silentIcon = icon( "silent" );
	handIcon = icon( "move" );
	bubble = icon( "bubble" );
	dot = icon( "dot" );
	ring = icon( "ring" );
	petal = icon( "petal" );
	name = declManager->FindMaterial( "dapple/name" );
}

/*
==============================================================================

    Buttons

==============================================================================
*/

idVec2 idGardenHud::ButtonPlace( gardenButton_t button ) const {
	const int   fromRight = button == gardenButton_t::SOUND ? 0
		  : button == gardenButton_t::RESTART               ? 1
															: 2;
	const float step = BUTTON_RADIUS * 2.0f + 9.0f;

	return idVec2( width - MARGIN - BUTTON_RADIUS - fromRight * step,
		MARGIN + BUTTON_RADIUS );
}

idVec2 idGardenHud::LevelPlace( int level, const gardenHud_t &shown ) const {
	constexpr float STEP = 22.0f;
	const float first = width * 0.5f - ( shown.numLevels - 1 ) * STEP * 0.5f;

	return idVec2( first + level * STEP, HEIGHT - 17.0f );
}

gardenButton_t idGardenHud::ButtonAt(
	const idVec2 &pointer, const gardenHud_t &shown ) {
	const idVec2 place = ToPoints( pointer );

	for ( const gardenButton_t button : { gardenButton_t::UNDO,
			  gardenButton_t::RESTART, gardenButton_t::SOUND } ) {
		if ( ( ButtonPlace( button ) - place ).Length()
			< BUTTON_RADIUS + 3.0f ) {
			return button;
		}
	}
	return LevelAt( pointer, shown ) != -1 ? gardenButton_t::LEVEL
										   : gardenButton_t::NONE;
}

// one that can be played, -1 if there is none
int idGardenHud::LevelAt(
	const idVec2 &pointer, const gardenHud_t &shown ) const {
	const idVec2 place = ToPoints( pointer );

	for ( int i = 0; i <= shown.numOpen && i < shown.numLevels; i++ ) {
		if ( ( LevelPlace( i, shown ) - place ).Length() < 11.0f ) {
			return i;
		}
	}
	return -1;
}

void idGardenHud::SetHovered( gardenButton_t button, int level ) {
	hovered = button;
	hoveredLevel = level;
}

/*
==============================================================================

    Petals

==============================================================================
*/

void idGardenHud::Scatter( const idVec2 &from, int count ) {
	for ( int i = 0; i < count; i++ ) {
		const float up = 150.0f + 210.0f * random.RandomFloat();

		petals.push_back( {
			.place = ToPoints( from ),
			.speed = idVec2( 110.0f * random.CRandomFloat(), -up ),
			.angle = 180.0f * random.CRandomFloat(),
			.spin = 260.0f * random.CRandomFloat(),
			.age = 0.0f,
			.color = random.RandomInt( 5 ),
		} );
	}
}

void idGardenHud::Think( float seconds ) {
	for ( petal_t &one : petals ) {
		one.age += seconds;
		one.angle += one.spin * seconds;

		// it falls slowly and from side to side, as a leaf does
		one.speed.y += ( 210.0f - one.speed.y * 1.9f ) * seconds;
		one.speed.x += ( idMath::Sin( one.age * 5.0f + one.spin ) * 130.0f
						   - one.speed.x * 1.6f )
			* seconds;
		one.place += one.speed * seconds;
	}
	std::erase_if( petals, []( const petal_t &one ) {
		return one.age > 4.0f || one.place.y > HEIGHT + 20.0f;
	} );
}

void idGardenHud::DrawPetals() {
	static const idVec4 colors[] = {
		idVec4( 1.0f, 0.62f, 0.75f, 1.0f ),
		idVec4( 1.0f, 0.82f, 0.30f, 1.0f ),
		idVec4( 1.0f, 0.98f, 0.95f, 1.0f ),
		idVec4( 0.72f, 0.64f, 0.95f, 1.0f ),
		idVec4( 1.0f, 0.52f, 0.45f, 1.0f ),
	};

	for ( const petal_t &one : petals ) {
		// it turns over while it falls
		const float  flat = idMath::Fabs( idMath::Cos( one.age * 6.0f ) );
		const idVec2 size( 9.0f * ( 0.35f + 0.65f * flat ), 13.0f );
		const float  alpha = Min( ( 4.0f - one.age ) * 2.0f, 1.0f );

		Picture( one.place, size, one.angle, petal,
			Faded( colors[one.color], alpha ) );
	}
}

/*
==============================================================================

    Drawing

==============================================================================
*/

/*
================
idGardenHud::Picture
================
*/
void idGardenHud::Picture( const idVec2 &middle, const idVec2 &size,
	float angle, const idMaterial *material, const idVec4 &color ) const {
	const glIndex_t indexes[] = { 3, 0, 2, 2, 0, 1 };
	const idVec2    corners[] = { idVec2( -0.5f, -0.5f ), idVec2( 0.5f, -0.5f ),
		   idVec2( 0.5f, 0.5f ), idVec2( -0.5f, 0.5f ) };
	const float     sine = idMath::Sin( DEG2RAD( angle ) );
	const float     cosine = idMath::Cos( DEG2RAD( angle ) );

	idDrawVert verts[4];
	for ( int i = 0; i < 4; i++ ) {
		const float x = corners[i].x * size.x;
		const float y = corners[i].y * size.y;

		verts[i].Clear();
		verts[i].xyz.x =
			( middle.x + x * cosine - y * sine ) * SCREEN_WIDTH / width;
		verts[i].xyz.y = middle.y + x * sine + y * cosine;
		verts[i].st = corners[i] + idVec2( 0.5f, 0.5f );
		verts[i].normal.Set( 0.0f, 0.0f, 1.0f );
		verts[i].tangents[0].Set( 1.0f, 0.0f, 0.0f );
		verts[i].tangents[1].Set( 0.0f, 1.0f, 0.0f );
	}
	renderSystem->SetColor( color );
	renderSystem->DrawStretchPic(
		verts, indexes, 4, 6, material, false, 0.0f, 0.0f, 0.0f, 0.0f );
}

float idGardenHud::TextWidth( const char *text, float size ) const {
	const fontInfo_t &letters = font.fontInfoLarge;
	const float       scale = size / 48.0f * letters.glyphScale;

	float total = 0.0f;
	for ( const char *at = text; *at; at++ ) {
		total += letters.glyphs[static_cast<byte>( *at )].xSkip * scale;
	}
	return total;
}

/*
================
idGardenHud::Text

`place` is on the base line. It gets smaller if it is too long
================
*/
void idGardenHud::Text( const idVec2 &place, float size, gardenAlign_t align,
	const idVec4 &color, const char *text, float maxWidth ) const {
	size *= Min( maxWidth / Max( TextWidth( text, size ), 1.0f ), 1.0f );

	const fontInfo_t &letters = font.fontInfoLarge;
	const float       scale = size / 48.0f * letters.glyphScale;
	const float       stretch = SCREEN_WIDTH / width;

	float x = place.x;
	if ( align != gardenAlign_t::LEFT ) {
		const float all = TextWidth( text, size );
		x -= align == gardenAlign_t::CENTER ? all * 0.5f : all;
	}

	renderSystem->SetColor( color );
	for ( const char *at = text; *at; at++ ) {
		const glyphInfo_t &letter = letters.glyphs[static_cast<byte>( *at )];

		if ( letter.glyph ) {
			renderSystem->DrawStretchPic( x * stretch,
				place.y - letter.top * scale,
				letter.imageWidth * scale * stretch, letter.imageHeight * scale,
				letter.s, letter.t, letter.s2, letter.t2, letter.glyph );
		}
		x += letter.xSkip * scale;
	}
}

void idGardenHud::DrawButton(
	gardenButton_t button, const idMaterial *icon, bool enabled ) const {
	const bool   isHovered = enabled && hovered == button;
	const float  size = BUTTON_RADIUS * ( isHovered ? 2.25f : 2.0f );
	const idVec2 place = ButtonPlace( button );
	const float  alpha = enabled ? 1.0f : 0.45f;

	Picture( place, Square( size ), 0.0f, dot, Faded( CREAM, alpha ) );
	Picture( place, Square( size * 0.66f ), 0.0f, icon,
		Faded( isHovered ? CORAL : INK, enabled ? 1.0f : 0.4f ) );
}

void idGardenHud::DrawLevels( const gardenHud_t &shown ) const {
	for ( int i = 0; i < shown.numLevels; i++ ) {
		const idVec2 place = LevelPlace( i, shown );
		const bool   isOpen = i <= shown.numOpen;
		const bool   isDone = i < shown.numOpen;
		const float  size = i == shown.level ? 15.0f
			 : i == hoveredLevel             ? 14.0f
			 : isOpen                        ? 11.0f
											 : 7.0f;

		if ( i == shown.level ) {
			Picture( place, Square( size + 6.0f ), 0.0f, dot, CREAM );
		}
		Picture( place, Square( size ), 0.0f, dot,
			i == shown.level ? CORAL
				: isDone     ? SUNNY
				: isOpen     ? CREAM
							 : Faded( CREAM, 0.7f ) );
	}
}

/*
================
idGardenHud::DrawWish
================
*/
void idGardenHud::DrawWish(
	gardenWish_t wish, const idVec2 &place, float size ) {
	if ( size < 0.03f ) {
		return;
	}
	const bool   wantsSun = wish == gardenWish_t::SUN;
	const idVec2 tip = ToPoints( place );
	const float  height = 32.0f * size;
	const idVec2 middle( tip.x, tip.y - height * 0.5f );

	Picture( middle, Square( height ), 0.0f, bubble, CREAM );
	Picture( middle - idVec2( 0.0f, height * 0.07f ), Square( height * 0.62f ),
		0.0f, wantsSun ? sunIcon : shadeIcon, wantsSun ? SUNNY : SHADY );
}

/*
================
idGardenHud::DrawHand

There, and faded back to where it began
================
*/
void idGardenHud::DrawHand( const idVec2 &from, const idVec2 &to, float time ) {
	const float part = std::fmod( time / 1.8f, 1.0f );
	const float way = idMath::ClampFloat( 0.0f, 1.0f, part * 1.5f );
	const float smooth = way * way * ( 3.0f - 2.0f * way );
	const float alpha = Min( Min( part * 8.0f, ( 1.0f - part ) * 4.0f ), 1.0f );

	const idVec2 start = ToPoints( from );
	const idVec2 place = start + ( ToPoints( to ) - start ) * smooth;

	Picture( place, Square( 34.0f ), 0.0f, ring, Faded( CREAM, alpha ) );
	Picture( place, Square( 13.0f ), 0.0f, dot, Faded( CREAM, alpha ) );
}

/*
================
idGardenHud::Draw
================
*/
void idGardenHud::Draw( const gardenHud_t &shown ) {
	const float middle = width * 0.5f;
	const float shownFor = shown.sinceEnter;

	if ( shown.isTitle ) {
		const float size = Pop( shownFor * 1.4f - 0.3f );

		// in the corner, as the sun goes along the top
		const idVec2 full = idVec2( 240.0f, 80.0f )
			* Min( ( width - BUTTONS_WIDTH ) / 240.0f, 1.0f );
		Picture( full * 0.5f + idVec2( 6.0f, 18.0f ), full * size, 0.0f, name,
			idVec4( 1.0f, 1.0f, 1.0f, Min( size, 1.0f ) ) );
	} else {
		const float alpha =
			idMath::ClampFloat( 0.0f, 1.0f, shownFor * 2.0f - 0.8f );

		Text( idVec2( MARGIN + 6.0f, MARGIN + 25.0f ), 22.0f,
			gardenAlign_t::LEFT, Faded( INK, alpha ), shown.title,
			width - BUTTONS_WIDTH );
	}

	const bool isPraised = !shown.praise.IsEmpty();
	if ( isPraised ) {
		const float size = Pop( shown.sincePraise * 1.8f );

		if ( size > 0.05f ) {
			const idVec2 place( middle, 104.0f + 16.0f * size );

			// with an edge, so that it can be read on any sky
			for ( const idVec2 &side :
				{ idVec2( -1.6f, 0.0f ), idVec2( 1.6f, 0.0f ),
					idVec2( 0.0f, -1.6f ), idVec2( 0.0f, 1.6f ) } ) {
				Text( place + side, 46.0f * size, gardenAlign_t::CENTER, CREAM,
					shown.praise );
			}
			Text( place, 46.0f * size, gardenAlign_t::CENTER, CORAL,
				shown.praise );
		}
	} else {
		const float alpha =
			idMath::ClampFloat( 0.0f, 1.0f, shownFor * 1.5f - 1.4f );

		Text( idVec2( middle, HEIGHT - 43.0f ), 17.0f, gardenAlign_t::CENTER,
			Faded( INK, alpha ), shown.hint, width - 2.0f * MARGIN );
	}

	DrawButton( gardenButton_t::UNDO, undoIcon, shown.canUndo );
	DrawButton( gardenButton_t::RESTART, restartIcon, shown.canUndo );
	DrawButton(
		gardenButton_t::SOUND, shown.isSilent ? silentIcon : soundIcon, true );
	DrawLevels( shown );
}
