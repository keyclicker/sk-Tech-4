// SPDX-License-Identifier: GPL-3.0-or-later

#include "../../idlib/precompiled.h"

#include <optional>

#include "webgpu_local.h"

#ifndef __EMSCRIPTEN__
#include <webgpu/wgpu.h>
#endif

/*
==============================================================================

    The device and the surface.

    The only file that knows whether WebGPU comes from a browser or from
    wgpu-native. Differences that matter here:

    - a browser answers after we return to it, wgpu-native when it is polled
    - wgpuInstanceWaitAny does not exist in wgpu-native
    - wgpu-native tells about an error during the call, a browser later
    - wgpu-native aborts the process when it gets an invalid command buffer,
      a browser reports it. The same for submits to a device that is lost

==============================================================================
*/

namespace webgpu {

gpu_t gpu;

static idCVar r_webgpuCompression( "r_webgpuCompression", "1",
	CVAR_RENDERER | CVAR_BOOL | CVAR_INIT,
	"0 = decode compressed textures on the CPU, as devices without BC do" );

static WGPUInstance instance;
static WGPUAdapter  adapter;

// What the last request got, until OpenDevice takes it
static struct {
	WGPUAdapter adapter;
	WGPUDevice  device;
	std::string error;
	bool        done;
	void ( *ready )();
} request;

// Requests have numbers, for a device to be told from the one before it
static int  numRequests;
static int  openRequest; // of gpu.device
static int  lostRequest; // of the last device that got lost
static bool recovering;

// a device that belongs to somebody else, see webgpu_host.h
static std::optional<webgpuHost_t> host;
static webgpuTarget_t              hostTarget;

// A browser paces the frames by itself
#ifndef __EMSCRIPTEN__
const int  MAX_SUBMITS_IN_FLIGHT = 3;
static int numSubmits; // to gpu.device
#endif

// not idStr, whose memory is gone before static objects are
static std::string vendorName;
static std::string deviceName;
static std::string apiName;

// what the callbacks report. They run inside of WebGPU calls, where nobody
// may throw
static std::string deviceError;
static int         numDeviceErrors;

static std::vector<std::string>     objectErrors;
static std::unordered_set<uint32_t> brokenObjects;

/*
================
ToString
================
*/
static std::string ToString( const WGPUStringView &view ) {
	if ( !view.data ) {
		return "";
	}
	if ( view.length == WGPU_STRLEN ) {
		return view.data;
	}
	return std::string( view.data, view.length );
}

/*
==============================================================================

    Device

==============================================================================
*/

/*
================
CreateInstance
================
*/
static WGPUInstance CreateInstance() {
#ifdef __EMSCRIPTEN__
	return wgpuCreateInstance( nullptr );
#else
	// not OpenGL, which can't do all we need and is slow to look for
	WGPUInstanceExtras extras = {};
	extras.chain.sType = static_cast<WGPUSType>( WGPUSType_InstanceExtras );
	extras.backends = WGPUInstanceBackend_Primary;

	WGPUInstanceDescriptor descriptor = WGPU_INSTANCE_DESCRIPTOR_INIT;
	descriptor.nextInChain = &extras.chain;

	return wgpuCreateInstance( &descriptor );
#endif
}

/*
================
FinishRequest
================
*/
static void FinishRequest( const std::string &error ) {
	request.error = error;
	request.done = true;

	if ( request.ready ) {
		request.ready();
	}
}

/*
================
DeviceArrived
================
*/
static void DeviceArrived( WGPURequestDeviceStatus status, WGPUDevice device,
	WGPUStringView message, void *, void * ) {
	if ( status == WGPURequestDeviceStatus_Success ) {
		request.device = device;
	}
	FinishRequest( ToString( message ) );
}

/*
================
AdapterArrived
================
*/
static void AdapterArrived( WGPURequestAdapterStatus status, WGPUAdapter found,
	WGPUStringView message, void *, void * ) {
	if ( status != WGPURequestAdapterStatus_Success ) {
		FinishRequest( ToString( message ) );
		return;
	}

	request.adapter = found;

	// take what the GPU has: tiled pictures and big maps may need it
	WGPULimits limits = WGPU_LIMITS_INIT;
	WGPULimits available = WGPU_LIMITS_INIT;
	wgpuAdapterGetLimits( found, &available );
	limits.maxTextureDimension2D = available.maxTextureDimension2D;

	const WGPUFeatureName blockCompression =
		WGPUFeatureName_TextureCompressionBC;

	WGPUDeviceDescriptor descriptor = WGPU_DEVICE_DESCRIPTOR_INIT;
	descriptor.requiredLimits = &limits;
	descriptor.requiredFeatureCount =
		wgpuAdapterHasFeature( found, blockCompression ) ? 1 : 0;
	descriptor.requiredFeatures = &blockCompression;

	descriptor.uncapturedErrorCallbackInfo.callback =
		[]( const WGPUDevice *, WGPUErrorType, WGPUStringView message, void *,
			void * ) {
			// the first one is the cause of the others
			if ( numDeviceErrors++ == 0 ) {
				deviceError = ToString( message );
			}
		};

	descriptor.deviceLostCallbackInfo.mode = WGPUCallbackMode_AllowSpontaneous;
	descriptor.deviceLostCallbackInfo.userdata1 =
		reinterpret_cast<void *>( static_cast<intptr_t>( numRequests ) );
	descriptor.deviceLostCallbackInfo.callback =
		[]( const WGPUDevice *, WGPUDeviceLostReason, WGPUStringView,
			void *number, void * ) {
			lostRequest = Max( lostRequest,
				static_cast<int>( reinterpret_cast<intptr_t>( number ) ) );
		};

	WGPURequestDeviceCallbackInfo callback =
		WGPU_REQUEST_DEVICE_CALLBACK_INFO_INIT;
	callback.mode = WGPUCallbackMode_AllowSpontaneous;
	callback.callback = DeviceArrived;

	wgpuAdapterRequestDevice( found, &descriptor, callback );
}

/*
================
DeviceLost
================
*/
bool DeviceLost() {
	return gpu.device && lostRequest == openRequest;
}

/*
================
RecoverDevice

Everything that was on the device has to be made again, which is what a
vid_restart does. It runs between two frames, not inside of this one
================
*/
void RecoverDevice() {
	if ( recovering ) {
		return;
	}
	recovering = true;

	common->Warning( "The graphics device was lost, starting a new one" );

	// before what a script still has to do
	const auto restart = []() {
		cmdSystem->BufferCommandText( CMD_EXEC_INSERT, "vid_restart\n" );
	};

#ifdef __EMSCRIPTEN__
	WebGPU_RequestDevice( restart );
#else
	restart();
#endif
}

/*
================
CloseDevice
================
*/
static void CloseDevice() {
	if ( gpu.device ) {
		wgpuQueueRelease( gpu.queue );
		wgpuDeviceRelease( gpu.device );
		wgpuAdapterRelease( adapter );
	}

	gpu = {};
	adapter = nullptr;

	numDeviceErrors = 0;
	objectErrors.clear();
	brokenObjects.clear();
}

/*
================
AdoptDevice

Take the device of the host instead of asking for one
================
*/
static void AdoptDevice() {
	instance = host->instance;
	request.adapter = host->adapter;
	request.device = host->device;
	numRequests++;

	// CloseDevice releases them, once each
	wgpuInstanceAddRef( instance );
	wgpuAdapterAddRef( request.adapter );
	wgpuDeviceAddRef( request.device );
}

/*
================
OpenDevice
================
*/
bool OpenDevice() {
	if ( gpu.device && !DeviceLost() ) {
		return true;
	}
	CloseDevice();

	if ( host ) {
		AdoptDevice();
	}

#ifndef __EMSCRIPTEN__
	if ( !host ) {
		WebGPU_RequestDevice( nullptr );

		while ( !request.done ) {
			wgpuInstanceProcessEvents( instance );
		}
	}
#endif

	if ( !request.device ) {
		common->Printf( "...no WebGPU device: %s\n", request.error.c_str() );
		return false;
	}

	adapter = std::exchange( request.adapter, nullptr );
	gpu.device = std::exchange( request.device, nullptr );
	gpu.queue = wgpuDeviceGetQueue( gpu.device );
	gpu.blockCompression = wgpuDeviceHasFeature(
		gpu.device, WGPUFeatureName_TextureCompressionBC );

	WGPULimits limits = WGPU_LIMITS_INIT;
	wgpuDeviceGetLimits( gpu.device, &limits );
	gpu.maxTextureSize = limits.maxTextureDimension2D;

	openRequest = numRequests;
	recovering = false;

#ifndef __EMSCRIPTEN__
	numSubmits = 0;
#endif

	return true;
}

/*
================
LoseDevice_f

What a driver that crashes does to us, for tests
================
*/
void LoseDevice_f( const idCmdArgs &args ) {
	if ( gpu.device ) {
		wgpuDeviceDestroy( gpu.device );
	}
}

/*
================
DescribeDevice
================
*/
void DescribeDevice() {
	WGPUAdapterInfo info = WGPU_ADAPTER_INFO_INIT;
	wgpuAdapterGetInfo( adapter, &info );

	vendorName = ToString( info.vendor );
	deviceName = ToString( info.device );
	if ( deviceName.empty() ) {
		deviceName = ToString( info.architecture ); // all that a browser tells
	}

	static const struct {
		WGPUBackendType type;
		const char     *name;
	} apis[] = {
		{ WGPUBackendType_Vulkan, "WebGPU on Vulkan" },
		{ WGPUBackendType_Metal, "WebGPU on Metal" },
		{ WGPUBackendType_D3D12, "WebGPU on Direct3D 12" },
		{ WGPUBackendType_D3D11, "WebGPU on Direct3D 11" },
		{ WGPUBackendType_OpenGL, "WebGPU on OpenGL" },
		{ WGPUBackendType_OpenGLES, "WebGPU on OpenGL ES" },
	};

	apiName = "WebGPU";
	for ( const auto &api : apis ) {
		if ( api.type == info.backendType ) {
			apiName = api.name;
		}
	}

	wgpuAdapterInfoFreeMembers( info );

	if ( !r_webgpuCompression.GetBool() ) {
		gpu.blockCompression = false;
	}

	glConfig.vendor_string = vendorName.c_str();
	glConfig.renderer_string = deviceName.c_str();
	glConfig.version_string = apiName.c_str();

	glConfig.maxTextureSize = gpu.maxTextureSize;
	glConfig.maxTextureAnisotropy = 16.0f;

	// what the device can't sample is decoded
	glConfig.textureCompressionAvailable = true;

	glConfig.colorBits = 32;
	glConfig.depthBits = 24;
	glConfig.stencilBits = 8;
}

/*
================
PollDevice
================
*/
void PollDevice( bool wait ) {
#ifndef __EMSCRIPTEN__
	if ( !DeviceLost() ) {
		wgpuDevicePoll( gpu.device, wait, nullptr );
	}
#endif
	wgpuInstanceProcessEvents( instance );
}

/*
==============================================================================

    Errors

    Game data can make WebGPU refuse a texture or a program. The object is
    left out then, the rest of the picture is still drawn. Any other error is
    a bug of ours.

==============================================================================
*/

static const WGPUErrorFilter objectFilters[] = {
	WGPUErrorFilter_Validation,
	WGPUErrorFilter_OutOfMemory,

#ifdef __EMSCRIPTEN__
	WGPUErrorFilter_Internal, // wgpu-native panics when it sees it
#endif
};

/*
================
NewObjectId
================
*/
uint32_t NewObjectId() {
	static uint32_t lastId;

	return ++lastId;
}

/*
================
BeginObject
================
*/
void BeginObject() {
	for ( const WGPUErrorFilter filter : objectFilters ) {
		wgpuDevicePushErrorScope( gpu.device, filter );
	}
}

/*
================
EndObject
================
*/
void EndObject( uint32_t id ) {
	WGPUPopErrorScopeCallbackInfo callback =
		WGPU_POP_ERROR_SCOPE_CALLBACK_INFO_INIT;
	callback.mode = WGPUCallbackMode_AllowSpontaneous;
	callback.userdata1 =
		reinterpret_cast<void *>( static_cast<uintptr_t>( id ) );
	callback.callback = []( WGPUPopErrorScopeStatus, WGPUErrorType type,
							WGPUStringView message, void *id, void * ) {
		if ( type == WGPUErrorType_NoError ) {
			return;
		}

		const bool added = brokenObjects
							   .insert( static_cast<uint32_t>(
								   reinterpret_cast<uintptr_t>( id ) ) )
							   .second;
		if ( added ) {
			objectErrors.push_back( ToString( message ) );
		}
	};

	for ( size_t i = 0; i < std::size( objectFilters ); i++ ) {
		wgpuDevicePopErrorScope( gpu.device, callback );
	}
}

/*
================
IsBroken
================
*/
bool IsBroken( uint32_t id ) {
	return !brokenObjects.empty() && brokenObjects.contains( id );
}

/*
================
CheckDeviceErrors
================
*/
bool CheckDeviceErrors() {
	const int count = std::exchange( numDeviceErrors, 0 );

	// a lost device fails at everything
	if ( DeviceLost() ) {
		objectErrors.clear();
		return false;
	}

	for ( const std::string &error : std::exchange( objectErrors, {} ) ) {
		common->Warning( "WebGPU can't use an object: %s", error.c_str() );
	}

	if ( !count ) {
		return true;
	}

#ifdef _DEBUG
	common->FatalError(
		"WebGPU, 1 of %d errors: %s", count, deviceError.c_str() );
#else
	common->Warning( "WebGPU, 1 of %d errors: %s", count, deviceError.c_str() );
#endif
	return false;
}

/*
================
FinishCommands
================
*/
WGPUCommandBuffer FinishCommands( WGPUCommandEncoder encoder ) {
	const int count = numDeviceErrors;

	const WGPUCommandBuffer commands =
		wgpuCommandEncoderFinish( encoder, nullptr );
	wgpuCommandEncoderRelease( encoder );

	// only wgpu-native has told by now, and only it needs to be spared them
	if ( numDeviceErrors != count || DeviceLost() ) {
		wgpuCommandBufferRelease( commands );
		return nullptr;
	}
	return commands;
}

/*
================
SubmitCommands
================
*/
void SubmitCommands( WGPUCommandBuffer commands ) {
#ifdef __EMSCRIPTEN__
	wgpuQueueSubmit( gpu.queue, 1, &commands );
#else
	static WGPUSubmissionIndex submits[MAX_SUBMITS_IN_FLIGHT];

	WGPUSubmissionIndex &oldest = submits[numSubmits % MAX_SUBMITS_IN_FLIGHT];

	if ( numSubmits >= MAX_SUBMITS_IN_FLIGHT ) {
		wgpuDevicePoll( gpu.device, true, &oldest );
	}

	oldest = wgpuQueueSubmitForIndex( gpu.queue, 1, &commands );
	numSubmits++;
#endif

	wgpuCommandBufferRelease( commands );
}

/*
==============================================================================

    Surface

==============================================================================
*/

static struct {
	WGPUSurface       surface;
	WGPUTextureFormat format = WGPUTextureFormat_BGRA8Unorm;
	WGPUPresentMode   unlocked; // for r_swapInterval 0

