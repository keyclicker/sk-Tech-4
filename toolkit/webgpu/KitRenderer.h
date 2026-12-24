// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <unordered_map>
#include <vector>

#include <webgpu/webgpu.h>

#include "../KitAtlas.h"
#include "../KitDrawList.h"

/*
==============================================================================

    Draws with WebGPU

    On a device that somebody else has, into a pass that somebody else begins:
    the engine and the toolkit share one, and a picture of the engine is an
    image here. For each picture:

        renderer.Prepare( list, fonts.Atlas(), width, height );
        ... begin a pass ...
        renderer.Draw( pass );

    Colors are gamma encoded and mixed that way, as in the engine, so the
    target must not have an sRGB format.

==============================================================================
*/

class idKitRenderer {
public:
	// Keeps its own references to the device and the queue
	idKitRenderer(
		WGPUDevice device, WGPUQueue queue, WGPUTextureFormat target );
	~idKitRenderer();

	idKitRenderer( const idKitRenderer & ) = delete;
	idKitRenderer &operator=( const idKitRenderer & ) = delete;

	// Hand over to the queue what the next Draw needs. The size of the target
	// is in pixels
	void Prepare(
		const idKitDrawList &list, idKitAtlas &atlas, int width, int height );

	void Draw( WGPURenderPassEncoder pass );

	// A texture that the interface can show, with colors that are multiplied
	// by their alpha. The program chooses the number, which stays when the
	// picture gets another view, after a change of its size. It may be drawn
	// into between two pictures
	void SetImage( kitImage_t image, WGPUTextureView view );
	void RemoveImage( kitImage_t image );

private:
	WGPUDevice device;
	WGPUQueue  queue;

	WGPUBindGroupLayout viewLayout = nullptr;
	WGPUBindGroupLayout imageLayout = nullptr;
	WGPURenderPipeline  pipeline = nullptr;
	WGPUSampler         sampler = nullptr;
	WGPUBuffer          viewBuffer = nullptr;

	WGPUBuffer quadBuffer = nullptr;
	size_t     quadCapacity = 0; // bytes

	WGPUTexture   atlasTexture = nullptr;
	int           atlasSize = 0;
	WGPUBindGroup viewGroup = nullptr;

	std::unordered_map<kitImage_t, WGPUBindGroup> images;

	std::vector<kitBatch_t> batches;

	void CreateLayouts();
	void CreatePipeline( WGPUTextureFormat target );
	void CreateAtlasTexture( int size );
	void UploadAtlas( idKitAtlas &atlas );
	void UploadQuads( const std::vector<kitQuad_t> &quads );

	WGPUBindGroup CreateImageGroup( WGPUTextureView view );
};
