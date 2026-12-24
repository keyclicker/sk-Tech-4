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

/*
==================
idSoundWorldLocal::Init
==================
*/
void idSoundWorldLocal::Init( idRenderWorld *renderWorld ) {
	rw = renderWorld;
	writeDemo = nullptr;

	listenerAxis.Identity();
	listenerPos.Zero();
	listenerPrivateId = 0;
	listenerQU.Zero();
	listenerArea = 0;
	listenerAreaName = "Undefined";
	listenerEnvironmentID = -2;

	gameMsec = 0;
	game44kHz = 0;
	pause44kHz = -1;
	lastAVI44kHz = 0;

	for ( int i = 0; i < SOUND_MAX_CLASSES; i++ ) {
		soundClassFade[i].Clear();
	}

	// fill in the 0 index spot
	idSoundEmitterLocal *placeHolder = new idSoundEmitterLocal;
	emitters.Append( placeHolder );

	fpa[0] = fpa[1] = fpa[2] = fpa[3] = fpa[4] = fpa[5] = nullptr;

	aviDemoPath = "";
	aviDemoName = "";

	localSound = nullptr;

	slowmoActive = false;
	slowmoSpeed = 0;
	enviroSuitActive = false;
}

/*
===============
idSoundWorldLocal::idSoundWorldLocal
===============
*/
idSoundWorldLocal::idSoundWorldLocal() = default;

/*
===============
idSoundWorldLocal::~idSoundWorldLocal
===============
*/
idSoundWorldLocal::~idSoundWorldLocal() {
	Shutdown();
}

/*
===============
idSoundWorldLocal::Shutdown

  this is called from the main thread
===============
*/
void idSoundWorldLocal::Shutdown() {
	if ( soundSystemLocal.currentSoundWorld == this ) {
		// the mixer is done with it when this returns
		soundSystemLocal.SetPlayingSoundWorld( nullptr );
	}

	AVIClose();

	emitters.DeleteContents( true );
	localSound = nullptr;
}

/*
===================
idSoundWorldLocal::ClearAllSoundEmitters
===================
*/
void idSoundWorldLocal::ClearAllSoundEmitters() {
	AVIClose();

	const idSoundLock lock;

	for ( int i = 0; i < emitters.Num(); i++ ) {
		emitters[i]->Clear();
	}
	localSound = nullptr;
}

/*
===================
idSoundWorldLocal::AllocLocalSoundEmitter
===================
*/
idSoundEmitterLocal *idSoundWorldLocal::AllocLocalSoundEmitter() {
	int                  i, index;
	idSoundEmitterLocal *def = nullptr;

	index = -1;

	// never use the 0 index spot

	for ( i = 1; i < emitters.Num(); i++ ) {
		def = emitters[i];

		// check for a completed and freed spot
		if ( def->removeStatus >= REMOVE_STATUS_SAMPLEFINISHED ) {
			index = i;
			if ( idSoundSystemLocal::s_showStartSound.GetInteger() ) {
				common->Printf( "sound: recycling sound def %d\n", i );
			}
			break;
		}
	}

	// we need to protect this from the async thread
	const idSoundLock lock;

	if ( index == -1 ) {
		// append a brand new one
		def = new idSoundEmitterLocal;
		index = emitters.Append( def );

		if ( idSoundSystemLocal::s_showStartSound.GetInteger() ) {
			common->Printf( "sound: appended new sound def %d\n", index );
		}
	}

	def->Clear();
	def->index = index;
	def->removeStatus = REMOVE_STATUS_ALIVE;
	def->soundWorld = this;

	return def;
}

/*
===================
idSoundWorldLocal::AllocSoundEmitter

  this is called from the main thread
===================
*/
idSoundEmitter *idSoundWorldLocal::AllocSoundEmitter() {
	idSoundEmitterLocal *emitter = AllocLocalSoundEmitter();

	if ( idSoundSystemLocal::s_showStartSound.GetInteger() ) {
		common->Printf( "AllocSoundEmitter = %i\n", emitter->index );
	}
	if ( writeDemo ) {
		writeDemo->WriteInt( DS_SOUND );
		writeDemo->WriteInt( SCMD_ALLOC_EMITTER );
		writeDemo->WriteInt( emitter->index );
	}

	return emitter;
}

/*
===================
idSoundWorldLocal::StartWritingDemo

  this is called from the main thread
===================
*/
void idSoundWorldLocal::StartWritingDemo( idDemoFile *demo ) {
	writeDemo = demo;

	writeDemo->WriteInt( DS_SOUND );
	writeDemo->WriteInt( SCMD_STATE );

	// use the normal save game code to archive all the emitters
	WriteToSaveGame( writeDemo );
}

/*
===================
idSoundWorldLocal::StopWritingDemo

  this is called from the main thread
===================
*/
void idSoundWorldLocal::StopWritingDemo() {
	writeDemo = nullptr;
}

/*
===================
idSoundWorldLocal::EmitterFromDemo

  the file can be damaged
===================
*/
idSoundEmitterLocal *idSoundWorldLocal::EmitterFromDemo(
	idDemoFile *readDemo ) {
	int index = 0;

	readDemo->ReadInt( index );
	if ( index < 1 || index >= emitters.Num() ) {
		common->Error( "idSoundWorldLocal::ProcessDemoCommand: bad "
					   "emitter number" );
	}
	return emitters[index];
}

/*
===================
idSoundWorldLocal::ProcessDemoCommand

  this is called from the main thread
===================
*/
void idSoundWorldLocal::ProcessDemoCommand( idDemoFile *readDemo ) {
	int                  index;
	idSoundEmitterLocal *def;

	if ( !readDemo ) {
		return;
	}

	int dc;

	if ( !readDemo->ReadInt( dc ) ) {
		return;
	}

	switch ( (soundDemoCommand_t)dc ) {
		case SCMD_STATE:
			ReadFromSaveGame( readDemo );
			UnPause();
			break;
		case SCMD_PLACE_LISTENER: {
			idVec3 origin;
			idMat3 axis;
			int    listenerId;
			int    gameTime;

			readDemo->ReadVec3( origin );
			readDemo->ReadMat3( axis );
			readDemo->ReadInt( listenerId );
			readDemo->ReadInt( gameTime );

			PlaceListener( origin, axis, listenerId, gameTime, "" );
		}; break;
		case SCMD_ALLOC_EMITTER: {
			index = 0;
			readDemo->ReadInt( index );
			if ( index < 1 || index > emitters.Num() ) {
				common->Error( "idSoundWorldLocal::ProcessDemoCommand: bad "
							   "emitter number" );
			}

			const idSoundLock lock;

			if ( index == emitters.Num() ) {
				// append a brand new one
				emitters.Append( new idSoundEmitterLocal );
			}
			def = emitters[index];
			def->Clear();
			def->index = index;
			def->removeStatus = REMOVE_STATUS_ALIVE;
			def->soundWorld = this;
		} break;
		case SCMD_FREE: {
			int immediate;

			def = EmitterFromDemo( readDemo );
			readDemo->ReadInt( immediate );
			def->Free( immediate != 0 );
		} break;
		case SCMD_UPDATE: {
			idVec3             origin;
			int                listenerId;
			soundShaderParms_t parms;

			def = EmitterFromDemo( readDemo );
			readDemo->ReadVec3( origin );
			readDemo->ReadInt( listenerId );
			ReadSoundShaderParms( readDemo, &parms );
			def->UpdateEmitter( origin, listenerId, &parms );
		} break;
		case SCMD_START: {
			const idSoundShader *shader;
			int                  channel;
			float                diversity;
			int                  shaderFlags;

			def = EmitterFromDemo( readDemo );
			shader = declManager->FindSound( readDemo->ReadHashString() );
			readDemo->ReadInt( channel );
			readDemo->ReadFloat( diversity );
			readDemo->ReadInt( shaderFlags );
			def->StartSound(
				shader, (s_channelType)channel, diversity, shaderFlags );
		} break;
		case SCMD_MODIFY: {
			int                channel;
			soundShaderParms_t parms;

			def = EmitterFromDemo( readDemo );
			readDemo->ReadInt( channel );
			ReadSoundShaderParms( readDemo, &parms );
			def->ModifySound( (s_channelType)channel, &parms );
		} break;
		case SCMD_STOP: {
			int channel;

			def = EmitterFromDemo( readDemo );
			readDemo->ReadInt( channel );
			def->StopSound( (s_channelType)channel );
		} break;
		case SCMD_FADE: {
			int   channel;
			float to, over;

			def = EmitterFromDemo( readDemo );
			readDemo->ReadInt( channel );
			readDemo->ReadFloat( to );
			readDemo->ReadFloat( over );
			def->FadeSound( (s_channelType)channel, to, over );
		} break;
	}
}

