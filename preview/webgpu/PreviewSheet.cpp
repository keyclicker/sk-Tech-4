// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <functional>

#include "../../toolkit/KitPainter.h"
#include "../../toolkit/KitWidgets.h"
#include "../../toolkit/webgpu/KitRenderer.h"
#include "PreviewSheet.h"

// units, which are pixels here
constexpr float GAP = 8.0f;
constexpr float LINE = 16.0f;
constexpr float TITLE = 24.0f;

// Nobody is there
class idPreviewPlatform final : public idKitPlatform {
public:
	double Time() override { return 0.0; }
	void SetCursor( kitCursor_t ) override {}
	void SetTextInput( const kitRect_t * ) override {}
	void SetClipboard( std::string_view ) override {}
	void RequestPaste() override {}
};

// The number of an image of the toolkit. 0 is none
static kitImage_t ImageOf( size_t tile ) {
	return static_cast<kitImage_t>( tile + 1 );
}

/*
================
DrawPage
================
*/
static std::unique_ptr<idKitPicture> DrawPage( const idKitDevice &device,
	int width, int height,
	const std::function<void( idKitRenderer &renderer )> &setImages,
	const idKit::program_t                               &program ) {
	idPreviewPlatform platform;
	idKitFonts        fonts;
	idKitDrawList     list;
	idKitPainter      painter( fonts, list );
	idKitRenderer     renderer(
        device.Device(), device.Queue(), idKitPicture::FORMAT );
	idKit ui( platform, fonts );

	setImages( renderer );
	ui.SetTheme( KitTheme_Dark() );
	ui.SetView(
		static_cast<float>( width ), static_cast<float>( height ), 1.0f );
	ui.Frame( program );
	painter.Paint( ui.Tree(), ui.Theme(), ui.Scale() );
	renderer.Prepare( list, fonts.Atlas(), width, height );

	auto page = std::make_unique<idKitPicture>( device, width, height );
	page->Draw( [&]( auto pass ) { renderer.Draw( pass ); } );
	return page;
}

static kitLayout_t Square( float size ) {
	return { .width = KitFixed( size ), .height = KitFixed( size ) };
}

/*
================
DescribeTile
================
*/
static void DescribeTile( idKit &ui, const previewTile_t &tile,
	kitImage_t image, float size, bool hasFolders ) {
	const idKitItem cell = ui.Column( { .width = KitFixed( size ) } );
	KitImage( ui, tile.name, image, Square( size ) );

	const auto line = [&]( std::string_view text, kitTone_t tone ) {
		const idKitItem row = ui.Row( { .height = KitFixed( LINE ) } );
		KitLabel( ui, text, { .width = KitGrow(), .tone = tone } );
	};
	const std::string_view name = tile.name;
	const size_t           slash = name.rfind( '/' );
	if ( hasFolders ) {
		line( slash == name.npos ? "" : name.substr( 0, slash + 1 ),
			kitTone_t::MUTED );
	}
	line( slash == name.npos ? name : name.substr( slash + 1 ),
		kitTone_t::NORMAL );
	line( tile.note, kitTone_t::MUTED );
}

/*
================
PreviewSheet_Draw
================
*/
std::unique_ptr<idKitPicture> PreviewSheet_Draw(
	const idKitDevice &device, const previewSheet_t &sheet ) {
	const int   num = static_cast<int>( sheet.tiles.size() );
	const int   numRows = ( num + sheet.columns - 1 ) / sheet.columns;
	const auto  size = static_cast<float>( sheet.size );
	const float width = GAP + ( size + GAP ) * sheet.columns;

	const bool  hasFolders = std::ranges::any_of( sheet.tiles,
		 []( const previewTile_t &tile ) { return tile.name.contains( '/' ); } );
	const float texts = LINE * ( hasFolders ? 3.0f : 2.0f );
	const float height = GAP + TITLE + ( size + texts + GAP ) * numRows;

	return DrawPage(
		device, static_cast<int>( width ), static_cast<int>( height ),
		[&]( idKitRenderer &renderer ) {
			for ( size_t i = 0; i < sheet.tiles.size(); i++ ) {
				renderer.SetImage(
					ImageOf( i ), sheet.tiles[i].picture->View() );
			}
		},
		[&]( idKit &ui ) {
			const idKitItem page = ui.Column( { .width = KitGrow(),
				.height = KitGrow(),
				.padding = { GAP, GAP, GAP, 0.0f },
				.gap = GAP } );
			{
				const idKitItem title =
					ui.Row( { .height = KitFixed( TITLE - GAP ) } );
				KitHeading( ui, sheet.title, { .width = KitGrow() } );
			}

			for ( int row = 0; row < numRows; row++ ) {
				const idKitItem line = ui.Row( { .gap = GAP } );
				for ( int i = row * sheet.columns;
					i < std::min( num, ( row + 1 ) * sheet.columns ); i++ ) {
					DescribeTile(
						ui, sheet.tiles[i], ImageOf( i ), size, hasFolders );
				}
			}
		} );
}

std::unique_ptr<idKitPicture> PreviewSheet_Shrink(
	const idKitDevice &device, const idKitPicture &picture, int size ) {
	return DrawPage(
		device, size, size,
		[&]( idKitRenderer &renderer ) {
			renderer.SetImage( ImageOf( 0 ), picture.View() );
		},
		[&]( idKit &ui ) {
			KitImage(
				ui, "", ImageOf( 0 ), Square( static_cast<float>( size ) ) );
		} );
}
