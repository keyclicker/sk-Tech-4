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

#include "../../idlib/precompiled.h"
#pragma hdrstop

#include "gl_local.h"

/*
==============================================================================

    Textures.

==============================================================================
*/

/*
================
GL_ImageFormat
================
*/
static GLenum GL_ImageFormat( imageFormat_t format ) {
	switch ( format ) {
		case imageFormat_t::RGB8: return GL_RGB8;
		case imageFormat_t::RGBA4: return GL_RGBA4;
		case imageFormat_t::RGB5: return GL_RGB5;
		case imageFormat_t::LA8: return GL_LUMINANCE8_ALPHA8;
		case imageFormat_t::I8: return GL_INTENSITY8;
		case imageFormat_t::A8: return GL_ALPHA8;
		case imageFormat_t::BC1: return GL_COMPRESSED_RGB_S3TC_DXT1_EXT;
		case imageFormat_t::BC1A: return GL_COMPRESSED_RGBA_S3TC_DXT1_EXT;
		case imageFormat_t::BC2: return GL_COMPRESSED_RGBA_S3TC_DXT3_EXT;
		case imageFormat_t::BC3: return GL_COMPRESSED_RGBA_S3TC_DXT5_EXT;
		default: return GL_RGBA8;
	}
}

/*
================
GL_BindTexture

Binds to the current unit, whatever target is enabled there
================
*/
static void GL_BindTexture( const idBackendImageGL *image ) {
	tmu_t &tmu = glState.tmu[glState.currenttmu];

	GLuint *current;
	if ( image->target == GL_TEXTURE_CUBE_MAP_EXT ) {
		current = &tmu.currentCubeMap;
	} else if ( image->target == GL_TEXTURE_3D ) {
		current = &tmu.current3DMap;
	} else {
		current = &tmu.current2DMap;
	}

	if ( *current != image->texnum ) {
		*current = image->texnum;
		qglBindTexture( image->target, image->texnum );
	}
}

/*
================
GL_EnableTextureType

Fragment programs ignore this
================
*/
static void GL_EnableTextureType( textureType_t type ) {
	tmu_t &tmu = glState.tmu[glState.currenttmu];

	if ( tmu.textureType == type
		|| glState.currenttmu >= glCaps.maxTextureUnits ) {
		return;
	}

	switch ( tmu.textureType ) {
		case TT_CUBIC: qglDisable( GL_TEXTURE_CUBE_MAP_EXT ); break;
		case TT_3D: qglDisable( GL_TEXTURE_3D ); break;
		case TT_2D: qglDisable( GL_TEXTURE_2D ); break;
		default: break;
	}

	switch ( type ) {
		case TT_CUBIC: qglEnable( GL_TEXTURE_CUBE_MAP_EXT ); break;
		case TT_3D: qglEnable( GL_TEXTURE_3D ); break;
		case TT_2D: qglEnable( GL_TEXTURE_2D ); break;
		default: break;
	}

	tmu.textureType = type;
}

/*
================
GL_BindImage
================
*/
void GL_BindImage( idImage *image ) {
	RB_LogComment( "GL_BindImage( %s )\n", image->imgName.c_str() );

	image = image->PrepareForDraw();

	const idBackendImageGL *imageGL =
		static_cast<idBackendImageGL *>( image->backendImage );

	GL_EnableTextureType( image->type );
	GL_BindTexture( imageGL );

	if ( com_purgeAll.GetBool() ) {
		const GLclampf priority = 1.0f;
		qglPrioritizeTextures( 1, &imageGL->texnum, &priority );
	}
}

/*
================
GL_BindNull
================
*/
void GL_BindNull() {
	RB_LogComment( "GL_BindNull()\n" );

	GL_EnableTextureType( TT_DISABLED );
}

