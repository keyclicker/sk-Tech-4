// SPDX-License-Identifier: GPL-3.0-or-later

#include "../../idlib/precompiled.h"
#pragma hdrstop

#include "webgpu_local.h"

#include <bit>

/*
==============================================================================

    Buffers.

    Everything that is written to a buffer arrives before the draws of the
    next submit, however late the write came. So nothing may be written twice
    between two submits, and a freed buffer waits for one before it is used
    again.

==============================================================================
*/

namespace webgpu {

idStreamBuffer uniformStream;
idStreamBuffer vertexStream;
idStreamBuffer indexStream;

/*
================
CreateBuffer
================
*/
static WGPUBuffer CreateBuffer( WGPUBufferUsage usage, int size ) {
	WGPUBufferDescriptor descriptor = WGPU_BUFFER_DESCRIPTOR_INIT;
	descriptor.usage = usage | WGPUBufferUsage_CopyDst;
	descriptor.size = size;

	return wgpuDeviceCreateBuffer( gpu.device, &descriptor );
}

/*
================
DestroyBuffer

Without the destroy the memory waits for a browser's garbage collector
================
*/
static void DestroyBuffer( WGPUBuffer buffer ) {
	wgpuBufferDestroy( buffer );
	wgpuBufferRelease( buffer );
}

/*
================
WriteBuffer

WebGPU writes whole words, buffers have room for that
================
*/
static void WriteBuffer(
	WGPUBuffer buffer, int offset, const void *data, int bytes ) {
	const int words = bytes & ~3;

	if ( words ) {
		wgpuQueueWriteBuffer( gpu.queue, buffer, offset, data, words );
	}

	if ( words != bytes ) {
		uint32_t last = 0;
		memcpy(
			&last, static_cast<const byte *>( data ) + words, bytes - words );
		wgpuQueueWriteBuffer(
			gpu.queue, buffer, offset + words, &last, sizeof( last ) );
	}
}

/*
==============================================================================

    Pool

    Dynamic lights take and drop dozens of small buffers a frame. Creating one
    costs more than filling it, so they are kept for a while, by size.

==============================================================================
*/

const int MIN_BUFFER_SIZE = 256;
const int NUM_SIZE_CLASSES = 4 * 24;

// submits that a buffer may go unused
const int MAX_IDLE_SUBMITS = 120;

struct idleBuffer_t {
	WGPUBuffer buffer;
	int        freedInFrame;
};

// the oldest first
static std::vector<idleBuffer_t> idleBuffers[NUM_SIZE_CLASSES];

// freed while commands were open, by class
static std::vector<std::pair<int, WGPUBuffer>> retiredBuffers;

static std::vector<idBackendBufferWebGPU *> pendingBuffers;

/*
================
SizeClass

Four steps for each power of two. Rounds the size up to that of its class.
================
*/
static int SizeClass( int &size ) {
	size = Max( size, MIN_BUFFER_SIZE );

	const int exponent =
		std::bit_width( static_cast<unsigned int>( size - 1 ) ) - 1;
	const int step = 1 << ( exponent - 2 );
	const int steps = ( size + step - 1 ) / step; // 5 to 8

	size = steps * step;

	return ( exponent - 7 ) * 4 + steps - 5;
}

/*
================
UploadPendingBuffers
================
*/
void UploadPendingBuffers() {
	for ( idBackendBufferWebGPU *buffer : pendingBuffers ) {
		WriteBuffer( buffer->buffer, buffer->pendingStart,
			buffer->pending.data() + buffer->pendingStart,
			buffer->pendingEnd - buffer->pendingStart );

		buffer->pendingEnd = 0;
	}
	pendingBuffers.clear();
}

/*
================
CollectBuffers
================
*/
void CollectBuffers() {
	for ( const auto &[sizeClass, buffer] : retiredBuffers ) {
		idleBuffers[sizeClass].push_back( { buffer, frame.number } );
	}
	retiredBuffers.clear();

	for ( auto &idle : idleBuffers ) {
		size_t numOld = 0;

		while ( numOld < idle.size()
			&& idle[numOld].freedInFrame + MAX_IDLE_SUBMITS < frame.number ) {
			DestroyBuffer( idle[numOld].buffer );
			numOld++;
		}
		idle.erase( idle.begin(), idle.begin() + numOld );
	}
}

/*
================
InitBuffers
================
*/
void InitBuffers() {
	uniformStream.Init( WGPUBufferUsage_Uniform, 1 << 20, 256 );
	vertexStream.Init( WGPUBufferUsage_Vertex, 1 << 18, 4 );
	indexStream.Init( WGPUBufferUsage_Index, 1 << 18, 4 );
}

/*
================
ShutdownBuffers
================
*/
void ShutdownBuffers() {
	uniformStream.Shutdown();
	vertexStream.Shutdown();
	indexStream.Shutdown();

	for ( const auto &[sizeClass, buffer] : retiredBuffers ) {
		DestroyBuffer( buffer );
	}
	retiredBuffers.clear();

	for ( auto &idle : idleBuffers ) {
		for ( const idleBuffer_t &old : idle ) {
			DestroyBuffer( old.buffer );
		}
		idle.clear();
	}
}

/*
==============================================================================

    idStreamBuffer

==============================================================================
*/

/*
================
idStreamBuffer::Init
================
*/
void idStreamBuffer::Init(
	WGPUBufferUsage usage, int pageSize, int alignment ) {
	this->usage = usage;
	this->pageSize = pageSize;
	this->alignment = alignment;
}

/*
================
idStreamBuffer::Shutdown
================
*/
void idStreamBuffer::Shutdown() {
	for ( page_t &page : pages ) {
		if ( page.uniforms ) {
			wgpuBindGroupRelease( page.uniforms );
		}
		DestroyBuffer( page.buffer );
	}
	pages.clear();
	current = 0;
}

/*
================
idStreamBuffer::AddPage
================
*/
idStreamBuffer::page_t &idStreamBuffer::AddPage( int size ) {
	page_t page = {};
	page.size = Max( size, pageSize );
	page.data = std::make_unique_for_overwrite<byte[]>( page.size );

	if ( usage != WGPUBufferUsage_Uniform ) {
		page.buffer = CreateBuffer( usage, page.size );
	} else {
		// the last block is seen at its full size too
		page.buffer = CreateBuffer( usage, page.size + MAX_UNIFORM_BLOCK );

		WGPUBindGroupEntry entries[2] = {
			WGPU_BIND_GROUP_ENTRY_INIT,
			WGPU_BIND_GROUP_ENTRY_INIT,
		};
		for ( int i = 0; i < 2; i++ ) {
			entries[i].binding = i;
			entries[i].buffer = page.buffer;
			entries[i].size = MAX_UNIFORM_BLOCK;
		}

		WGPUBindGroupDescriptor descriptor = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
		descriptor.layout = UniformLayout();
		descriptor.entryCount = 2;
		descriptor.entries = entries;

		page.uniforms = wgpuDeviceCreateBindGroup( gpu.device, &descriptor );
	}

	pages.push_back( std::move( page ) );
	return pages.back();
}

/*
================
idStreamBuffer::Append
================
*/
idStreamBuffer::slice_t idStreamBuffer::Append( const void *data, int bytes ) {
	while ( current < pages.size()
		&& pages[current].used + bytes > pages[current].size ) {
		current++;
	}

	page_t &page =
		( current < pages.size() ) ? pages[current] : AddPage( bytes );
	const slice_t slice = {
		page.buffer,
		page.uniforms,
		static_cast<uint32_t>( page.used ),
	};

	if ( bytes ) {
		memcpy( page.data.get() + page.used, data, bytes );
	}
	page.used = ( page.used + bytes + alignment - 1 ) & ~( alignment - 1 );

	return slice;
}

/*
================
idStreamBuffer::Upload
================
*/
void idStreamBuffer::Upload() {
	for ( const page_t &page : pages ) {
		if ( page.used ) {
			WriteBuffer(
				page.buffer, 0, page.data.get(), Min( page.used, page.size ) );
		}
	}
}

/*
================
idStreamBuffer::Reset
================
*/
void idStreamBuffer::Reset() {
	for ( page_t &page : pages ) {
		page.used = 0;
	}
	current = 0;
}

} // namespace webgpu