/*
===================
idSoundWorldLocal::CurrentShakeAmplitudeForPosition

  this is called from the main thread
===================
*/
float idSoundWorldLocal::CurrentShakeAmplitudeForPosition(
	const int time, const idVec3 &listererPosition ) {
	float amp = 0.0f;
	int   localTime;

	if ( idSoundSystemLocal::s_constantAmplitude.GetFloat() >= 0.0f ) {
		return 0.0f;
	}

	localTime = soundSystemLocal.GetCurrent44kHzTime();

	for ( int i = 1; i < emitters.Num(); i++ ) {
		idSoundEmitterLocal *sound = emitters[i];
		if ( !sound->hasShakes ) {
			continue;
		}
		amp += FindAmplitude(
			sound, localTime, &listererPosition, SCHANNEL_ANY, true );
	}
	return amp;
}

/*
===================
idSoundWorldLocal::MixLoop

Sum all sound contributions into finalMixBuffer, an unclamped float buffer
holding all output channels.  MIXBUFFER_SAMPLES samples will be created, with
each sample consisting of 2 or 6 floats depending on numSpeakers.

this is normally called from the sound thread, but also from the main thread
for AVIdemo writing
===================
*/
void idSoundWorldLocal::MixLoop(
	int current44kHz, int numSpeakers, float *finalMixBuffer ) {
	int                  i, j;
	idSoundEmitterLocal *sound;

	// if noclip flying outside the world, leave silence
	if ( listenerArea == -1 ) {
		return;
	}

	// debugging option to mute all but a single soundEmitter
	if ( idSoundSystemLocal::s_singleEmitter.GetInteger() > 0
		&& idSoundSystemLocal::s_singleEmitter.GetInteger() < emitters.Num() ) {
		sound = emitters[idSoundSystemLocal::s_singleEmitter.GetInteger()];

		if ( sound && sound->playing ) {
			// run through all the channels
			for ( j = 0; j < SOUND_MAX_CHANNELS; j++ ) {
				idSoundChannel *chan = &sound->channels[j];

				// see if we have a sound triggered on this channel
				if ( !chan->triggerState ) {
					continue;
				}

				AddChannelContribution(
					sound, chan, current44kHz, numSpeakers, finalMixBuffer );
			}
		}
		return;
	}

	for ( i = 1; i < emitters.Num(); i++ ) {
		sound = emitters[i];

		if ( !sound ) {
			continue;
		}
		// if no channels are active, do nothing
		if ( !sound->playing ) {
			continue;
		}
		// run through all the channels
		for ( j = 0; j < SOUND_MAX_CHANNELS; j++ ) {
			idSoundChannel *chan = &sound->channels[j];

			// see if we have a sound triggered on this channel
			if ( !chan->triggerState ) {
				continue;
			}

			AddChannelContribution(
				sound, chan, current44kHz, numSpeakers, finalMixBuffer );
		}
	}

	if ( enviroSuitActive ) {
		soundSystemLocal.DoEnviroSuit(
			finalMixBuffer, MIXBUFFER_SAMPLES, numSpeakers );
	}
}

//============================================================================

/*
===================
idSoundWorldLocal::AVIOpen

    this is called by the main thread
===================
*/
void idSoundWorldLocal::AVIOpen( const char *path, const char *name ) {
	aviDemoPath = path;
	aviDemoName = name;

	lastAVI44kHz = game44kHz - game44kHz % MIXBUFFER_SAMPLES;

	// with a file open the async thread leaves the mixing to AVIUpdate
	const idSoundLock lock;

	if ( soundSystemLocal.NumSpeakers() == 6 ) {
		fpa[0] =
			fileSystem->OpenFileWrite( aviDemoPath + "channel_51_left.raw" );
		fpa[1] =
			fileSystem->OpenFileWrite( aviDemoPath + "channel_51_right.raw" );
		fpa[2] =
			fileSystem->OpenFileWrite( aviDemoPath + "channel_51_center.raw" );
		fpa[3] =
			fileSystem->OpenFileWrite( aviDemoPath + "channel_51_lfe.raw" );
		fpa[4] = fileSystem->OpenFileWrite(
			aviDemoPath + "channel_51_backleft.raw" );
		fpa[5] = fileSystem->OpenFileWrite(
			aviDemoPath + "channel_51_backright.raw" );
	} else {
		fpa[0] = fileSystem->OpenFileWrite( aviDemoPath + "channel_left.raw" );
		fpa[1] = fileSystem->OpenFileWrite( aviDemoPath + "channel_right.raw" );
	}

	soundSystemLocal.SetMute( true );
}

/*
===================
idSoundWorldLocal::AVIUpdate

this is called by the main thread
writes one block of sound samples if enough time has passed
This can be used to write wave files even if no sound hardware exists
===================
*/
void idSoundWorldLocal::AVIUpdate() {
	if ( game44kHz - lastAVI44kHz < MIXBUFFER_SAMPLES ) {
		return;
	}

	const int           numSpeakers = soundSystemLocal.NumSpeakers();
	alignas( 16 ) float mix[MIXBUFFER_SAMPLES * 6];

	SIMDProcessor->Memset(
		mix, 0, MIXBUFFER_SAMPLES * sizeof( float ) * numSpeakers );

	MixLoop( lastAVI44kHz, numSpeakers, mix );

	for ( int i = 0; i < numSpeakers; i++ ) {
		short outD[MIXBUFFER_SAMPLES];

		for ( int j = 0; j < MIXBUFFER_SAMPLES; j++ ) {
			float s = mix[j * numSpeakers + i];
			if ( s < -32768.0f ) {
				outD[j] = -32768;
			} else if ( s > 32767.0f ) {
				outD[j] = 32767;
			} else {
				outD[j] = idMath::FtoiFast( s );
			}
		}
		// write to file
		if ( fpa[i] ) {
			fpa[i]->Write( outD, MIXBUFFER_SAMPLES * sizeof( short ) );
		}
	}

	lastAVI44kHz += MIXBUFFER_SAMPLES;
}

