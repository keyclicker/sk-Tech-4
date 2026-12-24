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

#include "tr_local.h"

/*
==============================================================================

    Reads and writes images in files

    R_LoadImage takes tga, jpg, pcx and bmp, and gives 32 bit pixels. Nothing
    in a file is trusted: a damaged one is a warning and no image.

==============================================================================
*/

#include <stb_image.h>
#include <stb_image_write.h>

#include <algorithm>
#include <memory>
#include <span>
#include <vector>

#include "ByteReader.h"

/*
================
R_WritePNG
================
*/
void R_WritePNG( const char *filename, const byte *data, int width, int height,
	bool flipVertical ) {
	const auto write = []( void *name, void *png, int size ) {
		fileSystem->WriteFile( static_cast<const char *>( name ), png, size );
	};

	stbi_flip_vertically_on_write( flipVertical );
	stbi_write_png_to_func( write, const_cast<char *>( filename ), width,
		height, 3, data, width * 3 );
	stbi_flip_vertically_on_write( false );
}

/*
================
R_WriteTGA
================
*/
void R_WriteTGA( const char *filename, const byte *data, int width, int height,
	bool flipVertical ) {
	constexpr int HEADER_SIZE = 18;

	const int         size = HEADER_SIZE + width * height * 4;
	std::vector<byte> file( size, 0 );

	file[2] = 2; // uncompressed type
	file[12] = width & 255;
	file[13] = width >> 8;
	file[14] = height & 255;
	file[15] = height >> 8;
	file[16] = 32; // pixel size
	if ( !flipVertical ) {
		// flip bit, for normal top to bottom raster order
		file[17] = ( 1 << 5 );
	}

	// swap rgb to bgr
	for ( int i = HEADER_SIZE; i < size; i += 4, data += 4 ) {
		file[i + 0] = data[2];
		file[i + 1] = data[1];
		file[i + 2] = data[0];
		file[i + 3] = data[3];
	}

	fileSystem->WriteFile( filename, file.data(), size );
}

//===================================================================

// the callers of R_LoadImage free the pixels with R_StaticFree
struct staticFree_t {
	void operator()( byte *data ) const { R_StaticFree( data ); }
};
using pixels_t = std::unique_ptr<byte[], staticFree_t>;

// RGBA, from the top row to the bottom row
struct loadedImage_t {
	pixels_t pixels; // null if the file is of no use
	int      width = 0;
	int      height = 0;
};

// no texture is larger, and the size in bytes fits an int
static constexpr int MAX_FILE_DIMENSION = 16384;

/*
=============
AllocImage
=============
*/
static loadedImage_t AllocImage( int width, int height ) {
	void *pixels = R_StaticAlloc( width * height * 4 );
	return { pixels_t( static_cast<byte *>( pixels ) ), width, height };
}

/*
=============
Unusable
=============
*/
static loadedImage_t Unusable( const char *name, const char *reason ) {
	common->Warning( "image '%s': %s", name, reason );
	return {};
}

/*
=============
IsUsableSize
=============
*/
static bool IsUsableSize( int width, int height ) {
	return width >= 1 && width <= MAX_FILE_DIMENSION && height >= 1
		&& height <= MAX_FILE_DIMENSION;
}

/*
=============
CopyPixels

Gray, BGR or BGRA to RGBA
=============
*/
static void CopyPixels( byte *out, const byte *in, int count, int pixelBytes ) {
	switch ( pixelBytes ) {
		case 1:
			for ( ; count > 0; count--, in += 1, out += 4 ) {
				out[0] = out[1] = out[2] = in[0];
				out[3] = 255;
			}
			break;

		case 3:
			for ( ; count > 0; count--, in += 3, out += 4 ) {
				out[0] = in[2];
				out[1] = in[1];
				out[2] = in[0];
				out[3] = 255;
			}
			break;

		case 4:
			for ( ; count > 0; count--, in += 4, out += 4 ) {
				out[0] = in[2];
				out[1] = in[1];
				out[2] = in[0];
				out[3] = in[3];
			}
			break;
	}
}

