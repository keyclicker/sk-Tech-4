/*
===========================================================================

Doom 3 GPL Source Code
Copyright (C) 1999-2011 id Software LLC, a ZeniMax Media company.

This file is part of the Doom 3 GPL Source Code (?Doom 3 Source Code?).

Doom 3 Source Code is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

Doom 3 Source Code is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Doom 3 Source Code.  If not, see <http://www.gnu.org/licenses/>.

In addition, the Doom 3 Source Code is also subject to certain additional terms.
You should have received a copy of these additional terms immediately following
the terms and conditions of the GNU General Public License which accompanied the
Doom 3 Source Code.  If not, please request a copy in writing from id Software
at the address below.

If you have questions concerning this license or the applicable additional
terms, you may contact in writing id Software LLC, c/o ZeniMax Media Inc., Suite
120, Rockville, Maryland 20850 USA.

===========================================================================
*/

#include "../idlib/precompiled.h"
#pragma hdrstop

#include "tr_local.h"

/*
PROBLEM: compressed textures may break the zero clamp rule!
*/

int MakePowerOfTwo( int num ) {
	int pot;
	for ( pot = 1; pot < num; pot <<= 1 ) {}
	return pot;
}

// by imageFormat_t
static const struct {
	const char *name;
	int         bits; // per texel, a guess at what the driver does
} imageFormats[] = {
	{ "      ", 0 }, // NONE
	{ "RGBA8 ", 32 },
	{ "RGB8  ", 32 }, // 24 on some hardware, but be conservative
	{ "RGBA4 ", 16 },
	{ "RGB5  ", 16 },
	{ "LA    ", 16 },
	{ "I     ", 8 },
	{ "A     ", 8 },
	{ "DXT1  ", 4 },
	{ "DXT1A ", 4 },
	{ "DXT3  ", 8 },
	{ "DXT5  ", 8 },
};

/*
================
R_ImageFormatIsCompressed
================
*/
bool R_ImageFormatIsCompressed( imageFormat_t format ) {
	return format >= imageFormat_t::BC1;
}

/*
================
R_CompressedLevelBytes

Levels smaller than a block of 4x4 take a whole one
================
*/
static int R_CompressedLevelBytes(
	imageFormat_t format, int width, int height ) {
	const int blockBytes = imageFormats[(int)format].bits * 16 / 8;

	return ( ( width + 3 ) / 4 ) * ( ( height + 3 ) / 4 ) * blockBytes;
}

static byte mipBlendColors[16][4] = {
	{ 0, 0, 0, 0 },
	{ 255, 0, 0, 128 },
	{ 0, 255, 0, 128 },
	{ 0, 0, 255, 128 },
	{ 255, 0, 0, 128 },
	{ 0, 255, 0, 128 },
	{ 0, 0, 255, 128 },
	{ 255, 0, 0, 128 },
	{ 0, 255, 0, 128 },
	{ 0, 0, 255, 128 },
	{ 255, 0, 0, 128 },
	{ 0, 255, 0, 128 },
	{ 0, 0, 255, 128 },
	{ 255, 0, 0, 128 },
	{ 0, 255, 0, 128 },
	{ 0, 0, 255, 128 },
};

/*
===============
SelectFormat

This may need to scan six cube map images
===============
*/
imageFormat_t idImage::SelectFormat( const byte **dataPtrs, int numDataPtrs,
	int width, int height, textureDepth_t minimumDepth,
	bool *monochromeResult ) const {
	int         i, c;
	const byte *scan;
	int         rgbOr, rgbAnd, aOr, aAnd;
	int         rgbDiffer, rgbaDiffer;

	// determine if the rgb channels are all the same
	// and if either all rgb or all alpha are 255
	c = width * height;
	rgbDiffer = 0;
	rgbaDiffer = 0;
	rgbOr = 0;
	rgbAnd = -1;
	aOr = 0;
	aAnd = -1;

	*monochromeResult = true; // until shown otherwise

	for ( int side = 0; side < numDataPtrs; side++ ) {
		scan = dataPtrs[side];
		for ( i = 0; i < c; i++, scan += 4 ) {
			int cor, cand;

			aOr |= scan[3];
			aAnd &= scan[3];

			cor = scan[0] | scan[1] | scan[2];
			cand = scan[0] & scan[1] & scan[2];

			// if rgb are all the same, the or and and will match
			rgbDiffer |= ( cor ^ cand );

			// our "isMonochrome" test is more lax than rgbDiffer,
			// allowing the values to be off by several units and
			// still use the NV20 mono path
			if ( *monochromeResult ) {
				if ( abs( scan[0] - scan[1] ) > 16
					|| abs( scan[0] - scan[2] ) > 16 ) {
					*monochromeResult = false;
				}
			}

			rgbOr |= cor;
			rgbAnd &= cand;

			cor |= scan[3];
			cand &= scan[3];

			rgbaDiffer |= ( cor ^ cand );
		}
	}

	// we assume that all 0 implies that the alpha channel isn't needed,
	// because some tools will spit out 32 bit images with a 0 alpha instead
	// of 255 alpha, but if the alpha actually is referenced, there will be
	// different behavior in the compressed vs uncompressed states.
	bool needAlpha;
	if ( aAnd == 255 || aOr == 0 ) {
		needAlpha = false;
	} else {
		needAlpha = true;
	}

	// catch normal maps first
	if ( minimumDepth == TD_BUMP ) {
		if ( globalImages->image_useCompression.GetBool()
			&& globalImages->image_useNormalCompression.GetInteger()
			&& glConfig.textureCompressionAvailable ) {
			// the rxgb format produces really good quality for medium settings
			return imageFormat_t::BC3;
		} else {
			// we always need the alpha channel for bump maps for swizzling
			return imageFormat_t::RGBA8;
		}
	}

	// allow a complete override of image compression with a cvar
	if ( !globalImages->image_useCompression.GetBool() ) {
		minimumDepth = TD_HIGH_QUALITY;
	}

	if ( minimumDepth == TD_SPECULAR ) {
		// we are assuming that any alpha channel is unintentional
		if ( glConfig.textureCompressionAvailable ) {
			return imageFormat_t::BC1;
		} else {
			return imageFormat_t::RGB5;
		}
	}
	if ( minimumDepth == TD_DIFFUSE ) {
		// we might intentionally have an alpha channel for alpha tested
		// textures
		if ( glConfig.textureCompressionAvailable ) {
			if ( !needAlpha ) {
				return imageFormat_t::BC1;
			} else {
				return imageFormat_t::BC2;
			}
		} else if ( ( aAnd == 255 || aOr == 0 ) ) {
			return imageFormat_t::RGB5;
		} else {
			return imageFormat_t::RGBA4;
		}
	}

	// there will probably be some drivers that don't
	// correctly handle the intensity/alpha/luminance/luminance+alpha
	// formats, so provide a fallback that only uses the rgb/rgba formats
	if ( !globalImages->image_useAllFormats.GetBool() ) {
		// pretend rgb is varying and inconsistant, which
		// prevents any of the more compact forms
		rgbDiffer = 1;
		rgbaDiffer = 1;
		rgbAnd = 0;
	}

	// cases without alpha
	if ( !needAlpha ) {
		if ( minimumDepth == TD_HIGH_QUALITY ) {
			return imageFormat_t::RGB8; // four bytes
		}
		if ( glConfig.textureCompressionAvailable ) {
			return imageFormat_t::BC1; // half byte
		}
		return imageFormat_t::RGB5; // two bytes
	}

	// cases with alpha
	if ( !rgbaDiffer ) {
		if ( minimumDepth != TD_HIGH_QUALITY
			&& glConfig.textureCompressionAvailable ) {
			return imageFormat_t::BC2; // one byte
		}
		return imageFormat_t::I8; // single byte for all channels
	}

#if 0
	// we don't support alpha textures any more, because there
	// is a discrepancy in the definition of TEX_ENV_COMBINE that
	// causes them to be treated as 0 0 0 A, instead of 1 1 1 A as
	// normal texture modulation treats them
	if ( rgbAnd == 255 ) {
		return imageFormat_t::A8;		// single byte, only alpha
	}
#endif

	if ( minimumDepth == TD_HIGH_QUALITY ) {
		return imageFormat_t::RGBA8; // four bytes
	}
	if ( glConfig.textureCompressionAvailable ) {
		return imageFormat_t::BC2; // one byte
	}
	if ( !rgbDiffer ) {
		return imageFormat_t::LA8; // two bytes, max quality
	}
	return imageFormat_t::RGBA4; // two bytes
}

