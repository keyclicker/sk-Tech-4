// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "EditOperation.h"

/*
==============================================================================

    What operations with a list as their result have in common

    `limit` cuts the list, and `total` counts what was found.

==============================================================================
*/

editParm_t LimitParm();

// how many of `found` results `limit` lets through
size_t CountWithin( const idEditParms &parms, size_t found );
