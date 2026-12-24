// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include <algorithm>

#include "EditMedia.h"

/*
================
ReadLittle

A number of up to 4 bytes. What is behind the end counts as 0
================
*/
static uint32_t ReadLittle(
	std::string_view bytes, size_t offset, size_t numBytes ) {
	uint32_t value = 0;

	for ( size_t i = 0; i < numBytes && offset + i < bytes.size(); i++ ) {
		value |= uint32_t( (byte)bytes[offset + i] ) << ( 8 * i );
	}
	return value;
}

static uint32_t ReadBig( std::string_view bytes, size_t offset ) {
	return ReadLittle( bytes, offset, 1 ) << 8
		| ReadLittle( bytes, offset + 1, 1 );
}

/*
==============================================================================

    Images

==============================================================================
*/

/*
================
ReadTGA
================
*/
static editImageHeader_t ReadTGA( std::string_view bytes ) {
	enum {
		RGB = 2,
		GRAY = 3,
		RGB_RUNS = 10
	};

	const uint32_t    hasColormap = ReadLittle( bytes, 1, 1 );
	const uint32_t    type = ReadLittle( bytes, 2, 1 );
	editImageHeader_t header = {
		.format = "TGA",
		.width = (int)ReadLittle( bytes, 12, 2 ),
		.height = (int)ReadLittle( bytes, 14, 2 ),
		.bits = (int)ReadLittle( bytes, 16, 1 ),
	};
	header.hasAlpha = header.bits == 32;

	if ( hasColormap || ( type != RGB && type != GRAY && type != RGB_RUNS ) ) {
		header.problem = "the engine reads only TGA files of type 2, 3 and 10, "
						 "without a colormap";
	} else if ( header.bits != 24 && header.bits != 32
		&& ( type != GRAY || header.bits != 8 ) ) {
		header.problem =
			"the engine reads only TGA files with 24 or 32 bits, or 8 if gray";
	}
	return header;
}

/*
================
ReadJPG

The size is in the frame header, behind segments with their lengths
================
*/
static editImageHeader_t ReadJPG( std::string_view bytes ) {
	editImageHeader_t header = { .format = "JPG" };
	size_t            at = 2; // behind the start of the image

	while ( at + 9 < bytes.size() && (byte)bytes[at] == 0xFF ) {
		const auto marker = (byte)bytes[at + 1];

		// any marker may have more of these in front
		if ( marker == 0xFF ) {
			at++;
			continue;
		}

		// tables for Huffman and arithmetic coding are among the frames
		const bool isFrame = marker >= 0xC0 && marker <= 0xCF && marker != 0xC4
			&& marker != 0xC8 && marker != 0xCC;
		if ( isFrame ) {
			header.height = (int)ReadBig( bytes, at + 5 );
			header.width = (int)ReadBig( bytes, at + 7 );
			header.bits = 8 * (int)ReadLittle( bytes, at + 9, 1 );
			return header;
		}
		at += 2 + ReadBig( bytes, at + 2 );
	}

	header.problem = "it is no JPG file";
	return header;
}

/*
================
ReadDDS
================
*/
static editImageHeader_t ReadDDS( std::string_view bytes ) {
	enum {
		HAS_ALPHA = 1,
		IS_COMPRESSED = 4
	};

	editImageHeader_t header = { .format = "DDS" };
	if ( !bytes.starts_with( "DDS " ) || bytes.size() < 128 ) {
		header.problem = "it is no DDS file";
		return header;
	}

	const uint32_t flags = ReadLittle( bytes, 80, 4 );
	header.height = (int)ReadLittle( bytes, 12, 4 );
	header.width = (int)ReadLittle( bytes, 16, 4 );
	header.numLevels = std::max( 1, (int)ReadLittle( bytes, 28, 4 ) );

	if ( flags & IS_COMPRESSED ) {
		const std::string_view code = bytes.substr( 84, 4 );
		header.format += " " + std::string( code );

		// DXT1 has a bit for it, the others always have room for alpha
		header.hasAlpha = code != "DXT1" || ( flags & HAS_ALPHA );
	} else {
		header.bits = (int)ReadLittle( bytes, 88, 4 );
		header.hasAlpha = flags & HAS_ALPHA;
	}
	return header;
}

editImageHeader_t EditImage_ReadHeader(
	std::string_view path, std::string_view bytes ) {
	editImageHeader_t header = path.ends_with( ".dds" ) ? ReadDDS( bytes )
		: path.ends_with( ".jpg" )                      ? ReadJPG( bytes )
														: ReadTGA( bytes );

	if ( header.problem.empty()
		&& ( header.width <= 0 || header.height <= 0 ) ) {
		header.problem = "it has no size";
	}
	return header;
}

