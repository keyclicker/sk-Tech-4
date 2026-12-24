// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <webgpu/webgpu.h>

/*
==============================================================================

    A device for programs that have none

    The toolkit draws on any device. In the engine that is the engine's, a
    program of its own and the tests open one here.

==============================================================================
*/

// Records what is in a pass
using kitDraw_t = std::function<void( WGPURenderPassEncoder pass )>;

class idKitDevice {
public:
	// Look for a GPU. It is there when the callback comes, or null and the
	// reason why not. A browser answers after main has returned
	using ready_t = std::function<void(
		std::unique_ptr<idKitDevice> device, const std::string &error )>;
	static void Request( ready_t ready );

	~idKitDevice();

	idKitDevice( const idKitDevice & ) = delete;
	idKitDevice &operator=( const idKitDevice & ) = delete;

	WGPUInstance Instance() const { return instance; }
	WGPUAdapter Adapter() const { return adapter; }
	WGPUDevice Device() const { return device; }
	WGPUQueue Queue() const { return queue; }

	// The first error of WebGPU, a mistake in our code. Empty if there is none
	const std::string &Error() const { return error; }

private:
	struct request_t;

	WGPUInstance instance = nullptr;
	WGPUAdapter  adapter = nullptr;
	WGPUDevice   device = nullptr;
	WGPUQueue    queue = nullptr;
	std::string  error;

	idKitDevice() = default;
	static void AdapterArrived( WGPURequestAdapterStatus status,
		WGPUAdapter adapter, WGPUStringView message, void *data, void * );
	static void DeviceArrived( WGPURequestDeviceStatus status,
		WGPUDevice device, WGPUStringView message, void *data, void * );
};

// Something to draw into that nobody sees, and the way to its pixels. Not in
// a browser, where they come later
class idKitPicture {
public:
	static constexpr WGPUTextureFormat FORMAT = WGPUTextureFormat_RGBA8Unorm;

	idKitPicture( const idKitDevice &device, int width, int height );
	~idKitPicture();

	idKitPicture( const idKitPicture & ) = delete;
	idKitPicture &operator=( const idKitPicture & ) = delete;

	// Draw it: the callback gets a pass
	void Draw( const kitDraw_t &draw );

	WGPUTextureView View() const { return view; }
	int Width() const { return static_cast<int>( width ); }
	int Height() const { return static_cast<int>( height ); }

#ifndef __EMSCRIPTEN__
	// Four bytes for a pixel, from the top left
	std::vector<uint8_t> Read() const;

	// False if the file can't be written
	bool WritePng( const std::string &path ) const;
#endif

private:
	const idKitDevice &owner;
	uint32_t           width;
	uint32_t           height;
	WGPUTexture        texture;
	WGPUTextureView    view;
};

// Record a pass that draws into a view, and submit it
void KitDevice_DrawInto(
	const idKitDevice &device, WGPUTextureView view, const kitDraw_t &draw );
