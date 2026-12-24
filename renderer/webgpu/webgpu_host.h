// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <functional>

#include <webgpu/webgpu.h>

/*
==============================================================================

    The engine as a guest

    A program that has a window and a device of its own, the editor, wants
    pictures of the engine in its textures. It hands over the device before the
    renderer starts, and then says for each frame where that ends:

        WebGPU_SetTarget( { view, drawHandles } );
        renderSystem->BeginFrame( width, height );
        world->RenderScene( &renderView );
        renderSystem->EndFrame( nullptr, nullptr );

==============================================================================
*/

struct webgpuHost_t {
	WGPUInstance instance;
	WGPUAdapter  adapter;
	WGPUDevice   device;
};

// The engine keeps references of its own. Errors that nobody expects go to the
// device's callback, so it is the host that has to look for them
void WebGPU_SetHost( const webgpuHost_t &host );

struct webgpuTarget_t {
	static constexpr WGPUTextureFormat FORMAT = WGPUTextureFormat_RGBA8Unorm;

	// as large as the frame says, of a texture that can be rendered to
	WGPUTextureView view = nullptr;

	// Draws over the scene, with its depth. The pass has the formats below
	// and is upside down: y goes up from the first row
	std::function<void( WGPURenderPassEncoder pass )> overlay;

	static constexpr WGPUTextureFormat OVERLAY_COLOR =
		WGPUTextureFormat_RGBA8Unorm;
	static constexpr WGPUTextureFormat OVERLAY_DEPTH =
		WGPUTextureFormat_Depth24PlusStencil8;
};

// For every frame until the next call. Without a view a frame ends nowhere
void WebGPU_SetTarget( webgpuTarget_t target );
