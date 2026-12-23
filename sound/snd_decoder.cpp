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

// 64-bit and portability fixes from dhewm3, https://github.com/dhewm/dhewm3

#include "../idlib/precompiled.h"
#pragma hdrstop

#include "snd_local.h"

#define STB_VORBIS_HEADER_ONLY
#include <stb_vorbis.c>

/*
==============================================================================

  OggVorbis file loading/decoding with stb_vorbis.

==============================================================================
*/

/*
====================
idWaveFile::OpenOGG
====================
*/
int idWaveFile::OpenOGG( const char *strFileName, waveformatex_t *pwfx ) {
	int error;

	memset( pwfx, 0, sizeof( waveformatex_t ) );

	mhmmio = fileSystem->OpenFileRead( strFileName );
	if ( !mhmmio ) {
		return -1;
	}

	const int fileSize = mhmmio->Length();
	oggData = (byte *)Mem_Alloc( fileSize );
	mhmmio->Read( oggData, fileSize );

	ogg = stb_vorbis_open_memory( oggData, fileSize, &error, NULL );
	if ( !ogg ) {
		common->Warning( "'%s': stb_vorbis error %d", strFileName, error );
		CloseOGG();
		return -1;
	}

	mfileTime = mhmmio->Timestamp();

	const stb_vorbis_info info = stb_vorbis_get_info( ogg );

	mpwfx.Format.nSamplesPerSec = info.sample_rate;
	mpwfx.Format.nChannels = info.channels;
	mpwfx.Format.wBitsPerSample = sizeof( short ) * 8;

	// pcm samples * num channels
	mdwSize = stb_vorbis_stream_length_in_samples( ogg ) * info.channels;
	mbIsReadingFromMemory = false;

	if ( idSoundSystemLocal::s_realTimeDecoding.GetBool() ) {
		// hand out the encoded file
		CloseOGG();

		mpwfx.Format.wFormatTag = WAVE_FORMAT_TAG_OGG;
		mhmmio = fileSystem->OpenFileRead( strFileName );
		mMemSize = fileSize;

	} else {
		mpwfx.Format.wFormatTag = WAVE_FORMAT_TAG_PCM;
		mMemSize = mdwSize * sizeof( short );
	}

	memcpy( pwfx, &mpwfx, sizeof( waveformatex_t ) );

	isOgg = true;

	return 0;
}

/*
====================
idWaveFile::ReadOGG
====================
*/
int idWaveFile::ReadOGG( byte *pBuffer, int dwSizeToRead, int *pdwSizeRead ) {
	const int channels = mpwfx.Format.nChannels;
	short    *bufferPtr = (short *)pBuffer;
	int       total = dwSizeToRead / sizeof( short );

	while ( total >= channels ) {
		// takes a number of shorts and returns a number of samples per channel
		int ret = stb_vorbis_get_samples_short_interleaved(
			ogg, channels, bufferPtr, total );
		if ( ret == 0 ) {
			break;
		}
		bufferPtr += ret * channels;
		total -= ret * channels;
	}

	dwSizeToRead = (byte *)bufferPtr - pBuffer;

	if ( pdwSizeRead != NULL ) {
		*pdwSizeRead = dwSizeToRead;
	}

	return dwSizeToRead;
}

/*
====================
idWaveFile::CloseOGG
====================
*/
int idWaveFile::CloseOGG( void ) {
	if ( oggData == NULL ) {
		return -1;
	}

	stb_vorbis_close( ogg );
	ogg = NULL;

	Mem_Free( oggData );
	oggData = NULL;

	fileSystem->CloseFile( mhmmio );
	mhmmio = NULL;

	return 0;
}

/*
==============================================================================

  idSampleDecoderLocal

==============================================================================
*/

class idSampleDecoderLocal : public idSampleDecoder {
public:
	virtual void Decode( idSoundSample *sample, int sampleOffset44k,
		int sampleCount44k, float *dest );
	virtual void ClearDecoder( void );
	virtual idSoundSample *GetSample( void ) const;
	virtual int GetLastDecodeTime( void ) const;

