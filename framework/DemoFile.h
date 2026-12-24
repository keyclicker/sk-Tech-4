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

#pragma once

#include <deque>
#include <memory>
#include <utility>
#include <vector>

/*
==============================================================================

    Demo file

    A recording of what was drawn and heard, with the calls of the renderer
    and the sound system one after the other. It plays without a game.
    Strings are stored once and then by number, so a file can only be read
    from the start.

==============================================================================
*/

enum demoSystem_t {
	DS_FINISHED,
	DS_RENDER,
	DS_SOUND,
	DS_VERSION
};

class idDemoFile : public idFile {
public:
	idDemoFile() = default;
	~idDemoFile() override;

	const char *GetName() override { return ( f ? f->GetName() : "" ); }
	const char *GetFullPath() override { return ( f ? f->GetFullPath() : "" ); }

	void SetLog( bool b, const char *p );
	void Log( const char *p );
	bool OpenForReading( const char *fileName );
	bool OpenForWriting( const char *fileName );
	void Close();

	const char *ReadHashString();
	void WriteHashString( const char *str );

	void ReadDict( idDict &dict );
	void WriteDict( const idDict &dict );

	int Read( void *buffer, int len ) override;
	int Write( const void *buffer, int len ) override;

private:
	static std::unique_ptr<idCompressor> AllocCompressor( int type );

	bool    writing = false;
	idFile *f = nullptr;

	std::vector<char>             fileImage; // the whole file if preloaded
	std::unique_ptr<idCompressor> compressor;

	// every string is stored once, the file names it by its index later.
	// a deque, so the strings stay where the callers got them
	std::deque<idStr> demoStrings;

	idFile *fLog = nullptr;
	bool    log = false;
	idStr   logStr;

	static idCVar com_logDemos;
	static idCVar com_compressDemos;
	static idCVar com_preloadDemos;
};
