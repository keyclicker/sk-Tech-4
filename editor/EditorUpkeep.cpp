// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include <algorithm>

#include "Editor.h"

/*
==============================================================================

    What goes on beside the work of the user

    Copies of what isn't saved, a look at the files that somebody else may
    write, and programs that run: all of it now and then, and never in a drag.

==============================================================================
*/

static constexpr double COPY_AFTER = 10.0; // seconds without a copy
static constexpr double LOOK_AFTER = 2.0;  // the same for the files
static constexpr double POLL_AFTER = 0.1;  // of a program

bool idEditor::HasUnsaved() {
	return !session.Documents().ChangedPaths().empty();
}

// All of the text is compared, so not in every frame and not in a drag
void idEditor::FollowUnsaved() {
	if ( unsavedRevision != level->Revision() && !IsChanging() ) {
		unsavedRevision = level->Revision();
		hasUnsaved = HasUnsaved();
	}
}

/*
================
idEditor::Rest

Returns whether there is something new to describe
================
*/
bool idEditor::Rest( double now ) {
	if ( !level || work || IsChanging() ) {
		return false;
	}

	bool isNew = false;
	if ( jobs.IsRunning() && now >= nextPoll ) {
		nextPoll = now + POLL_AFTER;
		isNew |= FollowJob();
	}
	if ( now >= nextLook ) {
		nextLook = now + LOOK_AFTER;
		isNew |= LookAtFiles();
	}
	if ( now >= nextCopy ) {
		nextCopy = now + COPY_AFTER;
		isNew |= !KeepCopy();
	}
	return isNew;
}

bool idEditor::KeepCopy() {
	if ( !recovery || IsChanging() ) {
		return true;
	}
	const auto copied = recovery->Write();
	if ( !copied ) {
		Fail( copied.error() );
	}
	return copied.has_value();
}

double idEditor::NextRest() const {
	constexpr double NEVER = 1e30;

	if ( !level ) {
		return NEVER;
	}
	const double next = std::min( nextLook, nextCopy );
	return jobs.IsRunning() ? std::min( next, nextPoll ) : next;
}

/*
================
idEditor::LookAtFiles

What we haven't changed is read again. For the rest the user has to say which
one is right
================
*/
bool idEditor::LookAtFiles() {
	if ( !level->IsOpen() || isConflict
		|| !session.Documents().IsStale( level->Path() ) ) {
		return false;
	}
	if ( session.Documents().FindChanged( level->Path() ) ) {
		isConflict = true;
	} else {
		TakeTheirs();
	}
	return true;
}

void idEditor::TakeTheirs() {
	isConflict = false;
	if ( const auto taken = session.Documents().TakeTheirs( level->Path() );
		!taken ) {
		Fail( taken.error() );
		return;
	}
	Say( "Somebody else has changed " + level->Path()
		+ ". This is what it is now" );
}

void idEditor::DescribeConflict( idKit &ui ) {
	const idKitItem bar = ui.Row( { .width = KitGrow(),
		.padding = KitEdges( ui.Theme().padding, ui.Theme().gap ),
		.gap = ui.Theme().padding,
		.align = kitAlign_t::CENTER } );
	bar->look = kitLook_t::HEADER;

	KitLabel( ui,
		"Somebody else has written this file, and there are changes of yours.",
		{ .tone = kitTone_t::BAD } );
	KitSpacer( ui );
	if ( KitButton( ui, "Take theirs",
			 { .tip = "Yours are gone then, but undo brings them back" } ) ) {
		soon.emplace_back( [this] { TakeTheirs(); } );
	}
	if ( KitButton( ui, "Keep mine",
			 { .tip = "The next save writes over theirs" } ) ) {
		soon.emplace_back( [this] {
			isConflict = false;
			if ( const auto kept =
					 session.Documents().KeepOurs( level->Path() );
				!kept ) {
				Fail( kept.error() );
			}
		} );
	}
}

/*
==============================================================================

    Questions, in the place of the level

==============================================================================
*/

void idEditor::Ask(
	std::string title, std::string text, std::vector<answer_t> answers ) {
	question = { std::move( title ), std::move( text ), std::move( answers ) };
}

void idEditor::DescribeQuestion( idKit &ui ) {
	const kitTheme_t &theme = ui.Theme();
	const idKitItem   page = ui.Column( { .width = KitGrow(),
		  .height = KitGrow(),
		  .padding = KitEdges( 24.0f ),
		  .gap = theme.padding } );
	page->look = kitLook_t::PANEL;

	KitHeading( ui, question->title );
	KitParagraph( ui, question->text );

	const idKitItem row = ui.Row( { .gap = theme.gap } );
	for ( const answer_t &answer : question->answers ) {
		if ( KitButton( ui, answer.label ) ) {
			soon.emplace_back( [this, function = answer.function] {
				question.reset();
				function();
			} );
		}
	}
}