/*
================
idRenderBackendGL::AllocImage
================
*/
idBackendImage *idRenderBackendGL::AllocImage(
	const imageDesc_t &desc, const imageLevel_t *levels ) {
	idBackendImageGL *image = new idBackendImageGL;

	qglGenTextures( 1, &image->texnum );
	image->format = desc.format;
	image->width = desc.width;
	image->height = desc.height;

	switch ( desc.type ) {
		case TT_CUBIC: image->target = GL_TEXTURE_CUBE_MAP_EXT; break;
		case TT_3D: image->target = GL_TEXTURE_3D; break;
		default: image->target = GL_TEXTURE_2D; break;
	}

	GL_BindTexture( image );

	const GLenum internalFormat = GL_ImageFormat( desc.format );
	const int    numSides = ( desc.type == TT_CUBIC ) ? 6 : 1;

	for ( int side = 0; side < numSides; side++ ) {
		const GLenum target = ( desc.type == TT_CUBIC )
			? GL_TEXTURE_CUBE_MAP_POSITIVE_X_EXT + side
			: image->target;

		for ( int mip = 0; mip < desc.numLevels; mip++, levels++ ) {
			const int width = Max( desc.width >> mip, 1 );
			const int height = Max( desc.height >> mip, 1 );
			const int depth = Max( desc.depth >> mip, 1 );

			if ( desc.precompressed ) {
				qglCompressedTexImage2DARB( target, mip, internalFormat, width,
					height, 0, levels->bytes, levels->data );
			} else if ( desc.type == TT_3D ) {
				qglTexImage3D( target, mip, internalFormat, width, height,
					depth, 0, GL_RGBA, GL_UNSIGNED_BYTE, levels->data );
			} else {
				qglTexImage2D( target, mip, internalFormat, width, height, 0,
					GL_RGBA, GL_UNSIGNED_BYTE, levels->data );
			}
		}
	}

	SetImageSampling( image, desc.filter, desc.repeat );

	// see if we messed anything up
	GL_CheckErrors();

	return image;
}

/*
================
idRenderBackendGL::FreeImage
================
*/
void idRenderBackendGL::FreeImage( idBackendImage *image ) {
	const idBackendImageGL *imageGL = static_cast<idBackendImageGL *>( image );

	qglDeleteTextures( 1, &imageGL->texnum );
	delete image;

	// clear all the current binding caches, so the next bind will do a real one
	for ( tmu_t &tmu : glState.tmu ) {
		tmu.current2DMap = 0;
		tmu.current3DMap = 0;
		tmu.currentCubeMap = 0;
	}
}

/*
================
idRenderBackendGL::SetImageSampling
================
*/
void idRenderBackendGL::SetImageSampling(
	idBackendImage *image, textureFilter_t filter, textureRepeat_t repeat ) {
	const idBackendImageGL *imageGL = static_cast<idBackendImageGL *>( image );
	const GLenum            target = imageGL->target;

	GL_BindTexture( imageGL );

	// set the minimize / maximize filtering
	static const GLenum minFilters[2][3] = {
		// by mipFilter_t
		{ GL_NEAREST, GL_NEAREST_MIPMAP_NEAREST, GL_NEAREST_MIPMAP_LINEAR },
		{ GL_LINEAR, GL_LINEAR_MIPMAP_NEAREST, GL_LINEAR_MIPMAP_LINEAR },
	};

	bool        linear = ( filter == TF_LINEAR );
	mipFilter_t mipFilter = mipFilter_t::NONE;
	if ( filter == TF_DEFAULT ) {
		linear = globalImages->textureLinear;
		mipFilter = globalImages->textureMipFilter;
	}

	qglTexParameterf(
		target, GL_TEXTURE_MIN_FILTER, minFilters[linear][(int)mipFilter] );
	qglTexParameterf(
		target, GL_TEXTURE_MAG_FILTER, linear ? GL_LINEAR : GL_NEAREST );

	if ( target == GL_TEXTURE_2D ) {
		// only do aniso filtering on mip mapped images
		if ( glCaps.anisotropicAvailable ) {
			qglTexParameterf( target, GL_TEXTURE_MAX_ANISOTROPY_EXT,
				filter == TF_DEFAULT ? globalImages->textureAnisotropy : 1 );
		}
		if ( glCaps.textureLODBiasAvailable ) {
			qglTexParameterf(
				target, GL_TEXTURE_LOD_BIAS_EXT, globalImages->textureLODBias );
		}
	}

	// set the wrap/clamp modes
	GLenum wrap = GL_CLAMP_TO_EDGE;
	if ( target == GL_TEXTURE_CUBE_MAP_EXT ) {
		// no other clamp mode makes sense
	} else if ( repeat == TR_REPEAT ) {
		wrap = GL_REPEAT;
	} else if ( repeat == TR_CLAMP_TO_BORDER ) {
		wrap = GL_CLAMP_TO_BORDER; // 0 0 0 0 by default
	}

	qglTexParameterf( target, GL_TEXTURE_WRAP_S, wrap );
	qglTexParameterf( target, GL_TEXTURE_WRAP_T, wrap );
	if ( target == GL_TEXTURE_3D ) {
		qglTexParameterf( target, GL_TEXTURE_WRAP_R, wrap );
	}
}

