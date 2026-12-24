// SPDX-License-Identifier: GPL-3.0-or-later

#include "GalleryView.h"

#include <chrono>

idGalleryView::idGalleryView( idKitPlatform &platform,
	const idKitDevice &device, WGPUTextureFormat target )
	: device( device ),
	  renderer( device.Device(), device.Queue(), target ),
	  ui( platform, fonts ),
	  planRenderer( device.Device(), device.Queue(), idKitPicture::FORMAT ) {}

void idGalleryView::SetView( int newWidth, int newHeight, float scale ) {
	width = newWidth;
	height = newHeight;
	screenScale = scale;
}

// how long a function takes, in milliseconds
template<class function_t>
static double Measure( function_t function ) {
	const auto start = std::chrono::steady_clock::now();
	function();
	return std::chrono::duration<double, std::milli>(
		std::chrono::steady_clock::now() - start )
		.count();
}

void idGalleryView::Update() {
	const auto adopt = [&]() {
		ui.SetTheme( gallery.Theme() );
		ui.SetView( static_cast<float>( width ), static_cast<float>( height ),
			gallery.Scale() > 0.0f ? gallery.Scale() : screenScale );
	};
	const auto look = [&]() {
		return std::pair( &gallery.Theme(), gallery.Scale() );
	};

	times.describe = Measure( [&]() {
		adopt();
		const auto before = look();
		ui.Frame( Program() );

		// the user has just chosen another one
		if ( look() != before ) {
			adopt();
			ui.Frame( Program() );
		}
	} );
}

void idGalleryView::Prepare() {
	for ( auto &[area, map] : gallery.Maps() ) {
		if ( map.used ) {
			DrawPlan( map );
		}
	}

	times.paint = Measure( [&]() {
		painter.Paint( ui.Tree(), ui.Theme(), ui.Scale() );
		renderer.Prepare( list, fonts.Atlas(), width, height );
	} );
	gallery.SetTimes( times );
}

// the image of an area, as large as it is there
void idGalleryView::DrawPlan( idGallery::map_t &map ) {
	const int index = ui.Tree().Find( map.node );
	if ( index == KIT_NO_NODE ) {
		return;
	}
	const kitRect_t rect = ui.Tree()[index].rect;
	if ( rect.IsEmpty() ) {
		return;
	}
	const int planWidth = static_cast<int>( rect.w );
	const int planHeight = static_cast<int>( rect.h );

	std::unique_ptr<idKitPicture> &picture = plans[map.image];
	if ( !picture || picture->Width() != planWidth
		|| picture->Height() != planHeight ) {
		picture =
			std::make_unique<idKitPicture>( device, planWidth, planHeight );
		renderer.SetImage( map.image, picture->View() );
	}

	gallery.PaintMap( list, map, { rect.w, rect.h }, ui.Scale() );
	planRenderer.Prepare( list, planAtlas, planWidth, planHeight );
	picture->Draw(
		[&]( WGPURenderPassEncoder pass ) { planRenderer.Draw( pass ); } );
}
