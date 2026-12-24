// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include <algorithm>

#include "EditDecls.h"
#include "EditReferences.h"

static std::string KeyOf( declType_t type, std::string_view canonicalName ) {
	std::string key( 1, (char)( 'A' + type ) );
	return key += canonicalName;
}

/*
================
idEditDecls::Read

What was scanned before is taken again if the file is the same. One in a pk4
can't change while the engine has it open
================
*/
editResult_t<editDeclSource_t> idEditDecls::Read( const std::string &path ) {
	const auto old =
		std::ranges::find( sources, path, &editDeclSource_t::path );
	const auto isScanned = old != sources.end() && old->scanned;

	// EditDocument_ForPath makes one of these for every path that we ask for
	if ( const auto *document = static_cast<const idEditDeclFile *>(
			 documents.FindChanged( path ) ) ) {
		return editDeclSource_t{
			.path = path, .origin = {}, .file = document, .isUnsaved = true
		};
	}

	const std::unique_ptr<idFile> file = EditFiles_Open( path );
	if ( !file ) {
		return EditFail( EDIT_NOT_FOUND, "there is no file " + path );
	}

	editDeclSource_t source = {
		.path = path,
		.origin = EditFiles_Origin( *file ),
	};
	const bool isSameFile = isScanned && old->origin == source.origin;
	if ( isSameFile && source.origin.isPacked ) {
		return std::move( *old );
	}

	editResult_t<std::string> bytes = EditFiles_Read( *file );
	if ( !bytes ) {
		return std::unexpected( bytes.error() );
	}
	if ( isSameFile && old->file->Text().Bytes() == *bytes ) {
		return std::move( *old );
	}

	source.scanned = std::make_unique<idEditDeclFile>();
	source.file = source.scanned.get();
	return source.scanned->Open( idEditText( std::move( *bytes ) ), path )
		.transform( [&] { return std::move( source ); } );
}

/*
================
idEditDecls::Refresh

Files of a folder are read by name. Those that nobody has saved yet will be
among them
================
*/
editResult_t<void> idEditDecls::Refresh() {
	const std::vector<std::string> changed = documents.ChangedPaths();
	std::vector<editDeclSource_t>  found;

	for ( const editDeclFolder_t &folder : EditDecl_Folders() ) {
		editFileList_t files = EditFiles_In( folder.folder, folder.extension );

		const auto isListed = [&]( const std::string &path ) {
			return std::ranges::any_of( files, [&]( const std::string &file ) {
				return EditText_Equal( file, path );
			} );
		};
		for ( const std::string &path : changed ) {
			if ( EditDecl_FolderForPath( path ) == &folder
				&& !isListed( path ) ) {
				files.push_back( path );
			}
		}
		std::ranges::sort( files, []( const auto &a, const auto &b ) {
			return idStr::Icmp( a.c_str(), b.c_str() ) < 0;
		} );

		for ( const std::string &path : files ) {
			editResult_t<editDeclSource_t> source = Read( path );
			if ( !source ) {
				// some of them have moved already
				sources.clear();
				decls.clear();
				byName.clear();
				return std::unexpected( source.error() );
			}
			found.push_back( std::move( *source ) );
		}
	}

	sources = std::move( found );
	decls.clear();
	byName.clear();

	for ( const editDeclSource_t &source : sources ) {
		for ( const editDecl_t &decl : source.file->Decls() ) {
			if ( byName
					 .try_emplace( KeyOf( decl.type, decl.name ), decls.size() )
					 .second ) {
				decls.push_back( { &source, &decl } );
			}
		}
	}
	return {};
}

const editDeclPlace_t *idEditDecls::Find(
	declType_t type, std::string_view name ) const {
	return FindCanonical( type, EditDecl_CanonicalName( name ) );
}

const editDeclPlace_t *idEditDecls::FindCanonical(
	declType_t type, std::string_view name ) const {
	const auto found = byName.find( KeyOf( type, name ) );
	return found != byName.end() ? &decls[found->second] : nullptr;
}

/*
==============================================================================

    Inheritance

    As idDeclEntityDef::Parse and idDict do it: own keys win, then those of
    the first `inherit` with everything that one inherits, then the next.

==============================================================================
*/

void idEditDecls::Inherit(
	const editDeclPlace_t &entityDef, editInheritance_t &inheritance ) const {
	const std::string         &name = entityDef.decl->name;
	std::vector<editDeclKey_t> parents;

	inheritance.ancestors.push_back( name );

	const size_t numInherited = inheritance.keys.size();
	for ( editDeclKey_t &own :
		entityDef.source->file->KeysOf( *entityDef.decl ) ) {
		if ( idStr::Icmpn( own.key.c_str(), "inherit", 7 ) == 0 ) {
			std::erase_if( parents, [&]( const editDeclKey_t &parent ) {
				return EditText_Equal( parent.key, own.key );
			} );
			parents.push_back( std::move( own ) );
			continue;
		}
		if ( EditText_Equal( own.key, "classname" ) ) {
			continue;
		}

		const auto isKey = [&]( const editInheritedKey_t &key ) {
			return EditText_Equal( key.key, own.key );
		};
		const auto known = std::ranges::find_if( inheritance.keys, isKey );

		if ( known == inheritance.keys.end() ) {
			inheritance.keys.push_back( { own.key, own.value, name } );
		} else if ( known >= inheritance.keys.begin() + numInherited ) {
			// written twice, the last one counts
			known->value = own.value;
		}
	}

	for ( const editDeclKey_t &parent : parents ) {
		const editDeclPlace_t *found = Find( DECL_ENTITYDEF, parent.value );

		if ( !found ) {
			inheritance.missing.push_back( parent.value );
		} else if ( !std::ranges::contains(
						inheritance.ancestors, found->decl->name ) ) {
			Inherit( *found, inheritance );
		}
	}
}

editInheritance_t idEditDecls::Inherit(
	const editDeclPlace_t &entityDef ) const {
	editInheritance_t inheritance;

	Inherit( entityDef, inheritance );
	inheritance.ancestors.erase( inheritance.ancestors.begin() );
	return inheritance;
}
