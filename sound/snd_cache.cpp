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

#include <algorithm>
#include <cmath>

#include "../idlib/precompiled.h"

#include "snd_local.h"

idSoundCache::idSoundCache()
===================
*/
idSoundCache::idSoundCache() {
	listCache.AssureSize( 1024, nullptr );
	listCache.SetGranularity( 256 );
	insideLevelLoad = false;
}

/*
===================
idSoundCache::~idSoundCache()
===================
*/
idSoundCache::~idSoundCache() {
	listCache.DeleteContents( true );
}

/*
===================
idSoundCache::::GetObject

returns a single cached object pointer
===================
*/
const idSoundSample *idSoundCache::GetObject( const int index ) const {
	if ( index < 0 || index > listCache.Num() ) {
		return nullptr;
	}
	return listCache[index];
}

=======
/*
===================
idSoundCache::FindSound

Adds a sound object to the cache and returns a handle for it.
===================
*/
idSoundSample *idSoundCache::FindSound( const idStr &filename ) {
	idStr fname = filename;
	fname.BackSlashesToSlashes();
	fname.ToLower();

	declManager->MediaPrint( "%s\n", fname.c_str() );

	// check to see if object is already in cache
	const int key = hash.GenerateKey( fname );
	for ( int i = hash.First( key ); i != -1; i = hash.Next( i ) ) {
		idSoundSample *sample = samples[i].get();
		if ( sample->name == fname ) {
			sample->levelLoadReferenced = true;
			if ( sample->purged ) {
				sample->Load();
			}
			return sample;
		}
	}

	// create a new entry
	hash.Add( key, samples.size() );
	samples.push_back( std::make_unique<idSoundSample>() );
	idSoundSample *sample = samples.back().get();

	sample->name = fname;
	sample->levelLoadReferenced = true;

	// this may make it a default sound if it can't be loaded
	sample->Load();

	return sample;
}

/*
===================
idSoundCache::ReloadSounds
===================
*/
void idSoundCache::ReloadSounds( bool force ) {
	for ( const auto &sample : samples ) {
		sample->Reload( force );
	}
}

/*
====================
idSoundCache::BeginLevelLoad

Mark all samples as currently unused, but don't free anything. FindSound marks
the ones that the level uses.
====================
*/
void idSoundCache::BeginLevelLoad() {
	for ( const auto &sample : samples ) {
		if ( com_purgeAll.GetBool() ) {
			sample->PurgeSoundSample();
		}
		sample->levelLoadReferenced = false;
	}
}

/*
====================
idSoundCache::EndLevelLoad

Free all samples marked as unused
====================
*/
void idSoundCache::EndLevelLoad() {
	common->Printf( "----- idSoundCache::EndLevelLoad -----\n" );

	int useCount = 0;
	int purgeCount = 0;

	for ( const auto &sample : samples ) {
		if ( sample->purged ) {
			continue;
		}
		if ( !sample->levelLoadReferenced ) {
			purgeCount += sample->objectMemSize;
			sample->PurgeSoundSample();
		} else {
			useCount += sample->objectMemSize;
		}
	}

	common->Printf( "%5ik referenced\n", useCount / 1024 );
	common->Printf( "%5ik purged\n", purgeCount / 1024 );
	common->Printf( "----------------------------------------\n" );
}

/*
===================
idSoundCache::PrintMemInfo
===================
*/
void idSoundCache::PrintMemInfo( MemInfo_t *mi ) {
	idFile *f = fileSystem->OpenFileWrite( mi->filebase + "_sounds.txt" );
	if ( !f ) {
		return;
	}

	// the biggest first
	std::vector<const idSoundSample *> sorted;
	for ( const auto &sample : samples ) {
		sorted.push_back( sample.get() );
	}
	std::ranges::stable_sort(
		sorted, std::greater{}, &idSoundSample::objectMemSize );

	int total = 0;
	for ( const idSoundSample *sample : sorted ) {
		total += sample->objectMemSize;
		f->Printf( "%s %s\n",
			idStr::FormatNumber( sample->objectMemSize ).c_str(),
			sample->name.c_str() );
	}

	mi->soundAssetsTotal = total;

	f->Printf( "\nTotal sound bytes allocated: %s\n",
		idStr::FormatNumber( total ).c_str() );
	fileSystem->CloseFile( f );
}

/*
==========================================================================

idSoundSample

==========================================================================
*/

/*
===================
idSoundSample::DownSampleShift
===================
*/
int idSoundSample::DownSampleShift() const {
	switch ( objectInfo.nSamplesPerSec ) {
		case 11025: return 2;
		case 22050: return 1;
		default: return 0;
	}
}

