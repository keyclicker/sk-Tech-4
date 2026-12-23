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

/*
==============================================================================

    idCompressor is a layer ontop of idFile which provides lossless data
    compression. The compressor can be used as a regular file and multiple
    compressors can be stacked ontop of each other.

==============================================================================
*/

class idCompressor : public idFile {
public:
	// compressor allocation
	static idCompressor *AllocNoCompression();
	static idCompressor *AllocBitStream();
	static idCompressor *AllocRunLength();
	static idCompressor *AllocRunLength_ZeroBased();
	static idCompressor *AllocHuffman();
	static idCompressor *AllocArithmetic();
	static idCompressor *AllocLZSS();
	static idCompressor *AllocLZSS_WordAligned();
	static idCompressor *AllocLZW();

	// initialization
	virtual void Init( idFile *f, bool compress, int wordLength ) = 0;
	virtual void FinishCompress() = 0;
	virtual float GetCompressionRatio() const = 0;

	// common idFile interface
	const char *GetName() override = 0;
	const char *GetFullPath() override = 0;
	int Read( void *outData, int outLength ) override = 0;
	int Write( const void *inData, int inLength ) override = 0;
	int Length() override = 0;
	ID_TIME_T Timestamp() override = 0;
	int Tell() override = 0;
	void ForceFlush() override = 0;
	void Flush() override = 0;
	int Seek( long offset, fsOrigin_t origin ) override = 0;
};
