// SPDX-License-Identifier: GPL-3.0-or-later

#include "KitRenderer.h"

#include <algorithm>
#include <cstddef>

#include "KitShader.h"

static WGPUStringView MakeString( const char *text ) {
	return { text, WGPU_STRLEN };
}

idKitRenderer::idKitRenderer(
	WGPUDevice device, WGPUQueue queue, WGPUTextureFormat target )
	: device( device ), queue( queue ) {
	wgpuDeviceAddRef( device );
	wgpuQueueAddRef( queue );

	WGPUBufferDescriptor viewDescriptor = WGPU_BUFFER_DESCRIPTOR_INIT;
	viewDescriptor.usage = WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst;
	viewDescriptor.size = 16;
	viewBuffer = wgpuDeviceCreateBuffer( device, &viewDescriptor );

	WGPUSamplerDescriptor samplerDescriptor = WGPU_SAMPLER_DESCRIPTOR_INIT;
	samplerDescriptor.magFilter = WGPUFilterMode_Linear;
	samplerDescriptor.minFilter = WGPUFilterMode_Linear;
	sampler = wgpuDeviceCreateSampler( device, &samplerDescriptor );

	CreateLayouts();
	CreatePipeline( target );

	// what quads without an image are drawn with, nobody looks at it
	WGPUTextureDescriptor dot = WGPU_TEXTURE_DESCRIPTOR_INIT;
	dot.usage = WGPUTextureUsage_TextureBinding;
	dot.size = { 1, 1, 1 };
	dot.format = WGPUTextureFormat_RGBA8Unorm;

	const WGPUTexture     texture = wgpuDeviceCreateTexture( device, &dot );
	const WGPUTextureView view = wgpuTextureCreateView( texture, nullptr );
	images[KIT_NO_IMAGE] = CreateImageGroup( view );
	wgpuTextureViewRelease( view );
	wgpuTextureRelease( texture );
}

idKitRenderer::~idKitRenderer() {
	for ( const auto &[image, group] : images ) {
		wgpuBindGroupRelease( group );
	}
	if ( viewGroup ) {
		wgpuBindGroupRelease( viewGroup );
		wgpuTextureRelease( atlasTexture );
	}
	if ( quadBuffer ) {
		wgpuBufferRelease( quadBuffer );
	}
	wgpuBufferRelease( viewBuffer );
	wgpuSamplerRelease( sampler );
	wgpuRenderPipelineRelease( pipeline );
	wgpuBindGroupLayoutRelease( imageLayout );
	wgpuBindGroupLayoutRelease( viewLayout );
	wgpuQueueRelease( queue );
	wgpuDeviceRelease( device );
}

/*
==============================================================================

    Pipeline

==============================================================================
*/

void idKitRenderer::CreateLayouts() {
	WGPUBindGroupLayoutEntry view = WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT;
	view.binding = 0;
	view.visibility = WGPUShaderStage_Vertex;
	view.buffer.type = WGPUBufferBindingType_Uniform;

	WGPUBindGroupLayoutEntry texture = WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT;
	texture.binding = 1;
	texture.visibility = WGPUShaderStage_Fragment;
	texture.texture.sampleType = WGPUTextureSampleType_Float;
	texture.texture.viewDimension = WGPUTextureViewDimension_2D;

	WGPUBindGroupLayoutEntry smooth = WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT;
	smooth.binding = 2;
	smooth.visibility = WGPUShaderStage_Fragment;
	smooth.sampler.type = WGPUSamplerBindingType_Filtering;

	const WGPUBindGroupLayoutEntry entries[] = { view, texture, smooth };
	WGPUBindGroupLayoutDescriptor  descriptor =
		WGPU_BIND_GROUP_LAYOUT_DESCRIPTOR_INIT;
	descriptor.entryCount = std::size( entries );
	descriptor.entries = entries;
	viewLayout = wgpuDeviceCreateBindGroupLayout( device, &descriptor );

	texture.binding = 0;
	descriptor.entryCount = 1;
	descriptor.entries = &texture;
	imageLayout = wgpuDeviceCreateBindGroupLayout( device, &descriptor );
}