/*
=============
ReadTGARuns

The packets of a compressed TGA file: up to 128 different pixels, or as many
copies of one. They don't care for rows. Returns false if there are not enough
=============
*/
static bool ReadTGARuns(
	std::span<const byte> in, int pixelBytes, byte *out, int numPixels ) {
	while ( numPixels > 0 ) {
		if ( in.empty() ) {
			return false;
		}
		const bool isRun = in[0] & 0x80;
		const int  count = Min( 1 + ( in[0] & 0x7f ), numPixels );
		in = in.subspan( 1 );

		const size_t size = isRun ? pixelBytes : count * pixelBytes;
		if ( in.size() < size ) {
			return false;
		}

		if ( isRun ) {
			CopyPixels( out, in.data(), 1, pixelBytes );
			for ( int i = 1; i < count; i++ ) {
				memcpy( out + i * 4, out, 4 );
			}
		} else {
			CopyPixels( out, in.data(), count, pixelBytes );
		}

		in = in.subspan( size );
		out += count * 4;
		numPixels -= count;
	}

	return true;
}

/*
=============
LoadTGA
=============
*/
static loadedImage_t LoadTGA( const char *name, std::span<const byte> file ) {
	enum imageType_t {
		TGA_RGB = 2,
		TGA_GRAY = 3,
		TGA_RGB_RUNS = 10
	};

	idByteReader in( file );
	const int    commentSize = in.Byte();
	const int    colormapType = in.Byte();
	const int    imageType = in.Byte();
	in.Skip( 9 ); // the colormap and the origin
	const int width = in.Word();
	const int height = in.Word();
	const int pixelBits = in.Byte();
	const int attributes = in.Byte();
	in.Skip( commentSize );

	if ( in.IsCutOff() ) {
		return Unusable( name, "incomplete file" );
	}
	if ( imageType != TGA_RGB && imageType != TGA_GRAY
		&& imageType != TGA_RGB_RUNS ) {
		return Unusable( name,
			"only type 2 (RGB), 3 (gray), and 10 (RGB) TGA images supported" );
	}
	if ( colormapType != 0 ) {
		return Unusable( name, "colormaps not supported" );
	}
	if ( pixelBits != 32 && pixelBits != 24
		&& ( imageType != TGA_GRAY || pixelBits != 8 ) ) {
		return Unusable( name, "only 32 or 24 bit images supported" );
	}

	if ( !IsUsableSize( width, height ) ) {
		return Unusable( name, "bad size" );
	}

	const int numPixels = width * height;
	const int pixelBytes = pixelBits / 8;

	// at the very least, for the compressed ones all runs are of 128 pixels
	const size_t minBytes = ( imageType == TGA_RGB_RUNS )
		? size_t( numPixels + 127 ) / 128 * ( 1 + pixelBytes )
		: size_t( numPixels ) * pixelBytes;
	if ( in.Left().size() < minBytes ) {
		return Unusable( name, "incomplete file" );
	}

	loadedImage_t image = AllocImage( width, height );

	if ( imageType == TGA_RGB_RUNS ) {
		if ( !ReadTGARuns(
				 in.Left(), pixelBytes, image.pixels.get(), numPixels ) ) {
			return Unusable( name, "incomplete file" );
		}
	} else {
		CopyPixels(
			image.pixels.get(), in.Left().data(), numPixels, pixelBytes );
	}

	// from the bottom to the top, without the flip bit
	if ( !( attributes & ( 1 << 5 ) ) ) {
		R_VerticalFlip( image.pixels.get(), width, height );
	}

	return image;
}