/*
==================
CreateBackendImage

The levels go to the backend, the idImage only describes them
==================
*/
void idImage::CreateBackendImage(
	const imageLevel_t *levels, int numLevels, bool precompressed ) {
	imageDesc_t desc;

	desc.name = imgName.c_str();
	desc.type = type;
	desc.format = format;
	desc.precompressed = precompressed;
	desc.width = uploadWidth;
	desc.height = uploadHeight;
	desc.depth = ( type == TT_3D ) ? uploadDepth : 1;
	desc.numLevels = numLevels;
	desc.filter = filter;
	desc.repeat = repeat;

	backendImage = backend->AllocImage( desc, levels );
}

/*
================
idImage::Downsize
helper function that takes the current width/height and might make them smaller
================
*/
void idImage::GetDownsize( int &scaled_width, int &scaled_height ) const {
	int size = 0;

	// perform optional picmip operation to save texture memory
	if ( depth == TD_SPECULAR
		&& globalImages->image_downSizeSpecular.GetInteger() ) {
		size = globalImages->image_downSizeSpecularLimit.GetInteger();
		if ( size == 0 ) {
			size = 64;
		}
	} else if ( depth == TD_BUMP
		&& globalImages->image_downSizeBump.GetInteger() ) {
		size = globalImages->image_downSizeBumpLimit.GetInteger();
		if ( size == 0 ) {
			size = 64;
		}
	} else if ( ( allowDownSize || globalImages->image_forceDownSize.GetBool() )
		&& globalImages->image_downSize.GetInteger() ) {
		size = globalImages->image_downSizeLimit.GetInteger();
		if ( size == 0 ) {
			size = 256;
		}
	}

	if ( size > 0 ) {
		while ( scaled_width > size || scaled_height > size ) {
			if ( scaled_width > 1 ) {
				scaled_width >>= 1;
			}
			if ( scaled_height > 1 ) {
				scaled_height >>= 1;
			}
		}
	}

	// clamp to minimum size
	if ( scaled_width < 1 ) {
		scaled_width = 1;
	}
	if ( scaled_height < 1 ) {
		scaled_height = 1;
	}

	// clamp size to the hardware specific upper limit
	// scale both axis down equally so we don't have to
	// deal with a half mip resampling
	// This causes a 512*256 texture to sample down to
	// 256*128 on a voodoo3, even though it could be 256*256
	while ( scaled_width > glConfig.maxTextureSize
		|| scaled_height > glConfig.maxTextureSize ) {
		scaled_width >>= 1;
		scaled_height >>= 1;
	}
}