/*
===================
idSoundWorldLocal::AVIClose
===================
*/
void idSoundWorldLocal::AVIClose() {
	if ( !fpa[0] ) {
		return;
	}

	// make sure the final block is written
	game44kHz += MIXBUFFER_SAMPLES;
	AVIUpdate();
	game44kHz -= MIXBUFFER_SAMPLES;

	{
		const idSoundLock lock;
		for ( idFile *&file : fpa ) {
			fileSystem->CloseFile( file );
			file = nullptr;
		}
	}

	if ( soundSystemLocal.NumSpeakers() == 2 ) {
		AVIWriteWave();
	}
	soundSystemLocal.SetMute( false );
}

/*
===================
idSoundWorldLocal::AVIWriteWave

makes one .wav of the files of both channels
===================
*/
void idSoundWorldLocal::AVIWriteWave() {
	std::vector<short> channels[2];
	const idStr        names[2] = { aviDemoPath + "channel_left.raw",
			   aviDemoPath + "channel_right.raw" };

	for ( int i = 0; i < 2; i++ ) {
		idFile *f = fileSystem->OpenFileRead( names[i] );
		if ( !f ) {
			common->Warning( "Couldn't open %s", names[i].c_str() );
			return;
		}
		channels[i].resize( f->Length() / sizeof( short ) );
		f->Read( channels[i].data(), channels[i].size() * sizeof( short ) );
		fileSystem->CloseFile( f );
	}

	const idStr name = aviDemoPath + aviDemoName + ".wav";
	idFile     *f = fileSystem->OpenFileWrite( name );
	if ( !f ) {
		common->Warning( "Couldn't write %s", name.c_str() );
		return;
	}

	const int numFrames = Min( channels[0].size(), channels[1].size() );
	const int FRAME_SIZE = 2 * sizeof( short );
	const int dataSize = numFrames * FRAME_SIZE;

	f->Write( "RIFF", 4 );
	f->WriteInt( 36 + dataSize );
	f->Write( "WAVE", 4 );

	f->Write( "fmt ", 4 );
	f->WriteInt( 16 );
	f->WriteShort( 1 ); // PCM
	f->WriteShort( 2 ); // channels
	f->WriteInt( PRIMARYFREQ );
	f->WriteInt( PRIMARYFREQ * FRAME_SIZE );
	f->WriteShort( FRAME_SIZE );
	f->WriteShort( 16 ); // bits per sample

	f->Write( "data", 4 );
	f->WriteInt( dataSize );
	for ( int i = 0; i < numFrames; i++ ) {
		f->WriteShort( channels[0][i] );
		f->WriteShort( channels[1][i] );
	}
	fileSystem->CloseFile( f );

	fileSystem->RemoveFile( names[0] );
	fileSystem->RemoveFile( names[1] );
}

//============================================================================

/*
===================
idSoundWorldLocal::ResolveOrigin

Find out of the sound is completely occluded by a closed door portal, or
the virtual sound origin position at the portal closest to the listener.
  this is called by the main thread

dist is the distance from the orignial sound origin to the current portal that
enters soundArea def->distance is the distance we are trying to reduce.

If there is no path through open portals from the sound to the listener,
def->distance will remain set at maxDistance
===================
*/
static const int MAX_PORTAL_TRACE_DEPTH = 10;

void idSoundWorldLocal::ResolveOrigin( const int stackDepth,
	const soundPortalTrace_t *prevStack, const int soundArea, const float dist,
	const idVec3 &soundOrigin, idSoundEmitterLocal *def ) {
	if ( dist >= def->distance ) {
		// we can't possibly hear the sound through this chain of portals
		return;
	}

	if ( soundArea == listenerArea ) {
		float fullDist = dist + ( soundOrigin - listenerQU ).LengthFast();
		if ( fullDist < def->distance ) {
			def->distance = fullDist;
			def->spatializedOrigin = soundOrigin;
		}
		return;
	}

	if ( stackDepth == MAX_PORTAL_TRACE_DEPTH ) {
		// don't spend too much time doing these calculations in big maps
		return;
	}

	soundPortalTrace_t newStack;
	newStack.portalArea = soundArea;
	newStack.prevStack = prevStack;

	int numPortals = rw->NumPortalsInArea( soundArea );
	for ( int p = 0; p < numPortals; p++ ) {
		exitPortal_t re = rw->GetPortal( soundArea, p );

		float occlusionDistance = 0;

		// air blocking windows will block sound like closed doors
		if ( ( re.blockingBits & ( PS_BLOCK_VIEW | PS_BLOCK_AIR ) ) ) {
			// we could just completely cut sound off, but reducing the volume
			// works better continue;
			occlusionDistance =
				idSoundSystemLocal::s_doorDistanceAdd.GetFloat();
		}

		// what area are we about to go look at
		int otherArea = re.areas[0];
		if ( re.areas[0] == soundArea ) {
			otherArea = re.areas[1];
		}

		// if this area is already in our portal chain, don't bother looking
		// into it
		const soundPortalTrace_t *prev;
		for ( prev = prevStack; prev; prev = prev->prevStack ) {
			if ( prev->portalArea == otherArea ) {
				break;
			}
		}
		if ( prev ) {
			continue;
		}

		// pick a point on the portal to serve as our virtual sound origin
		idVec3 source;

		idPlane pl;
		re.w->GetPlane( pl );

		float  scale;
		idVec3 dir = listenerQU - soundOrigin;
		if ( !pl.RayIntersection( soundOrigin, dir, scale ) ) {
			source = re.w->GetCenter();
		} else {
			source = soundOrigin + scale * dir;

			// if this point isn't inside the portal edges, slide it in
			for ( int i = 0; i < re.w->GetNumPoints(); i++ ) {
				int    j = ( i + 1 ) % re.w->GetNumPoints();
				idVec3 edgeDir =
					( *( re.w ) )[j].ToVec3() - ( *( re.w ) )[i].ToVec3();
				idVec3 edgeNormal;

				edgeNormal.Cross( pl.Normal(), edgeDir );

				idVec3 fromVert = source - ( *( re.w ) )[j].ToVec3();

				float d = edgeNormal * fromVert;
				if ( d > 0 ) {
					// move it in
					float div = edgeNormal.Normalize();
					d /= div;

					source -= d * edgeNormal;
				}
			}
		}

		idVec3 tlen = source - soundOrigin;
		float  tlenLength = tlen.LengthFast();

		ResolveOrigin( stackDepth + 1, &newStack, otherArea,
			dist + tlenLength + occlusionDistance, source, def );
	}
}

/*
===================
idSoundWorldLocal::PlaceListener

  this is called by the main thread
===================
*/
void idSoundWorldLocal::PlaceListener( const idVec3 &origin, const idMat3 &axis,
	const int listenerId, const int gameTime, const idStr &areaName ) {
	int current44kHzTime;

	if ( !soundSystemLocal.isInitialized ) {
		return;
	}

	if ( pause44kHz >= 0 ) {
		return;
	}

	if ( writeDemo ) {
		writeDemo->WriteInt( DS_SOUND );
		writeDemo->WriteInt( SCMD_PLACE_LISTENER );
		writeDemo->WriteVec3( origin );
		writeDemo->WriteMat3( axis );
		writeDemo->WriteInt( listenerId );
		writeDemo->WriteInt( gameTime );
	}

	current44kHzTime = soundSystemLocal.GetCurrent44kHzTime();

	// we usually expect gameTime to be increasing by 16 or 32 msec, but when
	// a cinematic is fast-forward skipped through, it can jump by a significant
	// amount, while the hardware 44kHz position will not have changed
	// accordingly, which would make sounds (like long character speaches)
	// continue from the old time.  Fix this by killing all non-looping sounds
	if ( gameTime > gameMsec + 500 ) {
		OffsetSoundTime( -( gameTime - gameMsec ) * 0.001f * 44100.0f );
	}

	gameMsec = gameTime;
	if ( fpa[0] ) {
		// exactly 30 fps so the wave file can be used for exact video frames
		game44kHz = idMath::FtoiFast(
			gameMsec * ( ( 1000.0f / 60.0f ) / 16.0f ) * 0.001f * 44100.0f );
	} else {
		// the normal 16 msec / frame
		game44kHz = idMath::FtoiFast( gameMsec * 0.001f * 44100.0f );
	}

	listenerPrivateId = listenerId;

	listenerQU = origin;                   // Doom units
	listenerPos = origin * DOOM_TO_METERS; // meters
	listenerAxis = axis;
	listenerAreaName = areaName;
	listenerAreaName.ToLower();

	if ( rw ) {
		listenerArea = rw->PointInArea( listenerQU ); // where are we?
	} else {
		listenerArea = 0;
	}

	if ( listenerArea < 0 ) {
		return;
	}

	ForegroundUpdate( current44kHzTime );
}

