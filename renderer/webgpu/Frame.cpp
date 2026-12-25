// SPDX-License-Identifier: GPL-3.0-or-later

#include "../../idlib/precompiled.h"

#include "webgpu_local.h"

/*
==============================================================================

    Frame.

    One list of commands makes one submit. State is set as in OpenGL, at any
    time. The draw call then finds out what the open pass doesn't have yet.

==============================================================================
*/

namespace webgpu {

idFrame frame;

/*
================
idFrame::Begin
================
*/
void idFrame::Begin() {
	if ( encoder ) {
		// an error got us out of the last list
		common->DPrintf( "WebGPU: dropped the commands of a frame\n" );

		EndPass();
		wgpuCommandEncoderRelease( encoder );
		encoder = nullptr;
		ReleasePresented();
		uniformStream.Reset();
		vertexStream.Reset();
		indexStream.Reset();
	}

	ResizeTargets();

	encoder = wgpuDeviceCreateCommandEncoder( gpu.device, nullptr );

	state = {};
	bindings = {};
	constantColor.Set( 1.0f, 1.0f, 1.0f, 1.0f );
	constants = {};

	for ( int i = 0; i < 2; i++ ) {
		uniforms[i] = {};
		uniformData[i].clear();
	}

	// a host may want its overlay without a view of the engine below it
	if ( HostTarget() ) {
		ClearDepth();
	}

	SetViewport( 0, 0, scene.color.width, scene.color.height, true );
	SetScissor( 0, 0, scene.color.width, scene.color.height );
	SetDepthRange( 1.0f );
}

/*
================
idFrame::Submit
================
*/
void idFrame::Submit() {
	if ( clearColor || clearDepth ) {
		EndPass();
		BeginScenePass();
	}
	EndPass();

	const WGPUCommandBuffer commands = FinishCommands( encoder );
	encoder = nullptr;

	UploadPendingBuffers();
	uniformStream.Upload();
	vertexStream.Upload();
	indexStream.Upload();

	if ( commands ) {
		SubmitCommands( commands );

		if ( presented ) {
			PresentSurface();
		}
	}

	ReleasePresented();
	number++;

	uniformStream.Reset();
	vertexStream.Reset();
	indexStream.Reset();
	CollectBuffers();
	CollectTextures();

	PollDevice( false );
	CheckDeviceErrors();
}

/*
================
idFrame::ReleasePresented

wgpu gives up on a surface texture that is released before it is shown
================
*/
void idFrame::ReleasePresented() {
	if ( presented ) {
		wgpuTextureRelease( presented );
		presented = nullptr;
	}
}

/*
================
idFrame::Shutdown
================
*/
void idFrame::Shutdown() {
	if ( encoder ) {
		EndPass();
		wgpuCommandEncoderRelease( encoder );
		encoder = nullptr;
	}

	ReleasePresented();
	FreeTargets( scene );
	for ( targets_t &spare : spares ) {
		FreeTargets( spare );
	}
	spares.clear();
	clearColor = clearDepth = false;
}

/*
================
idFrame::FreeTargets
================
*/
void idFrame::FreeTargets( targets_t &targets ) {
	FreeTexture( targets.color );
	FreeTexture( targets.samples );
	FreeTexture( targets.depth );
	FreeTexture( targets.filtered );

	if ( targets.depthOnly ) {
		wgpuTextureViewRelease( targets.depthOnly );
	}
	targets = {};
}

/*
================
idFrame::ResizeTargets

The GPU can compress depth better if no shader may read it, so that is only
allowed while a tool does.

A host has several views of different sizes, so those of the last few are kept.
A window has one size.
================
*/
void idFrame::ResizeTargets() {
	const int  width = glConfig.vidWidth;
	const int  height = glConfig.vidHeight;
	const bool filter = r_showDepth.GetBool() || r_showIntensity.GetBool();

	// WebGPU has nothing between one and four. A host draws over the scene and
	// a tool reads its depth, both know only one
	const bool smooth = r_multiSamples.GetInteger() > 1;
	const int  numSamples = smooth && !filter && !HostTarget() ? 4 : 1;

	const auto fits = [&]( const targets_t &targets ) {
		return targets.color.width == width && targets.color.height == height
			&& targets.numSamples == numSamples && targets.filterable == filter;
	};
	if ( fits( scene ) ) {
		return;
	}

	const size_t maxSpares = HostTarget() ? 4 : 0;
	if ( scene.color.texture ) {
		spares.push_back( std::exchange( scene, {} ) );
	}

	const auto spare = std::ranges::find_if( spares, fits );
	if ( spare != spares.end() ) {
		scene = *spare;
		spares.erase( spare );
	}
	while ( spares.size() > maxSpares ) {
		FreeTargets( spares.front() );
		spares.erase( spares.begin() );
	}
	if ( scene.color.texture ) {
		return;
	}

	WGPUTextureUsage colorUsage = WGPUTextureUsage_RenderAttachment
		| WGPUTextureUsage_TextureBinding | WGPUTextureUsage_CopySrc;
	WGPUTextureUsage depthUsage = WGPUTextureUsage_RenderAttachment;
	if ( filter ) {
		colorUsage |= WGPUTextureUsage_CopyDst;
		depthUsage |= WGPUTextureUsage_TextureBinding;
	}

	scene.color =
		CreateTexture( width, height, SCENE_COLOR_FORMAT, colorUsage );
	if ( numSamples > 1 ) {
		scene.samples = CreateTexture( width, height, SCENE_COLOR_FORMAT,
			WGPUTextureUsage_RenderAttachment, numSamples );
	}
	scene.depth = CreateTexture(
		width, height, SCENE_DEPTH_FORMAT, depthUsage, numSamples );
	scene.numSamples = numSamples;
	scene.filterable = filter;

	if ( filter ) {
		WGPUTextureViewDescriptor depthOnly = WGPU_TEXTURE_VIEW_DESCRIPTOR_INIT;
		depthOnly.aspect = WGPUTextureAspect_DepthOnly;
		scene.depthOnly =
			wgpuTextureCreateView( scene.depth.texture, &depthOnly );
	}
}

/*
==============================================================================

    Passes

==============================================================================
*/

/*
================
idFrame::ClearColor
================
*/
void idFrame::ClearColor( const idVec4 &color ) {
	EndPass();
	clearColor = true;
	clearValue = color;
}

/*
================
idFrame::ClearDepth

and the stencil
================
*/
void idFrame::ClearDepth() {
	EndPass();
	clearDepth = true;
}

/*
================
idFrame::BeginScenePass

The end of each pass brings the color up to date, as copies and the window
read it
================
*/
void idFrame::BeginScenePass() {
	WGPURenderPassColorAttachment color =
		WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT;
	if ( scene.samples.view ) {
		color.view = scene.samples.view;
		color.resolveTarget = scene.color.view;
	} else {
		color.view = scene.color.view;
	}
	color.loadOp = clearColor ? WGPULoadOp_Clear : WGPULoadOp_Load;
	color.storeOp = WGPUStoreOp_Store;
	color.clearValue = {
		clearValue.x,
		clearValue.y,
		clearValue.z,
		clearValue.w,
	};

	WGPURenderPassDepthStencilAttachment depth =
		WGPU_RENDER_PASS_DEPTH_STENCIL_ATTACHMENT_INIT;
	depth.view = scene.depth.view;
	depth.depthLoadOp = clearDepth ? WGPULoadOp_Clear : WGPULoadOp_Load;
	depth.stencilLoadOp = depth.depthLoadOp;
	depth.depthStoreOp = depth.stencilStoreOp = WGPUStoreOp_Store;
	depth.depthClearValue = 1.0f;
	depth.stencilClearValue = STENCIL_REFERENCE;

	WGPURenderPassDescriptor descriptor = WGPU_RENDER_PASS_DESCRIPTOR_INIT;
	descriptor.colorAttachmentCount = 1;
	descriptor.colorAttachments = &color;
	descriptor.depthStencilAttachment = &depth;

	pass = wgpuCommandEncoderBeginRenderPass( encoder, &descriptor );

	set = {};
	clearColor = clearDepth = false;
}

/*
================
idFrame::BeginColorPass

for one draw to another texture. What isn't drawn to is kept or black
================
*/
void idFrame::BeginColorPass( WGPUTextureView view, bool clear ) {
	WGPURenderPassColorAttachment color =
		WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT;
	color.view = view;
	color.loadOp = clear ? WGPULoadOp_Clear : WGPULoadOp_Load;
	color.storeOp = WGPUStoreOp_Store;
	color.clearValue = { 0.0, 0.0, 0.0, 1.0 };

	WGPURenderPassDescriptor descriptor = WGPU_RENDER_PASS_DESCRIPTOR_INIT;
	descriptor.colorAttachmentCount = 1;
	descriptor.colorAttachments = &color;

	pass = wgpuCommandEncoderBeginRenderPass( encoder, &descriptor );
	set = {};
}

/*
================
idFrame::EndPass
================
*/
void idFrame::EndPass() {
	if ( pass ) {
		wgpuRenderPassEncoderEnd( pass );
		wgpuRenderPassEncoderRelease( pass );
		pass = nullptr;
	}
}

/*
==============================================================================

    State

==============================================================================
*/

/*
================
idFrame::SetViewport
================
*/
void idFrame::SetViewport( int x, int y, int width, int height, bool flat ) {
	viewport = { x, y, width, height };
	this->flat = flat;
}

/*
================
idFrame::SetDepthRange
================
*/
void idFrame::SetDepthRange( float zmax ) {
	depthRange = zmax;
}

/*
================
idFrame::SetScissor
================
*/
void idFrame::SetScissor( int x, int y, int width, int height ) {
	scissor = { x, y, width, height };
}

/*
================
idFrame::BindImage
================
*/
void idFrame::BindImage( int unit, idImage *image ) {
	idBackendImageWebGPU *imageGPU = PrepareImage( image );
	if ( IsBroken( imageGPU->current.id ) ) {
		imageGPU = PrepareImage( globalImages->defaultImage );
	}
	imageGPU->usedInFrame = number;

	textureBinding_t &binding = bindings[unit];
	if ( binding.texture == imageGPU->current.id
		&& binding.sampler == static_cast<uint32_t>( imageGPU->samplerId ) ) {
		return;
	}

	switch ( imageGPU->type ) {
		case TT_CUBIC: binding.kind = textureKind_t::COLOR_CUBE; break;
		default: binding.kind = textureKind_t::COLOR_2D; break;
	}
	binding.texture = imageGPU->current.id;
	binding.view = imageGPU->current.view;
	binding.sampler = imageGPU->samplerId;
	binding.samplerObject = imageGPU->sampler;

	bindingsChanged = true;
}

/*
================
idFrame::BindTexture

for shaders that load texels, any sampler will do
================
*/
void idFrame::BindTexture( int unit, const texture_t &texture ) {
	BindImage( unit, globalImages->blackImage );

	bindings[unit].texture = texture.id;
	bindings[unit].view = texture.view;
	bindingsChanged = true;
}

/*
================
idFrame::SetUniforms
================
*/
void idFrame::SetUniforms( programType_t type, const void *data, int bytes ) {
	const int i = static_cast<int>( type );

	if ( uniformData[i].size() == static_cast<size_t>( bytes )
		&& !memcmp( uniformData[i].data(), data, bytes ) ) {
		return;
	}

	uniformData[i].assign( static_cast<const byte *>( data ),
		static_cast<const byte *>( data ) + bytes );
	uniforms[i] = uniformStream.Append( data, bytes );
}

/*
================
idFrame::SetVertexes
================
*/
void idFrame::SetVertexes( vertexLayout_t layout, const vertCache_t *block,
	const vertCache_t *second ) {
	const vertCache_t *blocks[2] = { block, second };

	this->layout = layout;

	for ( int i = 0; i < NumVertexBuffers( layout ); i++ ) {
		sources[i].offset = vertexCache.Position( blocks[i] );
		sources[i].buffer =
			static_cast<idBackendBufferWebGPU *>( blocks[i]->buffer )->buffer;
	}
}

/*
================
idFrame::SetConstantColor
================
*/
void idFrame::SetConstantColor( const idVec4 &color ) {
	if ( !constantColor.Compare( color ) ) {
		constantColor = color;
		constants = {};
	}
}

/*
==============================================================================

    Draw calls

==============================================================================
*/

/*
================
idFrame::ClipScissor

WebGPU refuses what OpenGL clips to the target. Returns false if nothing is left
================
*/
bool idFrame::ClipScissor( rect_t &clipped ) const {
	const int x1 = Max( scissor.x, 0 );
	const int y1 = Max( scissor.y, 0 );
	const int x2 = Min( scissor.x + scissor.width, scene.color.width );
	const int y2 = Min( scissor.y + scissor.height, scene.color.height );

	clipped = { x1, y1, x2 - x1, y2 - y1 };
	return x1 < x2 && y1 < y2;
}

/*
================
idFrame::PrepareRects

Returns false if nothing can be seen
================
*/
bool idFrame::PrepareRects() {
	rect_t clipped;

	if ( !ClipScissor( clipped ) || viewport.width <= 0
		|| viewport.height <= 0 ) {
		return false;
	}

	if ( clipped != set.scissor ) {
		set.scissor = clipped;
		wgpuRenderPassEncoderSetScissorRect(
			pass, clipped.x, clipped.y, clipped.width, clipped.height );
	}

	if ( viewport != set.viewport || flat != set.flat
		|| depthRange != set.depthRange ) {
		set.viewport = viewport;
		set.flat = flat;
		set.depthRange = depthRange;

		// GUIs have edges that go right through pixels. Upside down, those
		// pixels would go to the other side. This is the smallest step that
		// rasterizers see
		const float nudge = flat ? 1.0f / 256.0f : 0.0f;
		wgpuRenderPassEncoderSetViewport( pass, viewport.x, viewport.y + nudge,
			viewport.width, viewport.height, 0.0f, depthRange );
	}
	return true;
}

/*
================
idFrame::PreparePipeline
================
*/
bool idFrame::PreparePipeline( const shader_t &shader, target_t target ) {
	const bool mirror = target == target_t::SCENE && backEnd.viewDef
		&& backEnd.viewDef->isMirror;

	pipelineKey_t key;
	key.shader = shader.id;
	key.stateBits = state.stateBits & ~GLS_POLYMODE_LINE;
	key.depthTest = state.depthTest;
	key.lines = state.lines;
	key.stencil = state.stencil;
	key.layout = layout;
	key.target = target;
	key.samples = target == target_t::SCENE ? scene.numSamples : 1;
	key.mirror = mirror
		&& ( state.stencil == stencilMode_t::VOLUME_EXTERNAL
			|| state.stencil == stencilMode_t::VOLUME_INTERNAL );

	if ( !state.lines ) {
		key.depthBias = static_cast<int>( state.offsetUnits );
		key.depthSlope = state.offsetFactor;

		if ( state.cull != CT_TWO_SIDED ) {
			// id's front faces are clockwise
			key.cull = ( ( state.cull == CT_FRONT_SIDED ) != mirror )
				? WGPUCullMode_Front
				: WGPUCullMode_Back;
		}
	}

	if ( set.pipeline && key == set.key ) {
		return true;
	}

	const WGPURenderPipeline pipeline = FindPipeline( key, shader );
	if ( !pipeline ) {
		return false;
	}

	// the units a shader looks at are part of its group of textures
	if ( !set.pipeline || key.shader != set.key.shader ) {
		bindingsChanged = true;
	}

	wgpuRenderPassEncoderSetPipeline( pass, pipeline );

	set.key = key;
	set.pipeline = pipeline;
	set.needsConstants = NeedsConstants( shader, layout );

	return true;
}

/*
================
idFrame::PrepareUniforms
================
*/
void idFrame::PrepareUniforms() {
	// a shader without the second block still has to get one
	if ( !uniforms[1].buffer ) {
		uniforms[1] = uniforms[0];
	}

	// one group has them both: if a page is full, both go to the next
	while ( uniforms[0].uniforms != uniforms[1].uniforms ) {
		for ( int i = 0; i < 2; i++ ) {
			uniforms[i] = uniformStream.Append(
				uniformData[i].data(), uniformData[i].size() );
		}
	}

	const uint32_t offsets[2] = { uniforms[0].offset, uniforms[1].offset };

	if ( set.uniformGroup != uniforms[0].uniforms
		|| set.uniformOffsets[0] != offsets[0]
		|| set.uniformOffsets[1] != offsets[1] ) {
		set.uniformGroup = uniforms[0].uniforms;
		set.uniformOffsets[0] = offsets[0];
		set.uniformOffsets[1] = offsets[1];
		wgpuRenderPassEncoderSetBindGroup(
			pass, 0, set.uniformGroup, 2, offsets );
	}
}

/*
================
idFrame::PrepareTextures

Returns false if a unit has nothing that the shader could read
================
*/
bool idFrame::PrepareTextures( const shader_t &shader ) {
	if ( !bindingsChanged ) {
		return true;
	}

	// Something has to be there. OpenGL reads black from an empty unit, and
	// from one with a cube map where the program wants a picture
	for ( int unit = 0; unit < MAX_UNITS; unit++ ) {
		const textureKind_t kind = shader.textures[unit];

		if ( kind != textureKind_t::NONE && kind != textureKind_t::DEPTH
			&& kind != bindings[unit].kind ) {
			BindImage( unit,
				kind == textureKind_t::COLOR_CUBE
					? globalImages->normalCubeMapImage
					: globalImages->blackImage );

			if ( kind != bindings[unit].kind ) {
				return false;
			}
		}
	}

	const WGPUBindGroup group = FindTextureGroup( shader, bindings );
	if ( group != set.textureGroup ) {
		set.textureGroup = group;
		wgpuRenderPassEncoderSetBindGroup( pass, 1, group, 0, nullptr );
	}
	bindingsChanged = false;

	return true;
}

/*
================
idFrame::PrepareVertexes
================
*/
void idFrame::PrepareVertexes() {
	const int numBuffers = NumVertexBuffers( layout );

	const auto setBuffer = [&]( int slot, const vertexSource_t &source ) {
		if ( set.vertexes[slot] != source ) {
			set.vertexes[slot] = source;
			wgpuRenderPassEncoderSetVertexBuffer(
				pass, slot, source.buffer, source.offset, WGPU_WHOLE_SIZE );
		}
	};

	for ( int i = 0; i < numBuffers; i++ ) {
		setBuffer( i, sources[i] );
	}

	if ( set.needsConstants ) {
		if ( !constants.buffer ) {
			// what attributes are that nobody set
			const idVec4 values[2] = {
				constantColor,
				idVec4( 0.0f, 0.0f, 0.0f, 1.0f ),
			};
			const idStreamBuffer::slice_t slice =
				vertexStream.Append( values, sizeof( values ) );

			constants = { slice.buffer, slice.offset };
		}
		setBuffer( numBuffers, constants );
	}
}

/*
================
idFrame::PrepareDraw
================
*/
bool idFrame::PrepareDraw( const shader_t &shader, target_t target ) {
	if ( target == target_t::SCENE ) {
		if ( !pass ) {
			BeginScenePass();
		}
		if ( !PrepareRects() ) {
			return false;
		}
	}

	if ( target == target_t::SCENE
		&& state.stencilReference != set.stencilReference ) {
		set.stencilReference = state.stencilReference;
		wgpuRenderPassEncoderSetStencilReference(
			pass, state.stencilReference );
	}

	if ( !PreparePipeline( shader, target ) || !PrepareTextures( shader ) ) {
		return false;
	}
	PrepareUniforms();
	PrepareVertexes();

	return true;
}

/*
================
idFrame::DrawIndexes
================
*/
void idFrame::DrawIndexes(
	const shader_t &shader, WGPUBuffer buffer, uint32_t offset, int count ) {
	if ( !PrepareDraw( shader, target_t::SCENE ) ) {
		return;
	}

	if ( set.indexes != buffer ) {
		set.indexes = buffer;
		wgpuRenderPassEncoderSetIndexBuffer(
			pass, buffer, WGPUIndexFormat_Uint32, 0, WGPU_WHOLE_SIZE );
	}
	wgpuRenderPassEncoderDrawIndexed(
		pass, count, 1, offset / sizeof( glIndex_t ), 0, 0 );
}

/*
================
idFrame::DrawIndexed
================
*/
void idFrame::DrawIndexed(
	const shader_t &shader, const srfTriangles_t *tri, int numIndexes ) {
	const int count =
		r_singleTriangle.GetBool() ? Min( numIndexes, 3 ) : numIndexes;

	if ( tri->indexCache && r_useIndexBuffers.GetBool() ) {
		const idBackendBuffer *buffer = tri->indexCache->buffer;
		backEnd.pc.c_vboIndexes += numIndexes;

		DrawIndexes( shader,
			static_cast<const idBackendBufferWebGPU *>( buffer )->buffer,
			vertexCache.Position( tri->indexCache ), count );
	} else {
		const idStreamBuffer::slice_t slice = indexStream.Append(
			tri->indexes, numIndexes * sizeof( glIndex_t ) );

		DrawIndexes( shader, slice.buffer, slice.offset, count );
	}
}

void idFrame::DrawIndexed(
	const shader_t &shader, const std::vector<glIndex_t> &indexes ) {
	if ( !indexes.empty() ) {
		const idStreamBuffer::slice_t slice = indexStream.Append(
			indexes.data(), indexes.size() * sizeof( glIndex_t ) );

		DrawIndexes( shader, slice.buffer, slice.offset, indexes.size() );
	}
}

/*
================
idFrame::Draw
================
*/
void idFrame::Draw( const shader_t &shader, int numVertexes ) {
	if ( PrepareDraw( shader, target_t::SCENE ) ) {
		wgpuRenderPassEncoderDraw( pass, numVertexes, 1, 0, 0 );
	}
}

/*
==============================================================================

    Copies of the scene

==============================================================================
*/

/*
================
idFrame::CopyScene

The sizes are those of OpenGL, as texture coordinates depend on them. With
useOversizedBuffer the image may be larger than needed, so that views of
several sizes don't thrash it.
================
*/
void idFrame::CopyScene( idImage *image, int x, int y, int width, int height,
	bool useOversizedBuffer ) {
	PrepareImage( image );

	if ( cvarSystem->GetCVarBool( "g_lowresFullscreenFX" ) ) {
		width = 512;
		height = 512;
	}

	int imageWidth = MakePowerOfTwo( width );
	int imageHeight = MakePowerOfTwo( height );

	image->GetDownsize( width, height );
	image->GetDownsize( imageWidth, imageHeight );

	if ( useOversizedBuffer && image->uploadWidth >= imageWidth
		&& image->uploadHeight >= imageHeight ) {
		imageWidth = image->uploadWidth;
		imageHeight = image->uploadHeight;
	}

	EndPass();
	if ( clearColor ) {
		// what is copied has to be there
		BeginScenePass();
		EndPass();
	}

	const bool       created = MakeRenderable( image, imageWidth, imageHeight );
	const texture_t &texture =
		static_cast<idBackendImageWebGPU *>( image->backendImage )->current;

	const struct {
		int origin[2];
		int size[2];
	} copy = { { x, y }, { width, height } };

	const drawState_t oldState = state;
	state = {};
	layout = vertexLayout_t::NONE;

	BeginColorPass( texture.view, created );
	SetUniforms( copy );
	BindTexture( 0, scene.color );

	if ( PrepareDraw( BuiltinShader( builtin_t::COPY ), target_t::COLOR ) ) {
		// one more row and column for the filter, which looks at the next
		// texel
		const int columns = Min( width + 1, imageWidth );
		const int rows = Min( height + 1, imageHeight );
		wgpuRenderPassEncoderSetScissorRect( pass, 0, 0, columns, rows );
		wgpuRenderPassEncoderDraw( pass, 3, 1, 0, 0 );
	}
	EndPass();

	bindings[0] = {};
	state = oldState;

	backEnd.c_copyFrameBuffer++;
}

/*
================
idFrame::FilterScene

A pass can't read what it draws to, so this goes through another texture
================
*/
void idFrame::FilterScene( const shader_t &shader ) {
	rect_t rect;

	// the cvar may have changed after the frame began
	if ( !scene.filterable || !ClipScissor( rect ) ) {
		return;
	}
	if ( !scene.filtered.texture ) {
		scene.filtered = CreateTexture( scene.color.width, scene.color.height,
			SCENE_COLOR_FORMAT,
			WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_CopySrc );
	}

	texture_t source = scene.color;
	if ( shader.textures[0] == textureKind_t::DEPTH ) {
		source = scene.depth;
		source.view = scene.depthOnly;
	}

	const drawState_t oldState = state;
	state = {};
	layout = vertexLayout_t::NONE;

	EndPass();
	BeginColorPass( scene.filtered.view, true );
	SetUniforms( vec4_zero );
	BindTexture( 0, source );
	const bool drawn = PrepareDraw( shader, target_t::COLOR );
	if ( drawn ) {
		wgpuRenderPassEncoderDraw( pass, 3, 1, 0, 0 );
	}
	EndPass();

	bindings[0] = {};
	state = oldState;

	if ( !drawn ) {
		return;
	}

	WGPUTexelCopyTextureInfo from = WGPU_TEXEL_COPY_TEXTURE_INFO_INIT;
	from.texture = scene.filtered.texture;
	from.origin = {
		static_cast<uint32_t>( rect.x ),
		static_cast<uint32_t>( rect.y ),
		0,
	};

	WGPUTexelCopyTextureInfo to = from;
	to.texture = scene.color.texture;

	const WGPUExtent3D size = {
		static_cast<uint32_t>( rect.width ),
		static_cast<uint32_t>( rect.height ),
		1,
	};
	wgpuCommandEncoderCopyTextureToTexture( encoder, &from, &to, &size );
}

/*
================
idFrame::Present

The last pass, with r_brightness and r_gamma. The same formula as id's ramp
for the monitor had
================
*/
void idFrame::Present() {
	if ( const webgpuTarget_t *target = HostTarget() ) {
		PresentToHost( *target );
		return;
	}

	const WGPUTexture target = AcquireSurfaceTexture();
	if ( !target ) {
		return;
	}

	const WGPUTextureView view = wgpuTextureCreateView( target, nullptr );
	PresentTo( view, static_cast<int>( wgpuTextureGetWidth( target ) ),
		static_cast<int>( wgpuTextureGetHeight( target ) ) );
	wgpuTextureViewRelease( view );

	presented = target;
}

/*
================
idFrame::PresentToHost
================
*/
void idFrame::PresentToHost( const webgpuTarget_t &target ) {
	if ( !target.view ) {
		return;
	}

	if ( target.overlay ) {
		if ( !pass ) {
			BeginScenePass();
		}
		wgpuRenderPassEncoderSetViewport(
			pass, 0, 0, scene.color.width, scene.color.height, 0.0f, 1.0f );
		wgpuRenderPassEncoderSetScissorRect(
			pass, 0, 0, scene.color.width, scene.color.height );
		target.overlay( pass );
		EndPass();
	}
	PresentTo( target.view, scene.color.width, scene.color.height );
}

/*
================
idFrame::PresentTo
================
*/
void idFrame::PresentTo( WGPUTextureView view, int width, int height ) {
	EndPass();
	if ( clearColor ) {
		BeginScenePass();
		EndPass();
	}

	const struct {
		float size[2];
		float brightness;
		float power;
	} present = {
		{ static_cast<float>( width ), static_cast<float>( height ) },
		r_brightness.GetFloat(),
		1.0f / r_gamma.GetFloat(),
	};

	state = {};
	layout = vertexLayout_t::NONE;

	BeginColorPass( view, true );
	SetUniforms( present );
	BindTexture( 0, scene.color );
	if ( PrepareDraw(
			 BuiltinShader( builtin_t::PRESENT ), target_t::SURFACE ) ) {
		wgpuRenderPassEncoderDraw( pass, 3, 1, 0, 0 );
	}
	EndPass();

	bindings[0] = {};
}

/*
================
idFrame::ReadPixels

The copy is made at once, the callback may come later: a browser maps the
buffer after we return to it.
================
*/
void idFrame::ReadPixels(
	const pixelRect_t &rect, readPixelsCallback_t callback ) {
	struct request_t {
		WGPUBuffer           buffer;
		size_t               rowBytes; // padded, as WebGPU wants them
		pixelRect_t          rect;     // of the target, what was read
		pixelRect_t          wanted;
		readPixelsCallback_t callback;
		std::vector<byte>    rgba;
		bool                 done;
	};

	const int x1 = Max( rect.x, 0 );
	const int y1 = Max( rect.y, 0 );
	const int x2 = Min( rect.x + rect.width, scene.color.width );
	const int y2 = Min( rect.y + rect.height, scene.color.height );

	if ( x1 >= x2 || y1 >= y2 || DeviceLost() ) {
		const std::vector<byte> black( rect.width * rect.height * 4 );
		callback( black.data() );
		return;
	}

	auto request = std::make_shared<request_t>();
	request->rect = { x1, y1, x2 - x1, y2 - y1 };
	request->wanted = rect;
	request->rowBytes = ( request->rect.width * 4 + 255 ) & ~255;
	request->callback = std::move( callback );
	request->done = false;

	WGPUBufferDescriptor descriptor = WGPU_BUFFER_DESCRIPTOR_INIT;
	descriptor.usage = WGPUBufferUsage_MapRead | WGPUBufferUsage_CopyDst;
	descriptor.size = request->rowBytes * request->rect.height;
	request->buffer = wgpuDeviceCreateBuffer( gpu.device, &descriptor );

	WGPUTexelCopyTextureInfo source = WGPU_TEXEL_COPY_TEXTURE_INFO_INIT;
	source.texture = scene.color.texture;
	source.origin = {
		static_cast<uint32_t>( x1 ),
		static_cast<uint32_t>( y1 ),
		0,
	};

	WGPUTexelCopyBufferInfo destination = WGPU_TEXEL_COPY_BUFFER_INFO_INIT;
	destination.buffer = request->buffer;
	destination.layout.bytesPerRow = request->rowBytes;
	destination.layout.rowsPerImage = request->rect.height;

	const WGPUExtent3D size = {
		static_cast<uint32_t>( request->rect.width ),
		static_cast<uint32_t>( request->rect.height ),
		1,
	};

	const WGPUCommandEncoder copy =
		wgpuDeviceCreateCommandEncoder( gpu.device, nullptr );
	wgpuCommandEncoderCopyTextureToBuffer( copy, &source, &destination, &size );
	if ( const WGPUCommandBuffer commands = FinishCommands( copy ) ) {
		SubmitCommands( commands );
	}

	WGPUBufferMapCallbackInfo mapped = WGPU_BUFFER_MAP_CALLBACK_INFO_INIT;
	mapped.mode = WGPUCallbackMode_AllowSpontaneous;
	mapped.userdata1 = new std::shared_ptr<request_t>( request );
	mapped.callback = []( WGPUMapAsyncStatus status, WGPUStringView,
						  void              *userdata, void * ) {
		const std::unique_ptr<std::shared_ptr<request_t>> holder(
			static_cast<std::shared_ptr<request_t> *>( userdata ) );
		request_t &request = **holder;

		const pixelRect_t &rect = request.rect;
		const pixelRect_t &wanted = request.wanted;
		request.rgba.resize( wanted.width * wanted.height * 4 );

		if ( status == WGPUMapAsyncStatus_Success ) {
			const byte *rows =
				static_cast<const byte *>( wgpuBufferGetConstMappedRange(
					request.buffer, 0, request.rowBytes * rect.height ) );

			for ( int y = 0; y < rect.height; y++ ) {
				const int offset = ( rect.y - wanted.y + y ) * wanted.width
					+ rect.x - wanted.x;
				memcpy( request.rgba.data() + offset * 4,
					rows + y * request.rowBytes, rect.width * 4 );
			}
		}

		wgpuBufferDestroy( request.buffer );
		wgpuBufferRelease( request.buffer );
		request.done = true;

#ifdef __EMSCRIPTEN__
		request.callback( request.rgba.data() );
#endif
	};
	wgpuBufferMapAsync(
		request->buffer, WGPUMapMode_Read, 0, descriptor.size, mapped );

#ifndef __EMSCRIPTEN__
	while ( !request->done ) {
		PollDevice( true );
	}

	// not from inside of WebGPU, as it may throw
	request->callback( request->rgba.data() );
#endif

	CheckDeviceErrors();
}

} // namespace webgpu