/*
==============================================================================

    idRenderBackendWebGPU

==============================================================================
*/

using namespace webgpu;

/*
================
idRenderBackendWebGPU::AllocBuffer
================
*/
idBackendBuffer *idRenderBackendWebGPU::AllocBuffer(
	const void *data, int bytes, bool indexBuffer ) {
	idBackendBufferWebGPU *buffer = new idBackendBufferWebGPU;

	buffer->size = bytes;
	std::vector<idleBuffer_t> &idle = idleBuffers[SizeClass( buffer->size )];

	if ( !idle.empty() ) {
		buffer->buffer = idle.back().buffer;
		idle.pop_back();
	} else {
		buffer->buffer = CreateBuffer(
			WGPUBufferUsage_Vertex | WGPUBufferUsage_Index, buffer->size );
	}

	if ( data ) {
		WriteBuffer( buffer->buffer, 0, data, bytes );
	} else {
		buffer->pending.resize( bytes );
	}

	return buffer;
}

/*
================
idRenderBackendWebGPU::UpdateBuffer
================
*/
void idRenderBackendWebGPU::UpdateBuffer(
	idBackendBuffer *buffer, int offset, const void *data, int bytes ) {
	auto     *bufferGPU = static_cast<idBackendBufferWebGPU *>( buffer );
	const int end = offset + bytes;

	assert( end <= static_cast<int>( bufferGPU->pending.size() ) );
	memcpy( bufferGPU->pending.data() + offset, data, bytes );

	if ( !bufferGPU->pendingEnd ) {
		pendingBuffers.push_back( bufferGPU );
		bufferGPU->pendingStart = offset;
		bufferGPU->pendingEnd = end;
	} else {
		bufferGPU->pendingStart = Min( bufferGPU->pendingStart, offset );
		bufferGPU->pendingEnd = Max( bufferGPU->pendingEnd, end );
	}
}

/*
================
idRenderBackendWebGPU::FreeBuffer
================
*/
void idRenderBackendWebGPU::FreeBuffer( idBackendBuffer *buffer ) {
	auto *bufferGPU = static_cast<idBackendBufferWebGPU *>( buffer );

	retiredBuffers.push_back(
		{ SizeClass( bufferGPU->size ), bufferGPU->buffer } );
	std::erase( pendingBuffers, bufferGPU );

	delete bufferGPU;
}