void idKitRenderer::CreatePipeline( WGPUTextureFormat target ) {
	WGPUShaderSourceWGSL source = WGPU_SHADER_SOURCE_WGSL_INIT;
	source.code = MakeString( kitWgsl );
	WGPUShaderModuleDescriptor moduleDescriptor =
		WGPU_SHADER_MODULE_DESCRIPTOR_INIT;
	moduleDescriptor.nextInChain = &source.chain;
	const WGPUShaderModule shader =
		wgpuDeviceCreateShaderModule( device, &moduleDescriptor );

	const WGPUBindGroupLayout    groups[] = { viewLayout, imageLayout };
	WGPUPipelineLayoutDescriptor layoutDescriptor =
		WGPU_PIPELINE_LAYOUT_DESCRIPTOR_INIT;
	layoutDescriptor.bindGroupLayoutCount = std::size( groups );
	layoutDescriptor.bindGroupLayouts = groups;
	const WGPUPipelineLayout layout =
		wgpuDeviceCreatePipelineLayout( device, &layoutDescriptor );

	// kitQuad_t
	static constexpr struct {
		WGPUVertexFormat format;
		size_t           offset;
	} MEMBERS[] = {
		{ WGPUVertexFormat_Float32x4, offsetof( kitQuad_t, rect ) },
		{ WGPUVertexFormat_Sint16x4, offsetof( kitQuad_t, clip ) },
		{ WGPUVertexFormat_Uint16x4, offsetof( kitQuad_t, source ) },
		{ WGPUVertexFormat_Unorm8x4, offsetof( kitQuad_t, fill ) },
		{ WGPUVertexFormat_Unorm8x4, offsetof( kitQuad_t, line ) },
		{ WGPUVertexFormat_Uint8x4, offsetof( kitQuad_t, corner ) },
		{ WGPUVertexFormat_Uint8x4, offsetof( kitQuad_t, lineWidth ) },
	};
	WGPUVertexAttribute attributes[std::size( MEMBERS )];
	for ( size_t i = 0; i < std::size( MEMBERS ); i++ ) {
		attributes[i] = WGPU_VERTEX_ATTRIBUTE_INIT;
		attributes[i].format = MEMBERS[i].format;
		attributes[i].offset = MEMBERS[i].offset;
		attributes[i].shaderLocation = static_cast<uint32_t>( i );
	}
	WGPUVertexBufferLayout buffer = WGPU_VERTEX_BUFFER_LAYOUT_INIT;
	buffer.stepMode = WGPUVertexStepMode_Instance;
	buffer.arrayStride = sizeof( kitQuad_t );
	buffer.attributeCount = std::size( attributes );
	buffer.attributes = attributes;

	// what comes is multiplied by its alpha
	WGPUBlendState blend = WGPU_BLEND_STATE_INIT;
	blend.color = { WGPUBlendOperation_Add, WGPUBlendFactor_One,
		WGPUBlendFactor_OneMinusSrcAlpha };
	blend.alpha = blend.color;

	WGPUColorTargetState color = WGPU_COLOR_TARGET_STATE_INIT;
	color.format = target;
	color.blend = &blend;

	WGPUFragmentState fragment = WGPU_FRAGMENT_STATE_INIT;
	fragment.module = shader;
	fragment.entryPoint = MakeString( "fragmentMain" );
	fragment.targetCount = 1;
	fragment.targets = &color;

	WGPURenderPipelineDescriptor descriptor =
		WGPU_RENDER_PIPELINE_DESCRIPTOR_INIT;
	descriptor.layout = layout;
	descriptor.vertex.module = shader;
	descriptor.vertex.entryPoint = MakeString( "vertexMain" );
	descriptor.vertex.bufferCount = 1;
	descriptor.vertex.buffers = &buffer;
	descriptor.primitive.topology = WGPUPrimitiveTopology_TriangleStrip;
	descriptor.fragment = &fragment;
	pipeline = wgpuDeviceCreateRenderPipeline( device, &descriptor );

	wgpuPipelineLayoutRelease( layout );
	wgpuShaderModuleRelease( shader );
}

/*
==============================================================================

    Images

==============================================================================
*/

WGPUBindGroup idKitRenderer::CreateImageGroup( WGPUTextureView view ) {
	WGPUBindGroupEntry entry = WGPU_BIND_GROUP_ENTRY_INIT;
	entry.binding = 0;
	entry.textureView = view;

	WGPUBindGroupDescriptor descriptor = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
	descriptor.layout = imageLayout;
	descriptor.entryCount = 1;
	descriptor.entries = &entry;
	return wgpuDeviceCreateBindGroup( device, &descriptor );
}

void idKitRenderer::SetImage( kitImage_t image, WGPUTextureView view ) {
	RemoveImage( image );
	images[image] = CreateImageGroup( view );
}

void idKitRenderer::RemoveImage( kitImage_t image ) {
	const auto found = images.find( image );
	if ( found != images.end() ) {
		wgpuBindGroupRelease( found->second );
		images.erase( found );
	}
}

/*
==============================================================================

    Pictures

==============================================================================
*/