/*
================
EditImage_Paths
================
*/
std::vector<std::string> EditImage_Paths( const std::string &name ) {
	constexpr int MAX_FOLDERS = 4;

	// see idImage::PrecompressedFileName
	std::string compressed = "dds/";
	int         depth = 0;
	for ( const char c : name ) {
		const bool isTooDeep = c == '/' && depth++ >= MAX_FOLDERS;
		compressed += isTooDeep ? ' ' : c;
	}

	std::vector<std::string> paths = { compressed + ".dds" };
	for ( const char *side : { "", "_px", "_nx", "_py", "_ny", "_pz", "_nz",
			  "_forward", "_back", "_left", "_right", "_up", "_down" } ) {
		for ( const char *extension : { ".tga", ".jpg" } ) {
			paths.push_back( name + side + extension );
		}
	}
	return paths;
}

/*
==============================================================================

    Sounds

==============================================================================
*/

/*
================
FindChunk

Looks at every byte like idWaveFile: some tools pad chunks and others don't
================
*/
static std::string_view FindChunk(
	std::string_view bytes, std::string_view name ) {
	constexpr size_t RIFF_HEADER = 12;
	constexpr size_t CHUNK_HEADER = 8;

	const size_t at = bytes.find( name, RIFF_HEADER );
	if ( at == std::string_view::npos || at + CHUNK_HEADER > bytes.size() ) {
		return {};
	}
	return bytes.substr(
		at + CHUNK_HEADER, ReadLittle( bytes, at + name.size(), 4 ) );
}

/*
================
ReadWAV
================
*/
static editSoundHeader_t ReadWAV( std::string_view bytes ) {
	constexpr uint32_t PCM = 1;

	editSoundHeader_t      header = { .format = "WAV" };
	const std::string_view description = FindChunk( bytes, "fmt " );

	if ( !bytes.starts_with( "RIFF" ) || description.size() < 16 ) {
		header.problem = "it is no WAV file";
		return header;
	}

	header.numChannels = (int)ReadLittle( description, 2, 2 );
	header.sampleRate = (int)ReadLittle( description, 4, 4 );
	header.bits = (int)ReadLittle( description, 14, 2 );

	const double bytesPerSecond =
		header.sampleRate * ( header.numChannels * header.bits / 8.0 );
	if ( bytesPerSecond > 0 ) {
		header.seconds = FindChunk( bytes, "data" ).size() / bytesPerSecond;
	}

	if ( ReadLittle( description, 0, 2 ) != PCM ) {
		header.problem = "the engine reads only WAV files that aren't "
						 "compressed";
	} else if ( header.bits != 16 ) {
		header.problem = "the engine plays only 16 bits";
	}
	return header;
}

/*
================
ReadOGG

Vorbis: the first page describes the sound, the last one says how many samples
there are up to its end
================
*/
static editSoundHeader_t ReadOGG( std::string_view bytes ) {
	constexpr std::string_view PAGE = "OggS";
	constexpr std::string_view IDENTIFICATION = "\x01vorbis";
	constexpr size_t           PAGE_HEADER = 27;

	editSoundHeader_t header = { .format = "OGG" };

	const size_t first = PAGE_HEADER + ReadLittle( bytes, 26, 1 );
	if ( !bytes.starts_with( PAGE )
		|| bytes.substr( std::min( first, bytes.size() ), 7 )
			!= IDENTIFICATION ) {
		header.problem = "it is no OGG file with Vorbis in it";
		return header;
	}
	header.numChannels = (int)ReadLittle( bytes, first + 11, 1 );
	header.sampleRate = (int)ReadLittle( bytes, first + 12, 4 );

	const size_t   last = bytes.rfind( PAGE );
	const uint64_t numSamples = ReadLittle( bytes, last + 6, 4 )
		| uint64_t( ReadLittle( bytes, last + 10, 4 ) ) << 32;
	if ( header.sampleRate > 0 ) {
		header.seconds = double( numSamples ) / header.sampleRate;
	}
	return header;
}

/*
================
EditSound_ReadHeader

What idSoundSample can't play is a beep in the game
================
*/
editSoundHeader_t EditSound_ReadHeader(
	std::string_view path, std::string_view bytes ) {
	editSoundHeader_t header =
		path.ends_with( ".ogg" ) ? ReadOGG( bytes ) : ReadWAV( bytes );

	if ( !header.problem.empty() ) {
		return header;
	}
	if ( header.numChannels != 1 && header.numChannels != 2 ) {
		header.problem = "the engine plays only one or two channels";
	} else if ( header.sampleRate != 11025 && header.sampleRate != 22050
		&& header.sampleRate != 44100 ) {
		header.problem = "the engine plays only 11025, 22050 and 44100 Hz";
	}
	return header;
}

std::vector<std::string> EditSound_Paths( const std::string &path ) {
	const size_t dot = path.rfind( '.' );
	return { path.substr( 0, dot ) + ".ogg", path };
}