/*
================
GenerateImage

The alpha channel bytes should be 255 if you don't
want the channel.

We need a material characteristic to ask for specific texture modes.

Designed limitations of flexibility:

No support for texture borders.

No support for texture border color.

No support for texture environment colors or blend or decal
texture environments, because the automatic optimization to single
or dual component textures makes those modes potentially undefined.

No non-power-of-two images.

No palettized textures.

There is no way to specify separate wrap/clamp values for S and T

There is no way to specify explicit mip map levels

================
*/
void idImage::GenerateImage( const byte *pic, int width, int height,
	textureFilter_t filterParm, bool allowDownSizeParm,
	textureRepeat_t repeatParm, textureDepth_t depthParm ) {
	bool  preserveBorder;
	byte *scaledBuffer;
	int   scaled_width, scaled_height;
	byte *shrunk;

	PurgeImage();

	filter = filterParm;
	allowDownSize = allowDownSizeParm;
	repeat = repeatParm;
	depth = depthParm;

	// if we don't have a rendering context, just return after we
	// have filled in the parms.  We must have the values set, or
	// an image match from a shader before the backend starts would miss
	// the generated texture
	if ( !glConfig.isInitialized ) {
		return;
	}

	// don't let mip mapping smear the texture into the clamped border
	if ( repeat == TR_CLAMP_TO_ZERO ) {
		preserveBorder = true;
	} else {
		preserveBorder = false;
	}

	// make sure it is a power of 2
	scaled_width = MakePowerOfTwo( width );
	scaled_height = MakePowerOfTwo( height );

	if ( scaled_width != width || scaled_height != height ) {
		common->Error( "R_CreateImage: not a power of 2 image" );
	}

	// Optionally modify our width/height based on options/hardware
	GetDownsize( scaled_width, scaled_height );

	scaledBuffer = NULL;

	// select proper format before we resample
	format = SelectFormat( &pic, 1, width, height, depth, &isMonochrome );

	// copy or resample data as appropriate for first MIP level
	if ( ( scaled_width == width ) && ( scaled_height == height ) ) {
		// we must copy even if unchanged, because the border zeroing
		// would otherwise modify const data
		scaledBuffer = (byte *)R_StaticAlloc(
			sizeof( unsigned ) * scaled_width * scaled_height );
		memcpy( scaledBuffer, pic, width * height * 4 );
	} else {
		// resample down as needed (FIXME: this doesn't seem like it resamples
		// anymore!) scaledBuffer = R_ResampleTexture( pic, width, height, width
		// >>= 1, height >>= 1 );
		scaledBuffer = R_MipMap( pic, width, height, preserveBorder );
		width >>= 1;
		height >>= 1;
		if ( width < 1 ) {
			width = 1;
		}
		if ( height < 1 ) {
			height = 1;
		}

		while ( width > scaled_width || height > scaled_height ) {
			shrunk = R_MipMap( scaledBuffer, width, height, preserveBorder );
			R_StaticFree( scaledBuffer );
			scaledBuffer = shrunk;

			width >>= 1;
			height >>= 1;
			if ( width < 1 ) {
				width = 1;
			}
			if ( height < 1 ) {
				height = 1;
			}
		}

		// one might have shrunk down below the target size
		scaled_width = width;
		scaled_height = height;
	}

	uploadHeight = scaled_height;
	uploadWidth = scaled_width;
	type = TT_2D;

	// zero the border if desired, allowing clamped projection textures
	// even after picmip resampling or careless artists.
	if ( repeat == TR_CLAMP_TO_ZERO ) {
		byte rgba[4];

		rgba[0] = rgba[1] = rgba[2] = 0;
		rgba[3] = 255;
		R_SetBorderTexels( (byte *)scaledBuffer, width, height, rgba );
	}
	if ( repeat == TR_CLAMP_TO_ZERO_ALPHA ) {
		byte rgba[4];

		rgba[0] = rgba[1] = rgba[2] = 255;
		rgba[3] = 0;
		R_SetBorderTexels( (byte *)scaledBuffer, width, height, rgba );
	}

	if ( generatorFunction == NULL
		&& ( ( depth == TD_BUMP
				 && globalImages->image_writeNormalTGA.GetBool() )
			|| ( depth != TD_BUMP
				&& globalImages->image_writeTGA.GetBool() ) ) ) {
		// Optionally write out the texture to a .tga
		char filename[MAX_IMAGE_NAME];
		ImageProgramStringToCompressedFileName( imgName, filename );
		char *ext = strrchr( filename, '.' );
		if ( ext ) {
			strcpy( ext, ".tga" );
			// swap the red/alpha for the write
			/*
			if ( depth == TD_BUMP ) {
			    for ( int i = 0; i < scaled_width * scaled_height * 4; i +=
			        4 ) {
			        scaledBuffer[ i ] = scaledBuffer[ i + 3 ];
			        scaledBuffer[ i + 3 ] = 0;
			    }
			}
			*/
			R_WriteTGA(
				filename, scaledBuffer, scaled_width, scaled_height, false );

			// put it back
			/*
			if ( depth == TD_BUMP ) {
			    for ( int i = 0; i < scaled_width * scaled_height * 4; i +=
			        4 ) {
			        scaledBuffer[ i + 3 ] = scaledBuffer[ i ];
			        scaledBuffer[ i ] = 0;
			    }
			}
			*/
		}
	}

	// swap the red and alpha for rxgb support
	// do this even on tga normal maps so we only have to use
	// one fragment program
	// if the image is precompressed, then it is loaded above and the swap
	// never happens here
	if ( depth == TD_BUMP ) {
		for ( int i = 0; i < scaled_width * scaled_height * 4; i += 4 ) {
			scaledBuffer[i + 3] = scaledBuffer[i];
			scaledBuffer[i] = 0;
		}
	}

	idList<imageLevel_t> levels;
	levels.Append( { scaledBuffer, scaled_width * scaled_height * 4 } );

	// create the mip map levels, which we do in all cases, even if we don't
	// think they are needed
	int miplevel;

	miplevel = 0;
	while ( scaled_width > 1 || scaled_height > 1 ) {
		// preserve the border after mip map unless repeating
		scaledBuffer = R_MipMap(
			scaledBuffer, scaled_width, scaled_height, preserveBorder );

		scaled_width >>= 1;
		scaled_height >>= 1;
		if ( scaled_width < 1 ) {
			scaled_width = 1;
		}
		if ( scaled_height < 1 ) {
			scaled_height = 1;
		}
		miplevel++;

		// this is a visualization tool that shades each mip map
		// level with a different color so you can see the
		// rasterizer's texture level selection algorithm
		// Changing the color doesn't help with lumminance/alpha/intensity
		// formats...
		if ( depth == TD_DIFFUSE
			&& globalImages->image_colorMipLevels.GetBool() ) {
			R_BlendOverTexture( (byte *)scaledBuffer,
				scaled_width * scaled_height, mipBlendColors[miplevel] );
		}

		levels.Append( { scaledBuffer, scaled_width * scaled_height * 4 } );
	}

	CreateBackendImage( levels.Ptr(), levels.Num(), false );

	for ( int i = 0; i < levels.Num(); i++ ) {
		R_StaticFree( (void *)levels[i].data );
	}
}

