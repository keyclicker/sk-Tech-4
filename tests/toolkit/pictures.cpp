// SPDX-License-Identifier: GPL-3.0-or-later
//
// Draws what the toolkit draws with, for pictures_test.py to compare:
//
//   sktech4-toolkit-pictures <folder>
//
// Exits with 77 if there is no GPU.

#include <cstdio>
#include <string>

#include "../../toolkit/KitFonts.h"
#include "../../toolkit/KitTheme.h"
#include "../../toolkit/webgpu/KitDevice.h"
#include "../../toolkit/webgpu/KitRenderer.h"

constexpr int SKIPPED = 77;

/*
==============================================================================

    Scenes

==============================================================================
*/

static void DrawBoxes( idKitDrawList &list, const kitTheme_t &theme ) {
	const kitRect_t box = { 10.0f, 10.0f, 60.0f, 40.0f };
	const auto      at = [&]( int column, int row ) {
        return kitRect_t{ box.x + static_cast<float>( column ) * 74.0f,
            box.y + static_cast<float>( row ) * 54.0f, box.w, box.h };
	};

	list.Box( at( 0, 0 ), { .fill = theme.button } );
	list.Box( at( 1, 0 ), { .fill = theme.button, .corner = 8.0f } );
	list.Box( at( 2, 0 ), { .fill = theme.button, .corner = 20.0f } );
	list.Box( at( 3, 0 ),
		{ .fill = theme.field,
			.line = theme.accent,
			.lineWidth = 1.0f,
			.corner = 6.0f } );

	// the left ones round, the top right one cut off
	list.Box( at( 0, 1 ),
		{ .fill = theme.button,
			.corner = 12.0f,
			.corners = KIT_TOP_LEFT | KIT_BOTTOM_LEFT,
			.cuts = KIT_TOP_RIGHT } );
	list.Box( at( 1, 1 ),
		{ .line = theme.focus, .lineWidth = 3.0f, .corner = 10.0f } );
	list.Shadow(
		at( 2, 1 ), kitColor_t::Hex( 0 ).WithAlpha( 200 ), 8.0f, 4.0f );
	list.Box( at( 2, 1 ), { .fill = theme.popup, .corner = 4.0f } );
	list.Box( at( 3, 1 ),
		{ .fill = theme.accent.WithAlpha( 128 ),
			.line = theme.accent,
			.lineWidth = 2.0f,
			.corner = 8.0f,
			.cuts = KIT_CORNERS } );

	// a clip in the middle of a corner
	list.SetClip( { 10.0f, 118.0f, 40.0f, 24.0f } );
	list.Box( at( 0, 2 ), { .fill = theme.accent, .corner = 16.0f } );
}

static void DrawText(
	idKitDrawList &list, idKitFonts &fonts, const kitTheme_t &theme ) {
	constexpr std::string_view LINES[] = {
		"Hamburgefonstiv 0123456789 AVATAR To Ty",
		"Щастям б'ється жук їх глицю, ґанок Є",
	};

	float y = 6.0f;
	for ( const float size : { 13.0f, 16.25f, 26.0f } ) {
		for ( const kitFace_t face :
			{ kitFace_t::TEXT, kitFace_t::STRONG, kitFace_t::MONO } ) {
			for ( const std::string_view line : LINES ) {
				const kitTextStyle_t style = { face, size };
				y += fonts.LineHeight( style );
				fonts.Draw( list, line, style, { 8.0f, y }, theme.text );
			}
		}
	}
}

static void DrawIcons(
	idKitDrawList &list, idKitFonts &fonts, const kitTheme_t &theme ) {
	float y = 8.0f;
	for ( const int size : { 14, 18, 28 } ) {
		float x = 8.0f;
		for ( int i = 1; i < static_cast<int>( kitIcon_t::COUNT ); i++ ) {
			fonts.DrawIcon(
				list, static_cast<kitIcon_t>( i ), { x, y }, size, theme.text );
			x += static_cast<float>( size + 6 );
		}
		y += static_cast<float>( size + 6 );
	}
}

/*
==============================================================================

    Pictures

==============================================================================
*/