/*
==================
idSoundWorldLocal::DrawEmitter

  shows where a sound comes from and what it plays
==================
*/
void idSoundWorldLocal::DrawEmitter( const idSoundEmitterLocal *def ) const {
	const float vis = ( 1.0f - ( def->distance / def->maxDistance ) );

	// draw a box
	rw->DebugBounds( idVec4( vis, 0.25f, vis, vis ),
		idBounds( vec3_origin ).Expand( 10.0f ), def->origin );

	// draw an arrow to the audible position, possible a portal center
	if ( def->origin != def->spatializedOrigin ) {
		rw->DebugArrow( colorRed, def->origin, def->spatializedOrigin, 4 );
	}

	// draw the index
	idVec3 textPos = def->origin;
	textPos[2] -= 8;
	rw->DrawText( va( "%i", def->index ), textPos, 0.1f, idVec4( 1, 0, 0, 1 ),
		listenerAxis );
	textPos[2] += 8;

	// and each channel that has a sound triggered
	for ( const idSoundChannel &chan : def->channels ) {
		if ( !chan.triggerState || !chan.soundShader || !chan.leadinSample ) {
			continue;
		}

		rw->DrawText(
			va( "%s (%i/%i %i/%i)%s", chan.soundShader->GetName(),
				(int)def->distance, (int)def->realDistance,
				(int)chan.parms.minDistance, (int)chan.parms.maxDistance,
				chan.leadinSample->defaultSound ? "(DEFAULTED)" : "" ),
			textPos, 0.1f, idVec4( 1, 0, 0, 1 ), listenerAxis );
		textPos[2] += 8;
	}
}

/*
==================
idSoundWorldLocal::UpdateEmitters

  finishes the sounds that are over, and finds out where the others are heard
  from
==================
*/
void idSoundWorldLocal::UpdateEmitters( int current44kHzTime ) {
	const int drawSounds = idSoundSystemLocal::s_drawSounds.GetInteger();

	const idSoundLock lock;

	//
	// check to see if each sound is visible or not
	// speed up by checking maxdistance to origin
	// although the sound may still need to play if it has
	// just become occluded so it can ramp down to 0
	//
	for ( int i = 1; i < emitters.Num(); i++ ) {
		idSoundEmitterLocal *def = emitters[i];

		if ( def->removeStatus >= REMOVE_STATUS_SAMPLEFINISHED ) {
			continue;
		}

		// see if our last channel just finished
		def->CheckForCompletion( current44kHzTime );

		if ( !def->playing ) {
			continue;
		}

		// update virtual origin / distance, etc
		def->Spatialize( listenerPos, listenerArea, rw );

		// per-sound debug options
		if ( rw && drawSounds
			&& ( drawSounds > 1 || def->distance < def->maxDistance ) ) {
			DrawEmitter( def );
		}
	}
}

/*
==================
idSoundWorldLocal::ForegroundUpdate
==================
*/
void idSoundWorldLocal::ForegroundUpdate( int current44kHzTime ) {
	if ( !soundSystemLocal.isInitialized ) {
		return;
	}

	// if we are recording an AVI demo, don't use hardware time
	UpdateEmitters( fpa[0] ? lastAVI44kHz : current44kHzTime );

	//
	// the sound meter
	//
	if ( idSoundSystemLocal::s_showLevelMeter.GetInteger() ) {
		const idMaterial *gui = declManager->FindMaterial(
			"guis/assets/soundmeter/audiobg", false );
		if ( gui ) {
			const shaderStage_t *foo = gui->GetStage( 0 );
			if ( !foo->texture.cinematic ) {
				( (shaderStage_t *)foo )->texture.cinematic = new idSndWindow;
			}
		}
	}

	//
	// optionally dump out the generated sound
	//
	if ( fpa[0] ) {
		AVIUpdate();
	}
}

/*
===================
idSoundWorldLocal::OffsetSoundTime
===================
*/
void idSoundWorldLocal::OffsetSoundTime( int offset44kHz ) {
	int i, j;

	for ( i = 0; i < emitters.Num(); i++ ) {
		if ( emitters[i] == nullptr ) {
			continue;
		}
		for ( j = 0; j < SOUND_MAX_CHANNELS; j++ ) {
			idSoundChannel *chan = &emitters[i]->channels[j];

			if ( !chan->triggerState ) {
				continue;
			}

			chan->trigger44kHzTime += offset44kHz;
		}
	}
}

/*
===================
idSoundWorldLocal::WriteToSaveGame
===================
*/
void idSoundWorldLocal::WriteToSaveGame( idFile *savefile ) {
	int         i, j, num, currentSoundTime;
	const char *name;

	// the game soundworld is always paused at this point, save that time down
	if ( pause44kHz > 0 ) {
		currentSoundTime = pause44kHz;
	} else {
		currentSoundTime = soundSystemLocal.GetCurrent44kHzTime();
	}

	// write listener data
	savefile->WriteVec3( listenerQU );
	savefile->WriteMat3( listenerAxis );
	savefile->WriteInt( listenerPrivateId );
	savefile->WriteInt( gameMsec );
	savefile->WriteInt( game44kHz );
	savefile->WriteInt( currentSoundTime );

	num = emitters.Num();
	savefile->WriteInt( num );

	for ( i = 1; i < emitters.Num(); i++ ) {
		idSoundEmitterLocal *def = emitters[i];

		if ( def->removeStatus != REMOVE_STATUS_ALIVE ) {
			int skip = -1;
			savefile->Write( &skip, sizeof( skip ) );
			continue;
		}

		savefile->WriteInt( i );

		// Write the emitter data
		savefile->WriteVec3( def->origin );
		savefile->WriteInt( def->listenerId );
		WriteSoundShaderParms( savefile, &def->parms );
		savefile->WriteFloat( def->amplitude );
		savefile->WriteInt( def->ampTime );
		for ( int k = 0; k < SOUND_MAX_CHANNELS; k++ ) {
			WriteToSaveGameSoundChannel( savefile, &def->channels[k] );
		}
		savefile->WriteFloat( def->distance );
		savefile->WriteBool( def->hasShakes );
		savefile->WriteInt( def->lastValidPortalArea );
		savefile->WriteFloat( def->maxDistance );
		savefile->WriteBool( def->playing );
		savefile->WriteFloat( def->realDistance );
		savefile->WriteInt( def->removeStatus );
		savefile->WriteVec3( def->spatializedOrigin );

		// write the channel data
		for ( j = 0; j < SOUND_MAX_CHANNELS; j++ ) {
			idSoundChannel *chan = &def->channels[j];

			// Write out any sound commands for this def
			if ( chan->triggerState && chan->soundShader
				&& chan->leadinSample ) {
				savefile->WriteInt( j );

				// write the pointers out separately
				name = chan->soundShader->GetName();
				savefile->WriteString( name );

				name = chan->leadinSample->name;
				savefile->WriteString( name );
			}
		}

		// End active channels with -1
		int end = -1;
		savefile->WriteInt( end );
	}

	// new in Doom3 v1.2
	savefile->Write( &slowmoActive, sizeof( slowmoActive ) );
	savefile->Write( &slowmoSpeed, sizeof( slowmoSpeed ) );
	savefile->Write( &enviroSuitActive, sizeof( enviroSuitActive ) );
}

