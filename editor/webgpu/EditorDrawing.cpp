// SPDX-License-Identifier: GPL-3.0-or-later

#include "../precompiled.h"

#include <webgpu/wgpu.h>

#include "../../renderer/webgpu/webgpu_host.h"
#include "../../sys/native_window.h"
#include "EditorDrawing.h"
#include "EditorShader.h"

// what the engine asks for a window, which it doesn't have here
nativeWindow_t WebGPUWindow_GetNative() {
	return {};
}

void EditorDrawing_ShareDevice( const idKitDevice &device ) {
	WebGPU_SetHost( { .instance = device.Instance(),
		.adapter = device.Adapter(),
		.device = device.Device() } );
}

void EditorDrawing_Finish( const idKitDevice &device ) {
	wgpuDevicePoll( device.Device(), true, nullptr );
}

/*
==============================================================================

    idEditorLineBuffer

==============================================================================
*/

idEditorLineBuffer::~idEditorLineBuffer() {
	for ( const part_t &part : { lines, triangles } ) {
		if ( part.buffer ) {
			wgpuBufferRelease( part.buffer );
		}
	}
}

void idEditorLineBuffer::Upload(
	part_t &part, const void *data, size_t num, size_t size ) {
	const size_t bytes = num * size;

	if ( bytes > part.capacity ) {
		if ( part.buffer ) {
			wgpuBufferRelease( part.buffer );
		}
		part.capacity = std::max<size_t>( num * 3 / 2, 64 ) * size;

		WGPUBufferDescriptor descriptor = WGPU_BUFFER_DESCRIPTOR_INIT;
		descriptor.usage = WGPUBufferUsage_Vertex | WGPUBufferUsage_CopyDst;
		descriptor.size = part.capacity;
		part.buffer = wgpuDeviceCreateBuffer( device.Device(), &descriptor );
	}
	if ( bytes > 0 ) {
		wgpuQueueWriteBuffer( device.Queue(), part.buffer, 0, data, bytes );
	}
	part.num = static_cast<uint32_t>( num );
}

void idEditorLineBuffer::Set( const idEditorLines &from ) {
	Upload( lines, from.Lines().data(), from.Lines().size(),
		sizeof( editorLine_t ) );
	Upload( triangles, from.Triangles().data(), from.Triangles().size(),
		sizeof( editorCorner_t ) );
}

/*
==============================================================================

    Pipelines

==============================================================================
*/

// view_t of lines.wgsl. Each layer has one, as far apart as WebGPU wants
struct alignas( 256 ) layerView_t {
	std::array<idVec4, 4> rows;
	float                 width;
	float                 height;
	float                 closer;
	float                 fade;
};
constexpr size_t VIEW_SIZE = 80; // that the shader sees

static WGPUStringView MakeString( const char *text ) {
	return { text, WGPU_STRLEN };
}

void idEditorDrawing::CreateViews() {
	WGPUBufferDescriptor buffer = WGPU_BUFFER_DESCRIPTOR_INIT;
	buffer.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
	buffer.size = sizeof( layerView_t ) * MAX_LAYERS;
	views = wgpuDeviceCreateBuffer( device.Device(), &buffer );

	WGPUBindGroupLayoutEntry place = WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT;
	place.visibility = WGPUShaderStage_Vertex;
	place.buffer.type = WGPUBufferBindingType_Uniform;
	place.buffer.hasDynamicOffset = true;
	place.buffer.minBindingSize = VIEW_SIZE;

	WGPUBindGroupLayoutDescriptor layoutDescriptor =
		WGPU_BIND_GROUP_LAYOUT_DESCRIPTOR_INIT;
	layoutDescriptor.entryCount = 1;
	layoutDescriptor.entries = &place;
	layout =
		wgpuDeviceCreateBindGroupLayout( device.Device(), &layoutDescriptor );

	WGPUBindGroupEntry entry = WGPU_BIND_GROUP_ENTRY_INIT;
	entry.buffer = views;
	entry.size = VIEW_SIZE;

	WGPUBindGroupDescriptor descriptor = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
	descriptor.layout = layout;
	descriptor.entryCount = 1;
	descriptor.entries = &entry;
	group = wgpuDeviceCreateBindGroup( device.Device(), &descriptor );
}

