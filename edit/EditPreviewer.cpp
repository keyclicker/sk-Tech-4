// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include <algorithm>

#include "EditPreviewer.h"

namespace fs = std::filesystem;

// Seconds for a picture, with a page full of large models in mind
constexpr double TIMEOUT = 120.0;

editStates_t EditPreviewer_DeclFiles( const idEditDecls &decls ) {
	editStates_t states;

	for ( const editDeclSource_t &source : decls.Sources() ) {
		states[source.path] = EditFiles_State( source.path );
	}
	return states;
}

std::string EditPreviewer_UniqueName() {
	std::random_device random;
	char               name[17];

	idStr::snPrintf( name, sizeof( name ), "%08x%08x", random(), random() );
	return name;
}

/*
================
idEditPreviewer::Start
================
*/
editResult_t<std::unique_ptr<idEditPreviewer>> idEditPreviewer::Start(
	const fs::path &programs, const editVariables_t &variables,
	const fs::path &folder, editStates_t declFiles ) {
	const fs::path  program = Program( programs );
	std::error_code error;
	if ( !fs::exists( program, error ) ) {
		return std::unexpected( editError_t{ .code = EDIT_NOT_SUPPORTED,
			.message = "there is no sktech4-preview, which draws the pictures",
			.file = program.string(),
			.hint = "it is built with SKTECH4_EDITOR and belongs beside "
					"sk4" } );
	}

	std::vector<std::string> command = { program.string() };
	for ( const auto &[name, value] : variables ) {
		command.insert( command.end(), { "+set", name, value } );
	}

	auto helper = idEditHelper::Start( {
		.name = "the preview",
		.failure = EDIT_PREVIEW_FAILED,
		.command = std::move( command ),
		.log = folder / ( "log-" + EditPreviewer_UniqueName() + ".txt" ),
	} );
	if ( !helper ) {
		return std::unexpected( helper.error() );
	}

	std::unique_ptr<idEditPreviewer> previewer( new idEditPreviewer );
	previewer->helper = *std::move( helper );
	previewer->declFiles = std::move( declFiles );
	return previewer;
}

/*
================
idEditPreviewer::~idEditPreviewer

What it has printed is worth a look only if it has failed
================
*/
idEditPreviewer::~idEditPreviewer() {
	if ( IsRunning() ) {
		const fs::path  log = helper->GetLog();
		std::error_code error;

		helper.reset();
		fs::remove( log, error );
	}
}

/*
================
idEditPreviewer::IsCurrent
================
*/
bool idEditPreviewer::IsCurrent(
	const editStates_t &ingredients, const editStates_t &declFiles ) const {
	return declFiles == this->declFiles
		&& std::ranges::all_of( ingredients, [&]( const auto &state ) {
			   const auto found = known.find( state.first );
			   return found == known.end() || found->second == state.second;
		   } );
}

editResult_t<idJson> idEditPreviewer::Ask( const idJson &request,
	const editStates_t &ingredients, std::vector<std::string> &warnings ) {
	known.insert( ingredients.begin(), ingredients.end() );
	return helper->Ask( request, TIMEOUT, warnings );
}