/*
 ===================
 idSoundWorldLocal::WriteSoundShaderParms
 ===================
 */
void idSoundWorldLocal::WriteSoundShaderParms(
	idFile *file, const soundShaderParms_t *parms ) {
	file->WriteFloat( parms->minDistance );
	file->WriteFloat( parms->maxDistance );
	file->WriteFloat( parms->volume );
	file->WriteFloat( parms->shakes );
	file->WriteInt( parms->soundShaderFlags );
	file->WriteInt( parms->soundClass );
}

/*
 ===================
 idSoundWorldLocal::WriteToSaveGameSoundChannel
 ===================
 */
void idSoundWorldLocal::WriteToSaveGameSoundChannel(
	idFile *saveGame, const idSoundChannel *ch ) {
	saveGame->WriteBool( ch->triggerState );
	saveGame->WriteUnsignedChar( 0 );
	saveGame->WriteUnsignedChar( 0 );
	saveGame->WriteUnsignedChar( 0 );
	saveGame->WriteInt( ch->trigger44kHzTime );
	saveGame->WriteInt( ch->triggerGame44kHzTime );
	WriteSoundShaderParms( saveGame, &ch->parms );
	saveGame->WriteInt( 0 /* ch->leadinSample */ );
	saveGame->WriteInt( ch->triggerChannel );
	saveGame->WriteInt( 0 /* ch->soundShader */ );
	saveGame->WriteInt( 0 /* ch->decoder */ );
	saveGame->WriteFloat( ch->diversity );
	saveGame->WriteFloat( ch->lastVolume );
	for ( int m = 0; m < 6; m++ ) {
		saveGame->WriteFloat( ch->lastV[m] );
	}
	saveGame->WriteInt( ch->channelFade.fadeStart44kHz );
	saveGame->WriteInt( ch->channelFade.fadeEnd44kHz );
	saveGame->WriteFloat( ch->channelFade.fadeStartVolume );
	saveGame->WriteFloat( ch->channelFade.fadeEndVolume );
}

/*
===================
idSoundWorldLocal::ReadFromSaveGame
===================
*/
void idSoundWorldLocal::ReadFromSaveGame( idFile *savefile ) {
	int                  i, num, handle, listenerId, gameTime, channel;
	int                  savedSoundTime, currentSoundTime, soundTimeOffset;
	idSoundEmitterLocal *def;
	idVec3               origin;
	idMat3               axis;
	idStr                soundShader;
	bool                 playing = false;

	ClearAllSoundEmitters();

	savefile->ReadVec3( origin );
	savefile->ReadMat3( axis );
	savefile->ReadInt( listenerId );
	savefile->ReadInt( gameTime );
	savefile->ReadInt( game44kHz );
	savefile->ReadInt( savedSoundTime );

	// we will adjust the sound starting times from those saved with the demo
	currentSoundTime = soundSystemLocal.GetCurrent44kHzTime();
	soundTimeOffset = currentSoundTime - savedSoundTime;

	// at the end of the level load we unpause the sound world and adjust the
	// sound starting times once more
	pause44kHz = currentSoundTime;

	// place listener
	PlaceListener( origin, axis, listenerId, gameTime, "Undefined" );

	// make sure there are enough
	// slots to read the saveGame in.  We don't shrink the list
	// if there are extras.
	savefile->ReadInt( num );

	while ( emitters.Num() < num ) {
		const idSoundLock lock;

		def = new idSoundEmitterLocal;
		def->index = emitters.Append( def );
		def->soundWorld = this;
	}

	// read in the state
	for ( i = 1; i < num; i++ ) {
		savefile->ReadInt( handle );
		if ( handle < 0 ) {
			continue;
		}
		if ( handle != i ) {
			common->Error(
				"idSoundWorldLocal::ReadFromSaveGame: index mismatch" );
		}
		def = emitters[i];

		def->removeStatus = REMOVE_STATUS_ALIVE;

		savefile->ReadVec3( def->origin );
		savefile->ReadInt( def->listenerId );
		ReadSoundShaderParms( savefile, &def->parms );
		savefile->ReadFloat( def->amplitude );
		savefile->ReadInt( def->ampTime );
		for ( int k = 0; k < SOUND_MAX_CHANNELS; k++ ) {
			ReadFromSaveGameSoundChannel( savefile, &def->channels[k] );
		}
		savefile->ReadFloat( def->distance );
		savefile->ReadBool( def->hasShakes );
		savefile->ReadInt( def->lastValidPortalArea );
		savefile->ReadFloat( def->maxDistance );
		savefile->ReadBool( playing );
		savefile->ReadFloat( def->realDistance );

		int removeStatus;
		savefile->ReadInt( removeStatus );
		def->removeStatus = static_cast<removeStatus_t>( removeStatus );

		savefile->ReadVec3( def->spatializedOrigin );

		// read the individual channels
		savefile->ReadInt( channel );

		while ( channel >= 0 ) {
			if ( channel >= SOUND_MAX_CHANNELS ) {
				common->Error( "idSoundWorldLocal::ReadFromSaveGame: channel "
							   ">= SOUND_MAX_CHANNELS" );
			}

			idSoundChannel *chan = &def->channels[channel];

			if ( !chan->decoder ) {
				// The pointer in the save file is not valid, so we grab a new
				// one
				chan->decoder = std::make_unique<idSampleDecoder>();
			}

			savefile->ReadString( soundShader );
			chan->soundShader = declManager->FindSound( soundShader );

			savefile->ReadString( soundShader );
			// load savegames with s_noSound 1
			if ( soundSystemLocal.soundCache ) {
				chan->leadinSample =
					soundSystemLocal.soundCache->FindSound( soundShader );
			} else {
				chan->leadinSample = nullptr;
			}

			// adjust the hardware start time
			chan->trigger44kHzTime += soundTimeOffset;

			// adjust the hardware fade time
			if ( chan->channelFade.fadeStart44kHz != 0 ) {
				chan->channelFade.fadeStart44kHz += soundTimeOffset;
				chan->channelFade.fadeEnd44kHz += soundTimeOffset;
			}

			// next command
			savefile->ReadInt( channel );
		}

		// the mixer looks at it from here on
		const idSoundLock lock;
		def->playing = playing;
	}

	if ( session->GetSaveGameVersion() >= 17 ) {
		savefile->Read( &slowmoActive, sizeof( slowmoActive ) );
		savefile->Read( &slowmoSpeed, sizeof( slowmoSpeed ) );
		savefile->Read( &enviroSuitActive, sizeof( enviroSuitActive ) );
	} else {
		slowmoActive = false;
		slowmoSpeed = 0;
		enviroSuitActive = false;
	}
}

/*
 ===================
 idSoundWorldLocal::ReadSoundShaderParms
 ===================
 */
