// SPDX-License-Identifier: GPL-3.0-or-later

#include "KitSurface.h"

#include <span>

static WGPUSurface CreateSurface(
	const idKitDevice &device, const nativeWindow_t &window ) {
	WGPUSurfaceDescriptor descriptor = WGPU_SURFACE_DESCRIPTOR_INIT;

#ifdef __EMSCRIPTEN__
	WGPUEmscriptenSurfaceSourceCanvasHTMLSelector canvas =
		WGPU_EMSCRIPTEN_SURFACE_SOURCE_CANVAS_HTML_SELECTOR_INIT;
	canvas.selector = { window.canvas, WGPU_STRLEN };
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

	return wgpuInstanceCreateSurface( device.Instance(), &descriptor );
}

idKitSurface::idKitSurface(
	const idKitDevice &device, const nativeWindow_t &window )
	: device( device ) {
	if ( window.system == windowSystem_t::NONE ) {
		return;
	}
	surface = CreateSurface( device, window );

	// not an sRGB one: colors are gamma encoded
	WGPUSurfaceCapabilities capabilities = WGPU_SURFACE_CAPABILITIES_INIT;
	wgpuSurfaceGetCapabilities( surface, device.Adapter(), &capabilities );
	for ( const WGPUTextureFormat offered :
		std::span( capabilities.formats, capabilities.formatCount ) ) {
		if ( offered == WGPUTextureFormat_BGRA8Unorm
			|| offered == WGPUTextureFormat_RGBA8Unorm ) {
			format = offered;
			break;
		}
	}
	wgpuSurfaceCapabilitiesFreeMembers( capabilities );
}

idKitSurface::~idKitSurface() {
	if ( surface ) {
		wgpuSurfaceRelease( surface );
	}
}

// null if there is none now
WGPUTexture idKitSurface::NextTexture() {
	WGPUSurfaceTexture current = WGPU_SURFACE_TEXTURE_INIT;
	wgpuSurfaceGetCurrentTexture( surface, &current );

	if ( current.status == WGPUSurfaceGetCurrentTextureStatus_SuccessOptimal ) {
		return current.texture;
	}
	width = 0; // configure it again for the next one
	if ( current.status
		== WGPUSurfaceGetCurrentTextureStatus_SuccessSuboptimal ) {
		return current.texture;
	}
	if ( current.texture ) {
		wgpuTextureRelease( current.texture );
	}
	return nullptr;
}

bool idKitSurface::Draw( int newWidth, int newHeight, const kitDraw_t &draw ) {
	if ( newWidth <= 0 || newHeight <= 0 ) {
		return true; // minimized
	}
	const bool resized = newWidth != width || newHeight != height;
	width = newWidth;
	height = newHeight;

	if ( !surface ) {
		if ( resized ) {
			hidden.emplace( device, width, height );
		}
		hidden->Draw( draw );
		return true;
	}

	if ( resized ) {
		WGPUSurfaceConfiguration configuration =
			WGPU_SURFACE_CONFIGURATION_INIT;
		configuration.device = device.Device();
		configuration.format = format;
		configuration.usage = WGPUTextureUsage_RenderAttachment;
		configuration.width = static_cast<uint32_t>( width );
		configuration.height = static_cast<uint32_t>( height );
		configuration.presentMode = WGPUPresentMode_Fifo;
		wgpuSurfaceConfigure( surface, &configuration );
	}

	const WGPUTexture texture = NextTexture();
	if ( !texture ) {
		return false;
	}
	const WGPUTextureView view = wgpuTextureCreateView( texture, nullptr );
	KitDevice_DrawInto( device, view, draw );
	wgpuTextureViewRelease( view );

#ifndef __EMSCRIPTEN__
	wgpuSurfacePresent( surface ); // a browser does it by itself
#endif
	wgpuTextureRelease( texture );
	return true;
}
