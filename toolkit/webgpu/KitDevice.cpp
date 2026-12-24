// SPDX-License-Identifier: GPL-3.0-or-later

#include "KitDevice.h"

#include <cstring>
#include <utility>

#ifndef __EMSCRIPTEN__
#include <fstream>

#include <stb_image_write.h>
#include <webgpu/wgpu.h>
#endif

static std::string ToString( WGPUStringView text ) {
	if ( !text.data ) {
		return "";
	}
	return text.length == WGPU_STRLEN ? std::string( text.data )
									  : std::string( text.data, text.length );
}

/*
==============================================================================

    idKitDevice

==============================================================================
*/

// on its way through the callbacks, which are C and own it
struct idKitDevice::request_t {
	std::unique_ptr<idKitDevice> device;
	ready_t                      ready;

	void Finish( const std::string &error ) {
		const std::unique_ptr<request_t> self( this );
		ready( error.empty() ? std::move( device ) : nullptr, error );
	}
};

static WGPUInstance CreateInstance() {
#ifdef __EMSCRIPTEN__
	return wgpuCreateInstance( nullptr );
#else
	// not OpenGL, which can't do all and is slow to look for
	WGPUInstanceExtras extras = {};
	extras.chain.sType = static_cast<WGPUSType>( WGPUSType_InstanceExtras );
	extras.backends = WGPUInstanceBackend_Primary;

	WGPUInstanceDescriptor descriptor = WGPU_INSTANCE_DESCRIPTOR_INIT;
	descriptor.nextInChain = &extras.chain;
	return wgpuCreateInstance( &descriptor );
#endif
}

void idKitDevice::Request( ready_t ready ) {
	const WGPUInstance instance = CreateInstance();

	auto request = std::make_unique<request_t>();
	request->device = std::unique_ptr<idKitDevice>( new idKitDevice );
	request->device->instance = instance;
	request->ready = std::move( ready );

#ifndef __EMSCRIPTEN__
	bool done = false;
	request->ready = [&done, next = std::move( request->ready )](
						 std::unique_ptr<idKitDevice> device,
						 const std::string           &error ) {
		done = true;
		next( std::move( device ), error );
	};
	wgpuInstanceAddRef( instance ); // without a device it is gone too early
#endif

	WGPURequestAdapterCallbackInfo callback =
		WGPU_REQUEST_ADAPTER_CALLBACK_INFO_INIT;
	callback.mode = WGPUCallbackMode_AllowSpontaneous;
	callback.callback = AdapterArrived;
	callback.userdata1 = request.release();

	const WGPURequestAdapterOptions options = WGPU_REQUEST_ADAPTER_OPTIONS_INIT;
	wgpuInstanceRequestAdapter( instance, &options, callback );

#ifndef __EMSCRIPTEN__
	while ( !done ) {
		wgpuInstanceProcessEvents( instance );
	}
	wgpuInstanceRelease( instance );
#endif
}

void idKitDevice::AdapterArrived( WGPURequestAdapterStatus status,
	WGPUAdapter adapter, WGPUStringView message, void *data, void * ) {
	auto *request = static_cast<request_t *>( data );

	if ( status != WGPURequestAdapterStatus_Success ) {
		const std::string why = ToString( message );
		request->Finish( why.empty() ? "no graphics adapter" : why );
		return;
	}
	request->device->adapter = adapter;

	// what the engine can use if it is there, so that both can have one device
	WGPULimits limits = WGPU_LIMITS_INIT;
	WGPULimits available = WGPU_LIMITS_INIT;
	wgpuAdapterGetLimits( adapter, &available );
	limits.maxTextureDimension2D = available.maxTextureDimension2D;

	const WGPUFeatureName blockCompression =
		WGPUFeatureName_TextureCompressionBC;

	WGPUDeviceDescriptor descriptor = WGPU_DEVICE_DESCRIPTOR_INIT;
	descriptor.requiredLimits = &limits;
	descriptor.requiredFeatureCount =
		wgpuAdapterHasFeature( adapter, blockCompression ) ? 1 : 0;
	descriptor.requiredFeatures = &blockCompression;
	descriptor.uncapturedErrorCallbackInfo.userdata1 = request->device.get();
	descriptor.uncapturedErrorCallbackInfo.callback =
		[]( const WGPUDevice *, WGPUErrorType, WGPUStringView message,
			void *device, void * ) {
			// the first one is the cause of the others
			std::string &error = static_cast<idKitDevice *>( device )->error;
			if ( error.empty() ) {
				error = ToString( message );
			}
		};

	WGPURequestDeviceCallbackInfo callback =
		WGPU_REQUEST_DEVICE_CALLBACK_INFO_INIT;
	callback.mode = WGPUCallbackMode_AllowSpontaneous;
	callback.callback = DeviceArrived;
	callback.userdata1 = request;
	wgpuAdapterRequestDevice( adapter, &descriptor, callback );
}

void idKitDevice::DeviceArrived( WGPURequestDeviceStatus status,
	WGPUDevice device, WGPUStringView message, void *data, void * ) {
	auto *request = static_cast<request_t *>( data );

	if ( status != WGPURequestDeviceStatus_Success ) {
		const std::string why = ToString( message );
		request->Finish( why.empty() ? "no graphics device" : why );
		return;
	}
	request->device->device = device;
	request->device->queue = wgpuDeviceGetQueue( device );
	request->Finish( "" );
}

idKitDevice::~idKitDevice() {
	if ( queue ) {
		wgpuQueueRelease( queue );
	}
	if ( device ) {
		wgpuDeviceRelease( device );
	}
	if ( adapter ) {
		wgpuAdapterRelease( adapter );
	}
	wgpuInstanceRelease( instance );
}