void idSoundWorldLocal::ReadSoundShaderParms(
	idFile *file, soundShaderParms_t *parms ) {
	file->ReadFloat( parms->minDistance );
	file->ReadFloat( parms->maxDistance );
	file->ReadFloat( parms->volume );
	file->ReadFloat( parms->shakes );
	file->ReadInt( parms->soundShaderFlags );
	file->ReadInt( parms->soundClass );

	// indexes the fades of the classes
	parms->soundClass =
		idMath::ClampInt( 0, SOUND_MAX_CLASSES - 1, parms->soundClass );
}

/*
 ===================
 idSoundWorldLocal::ReadFromSaveGameSoundChannel
 ===================
 */
void idSoundWorldLocal::ReadFromSaveGameSoundChannel(
	idFile *saveGame, idSoundChannel *ch ) {
	saveGame->ReadBool( ch->triggerState );
	char tmp;
	int  i;
	saveGame->ReadChar( tmp );
	saveGame->ReadChar( tmp );
	saveGame->ReadChar( tmp );
	saveGame->ReadInt( ch->trigger44kHzTime );
	saveGame->ReadInt( ch->triggerGame44kHzTime );
	ReadSoundShaderParms( saveGame, &ch->parms );
	saveGame->ReadInt( i );
	ch->leadinSample = nullptr;
	saveGame->ReadInt( ch->triggerChannel );
	saveGame->ReadInt( i );
	ch->soundShader = nullptr;
	saveGame->ReadInt( i );
	ch->decoder = nullptr;
	saveGame->ReadFloat( ch->diversity );
	saveGame->ReadFloat( ch->lastVolume );
	for ( int m = 0; m < 6; m++ ) {
		saveGame->ReadFloat( ch->lastV[m] );
	}
	saveGame->ReadInt( ch->channelFade.fadeStart44kHz );
	saveGame->ReadInt( ch->channelFade.fadeEnd44kHz );
	saveGame->ReadFloat( ch->channelFade.fadeStartVolume );
	saveGame->ReadFloat( ch->channelFade.fadeEndVolume );
}

/*
===================
idSoundWorldLocal::EmitterForIndex
===================
*/
idSoundEmitter *idSoundWorldLocal::EmitterForIndex( int index ) {
	if ( index == 0 ) {
		return nullptr;
	}
	if ( index < 0 || index >= emitters.Num() ) {
		common->Error( "idSoundWorldLocal::EmitterForIndex: %i of %i", index,
			emitters.Num() );
	}
	return emitters[index];
}

/*
===============
idSoundWorldLocal::StopAllSounds

  this is called from the main thread
===============
*/
void idSoundWorldLocal::StopAllSounds() {
	for ( int i = 0; i < emitters.Num(); i++ ) {
		idSoundEmitterLocal *def = emitters[i];
		def->StopSound( SCHANNEL_ANY );
	}
}

/*
===============
idSoundWorldLocal::Pause
===============
*/
void idSoundWorldLocal::Pause() {
	if ( pause44kHz >= 0 ) {
		common->Warning( "idSoundWorldLocal::Pause: already paused" );
		return;
	}

	pause44kHz = soundSystemLocal.GetCurrent44kHzTime();
}

/*
===============
idSoundWorldLocal::UnPause
===============
*/
void idSoundWorldLocal::UnPause() {
	int offset44kHz;

	if ( pause44kHz < 0 ) {
		common->Warning( "idSoundWorldLocal::UnPause: not paused" );
		return;
	}

	offset44kHz = soundSystemLocal.GetCurrent44kHzTime() - pause44kHz;
	OffsetSoundTime( offset44kHz );

	pause44kHz = -1;
}

/*
===============
idSoundWorldLocal::IsPaused
===============
*/
bool idSoundWorldLocal::IsPaused() {
	return ( pause44kHz >= 0 );
}

/*
===============
idSoundWorldLocal::PlayShaderDirectly

start a music track

  this is called from the main thread
===============
*/
void idSoundWorldLocal::PlayShaderDirectly(
	const char *shaderName, int channel ) {
	if ( localSound && channel == -1 ) {
		localSound->StopSound( SCHANNEL_ANY );
	} else if ( localSound ) {
		localSound->StopSound( channel );
	}

	if ( !shaderName || !shaderName[0] ) {
		return;
	}

	const idSoundShader *shader = declManager->FindSound( shaderName );
	if ( !shader ) {
		return;
	}

	if ( !localSound ) {
		localSound = AllocLocalSoundEmitter();
	}

	static idRandom rnd;
	float           diversity = rnd.RandomFloat();

	localSound->StartSound( shader, ( channel == -1 ) ? SCHANNEL_ONE : channel,
		diversity, SSF_GLOBAL );

	// in case we are at the console without a game doing updates, force an
	// update
	ForegroundUpdate( soundSystemLocal.GetCurrent44kHzTime() );
}

/*
===============
idSoundWorldLocal::CalcEars

Determine the volumes from each speaker for a given sound emitter

spatialize goes down to 0 as the listener gets into it
===============
*/
void idSoundWorldLocal::CalcEars( int numSpeakers, const idVec3 &origin,
	float spatialize, float ears[6] ) const {
	idVec3 svec = origin * DOOM_TO_METERS - listenerPos;
	idVec3 ovec;

	ovec[0] = svec * listenerAxis[0];
	ovec[1] = svec * listenerAxis[1];
	ovec[2] = svec * listenerAxis[2];

	ovec.Normalize();

	if ( numSpeakers == 6 ) {
		static idVec3 speakerVector[6] = {
			idVec3( 0.707f, 0.707f, 0.0f ),  // front left
			idVec3( 0.707f, -0.707f, 0.0f ), // front right
			idVec3( 0.707f, 0.0f, 0.0f ),    // front center

			// sub
			idVec3( 0.0f, 0.0f, 0.0f ),
			idVec3( -0.707f, 0.707f, 0.0f ),  // rear left
			idVec3( -0.707f, -0.707f, 0.0f ), // rear right
		};
		for ( int i = 0; i < 6; i++ ) {
			if ( i == 3 ) {
				// subwoofer
				ears[i] = idSoundSystemLocal::s_subFraction.GetFloat();
				continue;
			}
			float dot = ovec * speakerVector[i];
			ears[i] = ( idSoundSystemLocal::s_dotbias6.GetFloat() + dot )
				/ ( 1.0f + idSoundSystemLocal::s_dotbias6.GetFloat() );
			if ( ears[i] < idSoundSystemLocal::s_minVolume6.GetFloat() ) {
				ears[i] = idSoundSystemLocal::s_minVolume6.GetFloat();
			}
		}
	} else {
		float dot = ovec.y;
		float dotBias = idSoundSystemLocal::s_dotbias2.GetFloat();

		// when we are inside the minDistance, start reducing the amount of
		// spatialization so NPC voices right in front of us aren't quieter that
		// off to the side
		dotBias +=
			( idSoundSystemLocal::s_spatializationDecay.GetFloat() - dotBias )
			* ( 1.0f - spatialize );

		ears[0] = ( idSoundSystemLocal::s_dotbias2.GetFloat() + dot )
			/ ( 1.0f + dotBias );
		ears[1] = ( idSoundSystemLocal::s_dotbias2.GetFloat() - dot )
			/ ( 1.0f + dotBias );

		if ( ears[0] < idSoundSystemLocal::s_minVolume2.GetFloat() ) {
			ears[0] = idSoundSystemLocal::s_minVolume2.GetFloat();
		}
		if ( ears[1] < idSoundSystemLocal::s_minVolume2.GetFloat() ) {
			ears[1] = idSoundSystemLocal::s_minVolume2.GetFloat();
		}

		ears[2] = ears[3] = ears[4] = ears[5] = 0.0f;
	}
}