/*
================
GL_SampleWithoutMips

For images that are only made of the first level
================
*/
static void GL_SampleWithoutMips( GLenum target, GLenum wrap ) {
	qglTexParameterf( target, GL_TEXTURE_MIN_FILTER, GL_LINEAR );
	qglTexParameterf( target, GL_TEXTURE_MAG_FILTER, GL_LINEAR );

	qglTexParameterf( target, GL_TEXTURE_WRAP_S, wrap );
	qglTexParameterf( target, GL_TEXTURE_WRAP_T, wrap );
}

/*
================
idRenderBackendGL::UploadScratch
================
*/
void idRenderBackendGL::UploadScratch(
	idImage *image, const byte *rgba, int width, int height ) {
	const bool          cubic = ( height == width * 6 );
	const textureType_t type = cubic ? TT_CUBIC : TT_2D;
	const int           numSides = cubic ? 6 : 1;

	height /= numSides;

	// a texture can't change its target
	if ( !image->backendImage || image->type != type ) {
		image->PurgeImage();

		idBackendImageGL *scratch = new idBackendImageGL;
		qglGenTextures( 1, &scratch->texnum );
		scratch->target = cubic ? GL_TEXTURE_CUBE_MAP_EXT : GL_TEXTURE_2D;
		scratch->format = imageFormat_t::RGB8;

		image->backendImage = scratch;
		image->type = type;
		image->uploadWidth = -1; // for a non-sub upload
	}

	const idBackendImageGL *imageGL =
		static_cast<idBackendImageGL *>( image->backendImage );
	GL_BindTexture( imageGL );

	// if the size isn't what we want, specify it as a new texture, otherwise
	// just subimage upload it so that drivers can tell we are going to be
	// changing it and don't try and do a texture compression
	const bool resize =
		( width != image->uploadWidth || height != image->uploadHeight );
	image->uploadWidth = width;
	image->uploadHeight = height;

	for ( int side = 0; side < numSides; side++ ) {
		const GLenum target =
			cubic ? GL_TEXTURE_CUBE_MAP_POSITIVE_X_EXT + side : GL_TEXTURE_2D;
		const byte *pixels = rgba + width * height * 4 * side;

		if ( resize ) {
			qglTexImage2D( target, 0, GL_RGB8, width, height, 0, GL_RGBA,
				GL_UNSIGNED_BYTE, pixels );
		} else {
			qglTexSubImage2D( target, 0, 0, 0, width, height, GL_RGBA,
				GL_UNSIGNED_BYTE, pixels );
		}
	}

	// 2D ones probably should be clamp, but we have a lot of issues with editor
	// geometry coming out with texcoords slightly off one side, resulting in
	// a smear across the entire polygon
	GL_SampleWithoutMips(
		imageGL->target, cubic ? GL_CLAMP_TO_EDGE : GL_REPEAT );
}