/*
=============
LoadBMP
=============
*/
static loadedImage_t LoadBMP( const char *name, std::span<const byte> file ) {
	constexpr int PALETTE_SIZE = 256 * 4;

	idByteReader in( file );
	const bool   isBMP = in.Byte() == 'B' && in.Byte() == 'M';
	const size_t fileSize = static_cast<unsigned int>( in.Long() );
	in.Skip( 12 ); // reserved, and the sizes of the headers
	const int width = in.Long();
	const int signedHeight = in.Long();
	in.Skip( 2 ); // planes
	const int pixelBits = in.Word();
	const int compression = in.Long();
	in.Skip( 20 ); // sizes and counts of colors

	if ( !isBMP ) {
		return Unusable( name, "only Windows-style BMP files supported" );
	}
	if ( fileSize != file.size() || in.IsCutOff() ) {
		return Unusable( name, "header size does not match file size" );
	}
	if ( compression != 0 ) {
		return Unusable( name, "only uncompressed BMP files supported" );
	}
	if ( pixelBits != 8 && pixelBits != 16 && pixelBits != 24
		&& pixelBits != 32 ) {
		return Unusable( name, "only 8, 16, 24 and 32 bit images supported" );
	}

	// the rows go from the bottom to the top, unless the height is negative
	const bool isTopDown = signedHeight < 0;
	const int  height =
        isTopDown ? static_cast<int>( 0u - signedHeight ) : signedHeight;
	if ( !IsUsableSize( width, height ) ) {
		return Unusable( name, "bad size" );
	}

	const byte *palette = in.Left().data();
	if ( pixelBits == 8 ) {
		in.Skip( PALETTE_SIZE );
	}

	// rows are padded to four bytes
	const int   rowBytes = ( width * pixelBits / 8 + 3 ) & ~3;
	const byte *row = in.Left().data();
	if ( in.IsCutOff() || in.Left().size() < size_t( rowBytes ) * height ) {
		return Unusable( name, "incomplete file" );
	}

	loadedImage_t image = AllocImage( width, height );

	for ( int y = 0; y < height; y++, row += rowBytes ) {
		byte *out = &image.pixels[y * width * 4];

		switch ( pixelBits ) {
			case 8:
				for ( int x = 0; x < width; x++ ) {
					CopyPixels( out + x * 4, palette + row[x] * 4, 1, 3 );
				}
				break;

			case 16:
				for ( int x = 0; x < width; x++ ) {
					const int color = row[x * 2] | row[x * 2 + 1] << 8;

					out[x * 4 + 0] = ( color >> 10 & 31 ) << 3;
					out[x * 4 + 1] = ( color >> 5 & 31 ) << 3;
					out[x * 4 + 2] = ( color & 31 ) << 3;
					out[x * 4 + 3] = 255;
				}
				break;

			default: CopyPixels( out, row, width, pixelBits / 8 ); break;
		}
	}

	if ( !isTopDown ) {
		R_VerticalFlip( image.pixels.get(), width, height );
	}

	return image;
}

/*
=============
LoadPCX

8 bit images, with a palette at the end of the file
=============
*/
static loadedImage_t LoadPCX( const char *name, std::span<const byte> file ) {
	constexpr int MAX_PCX_DIMENSION = 1024;
	constexpr int PALETTE_SIZE = 256 * 3;

	idByteReader in( file );
	const int    manufacturer = in.Byte();
	const int    version = in.Byte();
	const int    encoding = in.Byte();
	const int    pixelBits = in.Byte();
	in.Skip( 4 ); // the first pixel
	const int width = in.Word() + 1;
	const int height = in.Word() + 1;
	in.Skip( 54 ); // resolution, a palette of 16 colors, planes
	const int rowBytes = Max( in.Word(), width );
	in.Skip( 60 ); // kind of the palette, filler

	if ( in.IsCutOff() || manufacturer != 0x0a || version != 5 || encoding != 1
		|| pixelBits != 8 || width > MAX_PCX_DIMENSION
		|| height > MAX_PCX_DIMENSION ) {
		return Unusable( name, "bad pcx file" );
	}
	if ( in.Left().size() < PALETTE_SIZE ) {
		return Unusable( name, "incomplete file" );
	}

	loadedImage_t image = AllocImage( width, height );

	const byte *palette = file.last( PALETTE_SIZE ).data();
	in = idByteReader( in.Left().first( in.Left().size() - PALETTE_SIZE ) );

	for ( int y = 0; y < height; y++ ) {
		for ( int x = 0; x < rowBytes; ) {
			int value = in.Byte();
			int count = 1;
			if ( ( value & 0xC0 ) == 0xC0 ) {
				count = value & 0x3F;
				value = in.Byte();
			}
			if ( in.IsCutOff() ) {
				return Unusable( name, "incomplete file" );
			}

			// some rows are padded, and runs can go on after the end
			for ( ; count > 0; count--, x++ ) {
				if ( x < width ) {
					byte *out = &image.pixels[( y * width + x ) * 4];
					memcpy( out, palette + value * 3, 3 );
					out[3] = 255;
				}
			}
		}
	}

	return image;
}

