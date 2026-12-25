// SPDX-License-Identifier: GPL-3.0-or-later

#include "../../edit/precompiled.h"

#include "../../renderer/webgpu/webgpu_host.h"
#include "PreviewDrawing.h"

void PreviewDrawing_Draw( const idPreview &preview, const idKitPicture &into ) {
	const idVec3 &background = PREVIEW_BACKGROUND;
	cvarSystem->SetCVarString(
		"r_clear", va( "%f %f %f", background.x, background.y, background.z ) );

	WebGPU_SetTarget( { into.View(), {} } );
	renderSystem->BeginFrame( into.Width(), into.Height() );
	preview.Render();
	renderSystem->EndFrame( nullptr, nullptr );
	WebGPU_SetTarget( {} );
}
