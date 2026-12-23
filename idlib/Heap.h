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

#pragma once

/*
==============================================================================

    Memory Management

    The system's allocator, with counters for com_showMemoryUsage. An
    allocation that fails is a fatal error, nothing returns a null pointer
    except for a size of zero.

==============================================================================
*/

struct memoryStats_t {
	int       num;
	long long totalSize;
};

void Mem_ClearFrameStats();
void Mem_GetFrameStats( memoryStats_t &allocs, memoryStats_t &frees );
void Mem_GetStats( memoryStats_t &stats );

void *Mem_Alloc( const size_t size );
void *Mem_ClearedAlloc( const size_t size );
void Mem_Free( void *ptr );
char *Mem_CopyString( const char *in );

// aligned to 16 bytes
void *Mem_Alloc16( const size_t size );
void Mem_Free16( void *ptr );

// allocate SIZE bytes, aligned to 16 bytes - possibly on the stack (like
// _alloca16()) if it's too big (> ID_MAX_ALLOCA_SIZE, 1MB), it gets allocated
// on the Heap instead. ON_STACK should be a bool and will be set to true if it
// was allocated on the stack and false if it was allocated on the heap. if
// ON_STACK is false, you must free this with Mem_FreeA() or Mem_Free16()! (just
// pass your ON_STACK bool to Mem_FreeA() and it will do the right thing)
#define Mem_MallocA( SIZE, ON_STACK )                \
	( ( SIZE ) < ID_MAX_ALLOCA_SIZE                  \
			? ( ON_STACK = true, _alloca16( SIZE ) ) \
			: ( ON_STACK = false, Mem_Alloc16( SIZE ) ) )

// free memory allocated with Mem_MallocA()
ID_INLINE void Mem_FreeA( void *ptr, bool onStack ) {
	if ( !onStack ) {
		Mem_Free16( ptr );
	}
}

/*
==============================================================================

    Block based allocator for fixed size objects.

    All objects of the 'type' are properly constructed.
    However, the constructor is not called for re-used objects.

==============================================================================
*/

template<class type, int blockSize>
class idBlockAlloc {
public:
	idBlockAlloc();
	~idBlockAlloc();

	void Shutdown();

	type *Alloc();
	void Free( type *element );

	int GetTotalCount() const { return total; }
	int GetAllocCount() const { return active; }
	int GetFreeCount() const { return total - active; }

private:
	struct element_t {
		type       t;
		element_t *next;
	};
	struct block_t {
		element_t elements[blockSize];
		block_t  *next;
	};

	block_t   *blocks;
	element_t *free;
	int        total;
	int        active;
};

template<class type, int blockSize>
idBlockAlloc<type, blockSize>::idBlockAlloc() {
	blocks = nullptr;
	free = nullptr;
	total = active = 0;
}

template<class type, int blockSize>
idBlockAlloc<type, blockSize>::~idBlockAlloc() {
	Shutdown();
}

template<class type, int blockSize>
type *idBlockAlloc<type, blockSize>::Alloc() {
	if ( !free ) {
		block_t *block = new block_t;
		block->next = blocks;
		blocks = block;
		for ( int i = 0; i < blockSize; i++ ) {
			block->elements[i].next = free;
			free = &block->elements[i];
		}
		total += blockSize;
	}
	active++;
	element_t *element = free;
	free = free->next;
	element->next = nullptr;
	return &element->t;
}

template<class type, int blockSize>
void idBlockAlloc<type, blockSize>::Free( type *t ) {
	element_t *element = (element_t *)t;
	element->next = free;
	free = element;
	active--;
}

template<class type, int blockSize>
void idBlockAlloc<type, blockSize>::Shutdown() {
	while ( blocks ) {
		block_t *block = blocks;
		blocks = blocks->next;
		delete block;
	}
	blocks = nullptr;
	free = nullptr;
	total = active = 0;
}

/*
==============================================================================

    Allocator for arrays of plain data that counts what is in use.

    No constructor is called for the 'type'.
    Allocated blocks are always 16 byte aligned.

==============================================================================
*/

template<class type>
class idDynamicAlloc {
public:
	type *Alloc( const int num );

	// keeps what fits of the contents
	type *Resize( type *ptr, const int num );
	void Free( type *ptr );

	int GetNumUsedBlocks() const { return numUsedBlocks; }
	size_t GetUsedBlockMemory() const { return usedBlockMemory; }

private:
	// in front of each block
	struct alignas( 16 ) header_t {
		size_t size; // bytes the caller asked for
	};

	static header_t *GetHeader( type *ptr ) { return (header_t *)ptr - 1; }

	int    numUsedBlocks = 0;
	size_t usedBlockMemory = 0;
};

template<class type>
type *idDynamicAlloc<type>::Alloc( const int num ) {
	if ( num <= 0 ) {
		return nullptr;
	}

	const size_t size = num * sizeof( type );
	header_t    *header = (header_t *)Mem_Alloc16( sizeof( header_t ) + size );
	header->size = size;

	numUsedBlocks++;
	usedBlockMemory += size;

	return (type *)( header + 1 );
}

template<class type>
type *idDynamicAlloc<type>::Resize( type *ptr, const int num ) {
	type *newPtr = Alloc( num );

	if ( ptr && newPtr ) {
		memcpy( (void *)newPtr, (const void *)ptr,
			Min( GetHeader( ptr )->size, GetHeader( newPtr )->size ) );
	}

	Free( ptr );
	return newPtr;
}

template<class type>
void idDynamicAlloc<type>::Free( type *ptr ) {
	if ( !ptr ) {
		return;
	}

	numUsedBlocks--;
	usedBlockMemory -= GetHeader( ptr )->size;

	Mem_Free16( GetHeader( ptr ) );
}