void KitDevice_DrawInto(
	const idKitDevice &device, WGPUTextureView view, const kitDraw_t &draw ) {
	const WGPUCommandEncoder encoder =
		wgpuDeviceCreateCommandEncoder( device.Device(), nullptr );

	WGPURenderPassColorAttachment color =
		WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT;
	color.view = view;
	color.loadOp = WGPULoadOp_Clear;
	color.storeOp = WGPUStoreOp_Store;
	color.clearValue = { 0.0, 0.0, 0.0, 1.0 };

	WGPURenderPassDescriptor descriptor = WGPU_RENDER_PASS_DESCRIPTOR_INIT;
	descriptor.colorAttachmentCount = 1;
	descriptor.colorAttachments = &color;

	const WGPURenderPassEncoder pass =
		wgpuCommandEncoderBeginRenderPass( encoder, &descriptor );
	draw( pass );
	wgpuRenderPassEncoderEnd( pass );
	wgpuRenderPassEncoderRelease( pass );

	const WGPUCommandBuffer commands =
		wgpuCommandEncoderFinish( encoder, nullptr );
	wgpuQueueSubmit( device.Queue(), 1, &commands );
	wgpuCommandBufferRelease( commands );
	wgpuCommandEncoderRelease( encoder );
}

/*
==============================================================================

    idKitPicture

==============================================================================
*/

idKitPicture::idKitPicture( const idKitDevice &device, int width, int height )
	: owner( device ),
	  width( static_cast<uint32_t>( width ) ),
	  height( static_cast<uint32_t>( height ) ) {
	WGPUTextureDescriptor descriptor = WGPU_TEXTURE_DESCRIPTOR_INIT;
	descriptor.usage = WGPUTextureUsage_RenderAttachment
		| WGPUTextureUsage_CopySrc | WGPUTextureUsage_TextureBinding;
	descriptor.size = { this->width, this->height, 1 };
	descriptor.format = FORMAT;
	texture = wgpuDeviceCreateTexture( device.Device(), &descriptor );
	view = wgpuTextureCreateView( texture, nullptr );
}

idKitPicture::~idKitPicture() {
	wgpuTextureViewRelease( view );
	wgpuTextureRelease( texture );
}

void idKitPicture::Draw( const kitDraw_t &draw ) {
	KitDevice_DrawInto( owner, view, draw );
}

#ifndef __EMSCRIPTEN__

std::vector<uint8_t> idKitPicture::Read() const {
	const uint32_t rowSize = width * 4;
	const uint32_t paddedRow = ( rowSize + 255 ) / 256 * 256;

	WGPUBufferDescriptor descriptor = WGPU_BUFFER_DESCRIPTOR_INIT;
	descriptor.usage = WGPUBufferUsage_CopyDst | WGPUBufferUsage_MapRead;
	descriptor.size = static_cast<uint64_t>( paddedRow ) * height;
	const WGPUBuffer buffer =
		wgpuDeviceCreateBuffer( owner.Device(), &descriptor );

	WGPUTexelCopyTextureInfo source = WGPU_TEXEL_COPY_TEXTURE_INFO_INIT;
	source.texture = texture;
	WGPUTexelCopyBufferInfo target = WGPU_TEXEL_COPY_BUFFER_INFO_INIT;
	target.buffer = buffer;
	target.layout.bytesPerRow = paddedRow;
	target.layout.rowsPerImage = height;
	const WGPUExtent3D extent = { width, height, 1 };

	const WGPUCommandEncoder encoder =
		wgpuDeviceCreateCommandEncoder( owner.Device(), nullptr );
	wgpuCommandEncoderCopyTextureToBuffer( encoder, &source, &target, &extent );
	const WGPUCommandBuffer commands =
		wgpuCommandEncoderFinish( encoder, nullptr );
	wgpuQueueSubmit( owner.Queue(), 1, &commands );
	wgpuCommandBufferRelease( commands );
	wgpuCommandEncoderRelease( encoder );

	bool                      done = false;
	WGPUBufferMapCallbackInfo callback = WGPU_BUFFER_MAP_CALLBACK_INFO_INIT;
	callback.mode = WGPUCallbackMode_AllowSpontaneous;
	callback.userdata1 = &done;
	callback.callback = []( WGPUMapAsyncStatus, WGPUStringView, void *done,
							void * ) { *static_cast<bool *>( done ) = true; };
	wgpuBufferMapAsync(
		buffer, WGPUMapMode_Read, 0, descriptor.size, callback );
	while ( !done ) {
		wgpuDevicePoll( owner.Device(), true, nullptr );
	}

	std::vector<uint8_t> pixels( static_cast<size_t>( rowSize ) * height );
	const auto          *mapped = static_cast<const uint8_t *>(
        wgpuBufferGetConstMappedRange( buffer, 0, descriptor.size ) );
	if ( mapped ) {
		for ( uint32_t y = 0; y < height; y++ ) {
			memcpy( &pixels[static_cast<size_t>( y ) * rowSize],
				mapped + static_cast<size_t>( y ) * paddedRow, rowSize );
		}
	}
	wgpuBufferRelease( buffer );
	return pixels;
}

bool idKitPicture::WritePng( const std::string &path ) const {
	const std::vector<uint8_t> pixels = Read();
	std::ofstream              file( path, std::ios::binary );

	stbi_write_png_to_func(
		[]( void *out, void *data, int size ) {
			static_cast<std::ofstream *>( out )->write(
				static_cast<const char *>( data ), size );
		},
		&file, Width(), Height(), 4, pixels.data(), Width() * 4 );
	return !!file.flush();
}

#endif