WGPURenderPipeline idEditorDrawing::CreatePipeline( WGPUShaderModule shader,
	WGPUPipelineLayout pipelineLayout, bool isLines, bool isOnTop ) {
	struct member_t {
		WGPUVertexFormat format;
		size_t           offset;
	};
	static constexpr member_t LINE[] = {
		{ WGPUVertexFormat_Float32x3, offsetof( editorLine_t, from ) },
		{ WGPUVertexFormat_Unorm8x4, offsetof( editorLine_t, color ) },
		{ WGPUVertexFormat_Float32x3, offsetof( editorLine_t, to ) },
		{ WGPUVertexFormat_Float32, offsetof( editorLine_t, width ) },
	};
	static constexpr member_t CORNER[] = {
		{ WGPUVertexFormat_Float32x3, offsetof( editorCorner_t, xyz ) },
		{ WGPUVertexFormat_Unorm8x4, offsetof( editorCorner_t, color ) },
	};
	const std::span<const member_t> members =
		isLines ? std::span<const member_t>( LINE ) : CORNER;

	std::vector<WGPUVertexAttribute> attributes;
	for ( const member_t &member : members ) {
		WGPUVertexAttribute attribute = WGPU_VERTEX_ATTRIBUTE_INIT;
		attribute.format = member.format;
		attribute.offset = member.offset;
		attribute.shaderLocation = static_cast<uint32_t>( attributes.size() );
		attributes.push_back( attribute );
	}
	WGPUVertexBufferLayout buffer = WGPU_VERTEX_BUFFER_LAYOUT_INIT;
	buffer.stepMode =
		isLines ? WGPUVertexStepMode_Instance : WGPUVertexStepMode_Vertex;
	buffer.arrayStride =
		isLines ? sizeof( editorLine_t ) : sizeof( editorCorner_t );
	buffer.attributeCount = attributes.size();
	buffer.attributes = attributes.data();

	WGPUBlendState blend = WGPU_BLEND_STATE_INIT;
	blend.color = { WGPUBlendOperation_Add, WGPUBlendFactor_SrcAlpha,
		WGPUBlendFactor_OneMinusSrcAlpha };
	blend.alpha = { WGPUBlendOperation_Add, WGPUBlendFactor_One,
		WGPUBlendFactor_OneMinusSrcAlpha };

	WGPUColorTargetState color = WGPU_COLOR_TARGET_STATE_INIT;
	color.format = webgpuTarget_t::OVERLAY_COLOR;
	color.blend = &blend;

	WGPUFragmentState fragment = WGPU_FRAGMENT_STATE_INIT;
	fragment.module = shader;
	fragment.entryPoint =
		MakeString( isLines ? "lineFragment" : "solidFragment" );
	fragment.targetCount = 1;
	fragment.targets = &color;

	WGPUDepthStencilState depth = WGPU_DEPTH_STENCIL_STATE_INIT;
	depth.format = webgpuTarget_t::OVERLAY_DEPTH;
	depth.depthWriteEnabled = WGPUOptionalBool_False;
	depth.depthCompare =
		isOnTop ? WGPUCompareFunction_Always : WGPUCompareFunction_LessEqual;

	WGPURenderPipelineDescriptor descriptor =
		WGPU_RENDER_PIPELINE_DESCRIPTOR_INIT;
	descriptor.layout = pipelineLayout;
	descriptor.vertex.module = shader;
	descriptor.vertex.entryPoint =
		MakeString( isLines ? "lineVertex" : "solidVertex" );
	descriptor.vertex.bufferCount = 1;
	descriptor.vertex.buffers = &buffer;
	descriptor.primitive.topology = isLines
		? WGPUPrimitiveTopology_TriangleStrip
		: WGPUPrimitiveTopology_TriangleList;
	descriptor.depthStencil = &depth;
	descriptor.fragment = &fragment;
	return wgpuDeviceCreateRenderPipeline( device.Device(), &descriptor );
}

