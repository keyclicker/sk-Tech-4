// SPDX-License-Identifier: GPL-3.0-or-later

#include "../../idlib/precompiled.h"
#pragma hdrstop

#include "webgpu_local.h"

/*
==============================================================================

    Images.

    Textures are RGBA8 or block compressed. The formats of OpenGL that leave
    a channel out are expanded: WebGPU reads what is there.

==============================================================================
*/

namespace webgpu {

// freed while commands were open
static std::vector<texture_t> retiredTextures;

static std::vector<uint32_t> freedIds;

/*
================
ReleaseTexture

Without the destroy the memory waits for a browser's garbage collector
================
*/
static void ReleaseTexture( const texture_t &texture ) {
	wgpuTextureViewRelease( texture.view );
	wgpuTextureDestroy( texture.texture );
	wgpuTextureRelease( texture.texture );

	freedIds.push_back( texture.id );
}

/*
================
FreeTexture
================
*/
void FreeTexture( texture_t &texture ) {
	if ( texture.texture ) {
		if ( frame.IsOpen() ) {
			retiredTextures.push_back( texture );
		} else {
			ReleaseTexture( texture );
		}
	}
	texture = {};
}

/*
================
CollectTextures
================
*/
void CollectTextures() {
	for ( const texture_t &texture : retiredTextures ) {
		ReleaseTexture( texture );
	}
	retiredTextures.clear();

	if ( !freedIds.empty() ) {
		ForgetTextureGroups( freedIds );
		freedIds.clear();
	}
}

/*
================
CreateTexture
================
*/
static texture_t CreateTexture( const WGPUTextureDescriptor &descriptor,
	WGPUTextureViewDimension                                 dimension ) {
	texture_t texture;
	texture.texture = wgpuDeviceCreateTexture( gpu.device, &descriptor );
	texture.width = descriptor.size.width;
	texture.height = descriptor.size.height;
	texture.id = NewObjectId();

	WGPUTextureViewDescriptor view = WGPU_TEXTURE_VIEW_DESCRIPTOR_INIT;
	view.dimension = dimension;
	texture.view = wgpuTextureCreateView( texture.texture, &view );

	return texture;
}

texture_t CreateTexture(
	int width, int height, WGPUTextureFormat format, WGPUTextureUsage usage ) {
	WGPUTextureDescriptor descriptor = WGPU_TEXTURE_DESCRIPTOR_INIT;
	descriptor.size = {
		static_cast<uint32_t>( width ),
		static_cast<uint32_t>( height ),
		1,
	};
	descriptor.format = format;
	descriptor.usage = usage;

	BeginObject();
	const texture_t texture =
		CreateTexture( descriptor, WGPUTextureViewDimension_2D );
	EndObject( texture.id );

	return texture;
}

/*
================
WriteTexture
================
*/
static void WriteTexture( const texture_t &texture, int level,
	WGPUOrigin3D origin, WGPUExtent3D size, const byte *data, size_t bytes,
	int rowBytes, int numRows ) {
	WGPUTexelCopyTextureInfo destination = WGPU_TEXEL_COPY_TEXTURE_INFO_INIT;
	destination.texture = texture.texture;
	destination.mipLevel = level;
	destination.origin = origin;

	WGPUTexelCopyBufferLayout layout = WGPU_TEXEL_COPY_BUFFER_LAYOUT_INIT;
	layout.bytesPerRow = rowBytes;
	layout.rowsPerImage = numRows;

	wgpuQueueWriteTexture(
		gpu.queue, &destination, data, bytes, &layout, &size );
}

/*
==============================================================================

    Samplers

    There are few kinds, all images share them.

==============================================================================
*/

struct samplerKey_t {
	bool            linear;
	mipFilter_t     mipFilter;
	WGPUAddressMode wrap;
	uint16_t        anisotropy;