/*
==================
Generate3DImage
==================
*/
void idImage::Generate3DImage( const byte *pic, int width, int height,
	int picDepth, textureFilter_t filterParm, bool allowDownSizeParm,
	textureRepeat_t repeatParm, textureDepth_t minDepthParm ) {
	int scaled_width, scaled_height, scaled_depth;

	PurgeImage();

	filter = filterParm;
	allowDownSize = allowDownSizeParm;
	repeat = repeatParm;
	depth = minDepthParm;

	// if we don't have a rendering context, just return after we
	// have filled in the parms.  We must have the values set, or
	// an image match from a shader before the backend starts would miss
	// the generated texture
	if ( !glConfig.isInitialized ) {
		return;
	}

	// make sure it is a power of 2
	scaled_width = MakePowerOfTwo( width );
	scaled_height = MakePowerOfTwo( height );
	scaled_depth = MakePowerOfTwo( picDepth );
	if ( scaled_width != width || scaled_height != height
		|| scaled_depth != picDepth ) {
		common->Error( "R_Create3DImage: not a power of 2 image" );
	}

	// FIXME: allow picmip here

	// select proper format before we resample
	// this function doesn't need to know it is 3D, so just make it very "tall"
	format = SelectFormat(
		&pic, 1, width, height * picDepth, minDepthParm, &isMonochrome );

	uploadHeight = scaled_height;
	uploadWidth = scaled_width;
	uploadDepth = scaled_depth;

	type = TT_3D;

	idList<imageLevel_t> levels;
	levels.Append( { pic, scaled_width * scaled_height * scaled_depth * 4 } );

	// create the mip map levels
	while ( scaled_width > 1 || scaled_height > 1 || scaled_depth > 1 ) {
		// preserve the border after mip map unless repeating
		const byte *shrunk =
			R_MipMap3D( levels[levels.Num() - 1].data, scaled_width,
				scaled_height, scaled_depth, (bool)( repeat != TR_REPEAT ) );

		scaled_width = Max( scaled_width >> 1, 1 );
		scaled_height = Max( scaled_height >> 1, 1 );
		scaled_depth = Max( scaled_depth >> 1, 1 );

		levels.Append(
			{ shrunk, scaled_width * scaled_height * scaled_depth * 4 } );
	}

	CreateBackendImage( levels.Ptr(), levels.Num(), false );

	// the first one is the caller's
	for ( int i = 1; i < levels.Num(); i++ ) {
		R_StaticFree( (void *)levels[i].data );
	}
}

/*
====================
GenerateCubeImage

Non-square cube sides are not allowed
====================
*/
void idImage::GenerateCubeImage( const byte *pic[6], int size,
	textureFilter_t filterParm, bool allowDownSizeParm,
	textureDepth_t depthParm ) {
	PurgeImage();

	filter = filterParm;
	allowDownSize = allowDownSizeParm;
	depth = depthParm;

	type = TT_CUBIC;

	// if we don't have a rendering context, just return after we
	// have filled in the parms.  We must have the values set, or
	// an image match from a shader before the backend starts would miss
	// the generated texture
	if ( !glConfig.isInitialized ) {
		return;
	}

	// select proper format before we resample
	format = SelectFormat( pic, 6, size, size, depth, &isMonochrome );

	// don't bother with downsample for now
	uploadHeight = size;
	uploadWidth = size;

	// one side after the other, each with all its mip map levels
	const int            numLevels = NumLevelsForImageSize( size, size );
	idList<imageLevel_t> levels;

	for ( int side = 0; side < 6; side++ ) {
		levels.Append( { pic[side], size * size * 4 } );

		for ( int width = size; width > 1; width >>= 1 ) {
			const byte *shrunk =
				R_MipMap( levels[levels.Num() - 1].data, width, width, false );

			levels.Append( { shrunk, ( width / 2 ) * ( width / 2 ) * 4 } );
		}
	}

	CreateBackendImage( levels.Ptr(), numLevels, false );

	// the first one of each side is the caller's
	for ( int i = 0; i < levels.Num(); i++ ) {
		if ( i % numLevels != 0 ) {
			R_StaticFree( (void *)levels[i].data );
		}
	}
}

/*
================
ImageProgramStringToFileCompressedFileName
================
*/
void idImage::ImageProgramStringToCompressedFileName(
	const char *imageProg, char *fileName ) const {
	const char *s;
	char       *f;

	strcpy( fileName, "dds/" );
	f = fileName + strlen( fileName );

	int depth = 0;

	// convert all illegal characters to underscores
	// this could conceivably produce a duplicated mapping, but we aren't going
	// to worry about it
	for ( s = imageProg; *s; s++ ) {
		if ( *s == '/' || *s == '\\' || *s == '(' ) {
			if ( depth < 4 ) {
				*f = '/';
				depth++;
			} else {
				*f = ' ';
			}
			f++;
		} else if ( *s == '<' || *s == '>' || *s == ':' || *s == '|'
			|| *s == '"' || *s == '.' ) {
			*f = '_';
			f++;
		} else if ( *s == ' ' && *( f - 1 ) == '/' ) {
			// ignore a space right after a slash
		} else if ( *s == ')' || *s == ',' ) { // always ignore these
		} else {
			*f = *s;
			f++;
		}
	}
	*f++ = 0;
	strcat( fileName, ".dds" );
}

/*
==================
NumLevelsForImageSize
==================
*/
int idImage::NumLevelsForImageSize( int width, int height ) const {
	int numLevels = 1;

	while ( width > 1 || height > 1 ) {
		numLevels++;
		width >>= 1;
		height >>= 1;
	}

	return numLevels;
}