	void Clear( void );
	int DecodePCM( idSoundSample *sample, int sampleOffset44k,
		int sampleCount44k, float *dest );
	int DecodeOGG( idSoundSample *sample, int sampleOffset44k,
		int sampleCount44k, float *dest );

private:
	bool           failed;           // set if decoding failed
	int            lastFormat;       // last format being decoded
	idSoundSample *lastSample;       // last sample being decoded
	int            lastSampleOffset; // last offset into the decoded sample
	int            lastDecodeTime;   // last time decoding sound

	stb_vorbis *ogg; // decodes the nonCacheData of the lastSample
};

idBlockAlloc<idSampleDecoderLocal, 64> sampleDecoderAllocator;

/*
====================
idSampleDecoder::Shutdown
====================
*/
void idSampleDecoder::Shutdown( void ) {
	sampleDecoderAllocator.Shutdown();
}

/*
====================
idSampleDecoder::Alloc
====================
*/
idSampleDecoder *idSampleDecoder::Alloc( void ) {
	idSampleDecoderLocal *decoder = sampleDecoderAllocator.Alloc();
	decoder->Clear();
	return decoder;
}

/*
====================
idSampleDecoder::Free
====================
*/
void idSampleDecoder::Free( idSampleDecoder *decoder ) {
	idSampleDecoderLocal *localDecoder =
		static_cast<idSampleDecoderLocal *>( decoder );
	localDecoder->ClearDecoder();
	sampleDecoderAllocator.Free( localDecoder );
}

/*
====================
idSampleDecoderLocal::Clear
====================
*/
void idSampleDecoderLocal::Clear( void ) {
	failed = false;
	lastFormat = WAVE_FORMAT_TAG_PCM;
	lastSample = NULL;
	lastSampleOffset = 0;
	lastDecodeTime = 0;
	ogg = NULL;
}

/*
====================
idSampleDecoderLocal::ClearDecoder
====================
*/
void idSampleDecoderLocal::ClearDecoder( void ) {
	Sys_EnterCriticalSection( CRITICAL_SECTION_ONE );

	switch ( lastFormat ) {
		case WAVE_FORMAT_TAG_PCM: {
			break;
		}
		case WAVE_FORMAT_TAG_OGG: {
			stb_vorbis_close( ogg );
			break;
		}
	}

	Clear();

	Sys_LeaveCriticalSection( CRITICAL_SECTION_ONE );
}

/*
====================
idSampleDecoderLocal::GetSample
====================
*/
idSoundSample *idSampleDecoderLocal::GetSample( void ) const {
	return lastSample;
}

/*
====================
idSampleDecoderLocal::GetLastDecodeTime
====================
*/
int idSampleDecoderLocal::GetLastDecodeTime( void ) const {
	return lastDecodeTime;
}

/*
====================
idSampleDecoderLocal::Decode
====================
*/
void idSampleDecoderLocal::Decode( idSoundSample *sample, int sampleOffset44k,
	int sampleCount44k, float *dest ) {
	int readSamples44k;

	if ( sample->objectInfo.wFormatTag != lastFormat || sample != lastSample ) {
		ClearDecoder();
	}

	lastDecodeTime = soundSystemLocal.CurrentSoundTime;

	if ( failed ) {
		memset( dest, 0, sampleCount44k * sizeof( dest[0] ) );
		return;
	}

	// samples can be decoded both from the sound thread and the main thread for
	// shakes
	Sys_EnterCriticalSection( CRITICAL_SECTION_ONE );

	switch ( sample->objectInfo.wFormatTag ) {
		case WAVE_FORMAT_TAG_PCM: {
			readSamples44k =
				DecodePCM( sample, sampleOffset44k, sampleCount44k, dest );
			break;
		}
		case WAVE_FORMAT_TAG_OGG: {
			readSamples44k =
				DecodeOGG( sample, sampleOffset44k, sampleCount44k, dest );
			break;
		}
		default: {
			readSamples44k = 0;
			break;
		}
	}

	Sys_LeaveCriticalSection( CRITICAL_SECTION_ONE );

	if ( readSamples44k < sampleCount44k ) {
		memset( dest + readSamples44k, 0,
			( sampleCount44k - readSamples44k ) * sizeof( dest[0] ) );
	}
}