/*
=============
LoadJPG

Interfaces with stb_image
=============
*/
static loadedImage_t LoadJPG( const char *name, std::span<const byte> file ) {
	// always expands to RGBA, with all the alphas at 255
	int width, height, components;
	const std::unique_ptr<stbi_uc, decltype( &stbi_image_free )> decoded(
		stbi_load_from_memory( file.data(), static_cast<int>( file.size() ),
			&width, &height, &components, 4 ),
		stbi_image_free );
	if ( !decoded ) {
		return Unusable( name, stbi_failure_reason() );
	}
	if ( !IsUsableSize( width, height ) ) {
		return Unusable( name, "bad size" );
	}

	loadedImage_t image = AllocImage( width, height );
	memcpy( image.pixels.get(), decoded.get(), width * height * 4 );
	return image;
}

//===================================================================

using imageLoader_t = loadedImage_t ( * )(
	const char *name, std::span<const byte> file );

/*
=================
LoadImageFile

Only finds the time of the file, if the pixels are not wanted
=================
*/
static loadedImage_t LoadImageFile( imageLoader_t loader, const idStr &name,
	ID_TIME_T *timestamp, bool wantPixels ) {
	if ( !wantPixels ) {
		fileSystem->ReadFile( name, nullptr, timestamp );
		return {};
	}

	void     *buffer;
	const int length = fileSystem->ReadFile( name, &buffer, timestamp );
	if ( !buffer ) {
		return {};
	}

	loadedImage_t image = loader( name,
		{ static_cast<const byte *>( buffer ),
			static_cast<size_t>( length ) } );
	fileSystem->FreeFile( buffer );
	return image;
}

/*
=================
ResizeToPowerOf2
=================
*/
static void ResizeToPowerOf2( loadedImage_t &image ) {
	int width = MakePowerOfTwo( image.width );
	int height = MakePowerOfTwo( image.height );
	if ( width == image.width && height == image.height ) {
		return;
	}

	if ( idImageManager::image_roundDown.GetBool() ) {
		if ( width > image.width ) {
			width >>= 1;
		}
		if ( height > image.height ) {
			height >>= 1;
		}
	}

	image.pixels.reset( R_ResampleTexture(
		image.pixels.get(), image.width, image.height, width, height ) );
	image.width = width;
	image.height = height;
}

/*
=================
R_LoadImage

Loads any of the supported image types into a cannonical
32 bit format.

Automatically attempts to load .jpg files if .tga files fail to load.

*pic will be NULL if the load failed.

Anything that is going to make this into a texture would use
makePowerOf2 = true, but something loading an image as a lookup
table of some sort would leave it in identity form.

It is important to do this at image load time instead of texture load
time for bump maps.

Timestamp may be NULL if the value is going to be ignored

If pic is NULL, the image won't actually be loaded, it will just find the
timestamp.
=================
*/
void R_LoadImage( const char *cname, byte **pic, int *width, int *height,
	ID_TIME_T *timestamp, bool makePowerOf2 ) {
	idStr name = cname;

	if ( pic ) {
		*pic = nullptr;
	}
	if ( width ) {
		*width = 0;
	}
	if ( height ) {
		*height = 0;
	}

	ID_TIME_T fileTime = FILE_NOT_FOUND_TIMESTAMP;
	if ( !timestamp ) {
		timestamp = &fileTime;
	}
	*timestamp = FILE_NOT_FOUND_TIMESTAMP;

	name.DefaultFileExtension( ".tga" );
	if ( name.Length() < 5 ) {
		return;
	}
	name.ToLower();

	idStr ext;
	name.ExtractFileExtension( ext );

	const bool    wantPixels = pic != nullptr;
	loadedImage_t image;

	if ( ext == "tga" ) {
		image = LoadImageFile( LoadTGA, name, timestamp, wantPixels );

		if ( *timestamp == FILE_NOT_FOUND_TIMESTAMP
			|| ( wantPixels && !image.pixels ) ) {
			name.StripFileExtension();
			name.DefaultFileExtension( ".jpg" );
			image = LoadImageFile( LoadJPG, name, timestamp, wantPixels );
		}
	} else if ( ext == "jpg" ) {
		image = LoadImageFile( LoadJPG, name, timestamp, wantPixels );
	} else if ( ext == "pcx" ) {
		image = LoadImageFile( LoadPCX, name, timestamp, wantPixels );
	} else if ( ext == "bmp" ) {
		image = LoadImageFile( LoadBMP, name, timestamp, wantPixels );
	}

	if ( !image.pixels ) {
		return;
	}

	if ( makePowerOf2 ) {
		ResizeToPowerOf2( image );
	}

	*pic = image.pixels.release();
	if ( width ) {
		*width = image.width;
	}
	if ( height ) {
		*height = image.height;
	}
}

