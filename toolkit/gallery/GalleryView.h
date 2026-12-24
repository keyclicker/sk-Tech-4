// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <memory>
#include <unordered_map>

#include "../KitPainter.h"
#include "../webgpu/KitDevice.h"
#include "../webgpu/KitRenderer.h"
#include "Gallery.h"

// The gallery and all it takes to draw it, without what shows it: that is a
// window, or a picture
class idGalleryView {
public:
	idGalleryView( idKitPlatform &platform, const idKitDevice &device,
		WGPUTextureFormat target );

	idKit &Ui() { return ui; }
	idGallery &Gallery() { return gallery; }

	// what the kit wants to have described
	idKit::program_t Program() {
		return [this]( idKit &kit ) { gallery.Describe( kit ); };
	}

	// The size of the target, and the scale unless the gallery has its own
	void SetView( int newWidth, int newHeight, float scale );

	// Answer the events, then get everything ready for a pass
	void Update();
	void Prepare();
	void Draw( WGPURenderPassEncoder pass ) { renderer.Draw( pass ); }

private:
	const idKitDevice &device;

	idKitFonts    fonts;
	idKitDrawList list;
	idKitPainter  painter{ fonts, list };
	idKitRenderer renderer;
	idKit         ui;
	idGallery     gallery;

	int                width = 0;
	int                height = 0;
	float              screenScale = 1.0f;
	idGallery::times_t times;

	// the plans, each is an image. They have no text
	idKitRenderer                                                 planRenderer;
	idKitAtlas                                                    planAtlas;
	std::unordered_map<kitImage_t, std::unique_ptr<idKitPicture>> plans;

	void DrawPlan( idGallery::map_t &map );
};