	bool operator==( const samplerKey_t & ) const = default;
};

static std::vector<std::pair<samplerKey_t, WGPUSampler>> samplers;

/*
================
SetSampler
================
*/
static void SetSampler( idBackendImageWebGPU *image, const samplerKey_t &key ) {
	size_t i;

	for ( i = 0; i < samplers.size(); i++ ) {
		if ( samplers[i].first == key ) {
			break;
		}
	}

	if ( i == samplers.size() ) {
		const WGPUFilterMode filter =
			key.linear ? WGPUFilterMode_Linear : WGPUFilterMode_Nearest;

		WGPUSamplerDescriptor descriptor = WGPU_SAMPLER_DESCRIPTOR_INIT;
		descriptor.addressModeU = key.wrap;
		descriptor.addressModeV = key.wrap;
		descriptor.addressModeW = key.wrap;
		descriptor.magFilter = filter;
		descriptor.minFilter = filter;
		descriptor.maxAnisotropy = key.anisotropy;

		if ( key.mipFilter == mipFilter_t::LINEAR ) {
			descriptor.mipmapFilter = WGPUMipmapFilterMode_Linear;
		} else if ( key.mipFilter == mipFilter_t::NONE ) {
			descriptor.lodMaxClamp = 0.0f;
		}

		samplers.push_back(
			{ key, wgpuDeviceCreateSampler( gpu.device, &descriptor ) } );
	}

	image->sampler = samplers[i].second;
	image->samplerId = i + 1;
}

/*
================
SampleWithoutMips

For images that are only made of the first level
================
*/
static void SampleWithoutMips(
	idBackendImageWebGPU *image, WGPUAddressMode wrap ) {
	SetSampler( image, { true, mipFilter_t::NONE, wrap, 1 } );
}

/*
================
ShutdownImages
================
*/
void ShutdownImages() {
	CollectTextures();

	for ( const auto &[key, sampler] : samplers ) {
		wgpuSamplerRelease( sampler );
	}
	samplers.clear();
}

/*
==============================================================================

    Block compression

    For devices without it, sizes WebGPU refuses, and the one case where
    OpenGL reads the same bits in another way.

==============================================================================
*/

/*
================
Expand565
================
*/
static void Expand565( int color, byte rgb[3] ) {
	const int r = color >> 11;
	const int g = ( color >> 5 ) & 63;
	const int b = color & 31;

	rgb[0] = ( r << 3 ) | ( r >> 2 );
	rgb[1] = ( g << 2 ) | ( g >> 4 );
	rgb[2] = ( b << 3 ) | ( b >> 2 );
}

/*
================
DecodeColors

The half that all formats share. Only BC1 has the mode with a transparent
color
================
*/
static void DecodeColors(
	const byte *block, bool isBC1, byte *texels, int stride ) {
	const int color0 = block[0] | ( block[1] << 8 );
	const int color1 = block[2] | ( block[3] << 8 );

	byte palette[4][4] = {};
	Expand565( color0, palette[0] );
	Expand565( color1, palette[1] );

	const bool fourColors = !isBC1 || color0 > color1;

	for ( int i = 0; i < 3; i++ ) {
		const int a = palette[0][i];
		const int b = palette[1][i];

		if ( fourColors ) {
			palette[2][i] = ( 2 * a + b + 1 ) / 3;
			palette[3][i] = ( a + 2 * b + 1 ) / 3;
		} else {
			palette[2][i] = ( a + b ) / 2;
		}
	}

	palette[0][3] = palette[1][3] = palette[2][3] = 255;
	palette[3][3] = fourColors ? 255 : 0;

	for ( int y = 0; y < 4; y++ ) {
		for ( int x = 0; x < 4; x++ ) {
			memcpy( texels + y * stride + x * 4,
				palette[( block[4 + y] >> ( x * 2 ) ) & 3], 4 );
		}
	}
}

/*
================
DecodeInterpolatedAlpha
================
*/
static void DecodeInterpolatedAlpha(
	const byte *block, byte *texels, int stride ) {
	const int a = block[0];
	const int b = block[1];

	byte palette[8] = { block[0], block[1] };

	if ( a > b ) {
		for ( int i = 1; i < 7; i++ ) {
			palette[i + 1] = ( ( 7 - i ) * a + i * b + 3 ) / 7;
		}
	} else {
		for ( int i = 1; i < 5; i++ ) {
			palette[i + 1] = ( ( 5 - i ) * a + i * b + 2 ) / 5;
		}
		palette[6] = 0;
		palette[7] = 255;
	}

	uint64_t codes = 0;
	for ( int i = 0; i < 6; i++ ) {
		codes |= static_cast<uint64_t>( block[2 + i] ) << ( i * 8 );
	}

	for ( int i = 0; i < 16; i++, codes >>= 3 ) {
		texels[( i >> 2 ) * stride + ( i & 3 ) * 4 + 3] = palette[codes & 7];
	}
}

/*
================
DecodeBlock
================
*/
void DecodeBlock(
	imageFormat_t format, const byte *block, byte *texels, int stride ) {
	if ( format == imageFormat_t::BC1 || format == imageFormat_t::BC1A ) {
		DecodeColors( block, true, texels, stride );

		if ( format == imageFormat_t::BC1 ) {
			for ( int i = 0; i < 16; i++ ) {
				texels[( i >> 2 ) * stride + ( i & 3 ) * 4 + 3] = 255;
			}
		}
		return;
	}

	DecodeColors( block + 8, false, texels, stride );

	if ( format == imageFormat_t::BC3 ) {
		DecodeInterpolatedAlpha( block, texels, stride );
	} else {
		for ( int i = 0; i < 16; i++ ) {
			const int alpha = ( block[i >> 1] >> ( ( i & 1 ) * 4 ) ) & 15;
			texels[( i >> 2 ) * stride + ( i & 3 ) * 4 + 3] = alpha * 17;
		}
	}
}

/*
================
BlockBytes
================
*/
static int BlockBytes( imageFormat_t format ) {
	return ( format == imageFormat_t::BC1 || format == imageFormat_t::BC1A )
		? 8
		: 16;
}

/*
================
DecodeLevel
================
*/
static std::vector<byte> DecodeLevel(
	imageFormat_t format, const byte *blocks, int width, int height ) {
	const int         blockBytes = BlockBytes( format );
	std::vector<byte> rgba( width * height * 4 );

	for ( int y = 0; y < height; y += 4 ) {
		for ( int x = 0; x < width; x += 4, blocks += blockBytes ) {
			byte texels[4 * 4 * 4];
			DecodeBlock( format, blocks, texels, 16 );

			// small levels don't fill their blocks
			const int columns = Min( width - x, 4 );
			const int rows = Min( height - y, 4 );
			for ( int row = 0; row < rows; row++ ) {
				memcpy( &rgba[( ( y + row ) * width + x ) * 4],
					texels + row * 16, columns * 4 );
			}
		}
	}

	return rgba;
}

/*
================
HasTransparentTexels

True for a BC1 level with texels that are only black to OpenGL when the
format says opaque
================
*/
static bool HasTransparentTexels( const imageLevel_t &level ) {
	for ( int i = 0; i + 8 <= level.bytes; i += 8 ) {
		const byte *block = level.data + i;
		const int   color0 = block[0] | ( block[1] << 8 );
		const int   color1 = block[2] | ( block[3] << 8 );

		if ( color0 > color1 ) {
			continue;
		}

		for ( int texel = 0; texel < 16; texel++ ) {
			const int bits = block[4 + ( texel >> 2 )] >> ( ( texel & 3 ) * 2 );

			if ( ( bits & 3 ) == 3 ) {
				return true;
			}
		}
	}
	return false;
}

/*
================
CanUploadBlocks
================
*/
static bool CanUploadBlocks(
	const imageDesc_t &desc, const imageLevel_t *levels ) {
	if ( !desc.precompressed || !gpu.blockCompression ) {
		return false;
	}
	if ( ( desc.width & 3 ) || ( desc.height & 3 ) ) {
		return false;
	}

	if ( desc.format == imageFormat_t::BC1 ) {
		const int numSides = ( desc.type == TT_CUBIC ) ? 6 : 1;

		for ( int i = 0; i < desc.numLevels * numSides; i++ ) {
			if ( HasTransparentTexels( levels[i] ) ) {
				return false;
			}
		}
	}
	return true;
}

/*
================
ExpandFormat

Give RGBA8 texels what OpenGL returns for a format with fewer channels
================
*/
static void ExpandFormat( imageFormat_t format, byte *rgba, size_t bytes ) {
	switch ( format ) {
		case imageFormat_t::RGB8:
		case imageFormat_t::RGB5:
		case imageFormat_t::BC1:
			for ( size_t i = 0; i < bytes; i += 4 ) {
				rgba[i + 3] = 255;
			}
			break;

		case imageFormat_t::LA8:
			for ( size_t i = 0; i < bytes; i += 4 ) {
				rgba[i + 1] = rgba[i + 2] = rgba[i];
			}
			break;

		case imageFormat_t::I8:
			for ( size_t i = 0; i < bytes; i += 4 ) {
				rgba[i + 1] = rgba[i + 2] = rgba[i + 3] = rgba[i];
			}
			break;

		case imageFormat_t::A8:
			for ( size_t i = 0; i < bytes; i += 4 ) {
				rgba[i] = rgba[i + 1] = rgba[i + 2] = 0;
			}
			break;

		default: break;
	}
}

/*
==============================================================================

    Images

==============================================================================
*/

/*
================
PrepareImage
================
*/
idBackendImageWebGPU *PrepareImage( idImage *image ) {
	image = image->PrepareForDraw();

	return static_cast<idBackendImageWebGPU *>( image->backendImage );
}

/*
================
ReplaceTexture

The image gets a texture to write to. The one it had goes to the spares, if
the open commands draw with it
================
*/
static void ReplaceTexture(
	idBackendImageWebGPU *image, int width, int height, textureType_t type ) {
	const auto fits = [&]( const texture_t &texture ) {
		return !image->renderable && image->type == type
			&& texture.width == width && texture.height == height;
	};

	if ( image->current.texture ) {
		if ( fits( image->current ) ) {
			if ( image->usedInFrame != frame.number ) {
				return;
			}

			image->spares.push_back( { image->current, image->usedInFrame } );
			image->current = {};
			image->usedInFrame = -1;

			for ( auto &spare : image->spares ) {
				if ( spare.usedInFrame != frame.number ) {
					image->current = spare.texture;
					spare = image->spares.back();
					image->spares.pop_back();
					return;
				}
			}
		} else {
			FreeTexture( image->current );
			for ( auto &spare : image->spares ) {
				FreeTexture( spare.texture );
			}
			image->spares.clear();
		}
	}

	WGPUTextureDescriptor descriptor = WGPU_TEXTURE_DESCRIPTOR_INIT;
	descriptor.size = {
		static_cast<uint32_t>( width ),
		static_cast<uint32_t>( height ),
		type == TT_CUBIC ? 6u : 1u,
	};
	descriptor.format = WGPUTextureFormat_RGBA8Unorm;
	descriptor.usage =
		WGPUTextureUsage_TextureBinding | WGPUTextureUsage_CopyDst;

	image->type = type;
	image->renderable = false;
	image->usedInFrame = -1;
	image->current = CreateTexture( descriptor,
		type == TT_CUBIC ? WGPUTextureViewDimension_Cube
						 : WGPUTextureViewDimension_2D );
}

/*
================
MakeRenderable
================
*/
bool MakeRenderable( idImage *image, int width, int height ) {
	auto *imageGPU = static_cast<idBackendImageWebGPU *>( image->backendImage );
	bool  created = false;

	if ( !imageGPU->renderable || imageGPU->current.width != width
		|| imageGPU->current.height != height ) {
		FreeTexture( imageGPU->current );

		imageGPU->type = TT_2D;
		imageGPU->renderable = true;
		imageGPU->current = CreateTexture( width, height, SCENE_COLOR_FORMAT,
			WGPUTextureUsage_TextureBinding
				| WGPUTextureUsage_RenderAttachment );
		created = true;
	}

	SampleWithoutMips( imageGPU, WGPUAddressMode_ClampToEdge );

	image->type = TT_2D;
	image->uploadWidth = width;
	image->uploadHeight = height;

	return created;
}

} // namespace webgpu