/*
===============
idSoundWorldLocal::ChannelVolume

How loud a channel is in the mix, without the distance to it
===============
*/
float idSoundWorldLocal::ChannelVolume( const idSoundEmitterLocal *sound,
	const idSoundChannel *chan, int current44kHz ) const {
	const soundShaderParms_t &parms = chan->parms;

	// a private sound is only for its listener, an anti private one for all
	// the others
	const bool isListener = ( sound->listenerId == listenerPrivateId );
	if ( ( ( parms.soundShaderFlags & SSF_PRIVATE_SOUND ) && !isListener )
		|| ( ( parms.soundShaderFlags & SSF_ANTI_PRIVATE_SOUND )
			&& isListener ) ) {
		return 0.0f;
	}

	// leadin volume scale for shattering lights
	// this isn't exactly correct, because the modified volume will get applied
	// to some initial chunk of the loop as well, because the volume is scaled
	// for the entire mix buffer
	const float leadinVolume = chan->soundShader->leadinVolume;
	const bool  isLeadin = current44kHz - chan->trigger44kHzTime
		< chan->leadinSample->LengthIn44kHzSamples();

	// convert volumes from decibels to float scale
	const idSoundSystemLocal &system = soundSystemLocal;
	const idSoundFade        &classFade = soundClassFade[parms.soundClass];

	return system.dB2Scale(
			   leadinVolume && isLeadin ? leadinVolume : parms.volume )
		* system.dB2Scale( idSoundSystemLocal::s_volume.GetFloat() )
		* system.dB2Scale( chan->channelFade.FadeDbAt44kHz( current44kHz ) )
		* system.dB2Scale( classFade.FadeDbAt44kHz( current44kHz ) );
}

/*
===============
idSoundWorldLocal::SpeakerVolumes

How much of a channel with that volume goes to each speaker
===============
*/
void idSoundWorldLocal::SpeakerVolumes( const idSoundEmitterLocal *sound,
	const idSoundChannel *chan, int numSpeakers, float volume,
	float ears[6] ) const {
	const int flags = chan->parms.soundShaderFlags;

	// stereo samples are always omni, and if the sound is playing from the
	// current listener, it will not be spatialized at all
	const bool everywhere = ( flags & ( SSF_GLOBAL | SSF_OMNIDIRECTIONAL ) )
		|| chan->leadinSample->objectInfo.nChannels == 2
		|| sound->listenerId == listenerPrivateId;

	if ( everywhere ) {
		for ( int i = 0; i < 6; i++ ) {
			ears[i] = idSoundSystemLocal::s_globalFraction.GetFloat();
		}

		// subwoofer
		ears[3] = idSoundSystemLocal::s_subFraction.GetFloat();
	} else {
		const float distance = sound->ChannelDistance( chan );
		const float minDistance = chan->parms.minDistance;

		// we tweak the spatialization bias when you are inside the minDistance
		const float spatialize = distance <= minDistance && minDistance > 0.0f
			? distance / minDistance
			: 1.0f;

		CalcEars( numSpeakers, sound->ChannelOrigin( chan ), spatialize, ears );
	}

	// if the mask is 0, it really means do every channel
	const int mask = chan->soundShader->speakerMask;

	// if sounds are generally normalized, using a mixing volume over 1.0 will
	// almost always cause clipping noise.  If samples aren't normalized, there
	// is a good call to allow overvolumes
	const bool clip = idSoundSystemLocal::s_clipVolumes.GetBool()
		&& !( flags & SSF_UNCLAMPED );

	for ( int i = 0; i < 6; i++ ) {
		ears[i] *= volume;

		if ( mask && !( mask & ( 1 << i ) ) ) {
			ears[i] = 0.0f;
		}
		if ( clip && ears[i] > 1.0f ) {
			ears[i] = 1.0f;
		}
	}
}

/*
===============
DistanceFalloff

What is left of a sound at a distance in meters
===============
*/
static float DistanceFalloff(
	float distance, float minDistance, float maxDistance ) {
	if ( distance >= maxDistance ) {
		return 0.0f;
	}
	if ( distance <= minDistance ) {
		return 1.0f;
	}

	const float fraction = idMath::ClampFloat( 0.0f, 1.0f,
		1.0f - ( distance - minDistance ) / ( maxDistance - minDistance ) );
	return idSoundSystemLocal::s_quadraticFalloff.GetBool()
		? fraction * fraction
		: fraction;
}

/*
===============
idSoundWorldLocal::AddChannelContribution

Adds the contribution of a single sound channel to finalMixBuffer
this is called from the async thread

Mixes MIXBUFFER_SAMPLES samples starting at current44kHz sample time into
finalMixBuffer
===============
*/
void idSoundWorldLocal::AddChannelContribution( idSoundEmitterLocal *sound,
	idSoundChannel *chan, int current44kHz, int numSpeakers,
	float *finalMixBuffer ) {
	// assume we have a sound triggered on this channel
	assert( chan->triggerState );

	// a save may have been made with sounds that are not there any more
	const idSoundSample *sample = chan->leadinSample;
	if ( !sample || !chan->soundShader ) {
		return;
	}

	// if you don't want to hear all the beeps from missing sounds
	if ( sample->defaultSound
		&& !idSoundSystemLocal::s_playDefaultSound.GetBool() ) {
		return;
	}

	const bool slow = slowmoActive && !chan->disallowSlow;

	//
	// see if it's in range
	//
	float volume = ChannelVolume( sound, chan, current44kHz );

	if ( !( chan->parms.soundShaderFlags & SSF_GLOBAL )
		&& sound->listenerId != listenerPrivateId ) {
		float maxDistance = chan->parms.maxDistance;

		// speed goes from 1 to 0.2
		if ( slow && idSoundSystemLocal::s_slowAttenuate.GetBool() ) {
			maxDistance *= slowmoSpeed;
		}
		volume *= DistanceFalloff( sound->ChannelDistance( chan ),
			chan->parms.minDistance, maxDistance );
	}

	// do we have anything to add?
	if ( volume < SND_EPSILON && chan->lastVolume < SND_EPSILON ) {
		return;
	}
	chan->lastVolume = volume;

	//
	// fetch the sound from the cache as 44kHz, 16 bit samples
	//
	const int           channels = sample->objectInfo.nChannels;
	const int           offset = current44kHz - chan->trigger44kHzTime;
	idSlowChannel      &slowChannel = sound->GetSlowChannel( chan );
	alignas( 16 ) float samples[MIXBUFFER_SAMPLES * 2];

	if ( !slow ) {
		slowChannel.Reset();

		// we should probably check to make sure any looping is also to a
		// sample with as many channels...
		chan->GatherChannelSamples(
			offset * channels, MIXBUFFER_SAMPLES * channels, samples );
	} else if ( channels == 1 ) {
		slowChannel.GatherChannelSamples(
			*chan, slowmoSpeed, offset, MIXBUFFER_SAMPLES, samples );
	} else {
		// need to add a stereo path, but very few samples go through this
		memset( samples, 0, sizeof( samples ) );
	}

	//
	// mix it in, from the volumes of the last block to the ones of this
	//
	float ears[6];
	SpeakerVolumes( sound, chan, numSpeakers, volume, ears );

	// if this is the very first mixing block, set the lastV
	// to the current volume
	if ( current44kHz == chan->trigger44kHzTime ) {
		memcpy( chan->lastV, ears, sizeof( ears ) );
	}

	if ( numSpeakers == 6 && channels == 1 ) {
		SIMDProcessor->MixSoundSixSpeakerMono(
			finalMixBuffer, samples, MIXBUFFER_SAMPLES, chan->lastV, ears );
	} else if ( numSpeakers == 6 ) {
		SIMDProcessor->MixSoundSixSpeakerStereo(
			finalMixBuffer, samples, MIXBUFFER_SAMPLES, chan->lastV, ears );
	} else if ( channels == 1 ) {
		SIMDProcessor->MixSoundTwoSpeakerMono(
			finalMixBuffer, samples, MIXBUFFER_SAMPLES, chan->lastV, ears );
	} else {
		SIMDProcessor->MixSoundTwoSpeakerStereo(
			finalMixBuffer, samples, MIXBUFFER_SAMPLES, chan->lastV, ears );
	}

	memcpy( chan->lastV, ears, sizeof( ears ) );
}