/*
=======================
R_CameraToCubeSide

Converts from a "camera" image to the side of a native cube map: forward, back,
left, right, up and down
=======================
*/
void R_CameraToCubeSide( byte *pic, int size, int side ) {
	switch ( side ) {
		case 0: // forward
		case 4: // up
		case 5: // down
			R_RotatePic( pic, size );
			break;

		case 1: // back
			R_RotatePic( pic, size );
			R_HorizontalFlip( pic, size, size );
			R_VerticalFlip( pic, size, size );
			break;

		case 2: // left
			R_VerticalFlip( pic, size, size );
			break;

		case 3: // right
			R_HorizontalFlip( pic, size, size );
			break;
	}
}

/*
=======================
R_LoadCubeImages

Loads six files with proper extensions. If it fails, there are no pics
=======================
*/
bool R_LoadCubeImages( const char *imgName, cubeFiles_t extensions,
	byte *pics[6], int *outSize, ID_TIME_T *timestamp ) {
	static const char *const cameraSides[6] = {
		"_forward.tga",
		"_back.tga",
		"_left.tga",
		"_right.tga",
		"_up.tga",
		"_down.tga",
	};
	static const char *const axisSides[6] = {
		"_px.tga",
		"_nx.tga",
		"_py.tga",
		"_ny.tga",
		"_pz.tga",
		"_nz.tga",
	};
	const char *const *sides =
		( extensions == CF_CAMERA ) ? cameraSides : axisSides;

	// FIXME: precompressed cube map files

	pixels_t  loaded[6];
	int       size = 0;
	ID_TIME_T newest = 0;

	if ( pics ) {
		std::fill_n( pics, 6, nullptr );
	}
	if ( timestamp ) {
		*timestamp = 0;
	}

	for ( int i = 0; i < 6; i++ ) {
		const idStr fullName = idStr( imgName ) + sides[i];
		byte       *pic = nullptr;
		int         width = 0;
		int         height = 0;
		ID_TIME_T   thisTime;

		// just checking timestamps without pics
		R_LoadImageProgram(
			fullName, pics ? &pic : nullptr, &width, &height, &thisTime );
		loaded[i].reset( pic );

		if ( thisTime == FILE_NOT_FOUND_TIMESTAMP || ( pics && !pic ) ) {
			return false;
		}

		if ( i == 0 ) {
			size = width;
		}
		if ( width != size || height != size ) {
			common->Warning( "Mismatched sizes on cube map '%s'", imgName );
			return false;
		}
		newest = Max( newest, thisTime );

		if ( pics && extensions == CF_CAMERA ) {
			R_CameraToCubeSide( pic, size, i );
		}
	}

	if ( pics ) {
		for ( int i = 0; i < 6; i++ ) {
			pics[i] = loaded[i].release();
		}
	}
	if ( timestamp ) {
		*timestamp = newest;
	}
	if ( outSize ) {
		*outSize = size;
	}
	return true;
}