/*
================
WritePrecompressedImage

When we are happy with our source data, we can write out precompressed
versions of everything to speed future load times.
================
*/
void idImage::WritePrecompressedImage() {
	// Always write the precompressed image if we're making a build
	if ( !com_makingBuild.GetBool() ) {
		if ( !globalImages->image_writePrecompressedTextures.GetBool()
			|| !globalImages->image_usePrecompressedTextures.GetBool() ) {
			return;
		}
	}

	if ( !glConfig.isInitialized ) {
		return;
	}

	char filename[MAX_IMAGE_NAME];
	ImageProgramStringToCompressedFileName( imgName, filename );

	int numLevels = NumLevelsForImageSize( uploadWidth, uploadHeight );
	if ( numLevels > MAX_TEXTURE_LEVELS ) {
		common->Warning( "R_WritePrecompressedImage: level > "
						 "MAX_TEXTURE_LEVELS for image %s",
			filename );
		return;
	}

	// We have to use BGR(A) because DDS is a windows based format
	const bool compressed = R_ImageFormatIsCompressed( format );
	int        bitSize = 0;
	switch ( format ) {
		case imageFormat_t::RGB8:
		case imageFormat_t::I8: bitSize = 24; break;
		case imageFormat_t::RGBA8:
		case imageFormat_t::LA8: bitSize = 32; break;
		case imageFormat_t::A8: bitSize = 8; break;
		default:
			if ( !compressed ) {
				common->Warning(
					"Unknown or unsupported format for %s", filename );
				return;
			}
	}

	if ( globalImages->image_useOffLineCompression.GetBool() && compressed ) {
		idStr outFile =
			fileSystem->RelativePathToOSPath( filename, "fs_basepath" );
		idStr inFile = outFile;
		inFile.StripFileExtension();
		inFile.SetFileExtension( "tga" );
		idStr options;
		if ( depth == TD_BUMP ) {
			options = "RXGB +red 0.0 +green 0.5 +blue 0.5";
		} else {
			switch ( format ) {
				case imageFormat_t::BC1: options = "DXT1"; break;
				case imageFormat_t::BC1A:
					options = "DXT1 -alpha_threshold";
					break;
				case imageFormat_t::BC2: options = "DXT3"; break;
				case imageFormat_t::BC3: options = "DXT5"; break;
				default: break;
			}
		}
		globalImages->AddDDSCommand(
			va( "z:/d3xp/compressonator/thecompressonator -convert \"%s\" "
				"\"%s\" %s -mipmaps\n",
				inFile.c_str(), outFile.c_str(), options.c_str() ) );
		return;
	}

	ddsFileHeader_t header;
	memset( &header, 0, sizeof( header ) );
	header.dwSize = sizeof( header );
	header.dwFlags = DDSF_CAPS | DDSF_PIXELFORMAT | DDSF_WIDTH | DDSF_HEIGHT;
	header.dwHeight = uploadHeight;
	header.dwWidth = uploadWidth;

	// hack in our monochrome flag for the NV20 optimization
	if ( isMonochrome ) {
		header.dwFlags |= DDSF_ID_MONOCHROME;
	}

	if ( compressed ) {
		// size (in bytes) of the compressed base image
		header.dwFlags |= DDSF_LINEARSIZE;
		header.dwPitchOrLinearSize =
			R_CompressedLevelBytes( format, uploadWidth, uploadHeight );
	} else {
		// 4 Byte aligned line width (from nv_dds)
		header.dwFlags |= DDSF_PITCH;
		header.dwPitchOrLinearSize =
			( ( uploadWidth * bitSize + 31 ) & -32 ) >> 3;
	}

	header.dwCaps1 = DDSF_TEXTURE;

	if ( numLevels > 1 ) {
		header.dwMipMapCount = numLevels;
		header.dwFlags |= DDSF_MIPMAPCOUNT;
		header.dwCaps1 |= DDSF_MIPMAP | DDSF_COMPLEX;
	}

	header.ddspf.dwSize = sizeof( header.ddspf );
	if ( compressed ) {
		header.ddspf.dwFlags = DDSF_FOURCC;
		switch ( format ) {
			case imageFormat_t::BC1A:
				header.ddspf.dwFlags |= DDSF_ALPHAPIXELS;
				// Fall through
			case imageFormat_t::BC1:
				header.ddspf.dwFourCC = DDS_MAKEFOURCC( 'D', 'X', 'T', '1' );
				break;
			case imageFormat_t::BC2:
				header.ddspf.dwFourCC = DDS_MAKEFOURCC( 'D', 'X', 'T', '3' );
				break;
			default:
				header.ddspf.dwFourCC = DDS_MAKEFOURCC( 'D', 'X', 'T', '5' );
				break;
		}
	} else {
		header.ddspf.dwRGBBitCount = bitSize;
		if ( bitSize == 8 ) {
			header.ddspf.dwFlags = DDSF_ALPHAPIXELS;
			header.ddspf.dwABitMask = 0xFF000000;
		} else {
			header.ddspf.dwFlags = DDSF_RGB;
			header.ddspf.dwRBitMask = 0x00FF0000;
			header.ddspf.dwGBitMask = 0x0000FF00;
			header.ddspf.dwBBitMask = 0x000000FF;
		}
		if ( bitSize == 32 ) {
			header.ddspf.dwFlags |= DDSF_ALPHAPIXELS;
			header.ddspf.dwABitMask = 0xFF000000;
		}
	}

	idFile *f = fileSystem->OpenFileWrite( filename );
	if ( f == NULL ) {
		common->Warning(
			"Could not open %s trying to write precompressed image", filename );
		return;
	}
	common->Printf( "Writing precompressed image: %s\n", filename );

	f->Write( "DDS ", 4 );
	f->Write( &header, sizeof( header ) );

	int uw = uploadWidth;
	int uh = uploadHeight;

	for ( int level = 0; level < numLevels; level++ ) {
		const int texels = uw * uh;
		int       size =
            compressed ? R_CompressedLevelBytes( format, uw, uh ) : texels * 4;
		byte *data = (byte *)R_StaticAlloc( size );

		if ( !backend->ReadImage( backendImage, level, data ) ) {
			common->Warning( "Can't read back %s", filename );
			R_StaticFree( data );
			break;
		}

		// pack RGBA in place
		if ( !compressed ) {
			size = texels * ( bitSize / 8 );

			for ( int i = 0; i < texels; i++ ) {
				const byte rgba[4] = {
					data[i * 4 + 0],
					data[i * 4 + 1],
					data[i * 4 + 2],
					data[i * 4 + 3],
				};

				if ( bitSize == 8 ) {
					data[i] = rgba[3];
					continue;
				}

				byte *out = data + i * ( bitSize / 8 );
				out[0] = rgba[2];
				out[1] = rgba[1];
				out[2] = rgba[0];
				if ( bitSize == 32 ) {
					out[3] = rgba[3];
				}
			}
		}

		f->Write( data, size );
		R_StaticFree( data );

		uw = Max( uw / 2, 1 );
		uh = Max( uh / 2, 1 );
	}

	fileSystem->CloseFile( f );
}