/*
===============
idSoundWorldLocal::FindAmplitude

  this is called from the main thread

  if listenerPosition is NULL, this is being used for shader parameters,
  like flashing lights and glows based on sound level.  Otherwise, it is being
  used for the screen-shake on a player.

  This doesn't do the portal-occlusion currently, because it would have to reset
  all the defs which would be problematic in multiplayer
===============
*/
float idSoundWorldLocal::FindAmplitude( idSoundEmitterLocal *sound,
	const int localTime, const idVec3 *listenerPosition,
	const s_channelType channel, bool shakesOnly ) {
	int                 i, j;
	soundShaderParms_t *parms;
	float               volume;
	int                 activeChannelCount;
	static const int    AMPLITUDE_SAMPLES = MIXBUFFER_SAMPLES / 8;
	float               sourceBuffer[AMPLITUDE_SAMPLES];
	float               sumBuffer[AMPLITUDE_SAMPLES];
	// work out the distance from the listener to the emitter
	float               dlen;

	if ( !sound->playing ) {
		return 0;
	}

	if ( listenerPosition ) {
		// this doesn't do the portal spatialization
		idVec3 dist = sound->origin - *listenerPosition;
		dlen = dist.Length();
		dlen *= DOOM_TO_METERS;
	} else {
		dlen = 1;
	}

	activeChannelCount = 0;

	for ( i = 0; i < SOUND_MAX_CHANNELS; i++ ) {
		idSoundChannel *chan = &sound->channels[i];

		if ( !chan->triggerState ) {
			continue;
		}

		if ( channel != SCHANNEL_ANY && chan->triggerChannel != channel ) {
			continue;
		}

		parms = &chan->parms;

		int localTriggerTimes = chan->trigger44kHzTime;

		// check for screen shakes
		float shakes = parms->shakes;
		if ( shakesOnly && shakes <= 0.0f ) {
			continue;
		}

		//
		// calculate volume
		//
		if ( !listenerPosition ) {
			// just look at the raw wav data for light shader evaluation
			volume = 1.0;
		} else {
			volume = parms->volume;
			volume = soundSystemLocal.dB2Scale( volume );
			if ( shakesOnly ) {
				volume *= shakes;
			}

			if ( listenerPosition
				&& !( parms->soundShaderFlags & SSF_GLOBAL ) ) {
				// check for overrides
				volume *= DistanceFalloff(
					dlen, parms->minDistance, parms->maxDistance );
			}
		}

		if ( volume <= 0 ) {
			continue;
		}

		//
		// fetch the sound from the cache
		// this doesn't handle stereo samples correctly...
		//
		if ( !listenerPosition
			&& chan->parms.soundShaderFlags & SSF_NO_FLICKER ) {
			// the NO_FLICKER option is to allow a light to still play a sound,
			// but not have it effect the intensity
			for ( j = 0; j < ( AMPLITUDE_SAMPLES ); j++ ) {
				sourceBuffer[j] = j & 1 ? 32767.0f : -32767.0f;
			}
		} else if ( chan->leadinSample && chan->leadinSample->defaultSound ) {
			// the beep of a missing sound is not for the lights
			memset( sourceBuffer, 0, sizeof( sourceBuffer ) );
		} else {
			int offset = ( localTime - localTriggerTimes ); // offset in samples

			// get actual sample data
			chan->GatherChannelSamples(
				offset, AMPLITUDE_SAMPLES, sourceBuffer );
		}
		activeChannelCount++;
		if ( activeChannelCount == 1 ) {
			// store to the buffer
			for ( j = 0; j < AMPLITUDE_SAMPLES; j++ ) {
				sumBuffer[j] = volume * sourceBuffer[j];
			}
		} else {
			// add to the buffer
			for ( j = 0; j < AMPLITUDE_SAMPLES; j++ ) {
				sumBuffer[j] += volume * sourceBuffer[j];
			}
		}
	}

	if ( activeChannelCount == 0 ) {
		return 0.0;
	}

	float high = -32767.0f;
	float low = 32767.0f;

	// use a 20th of a second
	for ( i = 0; i < ( AMPLITUDE_SAMPLES ); i++ ) {
		float fabval = sumBuffer[i];
		if ( high < fabval ) {
			high = fabval;
		}
		if ( low > fabval ) {
			low = fabval;
		}
	}

	float sout;
	sout = idMath::ATan( ( high - low ) / 32767.0f ) / DEG2RAD( 45 );

	return sout;
}

/*
=================
idSoundWorldLocal::FadeSoundClasses

fade all sounds in the world with a given shader soundClass
to is in Db (sigh), over is in seconds
=================
*/
void idSoundWorldLocal::FadeSoundClasses(
	const int soundClass, const float to, const float over ) {
	if ( soundClass < 0 || soundClass >= SOUND_MAX_CLASSES ) {
		common->Error( "idSoundWorldLocal::FadeSoundClasses: bad soundClass %i",
			soundClass );
	}

	idSoundFade *fade = &soundClassFade[soundClass];

	int length44kHz = soundSystemLocal.MillisecondsToSamples( over * 1000 );

	// if it is already fading to this volume at this rate, don't change it
	if ( fade->fadeEndVolume == to
		&& fade->fadeEnd44kHz - fade->fadeStart44kHz == length44kHz ) {
		return;
	}

	int start44kHz;

	if ( fpa[0] ) {
		// if we are recording an AVI demo, don't use hardware time
		start44kHz = lastAVI44kHz + MIXBUFFER_SAMPLES;
	} else {
		start44kHz = soundSystemLocal.GetCurrent44kHzTime() + MIXBUFFER_SAMPLES;
	}

	// fade it
	fade->fadeStartVolume = fade->FadeDbAt44kHz( start44kHz );
	fade->fadeStart44kHz = start44kHz;
	fade->fadeEnd44kHz = start44kHz + length44kHz;
	fade->fadeEndVolume = to;
}

/*
=================
idSoundWorldLocal::SetSlowmo
=================
*/
void idSoundWorldLocal::SetSlowmo( bool active ) {
	slowmoActive = active;
}

/*
=================
idSoundWorldLocal::SetSlowmoSpeed
=================
*/
void idSoundWorldLocal::SetSlowmoSpeed( float speed ) {
	slowmoSpeed = speed;
}

/*
=================
idSoundWorldLocal::SetEnviroSuit
=================
*/
void idSoundWorldLocal::SetEnviroSuit( bool active ) {
	enviroSuitActive = active;
}