struct pictures_t {
	const idKitDevice &device;
	std::string        folder;
	idKitRenderer      renderer{ device.Device(), device.Queue(),
        idKitPicture::FORMAT };
	idKitFonts         fonts;
	idKitDrawList      list;

	template<class function_t>
	bool Make( const std::string &name, int width, int height,
		const kitTheme_t &theme, function_t draw ) {
		const kitRect_t all = { 0.0f, 0.0f, static_cast<float>( width ),
			static_cast<float>( height ) };
		list.Clear();
		list.SetClip( all );
		list.Box( all, { .fill = theme.panel } );
		draw();

		renderer.Prepare( list, fonts.Atlas(), width, height );
		idKitPicture picture( device, width, height );
		picture.Draw(
			[&]( WGPURenderPassEncoder pass ) { renderer.Draw( pass ); } );

		return picture.WritePng( folder + "/" + name + ".png" );
	}
};

static bool MakeAll( pictures_t &pictures ) {
	bool good = true;

	for ( const auto &[suffix, theme] : { std::pair( "dark", &KitTheme_Dark() ),
			  std::pair( "light", &KitTheme_Light() ) } ) {
		const std::string end = std::string( "-" ) + suffix;

		good &= pictures.Make( "boxes" + end, 310, 180, *theme,
			[&]() { DrawBoxes( pictures.list, *theme ); } );
		good &= pictures.Make( "text" + end, 620, 480, *theme,
			[&]() { DrawText( pictures.list, pictures.fonts, *theme ); } );
		good &= pictures.Make( "icons" + end, 460, 100, *theme,
			[&]() { DrawIcons( pictures.list, pictures.fonts, *theme ); } );
	}

	// an image between boxes, and one that is gone
	idKitPicture inner( pictures.device, 32, 32 );
	pictures.list.Clear();
	pictures.list.SetClip( { 0.0f, 0.0f, 32.0f, 32.0f } );
	pictures.list.Box(
		{ 0.0f, 0.0f, 32.0f, 32.0f }, { .fill = kitColor_t::Hex( 0x2060c0 ) } );
	pictures.list.Box( { 8.0f, 8.0f, 16.0f, 16.0f },
		{ .fill = kitColor_t::Hex( 0xf0c030 ), .corner = 8.0f } );
	pictures.renderer.Prepare( pictures.list, pictures.fonts.Atlas(), 32, 32 );
	inner.Draw(
		[&]( WGPURenderPassEncoder pass ) { pictures.renderer.Draw( pass ); } );

	constexpr kitImage_t image = 1;
	constexpr kitImage_t gone = 2;
	pictures.renderer.SetImage( image, inner.View() );
	pictures.renderer.SetImage( gone, inner.View() );
	pictures.renderer.RemoveImage( gone );
	good &= pictures.Make( "image", 200, 100, KitTheme_Dark(), [&]() {
		idKitDrawList &list = pictures.list;
		list.Image( { 10.0f, 10.0f, 80.0f, 80.0f }, image, 12.0f );
		list.Box( { 80.0f, 40.0f, 30.0f, 20.0f },
			{ .fill = KitTheme_Dark().accent } );
		list.Image( { 100.0f, 10.0f, 40.0f, 80.0f }, image, 0.0f );
		list.Image( { 150.0f, 10.0f, 40.0f, 80.0f }, gone, 0.0f );
	} );
	return good;
}

int main( int argc, char **argv ) {
	if ( argc != 2 ) {
		printf( "usage: sktech4-toolkit-pictures <folder>\n" );
		return EXIT_FAILURE;
	}

	int result = SKIPPED;
	idKitDevice::Request(
		[&]( std::unique_ptr<idKitDevice> device, const std::string &error ) {
			if ( !device ) {
				printf( "%s, skipped\n", error.c_str() );
				return;
			}
			pictures_t pictures{ .device = *device, .folder = argv[1] };
			result = MakeAll( pictures ) ? EXIT_SUCCESS : EXIT_FAILURE;

			if ( !device->Error().empty() ) {
				printf( "WebGPU: %s\n", device->Error().c_str() );
				result = EXIT_FAILURE;
			}
		} );
	return result;
}
