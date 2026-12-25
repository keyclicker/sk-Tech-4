// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include <algorithm>
#include <unordered_map>

#include "EditDeclCheck.h"

// what sk4 has a parser for
bool idEditDeclCheck::IsParsed( declType_t type ) {
	return type != DECL_MODELDEF;
}

/*
================
IsSame

Whether the engine has a decl with this text at this line. It has what is in
front of the decl, too
================
*/
static bool IsSame(
	const idDecl &engineDecl, std::string_view text, int line ) {
	std::string engineText( engineDecl.GetTextLength() + 1, '\0' );

	engineDecl.GetText( engineText.data() );
	engineText.pop_back();
	if ( !engineText.ends_with( text ) ) {
		return false;
	}

	const auto begin = engineText.end() - text.size();
	return engineDecl.GetLineNum()
		+ std::count( engineText.begin(), begin, '\n' )
		== line;
}

idEditDeclCheck::idEditDeclCheck(
	idEditSession &session, const idEditDecls &decls )
	: session( session ), decls( decls ) {
	Update();

	// about all files of the game, when they were loaded
	session.TakeEngineWarnings();
}

/*
================
idEditDeclCheck::Update

Give the engine the text of decls that have changed since it started. Those in
a pk4 can't
================
*/
void idEditDeclCheck::Update() {
	using known_t = std::unordered_map<std::string_view, idDecl *>;
	std::unordered_map<int, known_t> known;

	const auto knownOf = [&]( declType_t type ) -> const known_t & {
		const auto [found, isNew] = known.try_emplace( type );

		for ( int i = 0; isNew && i < declManager->GetNumDecls( type ); i++ ) {
			// there is no other way to change a decl from outside
			auto *decl = const_cast<idDecl *>(
				declManager->DeclByIndex( type, i, false ) );
			found->second.emplace( decl->GetName(), decl );
		}
		return found->second;
	};

	for ( const editDeclPlace_t &place : decls.Decls() ) {
		const editDecl_t &decl = *place.decl;
		if ( place.source->origin.isPacked || !IsParsed( decl.type ) ) {
			continue;
		}

		const std::string text( place.Text() );
		const known_t    &ofType = knownOf( decl.type );
		const auto        found = ofType.find( decl.name );
		idDecl           *engineDecl = nullptr;

		if ( found != ofType.end() ) {
			engineDecl = found->second;
			if ( IsSame( *engineDecl, text, decl.line ) ) {
				continue;
			}
		} else {
			engineDecl = const_cast<idDecl *>(
				declManager->FindType( decl.type, decl.name.c_str(), true ) );
		}
		engineDecl->SetText( text.c_str() );
		engineDecl->Invalidate();
	}
}

/*
================
idEditDeclCheck::Check
================
*/
void idEditDeclCheck::Check( const editDeclPlace_t &place ) {
	const editDecl_t &decl = *place.decl;

	result.checked.push_back( place );
	if ( !IsParsed( decl.type ) ) {
		result.notParsed.push_back( decl.name );
		return;
	}

	// it may have been parsed before, for another one
	auto *engineDecl = const_cast<idDecl *>(
		declManager->FindType( decl.type, decl.name.c_str(), true ) );
	session.TakeEngineWarnings();

	engineDecl->Invalidate();
	declManager->FindType( decl.type, decl.name.c_str(), true );

	// The engine counts from where it has found the decl. If it got a new
	// text, that is not where the text is now
	const bool isNewText =
		engineDecl->GetTextLength() == (int)place.Text().size();
	const int lineOffset = isNewText ? decl.line - engineDecl->GetLineNum() : 0;

	for ( editWarning_t &warning : session.TakeEngineWarnings() ) {
		if ( warning.file == engineDecl->GetFileName() ) {
			warning.file = place.source->path;
			warning.line += lineOffset;
		} else if ( warning.file.empty() ) {
			// about all of it
			warning.file = place.source->path;
			warning.line = decl.line;
		}
		result.problems.push_back( std::move( warning ) );
	}
	if ( engineDecl->GetState() == DS_DEFAULTED ) {
		result.damaged.push_back( decl.name );
	}
}

/*
================
idEditDeclCheck::CheckFile
================
*/
void idEditDeclCheck::CheckFile( const editDeclSource_t &source ) {
	for ( const editDeclProblem_t &problem : source.file->Problems() ) {
		result.problems.push_back(
			{ problem.message, source.path, problem.line } );
	}

	for ( const editDecl_t &decl : source.file->Decls() ) {
		const editDeclPlace_t *first = decls.Find( decl.type, decl.name );

		if ( first->decl == &decl ) {
			Check( *first );
			continue;
		}
		result.problems.push_back(
			{ std::string( EditDecl_TypeName( decl.type ) ) + " \"" + decl.name
					+ "\" is not used, the one at " + first->source->path + ":"
					+ std::to_string( first->decl->line ) + " comes first",
				source.path, decl.line } );
	}
}
