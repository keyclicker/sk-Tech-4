// SPDX-License-Identifier: GPL-3.0-or-later

#include "../precompiled.h"

#include "EditorView.h"

idEditorView::idEditorView( idKitPlatform &platform, const idKitDevice &device,
	WGPUTextureFormat target, idEditor &editor )
	: editor( editor ),
	  renderer( device.Device(), device.Queue(), target ),
	  ui( platform, fonts ) {}

void idEditorView::SetView( int newWidth, int newHeight, float newScale ) {
	width = newWidth;
	height = newHeight;
	ui.SetView(
		static_cast<float>( width ), static_cast<float>( height ), newScale );
}

void idEditorView::Update() {
	ui.SetTheme( editor.Theme() );
	if ( editor.IsMoving() ) {
		ui.Invalidate();
	}
	ui.Frame( Program() );

	// however often the mouse has moved, once is enough
	if ( editor.FollowTool() ) {
		ui.Invalidate();
		ui.Frame( Program() );
	}
}

void idEditorView::Prepare() {
	const auto setImage = [&]( idEditor::picture_t changed ) {
		renderer.SetImage( changed.image, changed.picture->View() );
	};
	editor.DrawViewports( ui, setImage );
	if ( editor.WorkOnAssets( ui, setImage ) ) {
		ui.Invalidate();
	}
	painter.Paint( ui.Tree(), ui.Theme(), ui.Scale() );
	renderer.Prepare( list, fonts.Atlas(), width, height );
}