	int width, height; // as configured, 0 if it isn't
	int swapInterval;
} output;

/*
================
CreateSurface
================
*/
static WGPUSurface CreateSurface( const nativeWindow_t &window ) {
	WGPUSurfaceDescriptor descriptor = WGPU_SURFACE_DESCRIPTOR_INIT;

#ifdef __EMSCRIPTEN__
	WGPUEmscriptenSurfaceSourceCanvasHTMLSelector canvas =
		WGPU_EMSCRIPTEN_SURFACE_SOURCE_CANVAS_HTML_SELECTOR_INIT;
	canvas.selector = MakeString( window.canvas );
	descriptor.nextInChain = &canvas.chain;
#else
	WGPUSurfaceSourceXlibWindow     x11 = WGPU_SURFACE_SOURCE_XLIB_WINDOW_INIT;
	WGPUSurfaceSourceWaylandSurface wayland =
		WGPU_SURFACE_SOURCE_WAYLAND_SURFACE_INIT;

	if ( window.system == windowSystem_t::X11 ) {
		x11.display = window.display;
		x11.window = window.window;
		descriptor.nextInChain = &x11.chain;
	} else {
		wayland.display = window.display;
		wayland.surface = window.surface;
		descriptor.nextInChain = &wayland.chain;
	}
#endif

	return wgpuInstanceCreateSurface( instance, &descriptor );
}

/*
================
OpenSurface
================
*/
void OpenSurface( const nativeWindow_t &window ) {
	if ( window.system == windowSystem_t::NONE ) {
		common->Printf( "...no window to present to\n" );
		return;
	}

	output.surface = CreateSurface( window );

	WGPUSurfaceCapabilities capabilities = WGPU_SURFACE_CAPABILITIES_INIT;
	if ( !output.surface
		|| wgpuSurfaceGetCapabilities( output.surface, adapter, &capabilities )
			!= WGPUStatus_Success
		|| !capabilities.formatCount ) {
		common->Warning( "WebGPU can't present to this window" );
		CloseSurface();
		return;
	}

	// not an sRGB one: the engine works on gamma encoded colors
	for ( size_t i = 0; i < capabilities.formatCount; i++ ) {
		const WGPUTextureFormat format = capabilities.formats[i];

		if ( format == WGPUTextureFormat_BGRA8Unorm
			|| format == WGPUTextureFormat_RGBA8Unorm ) {
			output.format = format;
			break;
		}
	}

	// every surface has Fifo
	const std::span presentModes(
		capabilities.presentModes, capabilities.presentModeCount );
	const auto canPresent = [&]( WGPUPresentMode mode ) {
		return std::ranges::find( presentModes, mode ) != presentModes.end();
	};

	if ( canPresent( WGPUPresentMode_Immediate ) ) {
		output.unlocked = WGPUPresentMode_Immediate;
	} else if ( canPresent( WGPUPresentMode_Mailbox ) ) {
		output.unlocked = WGPUPresentMode_Mailbox;
	} else {
		output.unlocked = WGPUPresentMode_Fifo;
	}

	wgpuSurfaceCapabilitiesFreeMembers( capabilities );
}

/*
================
CloseSurface
================
*/
void CloseSurface() {
	if ( output.surface ) {
		if ( output.width ) {
			wgpuSurfaceUnconfigure( output.surface );
		}
		wgpuSurfaceRelease( output.surface );
	}

	output.surface = nullptr;
	output.width = output.height = 0;
}

/*
================
SurfaceFormat
================
*/
WGPUTextureFormat SurfaceFormat() {
	return host ? webgpuTarget_t::FORMAT : output.format;
}

const webgpuTarget_t *HostTarget() {
	return host ? &hostTarget : nullptr;
}

/*
================
AcquireSurfaceTexture
================
*/
WGPUTexture AcquireSurfaceTexture() {
	if ( !output.surface ) {
		return nullptr;
	}

	const int swapInterval = r_swapInterval.GetInteger();

	if ( output.width != glConfig.vidWidth
		|| output.height != glConfig.vidHeight
		|| output.swapInterval != swapInterval ) {
		output.width = glConfig.vidWidth;
		output.height = glConfig.vidHeight;
		output.swapInterval = swapInterval;

		WGPUSurfaceConfiguration configuration =
			WGPU_SURFACE_CONFIGURATION_INIT;
		configuration.device = gpu.device;
		configuration.format = output.format;
		configuration.width = output.width;
		configuration.height = output.height;
		configuration.presentMode =
			swapInterval ? WGPUPresentMode_Fifo : output.unlocked;

		wgpuSurfaceConfigure( output.surface, &configuration );
	}

	// wgpu-native aborts if we ask for a texture of a lost device
	if ( DeviceLost() ) {
		return nullptr;
	}

	WGPUSurfaceTexture current = WGPU_SURFACE_TEXTURE_INIT;
	wgpuSurfaceGetCurrentTexture( output.surface, &current );

	switch ( current.status ) {
		case WGPUSurfaceGetCurrentTextureStatus_SuccessOptimal:
			return current.texture;

		case WGPUSurfaceGetCurrentTextureStatus_SuccessSuboptimal:
			// good enough to show, the next frame gets a better one
			output.width = 0;
			return current.texture;

		default:
			// the window changed under us: miss this frame, not the next
			if ( current.texture ) {
				wgpuTextureRelease( current.texture );
			}
			output.width = 0;
			return nullptr;
	}
}

/*
================
PresentSurface

a browser does it when we return to it
================
*/
void PresentSurface() {
#ifndef __EMSCRIPTEN__
	wgpuSurfacePresent( output.surface );
#endif
}

} // namespace webgpu

/*
================
WebGPU_SetHost
================
*/
void WebGPU_SetHost( const webgpuHost_t &host ) {
	webgpu::host = host;
}

void WebGPU_SetTarget( webgpuTarget_t target ) {
	webgpu::hostTarget = std::move( target );
}

/*
================
WebGPU_RequestDevice
================
*/
void WebGPU_RequestDevice( void ( *ready )() ) {
	using namespace webgpu;

	numRequests++;
	request = {};
	request.ready = ready;

	if ( !instance ) {
		instance = CreateInstance();
	}

	WGPURequestAdapterOptions options = WGPU_REQUEST_ADAPTER_OPTIONS_INIT;
	options.powerPreference = WGPUPowerPreference_HighPerformance;

	WGPURequestAdapterCallbackInfo callback =
		WGPU_REQUEST_ADAPTER_CALLBACK_INFO_INIT;
	callback.mode = WGPUCallbackMode_AllowSpontaneous;
	callback.callback = AdapterArrived;

	wgpuInstanceRequestAdapter( instance, &options, callback );
}
