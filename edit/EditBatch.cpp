// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include "EditBatch.h"

editResult_t<idJson> EditBatch_ParseJson( std::string_view text ) {
	return idJson::Parse( text ).transform_error(
		[]( const jsonError_t &error ) {
			return editError_t{ .code = EDIT_BAD_JSON,
				.message = error.message,
				.line = error.line };
		} );
}

/*
================
EditBatch_ParseLine
================
*/
editResult_t<editCall_t> EditBatch_ParseLine( std::string_view line ) {
	const auto invalid = []( std::string message ) {
		return std::unexpected( editError_t{ .code = EDIT_INVALID_PARAMETER,
			.message = std::move( message ),
			.hint = "a line is {\"operation\": \"file.read\", "
					"\"parameters\": {\"path\": \"default.cfg\"}}" } );
	};

	const auto json = EditBatch_ParseJson( line );
	if ( !json ) {
		return std::unexpected( json.error() );
	}
	if ( !json->IsObject() ) {
		return invalid( "a line has to be an object" );
	}

	editCall_t call;
	for ( const auto &[name, value] : json->GetObject() ) {
		if ( name == "operation" && value.IsString() ) {
			call.operation = value.GetUTF8();
		} else if ( name == "parameters" ) {
			call.parms = value;
		} else {
			return invalid( "\"" + name + "\" is unknown or no string" );
		}
	}
	if ( call.operation.empty() ) {
		return invalid( "\"operation\" is missing" );
	}
	return call;
}
