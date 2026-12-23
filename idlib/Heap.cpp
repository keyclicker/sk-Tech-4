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

#include <atomic>
#include <malloc.h>

// malloc() is safe to use from any thread, so the counters are as well
struct memoryCounter_t {
	std::atomic<int>       num;
	std::atomic<long long> totalSize;

	void Add( int count, long long size ) {
		num.fetch_add( count, std::memory_order_relaxed );
		totalSize.fetch_add( size, std::memory_order_relaxed );
	}

	void Clear() {
		num = 0;
		totalSize = 0;
	}

	memoryStats_t Get() const { return { num, totalSize }; }
};

static memoryCounter_t mem_total;
static memoryCounter_t mem_frame_allocs;
static memoryCounter_t mem_frame_frees;

/*
==================
Mem_ClearFrameStats
==================
*/
void Mem_ClearFrameStats() {
	mem_frame_allocs.Clear();
	mem_frame_frees.Clear();
}

/*
==================
Mem_GetFrameStats
==================
*/
void Mem_GetFrameStats( memoryStats_t &allocs, memoryStats_t &frees ) {
	allocs = mem_frame_allocs.Get();
	frees = mem_frame_frees.Get();
}

/*
==================
Mem_GetStats
==================
*/
void Mem_GetStats( memoryStats_t &stats ) {
	stats = mem_total.Get();
}

/*
==================
Mem_CheckAlloc

Counts a new block, or stops the engine if there is none
==================
*/
static void *Mem_CheckAlloc( void *mem, const size_t size ) {
	if ( !mem ) {
		idLib::common->FatalError( "out of memory, %zu bytes needed", size );
	}

	const long long usable = malloc_usable_size( mem );
	mem_total.Add( 1, usable );
	mem_frame_allocs.Add( 1, usable );

	return mem;
}

/*
==================
Mem_Alloc
==================
*/
void *Mem_Alloc( const size_t size ) {
	if ( !size ) {
		return nullptr;
	}
	return Mem_CheckAlloc( malloc( size ), size );
}

/*
==================
Mem_ClearedAlloc
==================
*/
void *Mem_ClearedAlloc( const size_t size ) {
	if ( !size ) {
		return nullptr;
	}
	return Mem_CheckAlloc( calloc( 1, size ), size );
}

/*
==================
Mem_Free
==================
*/
void Mem_Free( void *ptr ) {
	if ( !ptr ) {
		return;
	}

	const long long usable = malloc_usable_size( ptr );
	mem_total.Add( -1, -usable );
	mem_frame_frees.Add( 1, usable );

	free( ptr );
}

/*
==================
Mem_CopyString
==================
*/
char *Mem_CopyString( const char *in ) {
	const size_t size = strlen( in ) + 1;
	return (char *)memcpy( Mem_Alloc( size ), in, size );
}

/*
==================
Mem_Alloc16
==================
*/
void *Mem_Alloc16( const size_t size ) {
	if ( !size ) {
		return nullptr;
	}

	// aligned_alloc() wants a multiple of the alignment
	const size_t rounded = ( size + 15 ) & ~size_t( 15 );
	return Mem_CheckAlloc( aligned_alloc( 16, rounded ), size );
}

/*
==================
Mem_Free16
==================
*/
void Mem_Free16( void *ptr ) {
	Mem_Free( ptr );
}
