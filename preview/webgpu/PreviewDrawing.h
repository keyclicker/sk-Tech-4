// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "../../toolkit/webgpu/KitDevice.h"
#include "../Preview.h"

// Draw what a preview shows, in a frame of the engine that is as large as the
// picture. The engine has to be on the same device, see HostDevice_Share
void PreviewDrawing_Draw( const idPreview &preview, const idKitPicture &into );
