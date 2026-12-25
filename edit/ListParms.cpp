// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include <algorithm>

#include "ListParms.h"

editParm_t LimitParm() {
	return { .name = "limit",
		.help = "no more results than this, 0 for all. `total` counts them all",
		.type = EDIT_INTEGER,
		.defaultValue = 100 };
}

size_t CountWithin( const idEditParms &parms, size_t found ) {
	const int limit = parms.GetInteger( "limit" );
	return limit > 0 ? std::min<size_t>( limit, found ) : found;
}
