// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include <algorithm>

#include "EditRecovery.h"

namespace fs = std::filesystem;

idEditRecovery::idEditRecovery( idEditSession &session ) : session( session ) {
	if ( const auto project = session.GetProject() ) {
		folder = ( *project )->folder / idEditProject::LOCAL_FOLDER / "unsaved";
		ReadIndex();
	}
}

/*
================
idEditRecovery::ReadIndex

An index that is damaged says nothing. The copies stay until the next Write, so
a person can still find them
================
*/
void idEditRecovery::ReadIndex() {
	const auto    text = idEditText::Load( IndexFile().string() );
	const auto    json = text ? idJson::Parse( text->Bytes() )
							  : std::unexpected( jsonError_t{} );
	const idJson *files =
		json && json->IsObject() ? json->Find( "files" ) : nullptr;
	if ( !files || !files->IsArray() ) {
		return;
	}

	for ( const idJson &file : files->GetArray() ) {
		const idJson *path = file.IsObject() ? file.Find( "path" ) : nullptr;
		const idJson *base = file.IsObject() ? file.Find( "base" ) : nullptr;
		if ( !path || !path->IsString() || !base || !base->IsString() ) {
			continue;
		}

		// it comes from a file, so it may be anything
		const auto      normal = idEditDocuments::Normalize( path->GetUTF8() );
		std::error_code error;
		if ( normal && fs::is_regular_file( folder / *normal, error ) ) {
			found.push_back( { *normal, base->GetUTF8() } );
		}
	}
}

editResult_t<void> idEditRecovery::WriteIndex(
	const std::vector<copy_t> &copies ) const {
	idJson files = idJson::Array();
	for ( const copy_t &copy : copies ) {
		files.Append( idJson::Object( {
			{ "path", idJson::FromUTF8( copy.unsaved.path ) },
			{ "base", idJson::FromUTF8( copy.unsaved.base ) },
		} ) );
	}
	return idEditText(
		idJson::Object( { { "files", files } } ).Write( true ) + "\n" )
		.SaveAs( IndexFile().string(), true );
}

editResult_t<bool> idEditRecovery::Fits( const editUnsaved_t &unsaved ) {
	const auto opened = session.Documents().Open( unsaved.path );
	if ( !opened && opened.error().code == EDIT_NOT_FOUND ) {
		return unsaved.base.empty();
	}
	return opened.transform( [&]( const idEditDocument * ) {
		return session.Documents().BaseOf( unsaved.path ) == unsaved.base;
	} );
}

/*
================
idEditRecovery::Restore
================
*/
editResult_t<void> idEditRecovery::Restore() {
	idEditDocuments &documents = session.Documents();
	idEditStep       step(
        session.History(), "recover", session.GetSettings().author );

	for ( const editUnsaved_t &unsaved : found ) {
		const auto copy =
			idEditText::Load( ( folder / unsaved.path ).string() );
		if ( !copy ) {
			return std::unexpected( copy.error() );
		}

		const auto restored =
			documents.Open( unsaved.path )
				.and_then( [&]( const idEditDocument * ) {
					return documents.ChangeAll( unsaved.path, copy->Bytes() );
				} )
				.or_else( [&]( const editError_t &error ) {
					return error.code == EDIT_NOT_FOUND
						? documents.Create( unsaved.path, copy->Bytes() )
							  .transform( []( const idEditDocument * ) {} )
						: editResult_t<void>( std::unexpected( error ) );
				} );
		if ( !restored ) {
			return restored;
		}
	}
	step.Commit();

	// the next Write looks after them, as if they were our own
	for ( editUnsaved_t &unsaved : found ) {
		written.push_back( { std::move( unsaved ) } );
	}
	found.clear();
	return {};
}

editResult_t<void> idEditRecovery::Discard() {
	found.clear();
	written.clear();

	std::error_code error;
	if ( !folder.empty() ) {
		fs::remove_all( folder, error );
	}
	if ( error ) {
		return EditFail(
			EDIT_FILE_ERROR, "it can't be removed", folder.string() );
	}
	return {};
}

/*
================
idEditRecovery::Write

The index goes last. A crash in between leaves the old index, with texts that
are whole, old or new
================
*/
editResult_t<void> idEditRecovery::Write() {
	if ( folder.empty() || !found.empty() ) {
		return {};
	}

	const idEditDocuments &documents = session.Documents();
	std::vector<copy_t>    copies;
	bool                   isSame = true;

	for ( const std::string &path : documents.ChangedPaths() ) {
		const idEditText &text = documents.FindChanged( path )->Text();
		copy_t            copy = { { path, documents.BaseOf( path ) },
					   std::hash<std::string>()( text.Bytes() ) };

		const auto old =
			std::ranges::find_if( written, [&]( const copy_t &one ) {
				return one.unsaved.path == path && one.hash == copy.hash
					&& one.unsaved.base == copy.unsaved.base;
			} );
		if ( old == written.end() ) {
			const fs::path  file = folder / path;
			std::error_code error;
			fs::create_directories( file.parent_path(), error );

			const auto saved =
				idEditText( text.Bytes() ).SaveAs( file.string(), true );
			if ( !saved ) {
				return saved;
			}
			isSame = false;
		}
		copies.push_back( std::move( copy ) );
	}

	if ( copies.empty() ) {
		return written.empty() ? editResult_t<void>() : Discard();
	}
	if ( isSame && copies.size() == written.size() ) {
		return {};
	}
	return WriteIndex( copies ).transform(
		[&] { written = std::move( copies ); } );
}