/*
================
ShouldImageBePartialCached

Returns true if there is a precompressed image, and it is large enough
to be worth caching
================
*/
bool idImage::ShouldImageBePartialCached() {
	if ( !glConfig.textureCompressionAvailable ) {
		return false;
	}

	if ( !globalImages->image_useCache.GetBool() ) {
		return false;
	}

	// the allowDownSize flag does double-duty as don't-partial-load
	if ( !allowDownSize ) {
		return false;
	}

	if ( globalImages->image_cacheMinK.GetInteger() <= 0 ) {
		return false;
	}

	// if we are doing a copyFiles, make sure the original images are referenced
	if ( fileSystem->PerformingCopyFiles() ) {
		return false;
	}

	char filename[MAX_IMAGE_NAME];
	ImageProgramStringToCompressedFileName( imgName, filename );

	// get the file timestamp
	fileSystem->ReadFile( filename, NULL, &timestamp );

	if ( timestamp == FILE_NOT_FOUND_TIMESTAMP ) {
		return false;
	}

	// open it and get the file size
	idFile *f;

	f = fileSystem->OpenFileRead( filename );
	if ( !f ) {
		return false;
	}

	int len = f->Length();
	fileSystem->CloseFile( f );

	if ( len <= globalImages->image_cacheMinK.GetInteger() * 1024 ) {
		return false;
	}

	// we do want to do a partial load
	return true;
}

/*
================
CheckPrecompressedImage

If fullLoad is false, only the small mip levels of the image will be loaded
================
*/
bool idImage::CheckPrecompressedImage( bool fullLoad ) {
	if ( !glConfig.isInitialized || !glConfig.textureCompressionAvailable ) {
		return false;
	}

// ( _D3XP had disabled ) - Allow grabbing of DDS's from original Doom pak files
#if 1
	// if we are doing a copyFiles, make sure the original images are referenced
	if ( fileSystem->PerformingCopyFiles() ) {
		return false;
	}
#endif

	if ( depth == TD_BUMP
		&& !globalImages->image_useNormalCompression.GetInteger() ) {
		return false;
	}

	// god i love last minute hacks :-)
	if ( com_machineSpec.GetInteger() >= 1 && com_videoRam.GetInteger() >= 128
		&& imgName.Icmpn( "lights/", 7 ) == 0 ) {
		return false;
	}

	char filename[MAX_IMAGE_NAME];
	ImageProgramStringToCompressedFileName( imgName, filename );

	// get the file timestamp
	ID_TIME_T precompTimestamp;
	fileSystem->ReadFile( filename, NULL, &precompTimestamp );

	if ( precompTimestamp == FILE_NOT_FOUND_TIMESTAMP ) {
		return false;
	}

	if ( !generatorFunction && timestamp != FILE_NOT_FOUND_TIMESTAMP ) {
		if ( precompTimestamp < timestamp ) {
			// The image has changed after being precompressed
			return false;
		}
	}

	timestamp = precompTimestamp;

	// open it and just read the header
	idFile *f;

	f = fileSystem->OpenFileRead( filename );
	if ( !f ) {
		return false;
	}

	int len = f->Length();
	if ( len < sizeof( ddsFileHeader_t ) ) {
		fileSystem->CloseFile( f );
		return false;
	}

// DG: no idea what this was exactly meant to achieve, but it's definitely a bad
// idea:
#if 0
	//     we might try to load the lower mipmap levels of the image, but we'd still have
	//     to load the whole .dds file first.
	//     What's even weirder: idImage::ShouldImageBePartiallyCached() returns false
	//     if the file size is LESS THAN image_cacheMinK * 1024...
	if ( !fullLoad && len > globalImages->image_cacheMinK.GetInteger() * 1024 ) {
		len = globalImages->image_cacheMinK.GetInteger() * 1024;
	}
#endif

	byte *data = (byte *)R_StaticAlloc( len );

	f->Read( data, len );

	fileSystem->CloseFile( f );

	unsigned int     magic = LittleLong( *(unsigned int *)data );
	ddsFileHeader_t *_header = (ddsFileHeader_t *)( data + 4 );
	int              ddspf_dwFlags = LittleLong( _header->ddspf.dwFlags );

	if ( magic != DDS_MAKEFOURCC( 'D', 'D', 'S', ' ' ) ) {
		common->Printf( "CheckPrecompressedImage( %s ): magic != 'DDS '\n",
			imgName.c_str() );
		R_StaticFree( data );
		return false;
	}

	// we don't support color index textures, so we must load the full image
	// should we just expand the 256 color image to 32 bit for upload?
	if ( ddspf_dwFlags & DDSF_ID_INDEXCOLOR ) {
		R_StaticFree( data );
		return false;
	}

	// upload all the levels
	const bool uploaded = UploadPrecompressedImage( data, len );

	R_StaticFree( data );

	return uploaded;
}

/*
===================
R_ExpandTexels

Returns RGBA from the BGRA, BGR or alpha of a DDS file
===================
*/
static byte *R_ExpandTexels( const byte *in, int count, int texelBytes ) {
	byte *expanded = (byte *)R_StaticAlloc( count * 4 );

	for ( byte *out = expanded; out < expanded + count * 4;
		out += 4, in += texelBytes ) {
		if ( texelBytes == 1 ) {
			out[0] = out[1] = out[2] = 0;
			out[3] = in[0];
			continue;
		}

		out[0] = in[2];
		out[1] = in[1];
		out[2] = in[0];
		out[3] = ( texelBytes == 4 ) ? in[3] : 255;
	}

	return expanded;
}

