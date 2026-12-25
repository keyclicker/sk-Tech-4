// SPDX-License-Identifier: GPL-3.0-or-later

#include "../../idlib/precompiled.h"

#include "webgpu_local.h"

#include <bit>
#include <unordered_set>

/*
==============================================================================

    Pipelines and bind groups.

    A pipeline holds nearly all the state that OpenGL switches a piece at a
    time. Each combination is made when it is first drawn with, and kept.

==============================================================================
*/

namespace webgpu {

/*
================
HashBytes

FNV-1a
================
*/
static size_t HashBytes( const void *data, size_t bytes ) {
	uint64_t hash = 0xcbf29ce484222325ull;

	for ( size_t i = 0; i < bytes; i++ ) {
		hash =
			( hash ^ static_cast<const byte *>( data )[i] ) * 0x100000001b3ull;
	}
	return hash;
}

/*
==============================================================================

    Layouts

==============================================================================
*/

static WGPUBindGroupLayout uniformLayout;

struct textureLayout_t {
	textureKinds_t      kinds;
	WGPUBindGroupLayout textures;
	WGPUPipelineLayout  pipeline;
};

static std::vector<textureLayout_t> textureLayouts;

/*
================
UniformLayout

Hand-written shaders have one block for both stages, the first
================
*/
WGPUBindGroupLayout UniformLayout() {
	if ( !uniformLayout ) {
		WGPUBindGroupLayoutEntry entries[2] = {
			WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT,
			WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT,
		};

		for ( int i = 0; i < 2; i++ ) {
			entries[i].binding = i;
			entries[i].visibility = WGPUShaderStage_Fragment
				| ( i ? WGPUShaderStage_None : WGPUShaderStage_Vertex );
			entries[i].buffer.type = WGPUBufferBindingType_Uniform;
			entries[i].buffer.hasDynamicOffset = true;
			entries[i].buffer.minBindingSize = MAX_UNIFORM_BLOCK;
		}

		WGPUBindGroupLayoutDescriptor descriptor =
			WGPU_BIND_GROUP_LAYOUT_DESCRIPTOR_INIT;
		descriptor.entryCount = 2;
		descriptor.entries = entries;

		uniformLayout =
			wgpuDeviceCreateBindGroupLayout( gpu.device, &descriptor );
	}
	return uniformLayout;
}

/*
================
FindTextureLayout
================
*/
static const textureLayout_t &FindTextureLayout( const textureKinds_t &kinds ) {
	for ( const textureLayout_t &layout : textureLayouts ) {
		if ( layout.kinds == kinds ) {
			return layout;
		}
	}

	std::vector<WGPUBindGroupLayoutEntry> entries;

	for ( int unit = 0; unit < MAX_UNITS; unit++ ) {
		if ( kinds[unit] == textureKind_t::NONE ) {
			continue;
		}

		WGPUBindGroupLayoutEntry texture = WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT;
		texture.binding = unit * 2;
		texture.visibility = WGPUShaderStage_Fragment;
		texture.texture.sampleType = WGPUTextureSampleType_Float;

		switch ( kinds[unit] ) {
			case textureKind_t::COLOR_CUBE:
				texture.texture.viewDimension = WGPUTextureViewDimension_Cube;
				break;
			case textureKind_t::COLOR_3D:
				texture.texture.viewDimension = WGPUTextureViewDimension_3D;
				break;
			case textureKind_t::DEPTH:
				texture.texture.sampleType = WGPUTextureSampleType_Depth;
				[[fallthrough]];
			default:
				texture.texture.viewDimension = WGPUTextureViewDimension_2D;
				break;
		}
		entries.push_back( texture );

		if ( kinds[unit] != textureKind_t::DEPTH ) {
			WGPUBindGroupLayoutEntry sampler =
				WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT;
			sampler.binding = unit * 2 + 1;
			sampler.visibility = WGPUShaderStage_Fragment;
			sampler.sampler.type = WGPUSamplerBindingType_Filtering;
			entries.push_back( sampler );
		}
	}

	textureLayout_t layout;
	layout.kinds = kinds;

	WGPUBindGroupLayoutDescriptor textures =
		WGPU_BIND_GROUP_LAYOUT_DESCRIPTOR_INIT;
	textures.entryCount = entries.size();
	textures.entries = entries.data();
	layout.textures = wgpuDeviceCreateBindGroupLayout( gpu.device, &textures );

	const WGPUBindGroupLayout groups[2] = { UniformLayout(), layout.textures };

	WGPUPipelineLayoutDescriptor pipeline =
		WGPU_PIPELINE_LAYOUT_DESCRIPTOR_INIT;
	pipeline.bindGroupLayoutCount = 2;
	pipeline.bindGroupLayouts = groups;
	layout.pipeline = wgpuDeviceCreatePipelineLayout( gpu.device, &pipeline );

	textureLayouts.push_back( layout );
	return textureLayouts.back();
}

/*
==============================================================================

    Vertex layouts

==============================================================================
*/

struct vertexAttribute_t {
	int              slot; // of ARB programs, the @location
	int              buffer;
	WGPUVertexFormat format;
	size_t           offset;
};

struct vertexLayoutDef_t {
	std::vector<int>               strides;
	std::vector<vertexAttribute_t> attributes;
};

/*
================
VertexLayout
================
*/
static const vertexLayoutDef_t &VertexLayout( vertexLayout_t layout ) {
	const WGPUVertexFormat FLOAT2 = WGPUVertexFormat_Float32x2;
	const WGPUVertexFormat FLOAT3 = WGPUVertexFormat_Float32x3;
	const WGPUVertexFormat FLOAT4 = WGPUVertexFormat_Float32x4;
	const WGPUVertexFormat COLOR = WGPUVertexFormat_Unorm8x4;

	const vertexAttribute_t position = {
		0,
		0,
		FLOAT3,
		offsetof( idDrawVert, xyz ),
	};
	const vertexAttribute_t color = {
		3,
		0,
		COLOR,
		offsetof( idDrawVert, color ),
	};
	const vertexAttribute_t st = { 8, 0, FLOAT2, offsetof( idDrawVert, st ) };
	const vertexAttribute_t normalCoord = {
		8,
		0,
		FLOAT3,
		offsetof( idDrawVert, normal ),
	};
	const vertexAttribute_t skyCoord = { 8, 1, FLOAT3, 0 };

	const vertexAttribute_t normal = {
		2,
		0,
		FLOAT3,
		offsetof( idDrawVert, normal ),
	};
	const vertexAttribute_t tangent0 = {
		9,
		0,
		FLOAT3,
		offsetof( idDrawVert, tangents[0] ),
	};
	const vertexAttribute_t tangent1 = {
		10,
		0,
		FLOAT3,
		offsetof( idDrawVert, tangents[1] ),
	};
	const vertexAttribute_t normal11 = {
		11,
		0,
		FLOAT3,
		offsetof( idDrawVert, normal ),
	};

	const int drawVert = sizeof( idDrawVert );

	// by vertexLayout_t
	static const vertexLayoutDef_t layouts[] = {
		{},
		{
			{ drawVert },
			{ position, normal, color, st, tangent0, tangent1, normal11 },
		},
		{
			{ drawVert },
			{ position, normal, st, tangent0, tangent1, normal11 },
		},
		{
			{ drawVert },
			{ position, normal, color, normalCoord, tangent0, tangent1,
				normal11 },
		},
		{
			{ drawVert, sizeof( idVec3 ) },
			{ position, normal, color, skyCoord, tangent0, tangent1, normal11 },
		},
		{
			{ sizeof( shadowCache_t ) },
			{ { 0, 0, FLOAT4, 0 } },
		},
		{
			{ sizeof( shadowCache_t ) },
			{ { 0, 0, FLOAT3, 0 } },
		},
		{
			{ sizeof( toolVert_t ) },
			{
				{ 0, 0, FLOAT3, offsetof( toolVert_t, xyz ) },
				{ 3, 0, COLOR, offsetof( toolVert_t, color ) },
				{ 8, 0, FLOAT2, offsetof( toolVert_t, st ) },
			},
		},
	};

	return layouts[static_cast<int>( layout )];
}

/*
================
NumVertexBuffers
================
*/
int NumVertexBuffers( vertexLayout_t layout ) {
	return VertexLayout( layout ).strides.size();
}

/*
================
NeedsConstants

True if the shader reads what the vertexes don't have
================
*/
bool NeedsConstants( const shader_t &shader, vertexLayout_t layout ) {
	arb::SlotMask missing = shader.attributes;

	for ( const vertexAttribute_t &attribute :
		VertexLayout( layout ).attributes ) {
		missing &= ~arb::SlotBit( attribute.slot );
	}
	return missing != 0;
}

/*
==============================================================================

    State

==============================================================================
*/

/*
================
SourceFactor
================
*/
static WGPUBlendFactor SourceFactor( int stateBits ) {
	switch ( stateBits & GLS_SRCBLEND_BITS ) {
		case GLS_SRCBLEND_ZERO: return WGPUBlendFactor_Zero;
		case GLS_SRCBLEND_ONE: return WGPUBlendFactor_One;
		case GLS_SRCBLEND_DST_COLOR: return WGPUBlendFactor_Dst;
		case GLS_SRCBLEND_ONE_MINUS_DST_COLOR:
			return WGPUBlendFactor_OneMinusDst;
		case GLS_SRCBLEND_SRC_ALPHA: return WGPUBlendFactor_SrcAlpha;
		case GLS_SRCBLEND_ONE_MINUS_SRC_ALPHA:
			return WGPUBlendFactor_OneMinusSrcAlpha;
		case GLS_SRCBLEND_DST_ALPHA: return WGPUBlendFactor_DstAlpha;
		case GLS_SRCBLEND_ONE_MINUS_DST_ALPHA:
			return WGPUBlendFactor_OneMinusDstAlpha;
		case GLS_SRCBLEND_ALPHA_SATURATE:
			return WGPUBlendFactor_SrcAlphaSaturated;
		default:
			common->Error( "SourceFactor: invalid src blend state bits" );
			return WGPUBlendFactor_One;
	}
}

/*
================
DestinationFactor
================
*/
static WGPUBlendFactor DestinationFactor( int stateBits ) {
	switch ( stateBits & GLS_DSTBLEND_BITS ) {
		case GLS_DSTBLEND_ZERO: return WGPUBlendFactor_Zero;
		case GLS_DSTBLEND_ONE: return WGPUBlendFactor_One;
		case GLS_DSTBLEND_SRC_COLOR: return WGPUBlendFactor_Src;
		case GLS_DSTBLEND_ONE_MINUS_SRC_COLOR:
			return WGPUBlendFactor_OneMinusSrc;
		case GLS_DSTBLEND_SRC_ALPHA: return WGPUBlendFactor_SrcAlpha;
		case GLS_DSTBLEND_ONE_MINUS_SRC_ALPHA:
			return WGPUBlendFactor_OneMinusSrcAlpha;
		case GLS_DSTBLEND_DST_ALPHA: return WGPUBlendFactor_DstAlpha;
		case GLS_DSTBLEND_ONE_MINUS_DST_ALPHA:
			return WGPUBlendFactor_OneMinusDstAlpha;
		default:
			common->Error( "DestinationFactor: invalid dst blend state bits" );
			return WGPUBlendFactor_One;
	}
}

/*
================
SetDepthState
================
*/
static void SetDepthState(
	WGPUDepthStencilState &depth, const pipelineKey_t &key ) {
	depth.format = SCENE_DEPTH_FORMAT;
	depth.depthBias = key.depthBias;
	depth.depthBiasSlopeScale = key.depthSlope;

	if ( !key.depthTest ) {
		// OpenGL doesn't write depth either then
		depth.depthWriteEnabled = WGPUOptionalBool_False;
		depth.depthCompare = WGPUCompareFunction_Always;
		return;
	}

	depth.depthWriteEnabled = ( key.stateBits & GLS_DEPTHMASK )
		? WGPUOptionalBool_False
		: WGPUOptionalBool_True;

	if ( key.stateBits & GLS_DEPTHFUNC_EQUAL ) {
		depth.depthCompare = WGPUCompareFunction_Equal;
	} else if ( key.stateBits & GLS_DEPTHFUNC_ALWAYS ) {
		depth.depthCompare = WGPUCompareFunction_Always;
	} else {
		depth.depthCompare = WGPUCompareFunction_LessEqual;
	}
}

/*
================
SetStencilState

The front faces are those of OpenGL, the ones GL_Cull( CT_FRONT_SIDED ) drops
================
*/
static void SetStencilState(
	WGPUDepthStencilState &depth, const pipelineKey_t &key ) {
	WGPUStencilFaceState front = WGPU_STENCIL_FACE_STATE_INIT;
	WGPUStencilFaceState back = WGPU_STENCIL_FACE_STATE_INIT;

	switch ( key.stencil ) {
		case stencilMode_t::OFF: break;

		case stencilMode_t::TEST:
			front.compare = back.compare = WGPUCompareFunction_GreaterEqual;
			break;

		case stencilMode_t::VOLUME_EXTERNAL:
			// depth-pass: count the faces in front of what the view sees
			front.passOp = WGPUStencilOperation_DecrementWrap;
			back.passOp = WGPUStencilOperation_IncrementWrap;
			break;

		case stencilMode_t::VOLUME_INTERNAL:
			// depth-fail, "Carmack's reverse": count the faces behind it, as
			// the near plane may cut the ones in front
			front.depthFailOp = WGPUStencilOperation_IncrementWrap;
			back.depthFailOp = WGPUStencilOperation_DecrementWrap;
			break;

		case stencilMode_t::RESET:
			front.passOp = back.passOp = WGPUStencilOperation_Replace;
			break;

		case stencilMode_t::EQUAL:
			front.compare = back.compare = WGPUCompareFunction_Equal;
			break;

		case stencilMode_t::COUNT_ALL:
			front.depthFailOp = back.depthFailOp =
				WGPUStencilOperation_IncrementClamp;
			[[fallthrough]];

		case stencilMode_t::COUNT_VISIBLE:
			front.passOp = back.passOp = WGPUStencilOperation_IncrementClamp;
			break;
	}

	depth.stencilFront = key.mirror ? back : front;
	depth.stencilBack = key.mirror ? front : back;
}

/*
==============================================================================

    Pipelines

==============================================================================
*/

struct pipelineHash_t {
	size_t operator()( const pipelineKey_t &key ) const {
		// member by member, there may be holes between them
		const int members[] = {
			static_cast<int>( key.shader ),
			key.stateBits,
			key.depthBias,
			std::bit_cast<int>( key.depthSlope ),
			static_cast<int>( key.cull ),
			key.depthTest | key.lines << 1 | key.mirror << 2
				| static_cast<int>( key.stencil ) << 4
				| static_cast<int>( key.layout ) << 8
				| static_cast<int>( key.target ) << 12 | key.samples << 16,
		};
		return HashBytes( members, sizeof( members ) );
	}
};

struct pipeline_t {
	uint32_t           id;
	WGPURenderPipeline pipeline;
};

static std::unordered_map<pipelineKey_t, pipeline_t, pipelineHash_t> pipelines;

static int pipelineMsec;

/*
================
CreatePipeline
================
*/
static WGPURenderPipeline CreatePipeline(
	const pipelineKey_t &key, const shader_t &shader ) {
	WGPURenderPipelineDescriptor descriptor =
		WGPU_RENDER_PIPELINE_DESCRIPTOR_INIT;
	descriptor.layout = FindTextureLayout( shader.textures ).pipeline;

	// vertexes
	const vertexLayoutDef_t &layout = VertexLayout( key.layout );
	const size_t             constants = layout.strides.size();

	std::vector<std::vector<WGPUVertexAttribute>> attributes( constants + 1 );
	arb::SlotMask                                 missing = shader.attributes;

	for ( const vertexAttribute_t &source : layout.attributes ) {
		if ( !( shader.attributes & arb::SlotBit( source.slot ) ) ) {
			continue;
		}

		WGPUVertexAttribute attribute = WGPU_VERTEX_ATTRIBUTE_INIT;
		attribute.format = source.format;
		attribute.offset = source.offset;
		attribute.shaderLocation = source.slot;
		attributes[source.buffer].push_back( attribute );

		missing &= ~arb::SlotBit( source.slot );
	}

	// the buffer of constants has the color, then the default of the others
	for ( int slot = 0; slot < arb::MAX_ATTRIBUTES; slot++ ) {
		if ( missing & arb::SlotBit( slot ) ) {
			WGPUVertexAttribute attribute = WGPU_VERTEX_ATTRIBUTE_INIT;
			attribute.format = WGPUVertexFormat_Float32x4;
			attribute.offset = ( slot == 3 ) ? 0 : sizeof( idVec4 );
			attribute.shaderLocation = slot;
			attributes[constants].push_back( attribute );
		}
	}

	std::vector<WGPUVertexBufferLayout> buffers;
	for ( size_t i = 0; i < constants + ( missing ? 1 : 0 ); i++ ) {
		WGPUVertexBufferLayout buffer = WGPU_VERTEX_BUFFER_LAYOUT_INIT;
		buffer.stepMode = WGPUVertexStepMode_Vertex;
		buffer.arrayStride = ( i < constants ) ? layout.strides[i] : 0;
		buffer.attributeCount = attributes[i].size();
		buffer.attributes = attributes[i].data();
		buffers.push_back( buffer );
	}

	descriptor.vertex.module = shader.vertex;
	descriptor.vertex.entryPoint = MakeString( shader.vertexEntry );
	descriptor.vertex.bufferCount = buffers.size();
	descriptor.vertex.buffers = buffers.data();

	// turning the scene upside down turns the triangles too
	descriptor.primitive.topology = key.lines
		? WGPUPrimitiveTopology_LineList
		: WGPUPrimitiveTopology_TriangleList;
	descriptor.primitive.frontFace = WGPUFrontFace_CW;
	descriptor.primitive.cullMode = key.cull;
	descriptor.multisample.count = key.samples;

	WGPUDepthStencilState depth = WGPU_DEPTH_STENCIL_STATE_INIT;
	if ( key.target == target_t::SCENE ) {
		SetDepthState( depth, key );
		SetStencilState( depth, key );
		descriptor.depthStencil = &depth;
	}

	// colors
	WGPUBlendState blend = WGPU_BLEND_STATE_INIT;
	blend.color.srcFactor = SourceFactor( key.stateBits );
	blend.color.dstFactor = DestinationFactor( key.stateBits );
	blend.color.operation = WGPUBlendOperation_Add;
	blend.alpha = blend.color;

	WGPUColorTargetState color = WGPU_COLOR_TARGET_STATE_INIT;
	color.format = ( key.target == target_t::SURFACE ) ? SurfaceFormat()
													   : SCENE_COLOR_FORMAT;
	color.writeMask = WGPUColorWriteMask_All;
	if ( key.stateBits & GLS_REDMASK ) {
		color.writeMask &= ~WGPUColorWriteMask_Red;
	}
	if ( key.stateBits & GLS_GREENMASK ) {
		color.writeMask &= ~WGPUColorWriteMask_Green;
	}
	if ( key.stateBits & GLS_BLUEMASK ) {
		color.writeMask &= ~WGPUColorWriteMask_Blue;
	}
	if ( key.stateBits & GLS_ALPHAMASK ) {
		color.writeMask &= ~WGPUColorWriteMask_Alpha;
	}

	if ( key.stateBits & ( GLS_SRCBLEND_BITS | GLS_DSTBLEND_BITS ) ) {
		color.blend = &blend;
	}

	WGPUFragmentState fragment = WGPU_FRAGMENT_STATE_INIT;
	fragment.module = shader.fragment;
	fragment.entryPoint = MakeString( shader.fragmentEntry );
	fragment.targetCount = 1;
	fragment.targets = &color;
	descriptor.fragment = &fragment;

	return wgpuDeviceCreateRenderPipeline( gpu.device, &descriptor );
}

/*
================
FindPipeline
================
*/
WGPURenderPipeline FindPipeline(
	const pipelineKey_t &key, const shader_t &shader ) {
	auto found = pipelines.find( key );

	if ( found == pipelines.end() ) {
		const int      start = Sys_Milliseconds();
		const uint32_t id = NewObjectId();

		BeginObject();
		found =
			pipelines
				.emplace( key, pipeline_t{ id, CreatePipeline( key, shader ) } )
				.first;
		EndObject( id );

		pipelineMsec += Sys_Milliseconds() - start;
	}

	const pipeline_t &pipeline = found->second;
	return IsBroken( pipeline.id ) ? nullptr : pipeline.pipeline;
}

/*
================
ForgetPipelines
================
*/
void ForgetPipelines( uint32_t shader ) {
	std::erase_if( pipelines, [&]( const auto &entry ) {
		if ( entry.first.shader != shader ) {
			return false;
		}

		wgpuRenderPipelineRelease( entry.second.pipeline );
		return true;
	} );
}

/*
==============================================================================

    Texture groups

==============================================================================
*/

struct textureGroupKey_t {
	WGPUBindGroupLayout             layout;
	std::array<uint64_t, MAX_UNITS> units; // texture and sampler id