using namespace webgpu;

/*
================
idRenderBackendWebGPU::AllocImage
================
*/
idBackendImage *idRenderBackendWebGPU::AllocImage(
	const imageDesc_t &desc, const imageLevel_t *levels ) {
	const bool blocks = CanUploadBlocks( desc, levels );
	const int  numSides = ( desc.type == TT_CUBIC ) ? 6 : 1;

	WGPUTextureDescriptor descriptor = WGPU_TEXTURE_DESCRIPTOR_INIT;
	descriptor.label = MakeString( desc.name );
	descriptor.size = {
		static_cast<uint32_t>( desc.width ),
		static_cast<uint32_t>( desc.height ),
		static_cast<uint32_t>( desc.type == TT_3D ? desc.depth : numSides ),
	};
	descriptor.mipLevelCount = desc.numLevels;
	descriptor.usage =
		WGPUTextureUsage_TextureBinding | WGPUTextureUsage_CopyDst;
	descriptor.format = WGPUTextureFormat_RGBA8Unorm;

	if ( blocks ) {
		switch ( desc.format ) {
			case imageFormat_t::BC2:
				descriptor.format = WGPUTextureFormat_BC2RGBAUnorm;
				break;
			case imageFormat_t::BC3:
				descriptor.format = WGPUTextureFormat_BC3RGBAUnorm;
				break;
			default: descriptor.format = WGPUTextureFormat_BC1RGBAUnorm; break;
		}
	}

	WGPUTextureViewDimension dimension = WGPUTextureViewDimension_2D;
	if ( desc.type == TT_3D ) {
		descriptor.dimension = WGPUTextureDimension_3D;
		dimension = WGPUTextureViewDimension_3D;
	} else if ( desc.type == TT_CUBIC ) {
		dimension = WGPUTextureViewDimension_Cube;
	}

	idBackendImageWebGPU *image = new idBackendImageWebGPU;
	image->type = desc.type;

	BeginObject();
	image->current = CreateTexture( descriptor, dimension );

	for ( int side = 0; side < numSides; side++ ) {
		for ( int mip = 0; mip < desc.numLevels; mip++, levels++ ) {
			const uint32_t     width = Max( desc.width >> mip, 1 );
			const uint32_t     height = Max( desc.height >> mip, 1 );
			const uint32_t     depth = Max( desc.depth >> mip, 1 );
			const WGPUOrigin3D origin = { 0, 0, static_cast<uint32_t>( side ) };

			if ( blocks ) {
				const uint32_t columns = ( width + 3 ) / 4;
				const uint32_t rows = ( height + 3 ) / 4;
				const int      rowBytes = columns * BlockBytes( desc.format );

				// levels smaller than a block are written as a whole one
				WriteTexture( image->current, mip, origin,
					{ columns * 4, rows * 4, 1 }, levels->data, rowBytes * rows,
					rowBytes, rows );
				continue;
			}

			std::vector<byte> texels;
			if ( desc.precompressed ) {
				texels =
					DecodeLevel( desc.format, levels->data, width, height );
			} else {
				texels.assign(
					levels->data, levels->data + width * height * depth * 4 );
				ExpandFormat( desc.format, texels.data(), texels.size() );
			}

			WriteTexture( image->current, mip, origin, { width, height, depth },
				texels.data(), texels.size(), width * 4, height );
		}
	}

	EndObject( image->current.id );

	SetImageSampling( image, desc.filter, desc.repeat );

	return image;
}

