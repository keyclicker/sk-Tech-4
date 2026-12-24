// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include <algorithm>
#include <functional>

#include "EditDeclFile.h"
#include "EditDocuments.h"
#include "EditFiles.h"
#include "EditMap.h"

namespace fs = std::filesystem;

/*
==============================================================================

    Kinds of documents

==============================================================================
*/

// A text that we know nothing about: scripts, GUIs, configurations
class idEditPlainText final : public idEditDocument {
protected:
	editResult_t<void> Parse( const editHunks_t & ) override { return {}; }
};

std::unique_ptr<idEditDocument> EditDocument_ForPath( std::string_view path ) {
	if ( path.ends_with( ".map" ) ) {
		return std::make_unique<idEditMap>();
	}
	if ( EditDecl_FolderForPath( path ) ) {
		return std::make_unique<idEditDeclFile>();
	}
	return std::make_unique<idEditPlainText>();
}

static size_t HashOf( const std::string &bytes ) {
	return std::hash<std::string>()( bytes );
}

/*
==============================================================================

    idEditDocuments

==============================================================================
*/

idEditDocuments::idEditDocuments( idEditHistory &history )
	: history( history ) {
	history.AddListener( *this );
}

idEditDocuments::~idEditDocuments() {
	history.RemoveListener( *this );
}

void idEditDocuments::DocumentChanged(
	const idEditDocument &document, const editHunks_t &hunks ) {
	for ( entry_t &entry : entries ) {
		if ( entry.document.get() == &document ) {
			entry.hunks = idEditText::Combine( entry.hunks, hunks );
		}
	}
}

/*
================
idEditDocuments::Normalize
================
*/
editResult_t<std::string> idEditDocuments::Normalize( std::string_view path ) {
	std::string normal;

	for ( const char c : path ) {
		normal += c == '\\' ? '/' : idStr::ToLower( c );
	}
	normal = fs::path( normal ).lexically_normal().string();

	if ( normal.empty() || normal.starts_with( '/' ) || normal.ends_with( '/' )
		|| normal.starts_with( "." ) || normal.contains( ':' ) ) {
		return EditFail( EDIT_INVALID_PARAMETER,
			"\"" + std::string( path )
				+ "\" is no path of a file in the game" );
	}
	return normal;
}

/*
================
idEditDocuments::Find
================
*/
idEditDocuments::entry_t *idEditDocuments::Find( std::string_view path ) {
	const auto found = std::ranges::find( entries, path, &entry_t::path );
	return found != entries.end() ? &*found : nullptr;
}

const idEditDocuments::entry_t *idEditDocuments::Find(
	std::string_view path ) const {
	const auto found = std::ranges::find( entries, path, &entry_t::path );
	return found != entries.end() ? &*found : nullptr;
}

bool idEditDocuments::IsChanged( const entry_t &entry ) {
	const idEditText &text = entry.document->Text();

	return entry.isNew
		|| ( entry.isOutside ? HashOf( text.Bytes() ) != entry.sourceHash
							 : text.IsModified() );
}

const idEditDocument *idEditDocuments::FindChanged(
	std::string_view path ) const {
	const auto     normal = Normalize( path );
	const entry_t *entry = normal ? Find( *normal ) : nullptr;

	return entry && IsChanged( *entry ) ? entry->document.get() : nullptr;
}

std::vector<std::string> idEditDocuments::ChangedPaths() const {
	std::vector<std::string> paths;

	for ( const entry_t &entry : entries ) {
		if ( IsChanged( entry ) ) {
			paths.push_back( entry.path );
		}
	}
	return paths;
}

idEditDocuments::entry_t &idEditDocuments::Add( entry_t entry ) {
	history.Attach( *entry.document );
	entries.push_back( std::move( entry ) );
	return entries.back();
}

/*
================
idEditDocuments::ProjectFile

Where the project has a file, empty if it has none. The engine compares names
without case, so it is asked if the plain name doesn't fit
================
*/
fs::path idEditDocuments::ProjectFile( const std::string &path ) const {
	if ( contentFolder.empty() ) {
		return {};
	}

	std::error_code error;
	if ( fs::is_regular_file( contentFolder / path, error ) ) {
		return contentFolder / path;
	}

	const std::unique_ptr<idFile> file = EditFiles_Open( path );
	if ( !file || dynamic_cast<idFile_InZip *>( file.get() ) ) {
		return {};
	}

	const fs::path found = fs::path( file->GetFullPath() ).lexically_normal();
	return found.string().starts_with( ( contentFolder / "" ).string() )
		? found
		: fs::path();
}

