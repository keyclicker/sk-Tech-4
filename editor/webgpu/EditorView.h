// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "../../toolkit/KitPainter.h"
#include "../../toolkit/webgpu/KitRenderer.h"
#include "../Editor.h"

// The editor and all it takes to draw it, without what shows it: that is a
// window, or a picture
class idEditorView {
public:
	idEditorView( idKitPlatform &platform, const idKitDevice &device,
		WGPUTextureFormat target, idEditor &editor );

	idKit &Ui() { return ui; }

	// what the kit wants to have described
	idKit::program_t Program() {
		return [this]( idKit &kit ) { editor.Describe( kit ); };
	}

	void SetView( int newWidth, int newHeight, float newScale );

	// Answer the events, then draw the viewports and get everything ready for
	// a pass
	void Update();
	void Prepare();
	void Draw( WGPURenderPassEncoder pass ) { renderer.Draw( pass ); }

private:
	idEditor     &editor;
	idKitFonts    fonts;
	idKitDrawList list;
	idKitPainter  painter{ fonts, list };
	idKitRenderer renderer;
	idKit         ui;
	int           width = 0;
	int           height = 0;
};