/*
================
idRenderBackendWebGPU::FreeImage
================
*/
void idRenderBackendWebGPU::FreeImage( idBackendImage *image ) {
	auto *imageGPU = static_cast<idBackendImageWebGPU *>( image );

	FreeTexture( imageGPU->current );
	for ( auto &spare : imageGPU->spares ) {
		FreeTexture( spare.texture );
	}

	delete imageGPU;
}

/*
================
idRenderBackendWebGPU::SetImageSampling
================
*/
void idRenderBackendWebGPU::SetImageSampling(
	idBackendImage *image, textureFilter_t filter, textureRepeat_t repeat ) {
	auto *imageGPU = static_cast<idBackendImageWebGPU *>( image );

	samplerKey_t key = {
		filter == TF_LINEAR,
		mipFilter_t::NONE,
		WGPUAddressMode_ClampToEdge,
		1,
	};

	if ( filter == TF_DEFAULT ) {
		key.linear = globalImages->textureLinear;
		key.mipFilter = globalImages->textureMipFilter;

		// WebGPU has it for trilinear filtering only
		if ( imageGPU->type == TT_2D && key.linear
			&& key.mipFilter == mipFilter_t::LINEAR ) {
			key.anisotropy = uint16_t( globalImages->textureAnisotropy );
		}
	}

	// images that clamp to zero have their border in the texels
	if ( imageGPU->type != TT_CUBIC && repeat == TR_REPEAT ) {
		key.wrap = WGPUAddressMode_Repeat;
	}

	SetSampler( imageGPU, key );
}