/*
================
idRenderBackendGL::ReadImage
================
*/
bool idRenderBackendGL::ReadImage(
	idBackendImage *image, int level, byte *data ) {
	const idBackendImageGL *imageGL = static_cast<idBackendImageGL *>( image );

	GL_BindTexture( imageGL );

	if ( R_ImageFormatIsCompressed( imageGL->format ) ) {
		qglGetCompressedTexImageARB( imageGL->target, level, data );
		return true;
	}

	qglGetTexImage( imageGL->target, level, GL_RGBA, GL_UNSIGNED_BYTE, data );

	// OpenGL returns luminance and intensity in red alone
	if ( imageGL->format == imageFormat_t::LA8
		|| imageGL->format == imageFormat_t::I8 ) {
		const int width = Max( imageGL->width >> level, 1 );
		const int height = Max( imageGL->height >> level, 1 );

		for ( byte *texel = data; texel < data + width * height * 4;
			texel += 4 ) {
			texel[1] = texel[2] = texel[0];

			if ( imageGL->format == imageFormat_t::I8 ) {
				texel[3] = texel[0];
			}
		}
	}

	return true;
}

/*
====================
GL_CopyFramebuffer
====================
*/
void GL_CopyFramebuffer( idImage *image, int x, int y, int imageWidth,
	int imageHeight, bool useOversizedBuffer ) {
	GL_BindImage( image );

	if ( cvarSystem->GetCVarBool( "g_lowresFullscreenFX" ) ) {
		imageWidth = 512;
		imageHeight = 512;
	}

	// if the size isn't a power of 2, the image must be increased in size
	int potWidth, potHeight;

	potWidth = MakePowerOfTwo( imageWidth );
	potHeight = MakePowerOfTwo( imageHeight );

	image->GetDownsize( imageWidth, imageHeight );
	image->GetDownsize( potWidth, potHeight );

	qglReadBuffer( GL_BACK );

	// only resize if the current dimensions can't hold it at all,
	// otherwise subview renderings could thrash this
	if ( ( useOversizedBuffer
			 && ( image->uploadWidth < potWidth
				 || image->uploadHeight < potHeight ) )
		|| ( !useOversizedBuffer
			&& ( image->uploadWidth != potWidth
				|| image->uploadHeight != potHeight ) ) ) {
		image->uploadWidth = potWidth;
		image->uploadHeight = potHeight;
		if ( potWidth == imageWidth && potHeight == imageHeight ) {
			qglCopyTexImage2D(
				GL_TEXTURE_2D, 0, GL_RGB8, x, y, imageWidth, imageHeight, 0 );
		} else {
			byte *junk;
			// we need to create a dummy image with power of two dimensions,
			// then do a qglCopyTexSubImage2D of the data we want
			// this might be a 16+ meg allocation, which could fail on _alloca
			junk = (byte *)Mem_Alloc( potWidth * potHeight * 4 );
			memset( junk, 0, potWidth * potHeight * 4 ); //!@#

// Disabling because it's unnecessary and introduces a green strip on edge of
// _currentRender
#if 0
			for ( int i = 0 ; i < potWidth * potHeight * 4 ; i+=4 ) {
				junk[i+1] = 255;
			}
#endif
			qglTexImage2D( GL_TEXTURE_2D, 0, GL_RGB, potWidth, potHeight, 0,
				GL_RGBA, GL_UNSIGNED_BYTE, junk );
			Mem_Free( junk );

			qglCopyTexSubImage2D(
				GL_TEXTURE_2D, 0, 0, 0, x, y, imageWidth, imageHeight );
		}
	} else {
		// otherwise, just subimage upload it so that drivers can tell we are
		// going to be changing it and don't try and do a texture compression or
		// some other silliness
		qglCopyTexSubImage2D(
			GL_TEXTURE_2D, 0, 0, 0, x, y, imageWidth, imageHeight );
	}

	// if the image isn't a full power of two, duplicate an extra row and/or
	// column to fix bilerps
	if ( imageWidth != potWidth ) {
		qglCopyTexSubImage2D( GL_TEXTURE_2D, 0, imageWidth, 0,
			x + imageWidth - 1, y, 1, imageHeight );
	}
	if ( imageHeight != potHeight ) {
		qglCopyTexSubImage2D( GL_TEXTURE_2D, 0, 0, imageHeight, x,
			y + imageHeight - 1, imageWidth, 1 );
	}

	GL_SampleWithoutMips( GL_TEXTURE_2D, GL_CLAMP_TO_EDGE );

	backEnd.c_copyFrameBuffer++;
}
