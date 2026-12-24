// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include "EditDocument.h"
#include "EditHistory.h"

idEditDocument::~idEditDocument() {
	if ( history ) {
		history->Detach( *this );
	}
}

editResult_t<void> idEditDocument::Open(
	idEditText start, std::string startName ) {
	text = std::move( start );
	name = std::move( startName );
	return Parse( {} );
}

editResult_t<void> idEditDocument::SaveAs(
	const std::string &path, bool overwrite ) {
	const bool               isNamedAfterFile = name == text.Path();
	const editResult_t<void> saved = text.SaveAs( path, overwrite );

	if ( saved && isNamedAfterFile ) {
		name = path;
	}
	return saved;
}

std::unexpected<editError_t> idEditDocument::ErrorAt(
	size_t offset, editErrorCode_t code, std::string message ) const {
	const editPlace_t place = text.PlaceOf( offset );

	return std::unexpected( editError_t{
		.code = code,
		.message = std::move( message ),
		.file = name,
		.line = place.line,
		.column = place.column,
	} );
}

editResult_t<void> idEditDocument::Apply( const editHunks_t &hunks ) {
	text.Replace( hunks );

	editResult_t<void> parsed = Parse( hunks );
	if ( !parsed ) {
		text.Replace( idEditText::Inverse( hunks ) );
	}
	return parsed;
}

editResult_t<void> idEditDocument::Change( editHunks_t hunks ) {
	std::erase_if( hunks, []( const editHunk_t &hunk ) {
		return hunk.removed == hunk.inserted;
	} );
	if ( hunks.empty() ) {
		return {};
	}

	const editIds_t    before = Ids() ? *Ids() : editIds_t();
	editResult_t<void> applied = Apply( hunks );

	if ( applied && history ) {
		editChange_t change = { this, std::move( hunks ) };

		if ( Ids() && *Ids() != before ) {
			change.ids = { before, *Ids() };
		}
		history->Record( std::move( change ) );
	}
	return applied;
}
