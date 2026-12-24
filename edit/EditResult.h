// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "EditError.h"

// what a function of the editing API gives, or why it can't
template<class type>
using editResult_t = std::expected<type, editError_t>;

/*
================
EditFail

    return EditFail( EDIT_NOT_FOUND, "there is no entity \"door_1\"" );
================
*/
inline std::unexpected<editError_t> EditFail(
	editErrorCode_t code, std::string message, std::string file = {} ) {
	return std::unexpected( editError_t{
		.code = code,
		.message = std::move( message ),
		.file = std::move( file ),
	} );
}
