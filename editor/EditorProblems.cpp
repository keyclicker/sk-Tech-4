// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include <algorithm>

#include "../toolkit/KitLists.h"
#include "EditorProblems.h"

static std::string TextOf( const idJson &json, std::string_view name ) {
	const idJson *member = json.Find( name );
	return member && member->IsString() ? member->GetUTF8() : std::string();
}

/*
================
ReadProblem

Where it is, if it says so: an entity by its address, and a brush of it
================
*/
static editorProblem_t ReadProblem(
	const idJson &json, const idEditorLevel &level, bool isError ) {
	editorProblem_t problem = { .isError = isError,
		.message = TextOf( json, "message" ) };

	const std::string address = TextOf( json, "entity" );
	const auto        entity =
		level.Map().Resolve( UTF8ToLatin1( address ).value_or( "" ) );
	if ( address.empty() || !entity ) {
		return problem;
	}
	problem.item = { level.Map().IdOf( *entity ) };
	problem.where = address;

	if ( const idJson *brush = json.Find( "brush" );
		brush && brush->IsNumber() ) {
		const int number = static_cast<int>( brush->GetNumber() );
		problem.where = ( *entity == 0 ? "brush " : address + ", brush " )
			+ std::to_string( number );
		if ( *entity == 0 ) {
			problem.item.primitive = number;
		}
	}
	return problem;
}

editResult_t<void> idEditorProblems::Check(
	idEditSession &session, const idEditorLevel &level ) {
	const editAnswer_t answer = session.Run(
		"map.check", idJson::Object( { { "map", level.Path() } } ) );
	if ( !answer.result ) {
		return std::unexpected( answer.result.error() );
	}

	found.clear();
	for ( const idJson &finding :
		answer.result->Find( "findings" )->GetArray() ) {
		found.push_back( ReadProblem(
			finding, level, TextOf( finding, "severity" ) == "error" ) );
	}
	std::ranges::stable_partition( found, &editorProblem_t::isError );
	checked = level.Revision();
	return {};
}

/*
================
idEditorProblems::TakeAnswer

Of one that went well there can be `problems` in the result, of one that failed
in the details of the error
================
*/
void idEditorProblems::TakeAnswer(
	const idJson &answer, const idEditorLevel &level ) {
	compiled.clear();
	leak.clear();

	const idJson *error = answer.IsObject() ? answer.Find( "error" ) : nullptr;
	const idJson *result =
		answer.IsObject() ? answer.Find( "result" ) : nullptr;
	const idJson *details = error ? error->Find( "details" ) : result;

	if ( error ) {
		editorProblem_t problem = ReadProblem( *error, level, true );
		if ( details && details->Find( "entity" ) ) {
			problem = ReadProblem( *details, level, true );
			problem.message = TextOf( *error, "message" );
		}
		compiled.push_back( std::move( problem ) );
	}
	if ( !details || !details->IsObject() ) {
		return;
	}

	if ( const idJson *points = details->Find( "leak" );
		points && points->IsArray() ) {
		for ( const idJson &point : points->GetArray() ) {
			if ( point.IsArray() && point.GetArray().size() == 3 ) {
				idVec3 &to = leak.emplace_back();
				for ( int i = 0; i < 3; i++ ) {
					to[i] =
						static_cast<float>( point.GetArray()[i].GetNumber() );
				}
			}
		}
	}
	if ( const std::string inside = TextOf( *details, "leaksTo" );
		!inside.empty() && !compiled.empty() ) {
		const auto entity =
			level.Map().Resolve( UTF8ToLatin1( inside ).value_or( "" ) );
		compiled[0].where = inside;
		if ( entity ) {
			compiled[0].item = { level.Map().IdOf( *entity ) };
		}
	}
	if ( const idJson *problems = details->Find( "problems" );
		problems && problems->IsArray() ) {
		for ( const idJson &problem : problems->GetArray() ) {
			compiled.push_back( ReadProblem( problem, level, false ) );
		}
	}
}

void idEditorProblems::Clear() {
	found.clear();
	compiled.clear();
	leak.clear();
	checked = -1;
}

const editorProblem_t &idEditorProblems::At( int row ) const {
	const size_t index = row;
	return index < compiled.size() ? compiled[index]
								   : found[index - compiled.size()];
}

int idEditorProblems::NumErrors() const {
	return static_cast<int>(
		std::ranges::count( found, true, &editorProblem_t::isError )
		+ std::ranges::count( compiled, true, &editorProblem_t::isError ) );
}

int idEditorProblems::NumWarnings() const {
	return static_cast<int>( found.size() + compiled.size() ) - NumErrors();
}

const editorProblem_t *idEditorProblems::Describe(
	idKit &ui, const idEditorLevel &level, bool &wantsCheck ) {
	const kitTheme_t &theme = ui.Theme();
	const idKitItem   page = ui.Column( { .width = KitGrow(),
		  .height = KitGrow(),
		  .padding = KitEdges( theme.gap ),
		  .gap = theme.gap } );
	page->look = kitLook_t::PANEL;
	{
		const idKitItem row = ui.Row( { .width = KitGrow(),
			.gap = theme.gap,
			.align = kitAlign_t::CENTER } );
		const int       errors = NumErrors();
		const int       warnings = NumWarnings();
		KitLabel( ui,
			ui.Keep( va( "%d error%s, %d warning%s", errors,
				errors == 1 ? "" : "s", warnings, warnings == 1 ? "" : "s" ) ),
			{ .key = "Count",
				.tone = errors > 0 ? kitTone_t::BAD : kitTone_t::MUTED } );
		KitSpacer( ui );
		wantsCheck = KitButton( ui, "Check",
			{ .tip = "Look for mistakes in the level as it is now",
				.disabled = checked == level.Revision() } );
	}

	const int num = static_cast<int>( found.size() + compiled.size() );
	const kitListEvent_t event =
		KitList( ui, "Problems", num, [&]( int row, idKitItem &item ) {
			const editorProblem_t &problem = At( row );
			item->text = ui.Keep( problem.where.empty()
					? problem.message
					: problem.where + ": " + problem.message );
			item->tip = item->text;
			item->icon = kitIcon_t::DOT;
			item->tone = problem.isError ? kitTone_t::BAD : kitTone_t::NORMAL;
		} );
	return event.type == kitListEvent_t::CHOOSE
			|| event.type == kitListEvent_t::OPEN
		? &At( event.row )
		: nullptr;
}
