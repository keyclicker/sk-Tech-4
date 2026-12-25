// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <string>

/*
==============================================================================

    Materials that no file has

    What a program draws for itself, a light that shows everything for one.

==============================================================================
*/

// The body is what is between the braces. The first one of a name stays
const idMaterial *HostMaterial_Make(
	const char *name, const std::string &body );

// A white light without an end. An ambient one comes from everywhere, so
// that nothing is black
const idMaterial *HostMaterial_Light( const char *name, bool isAmbient );