idEditorDrawing::idEditorDrawing( const idKitDevice &device )
	: device( device ) {
	CreateViews();

	WGPUShaderSourceWGSL source = WGPU_SHADER_SOURCE_WGSL_INIT;
	source.code = MakeString( editorLinesWgsl );
	WGPUShaderModuleDescriptor moduleDescriptor =
		WGPU_SHADER_MODULE_DESCRIPTOR_INIT;
	moduleDescriptor.nextInChain = &source.chain;
	const WGPUShaderModule shader =
		wgpuDeviceCreateShaderModule( device.Device(), &moduleDescriptor );

	WGPUPipelineLayoutDescriptor layoutDescriptor =
		WGPU_PIPELINE_LAYOUT_DESCRIPTOR_INIT;
	layoutDescriptor.bindGroupLayoutCount = 1;
	layoutDescriptor.bindGroupLayouts = &layout;
	const WGPUPipelineLayout pipelineLayout =
		wgpuDeviceCreatePipelineLayout( device.Device(), &layoutDescriptor );

	inScene = { CreatePipeline( shader, pipelineLayout, true, false ),
		CreatePipeline( shader, pipelineLayout, false, false ) };
	onTop = { CreatePipeline( shader, pipelineLayout, true, true ),
		CreatePipeline( shader, pipelineLayout, false, true ) };

	wgpuPipelineLayoutRelease( pipelineLayout );
	wgpuShaderModuleRelease( shader );
}

idEditorDrawing::~idEditorDrawing() {
	for ( const pipelines_t &pipelines : { inScene, onTop } ) {
		wgpuRenderPipelineRelease( pipelines.lines );
		wgpuRenderPipelineRelease( pipelines.triangles );
	}
	wgpuBindGroupRelease( group );
	wgpuBindGroupLayoutRelease( layout );
	wgpuBufferRelease( views );
}

/*
==============================================================================

    A frame

==============================================================================
*/

void idEditorDrawing::DrawLayers(
	WGPURenderPassEncoder pass, std::span<const editorLayer_t> layers ) const {
	for ( size_t i = 0; i < layers.size(); i++ ) {
		const idEditorLineBuffer &from = *layers[i].lines;
		const pipelines_t        &pipelines = layers[i].onTop ? onTop : inScene;

		const auto offset = static_cast<uint32_t>( i * sizeof( layerView_t ) );
		wgpuRenderPassEncoderSetBindGroup( pass, 0, group, 1, &offset );

		if ( from.triangles.num > 0 ) {
			wgpuRenderPassEncoderSetPipeline( pass, pipelines.triangles );
			wgpuRenderPassEncoderSetVertexBuffer(
				pass, 0, from.triangles.buffer, 0, WGPU_WHOLE_SIZE );
			wgpuRenderPassEncoderDraw( pass, from.triangles.num, 1, 0, 0 );
		}
		if ( from.lines.num > 0 ) {
			wgpuRenderPassEncoderSetPipeline( pass, pipelines.lines );
			wgpuRenderPassEncoderSetVertexBuffer(
				pass, 0, from.lines.buffer, 0, WGPU_WHOLE_SIZE );
			wgpuRenderPassEncoderDraw( pass, 4, from.lines.num, 0, 0 );
		}
	}
}

void idEditorDrawing::Draw( const idKitPicture &into,
	const idEditorCamera &camera, kitColor_t background,
	const std::function<void()>   &scene,
	std::span<const editorLayer_t> layers ) {
	// far enough to win against the wall that a line is on
	constexpr float CLOSER = 1e-5f;

	layers = layers.first( std::min<size_t>( layers.size(), MAX_LAYERS ) );
	std::array<layerView_t, MAX_LAYERS> data = {};
	for ( size_t i = 0; i < layers.size(); i++ ) {
		data[i] = { camera.Matrix(), camera.Width(), camera.Height(), CLOSER,
			layers[i].fade };
	}
	wgpuQueueWriteBuffer( device.Queue(), views, 0, data.data(),
		layers.size() * sizeof( layerView_t ) );

	cvarSystem->SetCVarString( "r_clear",
		va( "%f %f %f", background.r / 255.0f, background.g / 255.0f,
			background.b / 255.0f ) );

	WebGPU_SetTarget( { into.View(),
		[&]( WGPURenderPassEncoder pass ) { DrawLayers( pass, layers ); } } );
	renderSystem->BeginFrame( into.Width(), into.Height() );
	if ( scene ) {
		scene();
	}
	renderSystem->EndFrame( nullptr, nullptr );
	WebGPU_SetTarget( {} );
}
