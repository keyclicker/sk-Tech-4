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

#include <algorithm>
#include <limits>

#include "../idlib/precompiled.h"

#include "snd_local.h"

#define STB_VORBIS_HEADER_ONLY
#include <stb_vorbis.c> // NOLINT(bugprone-suspicious-include)

/*
================
ReadFile
================
*/
static std::vector<byte> ReadFile( const char *fileName ) {
	std::vector<byte> file;

	if ( idFile *f = fileSystem->OpenFileRead( fileName ) ) {
		file.resize( Max( f->Length(), 0 ) );
		file.resize( Max( f->Read( file.data(), file.size() ), 0 ) );
		fileSystem->CloseFile( f );
	}
	return file;
}

/*
================
ReadLittle

A number of 2 or 4 bytes, whose place is known to be inside the file
================
*/
template<typename T>
static T ReadLittle( std::span<const byte> file, size_t offset ) {
	T value;

	memcpy( &value, &file[offset], sizeof( value ) );
	if constexpr ( sizeof( T ) == 2 ) {
		return LittleShort( value );
	} else {
		return LittleLong( value );
	}
}

/*
================
FindChunk

Returns what is in the first RIFF chunk of that name, cut off where the file
ends. Looks at every byte, as some tools pad their chunks and others don't.
================
*/
static std::span<const byte> FindChunk(
	std::span<const byte> file, const char *name ) {
	const size_t RIFF_HEADER = 12, CHUNK_HEADER = 8;

	for ( size_t i = RIFF_HEADER; i + CHUNK_HEADER <= file.size(); i++ ) {
		if ( memcmp( &file[i], name, 4 ) != 0 ) {
			continue;
		}

		const auto   content = file.subspan( i + CHUNK_HEADER );
		const size_t size = ReadLittle<unsigned int>( file, i + 4 );
		return content.first( std::min( size, content.size() ) );
	}
	return {};
}

/*
================
idWaveFile::FindFile
================
*/
idStr idWaveFile::FindFile( const char *fileName ) {
	idStr oggName = fileName;
	oggName.SetFileExtension( ".ogg" );

	const bool haveOgg = fileSystem->ReadFile( oggName, nullptr ) != -1;
	return haveOgg ? oggName : idStr( fileName );
}

/*
================
idWaveFile::Load
================
*/
bool idWaveFile::Load( const char *fileName ) {
	idStr             name = FindFile( fileName );
	std::vector<byte> file = ReadFile( name );

	const bool isOgg = name.CheckExtension( ".ogg" );
	if ( !( isOgg ? ParseOgg( std::move( file ) ) : ParseWave( file ) ) ) {
		return false;
	}

	// the clock of the mixer couldn't count more, that is 3 hours of stereo
	return numSamples <= std::numeric_limits<int>::max() / 4;
}

/*
================
idWaveFile::ParseWave
================
*/
bool idWaveFile::ParseWave( std::span<const byte> file ) {
	if ( file.size() < 12 || memcmp( &file[0], "RIFF", 4 ) != 0
		|| memcmp( &file[8], "WAVE", 4 ) != 0 ) {
		return false;
	}

	const std::span<const byte> description = FindChunk( file, "fmt " );
	const int                   PCM = 1;
	if ( description.size() < 16
		|| ReadLittle<short>( description, 0 ) != PCM ) {
		return false;
	}

	format.format = SOUND_FORMAT_PCM;
	format.nChannels = ReadLittle<short>( description, 2 );
	format.nSamplesPerSec = ReadLittle<int>( description, 4 );
	format.wBitsPerSample = ReadLittle<short>( description, 14 );

	const std::span<const byte> content = FindChunk( file, "data" );
	numSamples = content.size() / sizeof( short );

	if ( numSamples > 0 ) {
		data.samples.resize( numSamples );
		memcpy(
			data.samples.data(), content.data(), numSamples * sizeof( short ) );
		LittleRevBytes( data.samples.data(), sizeof( short ), numSamples );
	}
	return true;
}

/*
================
idWaveFile::ParseOgg
================
*/
bool idWaveFile::ParseOgg( std::vector<byte> file ) {
	int  error = 0;
	auto ogg = std::unique_ptr<stb_vorbis, decltype( &stb_vorbis_close )>(
		stb_vorbis_open_memory( file.data(), file.size(), &error, nullptr ),
		stb_vorbis_close );
	if ( !ogg ) {
		common->Warning( "stb_vorbis error %d", error );
		return false;
	}

	const stb_vorbis_info info = stb_vorbis_get_info( ogg.get() );
	const uint64_t        length =
		uint64_t( stb_vorbis_stream_length_in_samples( ogg.get() ) )
		* info.channels;
	if ( length > std::numeric_limits<int>::max() ) {
		return false;
	}

	format.nChannels = info.channels;
	format.nSamplesPerSec = info.sample_rate;
	format.wBitsPerSample = 16;
	numSamples = length;

	if ( idSoundSystemLocal::s_realTimeDecoding.GetBool() ) {
		format.format = SOUND_FORMAT_OGG;
		data.encoded = std::move( file );
		return true;
	}

	// what is missing at the end stays silent
	format.format = SOUND_FORMAT_PCM;
	data.samples.resize( numSamples );
	stb_vorbis_get_samples_short_interleaved(
		ogg.get(), info.channels, data.samples.data(), numSamples );
	return true;
}