/*
====================
idSampleDecoderLocal::DecodePCM
====================
*/
int idSampleDecoderLocal::DecodePCM( idSoundSample *sample, int sampleOffset44k,
	int sampleCount44k, float *dest ) {
	const byte *first;
	int         pos, size, readSamples;

	lastFormat = WAVE_FORMAT_TAG_PCM;
	lastSample = sample;

	int shift = 22050 / sample->objectInfo.nSamplesPerSec;
	int sampleOffset = sampleOffset44k >> shift;
	int sampleCount = sampleCount44k >> shift;

	if ( sample->nonCacheData == NULL ) {
		// this should never happen ( note: I've seen that happen with the main
		// thread down in idGameLocal::MapClear clearing entities - TTimo )
		assert( false );
		failed = true;
		return 0;
	}

	if ( !sample->FetchFromCache(
			 sampleOffset * sizeof( short ), &first, &pos, &size, false ) ) {
		failed = true;
		return 0;
	}

	if ( size - pos < sampleCount * sizeof( short ) ) {
		readSamples = ( size - pos ) / sizeof( short );
	} else {
		readSamples = sampleCount;
	}

	// duplicate samples for 44kHz output
	SIMDProcessor->UpSamplePCMTo44kHz( dest, (const short *)( first + pos ),
		readSamples, sample->objectInfo.nSamplesPerSec,
		sample->objectInfo.nChannels );

	return ( readSamples << shift );
}

/*
====================
idSampleDecoderLocal::DecodeOGG
====================
*/
int idSampleDecoderLocal::DecodeOGG( idSoundSample *sample, int sampleOffset44k,
	int sampleCount44k, float *dest ) {
	int readSamples, totalSamples;

	int shift = 22050 / sample->objectInfo.nSamplesPerSec;
	int sampleOffset = sampleOffset44k >> shift;
	int sampleCount = sampleCount44k >> shift;

	// open OGG file if not yet opened
	if ( lastSample == NULL ) {
		if ( sample->nonCacheData == NULL ) {
			// this should never happen
			assert( false );
			failed = true;
			return 0;
		}
		int error;
		ogg = stb_vorbis_open_memory(
			sample->nonCacheData, sample->objectMemSize, &error, NULL );
		if ( ogg == NULL ) {
			failed = true;
			return 0;
		}
		lastFormat = WAVE_FORMAT_TAG_OGG;
		lastSample = sample;
	}

	// seek to the right offset if necessary
	if ( sampleOffset != lastSampleOffset ) {
		if ( !stb_vorbis_seek(
				 ogg, sampleOffset / sample->objectInfo.nChannels ) ) {
			failed = true;
			return 0;
		}
	}

	lastSampleOffset = sampleOffset;

	// decode OGG samples
	const int channels = sample->objectInfo.nChannels;
	totalSamples = sampleCount;
	readSamples = 0;
	while ( totalSamples >= channels ) {
		float  decoded[2][MIXBUFFER_SAMPLES];
		float *samples[2] = { decoded[0], decoded[1] };

		int ret = stb_vorbis_get_samples_float( ogg, channels, samples,
			Min( totalSamples / channels, MIXBUFFER_SAMPLES ) );
		if ( ret == 0 ) {
			// the caller clears what is missing at the end of the stream
			failed = ( stb_vorbis_get_error( ogg ) != VORBIS__no_error );
			break;
		}
		ret *= channels;

		SIMDProcessor->UpSampleOGGTo44kHz( dest + ( readSamples << shift ),
			samples, ret, sample->objectInfo.nSamplesPerSec, channels );

		readSamples += ret;
		totalSamples -= ret;
	}

	lastSampleOffset += readSamples;

	return ( readSamples << shift );
}
