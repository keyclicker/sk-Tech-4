// SPDX-License-Identifier: GPL-3.0-or-later

#include "../precompiled.h"

#include <ranges>

#include <emscripten.h>

#include "../../edit/EditGame.h"
#include "../../edit/EditGameOutput.h"
#include "../EditorJobs.h"

/*
==============================================================================

    Jobs in a page

    web/editor/jobs.js does them: the server compiles, and the game runs in a
    frame over the editor. They tell line by line what is printed.

==============================================================================
*/

// `words` is a list as JSON. Nothing of a job is heard after Page_StopJob
EM_JS_DEPS( pageJobs, "$UTF8ToString,$stringToNewUTF8,free" );

EM_JS( void, Page_StartJob,
	( const char *kind, const char *map, const char *words ), {
		Module.jobs.start( {
			kind : UTF8ToString( kind ),
			map : UTF8ToString( map ),
			args : JSON.parse( UTF8ToString( words ) ),
			onLine( line ) {
				const text = stringToNewUTF8( line );
				_Editor_JobLine( text );
				_free( text );
			},
			onEnd : ( code ) => _Editor_JobEnd( code ),
} );
} );

EM_JS( void, Page_StopJob, (), { Module.jobs.stop(); } );

class idEditorPageJobs : public idEditorJobs {
public:
	explicit idEditorPageJobs( idEditSession &session ) : session( session ) {
		current = this;
	}
	~idEditorPageJobs() override { current = nullptr; }

	bool Start( editorJob_t newJob ) override;
	void Stop() override;

	bool IsRunning() const override { return isRunning; }
	std::string Progress() const override { return ProgressOf( lastLine ); }

	std::optional<end_t> Poll() override;

	// the page calls back without knowing whom
	static inline idEditorPageJobs *current = nullptr;

	void TakeLine( std::string_view line );
	void End( int code ) { exitCode = code; }

private:
	idEditSession     &session;
	bool               isRunning = false;
	std::string        lastLine;
	idEditGameOutput   output;
	std::optional<int> exitCode;
};

std::unique_ptr<idEditorJobs> idEditorJobs::Make( idEditSession &session ) {
	return std::make_unique<idEditorPageJobs>( session );
}

/*
================
idEditorPageJobs::Start

The game gets what it would get from sk4
================
*/
bool idEditorPageJobs::Start( editorJob_t newJob ) {
	Stop();
	job = std::move( newJob );
	error.clear();
	lastLine.clear();
	output = idEditGameOutput();
	exitCode.reset();

	const char *kind = "compile";
	idJson      arguments = idJson::Array();
	if ( job.kind == editorJobKind_t::PLAY ) {
		auto command = EditGame_Command( session, "sktech4" );
		if ( !command ) {
			error = command.error().message;
			return false;
		}
		command->append_range( EditGame_MapArguments( job.map ) );

		kind = "play";
		for ( const std::string &word : *command | std::views::drop( 1 ) ) {
			arguments.Append( idJson::FromUTF8( word ) );
		}
	}

	isRunning = true;
	Page_StartJob( kind, job.map.c_str(), arguments.Write( false ).c_str() );
	return true;
}

void idEditorPageJobs::Stop() {
	if ( isRunning ) {
		isRunning = false;
		Page_StopJob();
	}
}

void idEditorPageJobs::TakeLine( std::string_view line ) {
	if ( line.empty() ) {
		return;
	}
	if ( job.kind == editorJobKind_t::PLAY ) {
		output.ReadLine( line );
	}
	lastLine = line;
}

std::optional<idEditorJobs::end_t> idEditorPageJobs::Poll() {
	if ( !isRunning || !exitCode ) {
		return std::nullopt;
	}
	isRunning = false;

	if ( job.kind == editorJobKind_t::PLAY ) {
		editAnswer_t answer = { .result = idJson::Object() };
		if ( const auto failure = output.Explain(
				 { .end = PROCESS_EXITED, .code = *exitCode } ) ) {
			answer.result = std::unexpected( *failure );
		}
		return end_t{ job, answer.ToJson() };
	}
	const auto answer = idJson::Parse( lastLine );
	return end_t{ job, answer ? *answer : idJson() };
}

extern "C" {

EMSCRIPTEN_KEEPALIVE void Editor_JobLine( const char *line ) {
	if ( idEditorPageJobs::current ) {
		idEditorPageJobs::current->TakeLine( line );
	}
}

EMSCRIPTEN_KEEPALIVE void Editor_JobEnd( int code ) {
	if ( idEditorPageJobs::current ) {
		idEditorPageJobs::current->End( code );
	}
}

} // extern "C"