/*
================
idRenderBackendWebGPU::UploadScratch
================
*/
void idRenderBackendWebGPU::UploadScratch(
	idImage *image, const byte *rgba, int width, int height ) {
	const bool          cubic = ( height == width * 6 );
	const textureType_t type = cubic ? TT_CUBIC : TT_2D;
	const int           numSides = cubic ? 6 : 1;

	height /= numSides;

	if ( !image->backendImage ) {
		image->backendImage = new idBackendImageWebGPU;
	}

	auto *imageGPU = static_cast<idBackendImageWebGPU *>( image->backendImage );
	BeginObject();
	ReplaceTexture( imageGPU, width, height, type );

	image->type = type;
	image->uploadWidth = width;
	image->uploadHeight = height;

	// opaque, as the texture of OpenGL has no alpha
	std::vector<byte> texels( rgba, rgba + width * height * numSides * 4 );
	ExpandFormat( imageFormat_t::RGB8, texels.data(), texels.size() );

	WriteTexture( imageGPU->current, 0, {},
		{ static_cast<uint32_t>( width ), static_cast<uint32_t>( height ),
			static_cast<uint32_t>( numSides ) },
		texels.data(), texels.size(), width * 4, height );
	EndObject( imageGPU->current.id );

	// 2D ones probably should be clamp, but we have a lot of issues with editor
	// geometry coming out with texcoords slightly off one side, resulting in
	// a smear across the entire polygon
	SampleWithoutMips( imageGPU,
		cubic ? WGPUAddressMode_ClampToEdge : WGPUAddressMode_Repeat );
}

/*
================
idRenderBackendWebGPU::ReadImage

Only a tool asks, that saves what the driver compressed. This doesn't
================
*/
bool idRenderBackendWebGPU::ReadImage(
	idBackendImage *image, int level, byte *data ) {
	return false;
}
