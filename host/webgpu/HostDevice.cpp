// SPDX-License-Identifier: GPL-3.0-or-later

#include "../../edit/precompiled.h"

#include "../../renderer/webgpu/webgpu_host.h"
#include "../../sys/native_window.h"
#include "HostDevice.h"

// what the engine asks for a window, which it doesn't have here
nativeWindow_t WebGPUWindow_GetNative() {
	return {};
}

void HostDevice_Share( const idKitDevice &device ) {
	WebGPU_SetHost( { .instance = device.Instance(),
		.adapter = device.Adapter(),
		.device = device.Device() } );
}