/*
================
idEditDocuments::Read

The file that the engine finds, or fail with EDIT_NOT_FOUND
================
*/
editResult_t<idEditDocuments::entry_t> idEditDocuments::Read(
	const std::string &path ) const {
	const fs::path projectFile = ProjectFile( path );
	entry_t        entry = { .path = path,
			   .document = EditDocument_ForPath( path ),
			   .isOutside = projectFile.empty() };
	idEditText     text;

	if ( !entry.isOutside ) {
		editResult_t<idEditText> loaded =
			idEditText::Load( projectFile.string() );
		if ( !loaded ) {
			return std::unexpected( loaded.error() );
		}
		text = std::move( *loaded );
	} else {
		const std::unique_ptr<idFile> file = EditFiles_Open( path );
		if ( !file ) {
			return EditFail( EDIT_NOT_FOUND, "there is no file " + path );
		}

		editResult_t<std::string> bytes = EditFiles_Read( *file );
		if ( !bytes ) {
			return std::unexpected( bytes.error() );
		}
		entry.sourceHash = HashOf( *bytes );
		text = idEditText( std::move( *bytes ) );
	}

	if ( text.Bytes().contains( '\0' ) ) {
		return EditFail( EDIT_INVALID_FILE, "the file is not text", path );
	}
	return entry.document->Open( std::move( text ), path ).transform( [&] {
		return std::move( entry );
	} );
}

/*
================
idEditDocuments::Open
================
*/
editResult_t<idEditDocument *> idEditDocuments::Open( std::string_view path ) {
	const editResult_t<std::string> normal = Normalize( path );
	if ( !normal ) {
		return std::unexpected( normal.error() );
	}

	if ( const entry_t *entry = Find( *normal ) ) {
		if ( entry->isHeld || entry->isOutside || IsChanged( *entry )
			|| !entry->document->Text().IsStale() ) {
			return entry->document.get();
		}

		// its history was about another text
		std::erase_if( entries,
			[&]( const entry_t &old ) { return old.path == *normal; } );
	}

	editResult_t<entry_t> entry = Read( *normal );
	if ( !entry ) {
		return std::unexpected( entry.error() );
	}
	return Add( std::move( *entry ) ).document.get();
}

/*
================
idEditDocuments::Create
================
*/
editResult_t<idEditDocument *> idEditDocuments::Create(
	std::string_view path, std::string bytes ) {
	const editResult_t<std::string> normal = Normalize( path );
	if ( !normal ) {
		return std::unexpected( normal.error() );
	}

	const std::unique_ptr<idFile> file = EditFiles_Open( *normal );
	if ( Find( *normal ) || file || !ProjectFile( *normal ).empty() ) {
		return EditFail(
			EDIT_ALREADY_EXISTS, "there is such a file already", *normal );
	}

	entry_t entry = { .path = *normal,
		.document = EditDocument_ForPath( *normal ),
		.isOutside = true,
		.isNew = true,
		.isCreated = true };

	return entry.document->Open( idEditText( std::move( bytes ) ), *normal )
		.transform( [&] { return Add( std::move( entry ) ).document.get(); } );
}

/*
================
idEditDocuments::TakeChanges
================
*/
std::vector<editFileChange_t> idEditDocuments::TakeChanges() {
	std::vector<editFileChange_t> changes;

	for ( entry_t &entry : entries ) {
		const std::string &bytes = entry.document->Text().Bytes();
		editHunks_t        hunks = std::exchange( entry.hunks, {} );
		const bool         isCreated = std::exchange( entry.isCreated, false );

		if ( isCreated ) {
			hunks = { { 0, "", bytes } };
		}
		if ( hunks.empty() ) {
			continue;
		}
		changes.push_back( { .path = entry.path,
			.file = Target( entry ),
			.isNew = entry.isOutside,
			.diff = Latin1ToUTF8(
				EditDiff_Unified( { isCreated ? "" : entry.path, entry.path },
					bytes, hunks ) ) } );
	}
	return changes;
}

void idEditDocuments::DropCreated() {
	std::erase_if(
		entries, []( const entry_t &entry ) { return entry.isCreated; } );
}

void idEditDocuments::CloseChanged() {
	std::erase_if( entries, IsChanged );
}

/*
==============================================================================

    Together with others

==============================================================================
*/

void idEditDocuments::Hold( std::string_view path ) {
	if ( entry_t *entry = Find( path ) ) {
		entry->isHeld = true;
	}
}

void idEditDocuments::Release( std::string_view path ) {
	if ( entry_t *entry = Find( path ) ) {
		entry->isHeld = false;
	}
}

bool idEditDocuments::IsStale( std::string_view path ) const {
	const entry_t *entry = Find( path );
	if ( !entry ) {
		return false;
	}

	std::error_code error;
	return entry->isOutside
		? !contentFolder.empty() && fs::exists( Target( *entry ), error )
		: entry->document->Text().IsStale();
}

/*
================
WholeChange

From one text to another. What is the same at both ends stays, and with it the
ids of what is there
================
*/
static editHunk_t WholeChange(
	std::string_view before, std::string_view after ) {
	const size_t shorter = std::min( before.size(), after.size() );
	size_t       first = 0;
	while ( first < shorter && before[first] == after[first] ) {
		first++;
	}
	size_t last = 0;
	while ( last < shorter - first
		&& before[before.size() - 1 - last]
			== after[after.size() - 1 - last] ) {
		last++;
	}
	return { first,
		std::string( before.substr( first, before.size() - first - last ) ),
		std::string( after.substr( first, after.size() - first - last ) ) };
}