/*
================
idEditor::OfferUnsaved

What a crash has left
================
*/
void idEditor::OfferUnsaved() {
	const std::vector<editUnsaved_t> &found = recovery->Found();
	if ( found.empty() ) {
		return;
	}

	std::string text = "The editor ended without saving these files:";
	bool        fits = true;
	for ( const editUnsaved_t &unsaved : found ) {
		text += "\n    " + unsaved.path;
		fits &= recovery->Fits( unsaved ).value_or( false );
	}
	if ( !fits ) {
		text += "\nSomebody has changed them since then. If you save after "
				"you have taken yours, those changes are gone.";
	}

	Ask( "Unsaved changes from last time", text,
		{ { "Take them back",
			  [this] {
				  if ( const auto restored = recovery->Restore(); !restored ) {
					  Fail( restored.error() );
					  return;
				  }
				  Say( "Everything is there again, and not saved yet" );
			  } },
			{ "Throw them away", [this] {
				 if ( const auto gone = recovery->Discard(); !gone ) {
					 Fail( gone.error() );
				 }
			 } } } );
}

void idEditor::Quit() {
	if ( !level || !HasUnsaved() ) {
		quit = true;
		return;
	}

	std::string text = "Not saved:";
	for ( const std::string &path : session.Documents().ChangedPaths() ) {
		text += "\n    " + path;
	}
	Ask( "Save before you go?", text,
		{ { "Save",
			  [this] {
				  Save();
				  quit = !hasFailed;
			  } },
			{ "Don't save",
				[this] {
					// what stays is offered at the next start
					if ( const auto gone = recovery->Discard(); !gone ) {
						Fail( gone.error() );
					}
					quit = true;
				} },
			{ "Cancel", [] {} } } );
}

/*
==============================================================================

    Compile and run

    By sk4, which reads files, so the level is saved before.

==============================================================================
*/

bool idEditor::StartJob(
	const std::string &name, std::vector<std::string> arguments ) {
	if ( session.GetSettings().project.empty() ) {
		Fail( { .code = EDIT_NO_PROJECT,
			.message = "this needs a project",
			.hint = "Start the editor with `--project <folder>`" } );
		return false;
	}
	Save();
	if ( hasFailed ) {
		return false;
	}

	arguments.append_range( std::vector<std::string>{ "--project",
		session.GetSettings().project.string(), "--data",
		session.GetSettings().data.string() } );
	if ( !jobs.Start( { name, std::move( arguments ) } ) ) {
		Fail( { .code = EDIT_FILE_ERROR, .message = jobs.Error() } );
		return false;
	}
	Say( name );
	nextPoll = 0.0;
	return true;
}

void idEditor::Compile( bool andRun ) {
	runsAfter =
		StartJob( "Compiling", { "map", "compile", level->Path() } ) && andRun;
}

void idEditor::RunGame() {
	StartJob( "Playing", { "project", "run", "--map", level->Path() } );
}

void idEditor::CheckLevel() {
	if ( const auto checked = problems.Check( session, *level ); !checked ) {
		Fail( checked.error() );
	}
}

// true if it is over
bool idEditor::FollowJob() {
	const auto end = jobs.Poll();
	if ( !end ) {
		return true; // what it says is another thing now
	}

	const idJson *isGood =
		end->answer.IsObject() ? end->answer.Find( "ok" ) : nullptr;
	const bool good = isGood && isGood->IsBool() && isGood->GetBool();

	problems.TakeAnswer( end->answer, *level );
	overlay->SetLeak( problems.Leak() );
	if ( good ) {
		Say( end->job.name + " is done" );
		if ( std::exchange( runsAfter, false ) ) {
			RunGame();
		}
		return true;
	}

	runsAfter = false;
	const idJson *error =
		end->answer.IsObject() ? end->answer.Find( "error" ) : nullptr;
	Fail( { .code = EDIT_GAME_FAILED,
		.message = error ? error->Find( "message" )->GetUTF8()
						 : end->job.name + " ended without an answer" } );
	return true;
}

void idEditor::DescribeJob( idKit &ui ) {
	if ( !jobs.IsRunning() ) {
		return;
	}
	KitLabel( ui, ui.Keep( jobs.Progress() ),
		{ .key = "Progress", .tone = kitTone_t::MUTED } );
	if ( KitButton( ui, "Stop" ) ) {
		soon.emplace_back( [this] {
			const std::string name = jobs.Job().name;
			jobs.Stop();
			runsAfter = false;
			Say( name + " was stopped" );
		} );
	}
}

void idEditor::DescribeProblems( idKit &ui ) {
	bool                   wantsCheck = false;
	const editorProblem_t *chosen = problems.Describe( ui, *level, wantsCheck );
	if ( wantsCheck ) {
		soon.emplace_back( [this] { CheckLevel(); } );
	}
	if ( chosen && chosen->item.id != -1 ) {
		Select( { chosen->item } );
		soon.emplace_back( [this] { LookAtSelection(); } );
	}
}
