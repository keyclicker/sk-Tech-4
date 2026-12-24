// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <functional>
#include <span>

#include "../../toolkit/webgpu/KitDevice.h"
#include "../EditorLines.h"

/*
==============================================================================

    Drawing a viewport

    The engine draws a frame, the lines of the editor go over it with the same
    depth, and the result is a picture that the toolkit can show. All of them
    have one device, that of the toolkit.

==============================================================================
*/

// Before the engine starts: it draws on this device
void EditorDrawing_ShareDevice( const idKitDevice &device );

// Wait until everything is drawn, to measure it
void EditorDrawing_Finish( const idKitDevice &device );

// Lines in the memory of the GPU. Set them when they are others
class idEditorLineBuffer {
public:
	explicit idEditorLineBuffer( const idKitDevice &device )
		: device( device ) {}
	~idEditorLineBuffer();

	idEditorLineBuffer( const idEditorLineBuffer & ) = delete;
	idEditorLineBuffer &operator=( const idEditorLineBuffer & ) = delete;

	void Set( const idEditorLines &lines );

private:
	friend class idEditorDrawing;

	struct part_t {
		WGPUBuffer buffer = nullptr;
		size_t     capacity = 0; // bytes
		uint32_t   num = 0;
	};

	const idKitDevice &device;
	part_t             lines;
	part_t             triangles;

	void Upload( part_t &part, const void *data, size_t num, size_t size );
};

// The first ones are drawn first
struct editorLayer_t {
	const idEditorLineBuffer *lines;
	bool                      onTop = false; // of walls that are in front
	float                     fade = 1.0f;
};

class idEditorDrawing {
public:
	static constexpr int MAX_LAYERS = 16;

	explicit idEditorDrawing( const idKitDevice &device );
	~idEditorDrawing();

	idEditorDrawing( const idEditorDrawing & ) = delete;
	idEditorDrawing &operator=( const idEditorDrawing & ) = delete;

	// The function renders the scene, null leaves the background
	void Draw( const idKitPicture &into, const idEditorCamera &camera,
		kitColor_t background, const std::function<void()> &scene,
		std::span<const editorLayer_t> layers );

private:
	const idKitDevice  &device;
	WGPUBindGroupLayout layout = nullptr;
	WGPUBindGroup       group = nullptr;
	WGPUBuffer          views = nullptr;

	struct pipelines_t {
		WGPURenderPipeline lines = nullptr;
		WGPURenderPipeline triangles = nullptr;
	};
	pipelines_t inScene;
	pipelines_t onTop;

	WGPURenderPipeline CreatePipeline( WGPUShaderModule shader,
		WGPUPipelineLayout pipelineLayout, bool isLines, bool isOnTop );
	void CreateViews();
	void DrawLayers( WGPURenderPassEncoder pass,
		std::span<const editorLayer_t>     layers ) const;
};