editResult_t<void> idEditDocuments::ChangeAll(
	std::string_view path, std::string_view bytes ) {
	entry_t *entry = Find( path );
	if ( !entry ) {
		return EditFail(
			EDIT_NOT_FOUND, "it is not open", std::string( path ) );
	}
	return entry->document->Change(
		{ WholeChange( entry->document->Text().Bytes(), bytes ) } );
}

editResult_t<void> idEditDocuments::TakeTheirs( std::string_view path ) {
	entry_t *entry = Find( path );
	if ( !entry ) {
		return EditFail(
			EDIT_NOT_FOUND, "it is not open", std::string( path ) );
	}

	const fs::path file = Target( *entry );
	return idEditText::Load( file.string() )
		.and_then( [&]( const idEditText &theirs ) {
			return ChangeAll( path, theirs.Bytes() );
		} )
		.and_then( [&] { return KeepOurs( path ); } );
}

/*
================
idEditDocuments::KeepOurs

If somebody has deleted the file there is nothing to compare with later, so it
is written again now
================
*/
editResult_t<void> idEditDocuments::KeepOurs( std::string_view path ) {
	entry_t *entry = Find( path );
	if ( !entry ) {
		return EditFail(
			EDIT_NOT_FOUND, "it is not open", std::string( path ) );
	}

	const std::string file = Target( *entry ).string();
	std::error_code   error;
	const auto        kept = fs::exists( file, error )
			   ? entry->document->Rebase( file ).transform( []( const auto & ) {} )
			   : entry->document->SaveAs( file, true );
	if ( kept ) {
		entry->isOutside = false;
		entry->isNew = false;
	}
	return kept;
}

std::string idEditDocuments::BaseOf( std::string_view path ) const {
	const entry_t *entry = Find( path );
	if ( !entry || entry->isNew ) {
		return {};
	}
	return entry->isOutside ? "game-" + std::to_string( entry->sourceHash )
							: entry->document->Text().DiskStamp();
}

/*
==============================================================================

    Saving

==============================================================================
*/

fs::path idEditDocuments::Target( const entry_t &entry ) const {
	const std::string &file = entry.document->Text().Path();

	return file.empty() ? contentFolder / entry.path : fs::path( file );
}

/*
================
idEditDocuments::Save

If one file can't be written, those before it get back what was in them
================
*/
editResult_t<void> idEditDocuments::Save() {
	std::vector<entry_t *> changed;
	for ( entry_t &entry : entries ) {
		if ( IsChanged( entry ) ) {
			changed.push_back( &entry );
		}
	}
	if ( changed.empty() ) {
		return {};
	}
	if ( contentFolder.empty() ) {
		return std::unexpected( editError_t{ .code = EDIT_NO_PROJECT,
			.message = "a change needs a project, game data is only read",
			.hint = "--project names one, `sk4 project create <folder>` "
					"makes one" } );
	}

	// Look at all of them before the first is written
	for ( const entry_t *entry : changed ) {
		std::error_code error;

		if ( !entry->isOutside && entry->document->Text().IsStale() ) {
			return EditFail( EDIT_CHANGED_ON_DISK,
				"the file has changed since it was read",
				Target( *entry ).string() );
		}
		if ( entry->isOutside && fs::exists( Target( *entry ), error ) ) {
			return EditFail( EDIT_CHANGED_ON_DISK,
				"somebody has made the file in the meantime",
				Target( *entry ).string() );
		}
	}

	struct written_t {
		fs::path                  file;
		std::optional<idEditText> before;
	};
	std::vector<written_t> written;

	for ( entry_t *entry : changed ) {
		const fs::path     file = Target( *entry );
		written_t          backup = { file, std::nullopt };
		editResult_t<void> saved;

		if ( entry->isOutside ) {
			std::error_code error;
			fs::create_directories( file.parent_path(), error );
			saved = entry->document->SaveAs( file.string(), false );
		} else {
			// without a backup there is no way back, so don't write
			saved = idEditText::Load( file.string() )
						.and_then( [&]( idEditText old ) {
							backup.before = std::move( old );
							return entry->document->Save();
						} );
		}

		if ( !saved ) {
			for ( written_t &old : written ) {
				std::error_code error;
				const bool      isRestored = old.before
						 ? old.before->SaveAs( old.file.string(), true ).has_value()
						 : fs::remove( old.file, error );

				if ( !isRestored ) {
					saved.error().message +=
						", and " + old.file.string() + " keeps its change";
				}
			}
			return saved;
		}
		written.push_back( std::move( backup ) );
	}

	for ( entry_t *entry : changed ) {
		entry->isOutside = false;
		entry->isNew = false;
	}

	// the engine remembers what is in a folder
	fileSystem->ClearDirCache();
	return {};
}