/*
===================
idSoundSample::LengthIn44kHzSamples
===================
*/
int idSoundSample::LengthIn44kHzSamples() const {
	return objectSize << DownSampleShift();
}

/*
===================
idSoundSample::SetData

The mixer sees all of the old sound or all of the new one
===================
*/
void idSoundSample::SetData( const waveFormat_t &format, int numSamples,
	soundDataPtr_t newData, bool isDefault ) {
	const idSoundLock lock;

	objectInfo = format;
	objectSize = numSamples;
	objectMemSize = newData->Size();
	data = std::move( newData );
	defaultSound = isDefault;
	purged = false;
}

/*
===================
idSoundSample::MakeDefault
===================
*/
void idSoundSample::MakeDefault() {
	const int   NUM_SAMPLES = MIXBUFFER_SAMPLES * 2;
	soundData_t beep;

	beep.samples.resize( NUM_SAMPLES );
	for ( int i = 0; i < NUM_SAMPLES; i++ ) {
		beep.samples[i] =
			short( sin( idMath::PI * 2 * ( i / 2 ) / 64 ) * 0x4000 );
	}

	SetData( { SOUND_FORMAT_PCM, 1, PRIMARYFREQ, 16 }, NUM_SAMPLES,
		std::make_shared<const soundData_t>( std::move( beep ) ), true );
}

/*
===================
DownSample

Drops every second sample of each channel, to save memory
===================
*/
static soundDataPtr_t DownSample( const soundData_t &data, int channels ) {
	soundData_t half;

	half.samples.resize( data.samples.size() / 2 / channels * channels );
	for ( size_t i = 0; i < half.samples.size(); i++ ) {
		const size_t frame = i / channels, channel = i % channels;
		half.samples[i] = data.samples[frame * 2 * channels + channel];
	}
	return std::make_shared<const soundData_t>( std::move( half ) );
}

/*
===================
idSoundSample::GetNewTimeStamp
===================
*/
ID_TIME_T idSoundSample::GetNewTimeStamp() const {
	ID_TIME_T newTimestamp;

	fileSystem->ReadFile(
		idWaveFile::FindFile( name ), nullptr, &newTimestamp );
	return newTimestamp;
}

/*
===================
idSoundSample::Load

Loads based on name, possibly doing a MakeDefault if necessary
===================
*/
void idSoundSample::Load() {
	timestamp = GetNewTimeStamp();

	idWaveFile file;
	if ( timestamp == FILE_NOT_FOUND_TIMESTAMP || !file.Load( name ) ) {
		common->Warning(
			"Couldn't load sound '%s' using default", name.c_str() );
		MakeDefault();
		return;
	}

	waveFormat_t format = file.GetFormat();

	if ( format.nChannels != 1 && format.nChannels != 2 ) {
		common->Warning( "idSoundSample: %s has %i channels, using default",
			name.c_str(), format.nChannels );
		MakeDefault();
		return;
	}

	if ( format.wBitsPerSample != 16 ) {
		common->Warning(
			"idSoundSample: %s is %dbits, expected 16bits using default",
			name.c_str(), format.wBitsPerSample );
		MakeDefault();
		return;
	}

	if ( format.nSamplesPerSec != 44100 && format.nSamplesPerSec != 22050
		&& format.nSamplesPerSec != 11025 ) {
		common->Warning( "idSoundCache: %s is %dHz, expected 11025, 22050 or "
						 "44100 Hz. Using default",
			name.c_str(), format.nSamplesPerSec );
		MakeDefault();
		return;
	}

	int            numSamples = file.GetNumSamples();
	soundDataPtr_t newData = file.TakeData();

	// optionally convert it to 22kHz to save memory
	if ( idSoundSystemLocal::s_force22kHz.GetBool()
		&& format.format == SOUND_FORMAT_PCM
		&& format.nSamplesPerSec == 44100 ) {
		newData = DownSample( *newData, format.nChannels );
		numSamples = newData->samples.size();
		format.nSamplesPerSec /= 2;
	}

	SetData( format, numSamples, std::move( newData ), false );
}

/*
===================
idSoundSample::PurgeSoundSample

A decoder that is playing it keeps its data until it is done
===================
*/
void idSoundSample::PurgeSoundSample() {
	const idSoundLock lock;

	data = nullptr;
	purged = true;
}

/*
===================
idSoundSample::Reload
===================
*/
void idSoundSample::Reload( bool force ) {
	const ID_TIME_T newTimestamp = GetNewTimeStamp();

	if ( newTimestamp == timestamp && !force ) {
		return; // don't need to reload it
	}

	common->Printf( "reloading %s\n", name.c_str() );
	Load();
}