void idKitRenderer::CreateAtlasTexture( int size ) {
	if ( viewGroup ) {
		wgpuBindGroupRelease( viewGroup );
		wgpuTextureRelease( atlasTexture );
	}

	WGPUTextureDescriptor descriptor = WGPU_TEXTURE_DESCRIPTOR_INIT;
	descriptor.usage =
		WGPUTextureUsage_TextureBinding | WGPUTextureUsage_CopyDst;
	descriptor.size = { static_cast<uint32_t>( size ),
		static_cast<uint32_t>( size ), 1 };
	descriptor.format = WGPUTextureFormat_R8Unorm;
	atlasTexture = wgpuDeviceCreateTexture( device, &descriptor );
	atlasSize = size;

	const WGPUTextureView view = wgpuTextureCreateView( atlasTexture, nullptr );

	WGPUBindGroupEntry entries[3];
	std::ranges::fill( entries, WGPUBindGroupEntry WGPU_BIND_GROUP_ENTRY_INIT );
	entries[0].binding = 0;
	entries[0].buffer = viewBuffer;
	entries[1].binding = 1;
	entries[1].textureView = view;
	entries[2].binding = 2;
	entries[2].sampler = sampler;

	WGPUBindGroupDescriptor group = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
	group.layout = viewLayout;
	group.entryCount = std::size( entries );
	group.entries = entries;
	viewGroup = wgpuDeviceCreateBindGroup( device, &group );

	wgpuTextureViewRelease( view );
}

void idKitRenderer::UploadAtlas( idKitAtlas &atlas ) {
	idKitAtlas::rows_t rows = atlas.TakeChanged();

	if ( atlas.Size() != atlasSize ) {
		CreateAtlasTexture( atlas.Size() );
		rows = { 0, atlas.Size() };
	}
	if ( rows.begin == rows.end ) {
		return;
	}

	const auto size = static_cast<uint32_t>( atlas.Size() );
	const auto first = static_cast<uint32_t>( rows.begin );
	const auto num = static_cast<uint32_t>( rows.end - rows.begin );
	const std::span<const uint8_t> pixels =
		atlas.Pixels().subspan( static_cast<size_t>( first ) * size,
			static_cast<size_t>( num ) * size );

	WGPUTexelCopyTextureInfo target = WGPU_TEXEL_COPY_TEXTURE_INFO_INIT;
	target.texture = atlasTexture;
	target.origin.y = first;
	WGPUTexelCopyBufferLayout layout = WGPU_TEXEL_COPY_BUFFER_LAYOUT_INIT;
	layout.bytesPerRow = size;
	layout.rowsPerImage = num;
	const WGPUExtent3D extent = { size, num, 1 };

	wgpuQueueWriteTexture(
		queue, &target, pixels.data(), pixels.size(), &layout, &extent );
}

void idKitRenderer::UploadQuads( const std::vector<kitQuad_t> &quads ) {
	const size_t size = quads.size() * sizeof( kitQuad_t );
	if ( size > quadCapacity ) {
		if ( quadBuffer ) {
			wgpuBufferRelease( quadBuffer );
		}
		quadCapacity = std::max<size_t>( size * 3 / 2, 64 * 1024 );
		quadCapacity -= quadCapacity % sizeof( kitQuad_t );

		WGPUBufferDescriptor descriptor = WGPU_BUFFER_DESCRIPTOR_INIT;
		descriptor.usage = WGPUBufferUsage_Vertex | WGPUBufferUsage_CopyDst;
		descriptor.size = quadCapacity;
		quadBuffer = wgpuDeviceCreateBuffer( device, &descriptor );
	}
	if ( size > 0 ) {
		wgpuQueueWriteBuffer( queue, quadBuffer, 0, quads.data(), size );
	}
}

void idKitRenderer::Prepare(
	const idKitDrawList &list, idKitAtlas &atlas, int width, int height ) {
	const float size[4] = { static_cast<float>( width ),
		static_cast<float>( height ) };
	wgpuQueueWriteBuffer( queue, viewBuffer, 0, size, sizeof( size ) );

	UploadAtlas( atlas );
	UploadQuads( list.Quads() );
	batches = list.Batches();
}

void idKitRenderer::Draw( WGPURenderPassEncoder pass ) {
	if ( batches.empty() ) {
		return;
	}
	wgpuRenderPassEncoderSetPipeline( pass, pipeline );
	wgpuRenderPassEncoderSetBindGroup( pass, 0, viewGroup, 0, nullptr );
	wgpuRenderPassEncoderSetVertexBuffer(
		pass, 0, quadBuffer, 0, WGPU_WHOLE_SIZE );

	for ( const kitBatch_t &batch : batches ) {
		// one that was removed since is not drawn
		const auto image = images.find( batch.image );
		wgpuRenderPassEncoderSetBindGroup( pass, 1,
			image != images.end() ? image->second : images[KIT_NO_IMAGE], 0,
			nullptr );
		wgpuRenderPassEncoderDraw( pass, 4, static_cast<uint32_t>( batch.num ),
			0, static_cast<uint32_t>( batch.first ) );
	}
}