/*
===================
UploadPrecompressedImage

This can be called by the front end during nromal loading,
or by the backend after a background read of the file
has completed

Returns false if the file is of no use
===================
*/
bool idImage::UploadPrecompressedImage( byte *data, int len ) {
	ddsFileHeader_t *header = (ddsFileHeader_t *)( data + 4 );

	// ( not byte swapping dwReserved1 dwReserved2 )
	header->dwSize = LittleLong( header->dwSize );
	header->dwFlags = LittleLong( header->dwFlags );
	header->dwHeight = LittleLong( header->dwHeight );
	header->dwWidth = LittleLong( header->dwWidth );
	header->dwPitchOrLinearSize = LittleLong( header->dwPitchOrLinearSize );
	header->dwDepth = LittleLong( header->dwDepth );
	header->dwMipMapCount = LittleLong( header->dwMipMapCount );
	header->dwCaps1 = LittleLong( header->dwCaps1 );
	header->dwCaps2 = LittleLong( header->dwCaps2 );

	header->ddspf.dwSize = LittleLong( header->ddspf.dwSize );
	header->ddspf.dwFlags = LittleLong( header->ddspf.dwFlags );
	header->ddspf.dwFourCC = LittleLong( header->ddspf.dwFourCC );
	header->ddspf.dwRGBBitCount = LittleLong( header->ddspf.dwRGBBitCount );
	header->ddspf.dwRBitMask = LittleLong( header->ddspf.dwRBitMask );
	header->ddspf.dwGBitMask = LittleLong( header->ddspf.dwGBitMask );
	header->ddspf.dwBBitMask = LittleLong( header->ddspf.dwBBitMask );
	header->ddspf.dwABitMask = LittleLong( header->ddspf.dwABitMask );

	const int flags = header->ddspf.dwFlags;
	const int texelBytes = header->ddspf.dwRGBBitCount / 8;

	if ( flags & DDSF_FOURCC ) {
		switch ( header->ddspf.dwFourCC ) {
			case DDS_MAKEFOURCC( 'D', 'X', 'T', '1' ):
				format = ( flags & DDSF_ALPHAPIXELS ) ? imageFormat_t::BC1A
													  : imageFormat_t::BC1;
				break;
			case DDS_MAKEFOURCC( 'D', 'X', 'T', '3' ):
				format = imageFormat_t::BC2;
				break;
			case DDS_MAKEFOURCC( 'D', 'X', 'T', '5' ):
			case DDS_MAKEFOURCC( 'R', 'X', 'G', 'B' ):
				format = imageFormat_t::BC3;
				break;
			default:
				common->Warning(
					"Invalid compressed format in %s", imgName.c_str() );
				return false;
		}
	} else if ( ( flags & DDSF_RGBA ) && texelBytes == 4 ) {
		format = imageFormat_t::RGBA8;
	} else if ( ( flags & DDSF_RGB ) && texelBytes == 3 ) {
		format = imageFormat_t::RGB8;
	} else if ( texelBytes == 1 ) {
		format = imageFormat_t::A8;
	} else {
		common->Warning( "Invalid uncompressed format in %s", imgName.c_str() );
		return false;
	}

	precompressedFile = true;

	// we need the monochrome flag for the NV20 optimized path
	if ( header->dwFlags & DDSF_ID_MONOCHROME ) {
		isMonochrome = true;
	}

	// FIXME: we may want to support pre-compressed cube maps in the future
	type = TT_2D;

	int numMipmaps = 1;
	if ( header->dwFlags & DDSF_MIPMAPCOUNT ) {
		numMipmaps = header->dwMipMapCount;
	}

	int uw = header->dwWidth;
	int uh = header->dwHeight;

	if ( uw < 1 || uh < 1 ) {
		common->Warning( "%s has no size", imgName.c_str() );
		return false;
	}

	uploadWidth = uw;
	uploadHeight = uh;
	GetDownsize( uploadWidth, uploadHeight );

	const bool           compressed = R_ImageFormatIsCompressed( format );
	const byte          *imagedata = data + sizeof( ddsFileHeader_t ) + 4;
	idList<imageLevel_t> levels;

	for ( int i = 0; i < numMipmaps; i++ ) {
		const int size = compressed ? R_CompressedLevelBytes( format, uw, uh )
									: uw * uh * texelBytes;

		if ( imagedata + size > data + len ) {
			common->Warning( "%s is cut short", imgName.c_str() );
			break;
		}

		// We may skip some mip maps if we are downsizing
		if ( uw <= uploadWidth && uh <= uploadHeight ) {
			if ( compressed ) {
				levels.Append( { imagedata, size } );
			} else {
				levels.Append(
					{ R_ExpandTexels( imagedata, uw * uh, texelBytes ),
						uw * uh * 4 } );
			}
		}

		// some files have more, that no texture has a place for
		if ( uw == 1 && uh == 1 ) {
			break;
		}

		imagedata += size;
		uw = Max( uw / 2, 1 );
		uh = Max( uh / 2, 1 );
	}

	if ( !levels.Num() ) {
		common->Warning( "No level of %s is small enough", imgName.c_str() );
		return false;
	}

	CreateBackendImage( levels.Ptr(), levels.Num(), compressed );

	if ( !compressed ) {
		for ( int i = 0; i < levels.Num(); i++ ) {
			R_StaticFree( (void *)levels[i].data );
		}
	}

	return true;
}

