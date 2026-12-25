// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "EditDiff.h"
#include "EditDocument.h"
#include "EditHistory.h"

/*
==============================================================================

    The documents that are open, by their paths in the game

    An operation asks for `def/a.def` and gets the document, wherever the
    file is. A file of the project is changed in place. One of the game, in a
    pk4 or loose, is only read: what changes becomes a loose file in the
    project, which the engine finds first.

    Nothing is written before Save, and then all of it or nothing.

==============================================================================
*/

// An empty document of the class that fits to a path
std::unique_ptr<idEditDocument> EditDocument_ForPath( std::string_view path );

class idEditDocuments final : private idEditListener {
public:
	explicit idEditDocuments( idEditHistory &history );
	~idEditDocuments() override;

	idEditDocuments( const idEditDocuments & ) = delete;
	idEditDocuments &operator=( const idEditDocuments & ) = delete;

	// Where the files of the project are, empty without a project: then
	// documents can be read, but not saved
	void SetContentFolder( std::filesystem::path folder ) {
		contentFolder = std::move( folder );
	}

	// Lower case and slashes, as the engine compares them. Fails if the path
	// leads out of the game
	static editResult_t<std::string> Normalize( std::string_view path );

	// The document at a path. One that is open and has no changes is read
	// again if somebody else wrote the file
	editResult_t<idEditDocument *> Open( std::string_view path );

	// The same for an operation that knows the class
	template<class document_t>
	editResult_t<document_t *> OpenAs( std::string_view path ) {
		return Open( path ).and_then(
			[&]( idEditDocument *document ) -> editResult_t<document_t *> {
				if ( auto *wanted = dynamic_cast<document_t *>( document ) ) {
					return wanted;
				}
				return EditFail( EDIT_INVALID_PARAMETER,
					"this kind of file can't be used here",
					std::string( path ) );
			} );
	}

	// A new file with this text. Fails if the engine finds one already
	editResult_t<idEditDocument *> Create(
		std::string_view path, std::string bytes );

	// One that is open and is not what the engine finds on disk, or nullptr.
	// Whoever reads files looks here first
	const idEditDocument *FindChanged( std::string_view path ) const;
	// the paths of all those
	std::vector<std::string> ChangedPaths() const;

	// What has changed since the last call, for the answer of an operation
	std::vector<editFileChange_t> TakeChanges();
	// Forget documents that were created since then, their step was cancelled
	void DropCreated();

	editResult_t<void> Save();

	// Give up what isn't saved
	void CloseChanged();

	//
	// For a program that has a document open for hours
	//

	// Somebody has a pointer to the document. Open gives it as it is until
	// then, whatever is on disk
	void Hold( std::string_view path );
	void Release( std::string_view path );

	// Whether somebody else has written the file since it was read. This reads
	// all of it
	bool IsStale( std::string_view path ) const;
	// Take what is on disk now, as a step of the history. Ours can be undone
	editResult_t<void> TakeTheirs( std::string_view path );
	// The next save overwrites what is on disk now
	editResult_t<void> KeepOurs( std::string_view path );

	// Another text for an open document, by one change
	editResult_t<void> ChangeAll(
		std::string_view path, std::string_view bytes );

	// What a document was made from, whatever has been changed since. Two
	// sessions have the same if they began with the same file
	std::string BaseOf( std::string_view path ) const;

private:
	struct entry_t {
		std::string                     path;
		std::unique_ptr<idEditDocument> document;

		// it isn't in the project yet, and this is what it was read as
		bool     isOutside = false;
		uint64_t sourceHash = 0;

		bool isHeld = false;    // by a pointer
		bool isNew = false;     // the engine has no such file
		bool isCreated = false; // since the last TakeChanges

		editHunks_t hunks; // since the last TakeChanges
	};

	idEditHistory        &history;
	std::filesystem::path contentFolder;
	std::vector<entry_t>  entries; // few, in the order they were opened

	entry_t *Find( std::string_view path );
	const entry_t *Find( std::string_view path ) const;
	entry_t &Add( entry_t entry );
	std::filesystem::path Target( const entry_t &entry ) const;
	static bool IsChanged( const entry_t &entry );
	std::filesystem::path ProjectFile( const std::string &path ) const;
	editResult_t<entry_t> Read( const std::string &path ) const;

	void DocumentChanged(
		const idEditDocument &document, const editHunks_t &hunks ) override;
};
