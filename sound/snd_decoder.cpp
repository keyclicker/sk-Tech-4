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

#include "snd_local.h"

#define STB_VORBIS_HEADER_ONLY
#include <stb_vorbis.c> // NOLINT(bugprone-suspicious-include)

/*
====================
idSampleDecoder::~idSampleDecoder
====================
*/
idSampleDecoder::~idSampleDecoder() {
	Clear();
}

/*
====================
idSampleDecoder::Clear
====================
*/
void idSampleDecoder::Clear() {
	stb_vorbis_close( ogg );
	ogg = nullptr;

	failed = false;
	lastSample = nullptr;
	lastData = nullptr;
	lastSampleOffset = 0;
	lastDecodeTime = 0;
}

/*
====================
idSampleDecoder::ClearDecoder
====================
*/
void idSampleDecoder::ClearDecoder() {
	const idSoundLock lock( CRITICAL_SECTION_ONE );
	Clear();
}

/*
====================
idSampleDecoder::Decode
====================
*/
void idSampleDecoder::Decode( const idSoundSample *sample, int sampleOffset44k,
	int sampleCount44k, float *dest ) {
	// samples can be decoded both from the sound thread and the main thread for
	// shakes
	const idSoundLock lock( CRITICAL_SECTION_ONE );

	// Another sample, or it was reloaded. One that was purged plays to its end
	if ( sample != lastSample
		|| ( sample->data && sample->data != lastData ) ) {
		Clear();
		lastSample = sample;
		lastData = sample->data;
	}

	lastDecodeTime = soundSystemLocal.CurrentSoundTime.load();

	int readSamples44k = 0;
	if ( !failed && lastData ) {
		const int shift = sample->DownSampleShift();
		const int sampleOffset = sampleOffset44k >> shift;
		const int sampleCount = sampleCount44k >> shift;

		const int readSamples = sample->objectInfo.format == SOUND_FORMAT_OGG
			? DecodeOGG( sample, sampleOffset, sampleCount, dest )
			: DecodePCM( sample, sampleOffset, sampleCount, dest );
		readSamples44k = readSamples << shift;
	}

	memset( dest + readSamples44k, 0,
		( sampleCount44k - readSamples44k ) * sizeof( dest[0] ) );
}

/*
====================
idSampleDecoder::DecodePCM

Returns the number of samples read.
====================
*/
int idSampleDecoder::DecodePCM( const idSoundSample *sample, int sampleOffset,
	int sampleCount, float *dest ) {
	const int available = int( lastData->samples.size() ) - sampleOffset;
	const int readSamples = Min( sampleCount, available );
	if ( readSamples <= 0 ) {
		return 0;
	}

	// duplicate samples for 44kHz output
	SIMDProcessor->UpSamplePCMTo44kHz( dest,
		lastData->samples.data() + sampleOffset, readSamples,
		sample->objectInfo.nSamplesPerSec, sample->objectInfo.nChannels );

	return readSamples;
}

/*
====================
idSampleDecoder::DecodeOGG

Returns the number of samples read.
====================
*/
int idSampleDecoder::DecodeOGG( const idSoundSample *sample, int sampleOffset,
	int sampleCount, float *dest ) {
	const int channels = sample->objectInfo.nChannels;
	const int shift = sample->DownSampleShift();

	// open OGG file if not yet opened
	if ( !ogg ) {
		int error;
		ogg = stb_vorbis_open_memory( lastData->encoded.data(),
			lastData->encoded.size(), &error, nullptr );
		if ( !ogg ) {
			failed = true;
			return 0;
		}
	}

	// seek to the right offset if necessary
	if ( sampleOffset != lastSampleOffset ) {
		if ( !stb_vorbis_seek( ogg, sampleOffset / channels ) ) {
			failed = true;
			return 0;
		}
	}

	int readSamples = 0;
	while ( sampleCount - readSamples >= channels ) {
		float  decoded[2][MIXBUFFER_SAMPLES];
		float *samples[2] = { decoded[0], decoded[1] };

		int ret = stb_vorbis_get_samples_float( ogg, channels, samples,
			Min(
				( sampleCount - readSamples ) / channels, MIXBUFFER_SAMPLES ) );
		if ( ret == 0 ) {
			// the caller clears what is missing at the end of the stream
			failed = ( stb_vorbis_get_error( ogg ) != VORBIS__no_error );
			break;
		}
		ret *= channels;

		SIMDProcessor->UpSampleOGGTo44kHz( dest + ( readSamples << shift ),
			samples, ret, sample->objectInfo.nSamplesPerSec, channels );

		readSamples += ret;
	}

	lastSampleOffset = sampleOffset + readSamples;

	return readSamples;
}
