// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "../../toolkit/webgpu/KitDevice.h"

/*
==============================================================================

    One device for the engine and its host

    What the engine draws ends in a texture of the host, see
    renderer/webgpu/webgpu_host.h.

==============================================================================
*/

// Before the engine starts: it draws on this device
void HostDevice_Share( const idKitDevice &device );
