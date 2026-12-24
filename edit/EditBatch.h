// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <string>
#include <string_view>

#include "EditResult.h"

/*
==============================================================================

    A line of a batch

    `{"operation": "file.read", "parameters": {"path": "default.cfg"}}`, as
    `sk4 batch` and the tests of a project have it.

==============================================================================
*/

struct editCall_t {
	std::string operation;
	idJson      parms = idJson::Object();
};

// a text that comes from outside as JSON
editResult_t<idJson> EditBatch_ParseJson( std::string_view text );

editResult_t<editCall_t> EditBatch_ParseLine( std::string_view line );