/*
===============
ActuallyLoadImage

Absolutely every image goes through this path
On exit, the idImage will have a backend image that can be drawn
===============
*/
void idImage::ActuallyLoadImage(
	bool checkForPrecompressed, bool fromBackEnd ) {
	int   width, height;
	byte *pic;

	// this is the ONLY place generatorFunction will ever be called
	if ( generatorFunction ) {
		generatorFunction( this );
		return;
	}

	// if we are a partial image, we are only going to load from a compressed
	// file
	if ( isPartialImage ) {
		if ( CheckPrecompressedImage( false ) ) {
			return;
		}
		// this is an error -- the partial image failed to load
		MakeDefault();
		return;
	}

	//
	// load the image from disk
	//
	if ( cubeFiles != CF_2D ) {
		byte *pics[6];

		// we don't check for pre-compressed cube images currently
		R_LoadCubeImages( imgName, cubeFiles, pics, &width, &timestamp );

		if ( pics[0] == NULL ) {
			common->Warning( "Couldn't load cube image: %s", imgName.c_str() );
			MakeDefault();
			return;
		}

		GenerateCubeImage(
			(const byte **)pics, width, filter, allowDownSize, depth );
		precompressedFile = false;

		for ( int i = 0; i < 6; i++ ) {
			if ( pics[i] ) {
				R_StaticFree( pics[i] );
			}
		}
	} else {
		// see if we have a pre-generated image file that is
		// already image processed and compressed
		if ( checkForPrecompressed
			&& globalImages->image_usePrecompressedTextures.GetBool() ) {
			if ( CheckPrecompressedImage( true ) ) {
				// we got the precompressed image
				return;
			}
			// fall through to load the normal image
		}

		R_LoadImageProgram(
			imgName, &pic, &width, &height, &timestamp, &depth );

		if ( pic == NULL ) {
			common->Warning( "Couldn't load image: %s", imgName.c_str() );
			MakeDefault();
			return;
		}
		/*
		// swap the red and alpha for rxgb support
		// do this even on tga normal maps so we only have to use
		// one fragment program
		// if the image is precompressed ( either in palletized mode or true
		    rxgb mode )
		// then it is loaded above and the swap never happens here
		if ( depth == TD_BUMP &&
		    globalImages->image_useNormalCompression.GetInteger() != 1 ) {
		    for ( int i = 0; i < width * height * 4; i += 4 ) {
		        pic[ i + 3 ] = pic[ i ];
		        pic[ i ] = 0;
		    }
		}
*/
		// build a hash for checking duplicate image files
		// NOTE: takes about 10% of image load times (SD)
		// may not be strictly necessary, but some code uses it, so let's leave
		// it in
		imageHash = MD4_BlockChecksum( pic, width * height * 4 );

		GenerateImage(
			pic, width, height, filter, allowDownSize, repeat, depth );
		precompressedFile = false;

		R_StaticFree( pic );

		// write out the precompressed version of this file if needed
		WritePrecompressedImage();
	}
}

//============================================================================

/*
===============
PurgeImage
===============
*/
void idImage::PurgeImage() {
	if ( backendImage ) {
		// this should be the ONLY place it is ever called!
		backend->FreeImage( backendImage );
		backendImage = NULL;
	}
}

/*
==============
PrepareForDraw

Returns the image to draw with, which is another one while this one loads
==============
*/
idImage *idImage::PrepareForDraw() {
	// if this is an image that we are caching, move it to the front of the LRU
	// chain
	if ( partialImage ) {
		if ( cacheUsageNext ) {
			// unlink from old position
			cacheUsageNext->cacheUsagePrev = cacheUsagePrev;
			cacheUsagePrev->cacheUsageNext = cacheUsageNext;
		}
		// link in at the head of the list
		cacheUsageNext = globalImages->cacheLRU.cacheUsageNext;
		cacheUsagePrev = &globalImages->cacheLRU;

		cacheUsageNext->cacheUsagePrev = this;
		cacheUsagePrev->cacheUsageNext = this;
	}

	// load the image if necessary (FIXME: not SMP safe!)
	if ( !backendImage ) {
		if ( partialImage ) {
			// start a background load of the full thing if it isn't already in
			// the queue
			if ( !backgroundLoadInProgress ) {
				StartBackgroundImageLoad();
			}

			// if we have a partial image, go ahead and use that
			return partialImage->PrepareForDraw();
		}

		// load the image on demand here, which isn't our normal game operating
		// mode check for precompressed, load is from back end
		ActuallyLoadImage( true, true );
	}

	// bump our statistic counters
	frameUsed = backEnd.frameCount;
	bindCount++;

	return this;
}

/*
=============
UploadScratch

if rows = cols * 6, assume it is a cube map animation
=============
*/
void idImage::UploadScratch( const byte *data, int cols, int rows ) {
	backend->UploadScratch( this, data, cols, rows );
}

void idImage::SetClassification( int tag ) {
	classification = tag;
}

/*
==================
StorageSize
==================
*/
int idImage::StorageSize() const {
	int baseSize;

	if ( !backendImage ) {
		return 0;
	}

	switch ( type ) {
		default:
		case TT_2D: baseSize = uploadWidth * uploadHeight; break;
		case TT_3D: baseSize = uploadWidth * uploadHeight * uploadDepth; break;
		case TT_CUBIC: baseSize = 6 * uploadWidth * uploadHeight; break;
	}

	baseSize *= imageFormats[(int)format].bits;

	baseSize /= 8;

	// account for mip mapping
	baseSize = baseSize * 4 / 3;

	return baseSize;
}

/*
==================
Print
==================
*/
void idImage::Print() const {
	if ( precompressedFile ) {
		common->Printf( "P" );
	} else if ( generatorFunction ) {
		common->Printf( "F" );
	} else {
		common->Printf( " " );
	}

	switch ( type ) {
		case TT_2D: common->Printf( " " ); break;
		case TT_3D: common->Printf( "3" ); break;
		case TT_CUBIC: common->Printf( "C" ); break;
		case TT_RECT: common->Printf( "R" ); break;
		default: common->Printf( "<BAD TYPE:%i>", type ); break;
	}

	common->Printf( "%4i %4i ", uploadWidth, uploadHeight );

	switch ( filter ) {
		case TF_DEFAULT: common->Printf( "dflt " ); break;
		case TF_LINEAR: common->Printf( "linr " ); break;
		case TF_NEAREST: common->Printf( "nrst " ); break;
		default: common->Printf( "<BAD FILTER:%i>", filter ); break;
	}

	common->Printf( "%s", imageFormats[(int)format].name );

	switch ( repeat ) {
		case TR_REPEAT: common->Printf( "rept " ); break;
		case TR_CLAMP_TO_ZERO: common->Printf( "zero " ); break;
		case TR_CLAMP_TO_ZERO_ALPHA: common->Printf( "azro " ); break;
		case TR_CLAMP: common->Printf( "clmp " ); break;
		default: common->Printf( "<BAD REPEAT:%i>", repeat ); break;
	}

	common->Printf( "%4ik ", StorageSize() / 1024 );

	common->Printf( " %s\n", imgName.c_str() );
}