	bool operator==( const textureGroupKey_t & ) const = default;
};

struct textureGroupHash_t {
	size_t operator()( const textureGroupKey_t &key ) const {
		// member by member, there is a hole between them on 32 bits
		return HashBytes( &key.layout, sizeof( key.layout ) )
			^ HashBytes( key.units.data(), sizeof( key.units ) );
	}
};

static std::unordered_map<textureGroupKey_t, WGPUBindGroup, textureGroupHash_t>
	textureGroups;

/*
================
FindTextureGroup
================
*/
WGPUBindGroup FindTextureGroup(
	const shader_t &shader, const textureBindings_t &bindings ) {
	textureGroupKey_t key = {};
	key.layout = FindTextureLayout( shader.textures ).textures;

	for ( int unit = 0; unit < MAX_UNITS; unit++ ) {
		if ( shader.textures[unit] != textureKind_t::NONE ) {
			key.units[unit] = uint64_t( bindings[unit].texture ) << 32
				| bindings[unit].sampler;
		}
	}

	const auto found = textureGroups.find( key );
	if ( found != textureGroups.end() ) {
		return found->second;
	}

	std::vector<WGPUBindGroupEntry> entries;
	for ( int unit = 0; unit < MAX_UNITS; unit++ ) {
		if ( shader.textures[unit] == textureKind_t::NONE ) {
			continue;
		}

		WGPUBindGroupEntry texture = WGPU_BIND_GROUP_ENTRY_INIT;
		texture.binding = unit * 2;
		texture.textureView = bindings[unit].view;
		entries.push_back( texture );

		if ( shader.textures[unit] != textureKind_t::DEPTH ) {
			WGPUBindGroupEntry sampler = WGPU_BIND_GROUP_ENTRY_INIT;
			sampler.binding = unit * 2 + 1;
			sampler.sampler = bindings[unit].samplerObject;
			entries.push_back( sampler );
		}
	}

	WGPUBindGroupDescriptor descriptor = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
	descriptor.layout = key.layout;
	descriptor.entryCount = entries.size();
	descriptor.entries = entries.data();

	const WGPUBindGroup group =
		wgpuDeviceCreateBindGroup( gpu.device, &descriptor );
	textureGroups.emplace( key, group );
	return group;
}

/*
================
ForgetTextureGroups

The ids are never used again, but a group keeps its textures alive
================
*/
void ForgetTextureGroups( const std::vector<uint32_t> &textures ) {
	const std::unordered_set<uint32_t> freed(
		textures.begin(), textures.end() );

	std::erase_if( textureGroups, [&]( const auto &entry ) {
		for ( uint64_t unit : entry.first.units ) {
			if ( unit && freed.contains( unit >> 32 ) ) {
				wgpuBindGroupRelease( entry.second );
				return true;
			}
		}
		return false;
	} );
}

/*
================
ShutdownPipelines
================
*/
void ShutdownPipelines() {
	for ( const auto &[key, pipeline] : pipelines ) {
		wgpuRenderPipelineRelease( pipeline.pipeline );
	}
	pipelines.clear();
	pipelineMsec = 0;

	for ( const auto &[key, group] : textureGroups ) {
		wgpuBindGroupRelease( group );
	}
	textureGroups.clear();

	for ( const textureLayout_t &layout : textureLayouts ) {
		wgpuPipelineLayoutRelease( layout.pipeline );
		wgpuBindGroupLayoutRelease( layout.textures );
	}
	textureLayouts.clear();

	if ( uniformLayout ) {
		wgpuBindGroupLayoutRelease( uniformLayout );
		uniformLayout = nullptr;
	}
}

/*
================
PrintPipelines
================
*/
void PrintPipelines() {
	common->Printf(
		"%zu pipelines, built in %i msec\n", pipelines.size(), pipelineMsec );
	common->Printf( "%zu groups of textures\n", textureGroups.size() );
}

} // namespace webgpu
