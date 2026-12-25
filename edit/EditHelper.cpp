// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include "EditGameOutput.h"
#include "EditHelper.h"

// Seconds for a program that was told to quit, or to say where it hangs
constexpr double PATIENCE = 10.0;

/*
================
idEditHelper::Start
================
*/
editResult_t<std::unique_ptr<idEditHelper>> idEditHelper::Start(
	editHelperSetup_t setup ) {
	std::unique_ptr<idEditHelper> helper(
		new idEditHelper( std::move( setup ) ) );
	const editHelperSetup_t &its = helper->setup;

	auto process = idSysProcess::Start( {
		.command = its.command,
		.environment = its.environment,
		.log = its.log.string(),
	} );
	if ( !process ) {
		return EditFail( EDIT_FILE_ERROR,
			"can't start " + its.name + ": " + process.error(),
			its.command[0] );
	}
	helper->process = *std::move( process );
	return helper;
}

idEditHelper::~idEditHelper() {
	if ( process ) {
		process->Channel().Finish();
		process->Wait( PATIENCE );
	}
}

/*
================
idEditHelper::Lost

Why there won't be another answer. One that hangs is made to tell where
================
*/
editError_t idEditHelper::Lost( bool isHanging, double timeout ) {
	if ( isHanging ) {
		process->Abort();
	}

	auto result = process->Wait( PATIENCE );
	process.reset();
	if ( isHanging || !result ) {
		result = { PROCESS_TIMED_OUT };
	}

	idEditGameOutput output( setup.name, setup.failure );
	output.ReadFile( setup.log );

	editError_t failure = output.Explain( *result ).value_or( editError_t{
		.code = setup.failure, .message = setup.name + " has quit" } );
	if ( result->end == PROCESS_TIMED_OUT ) {
		failure.message = setup.name + " gave no answer in "
			+ idJson( timeout ).Write() + " seconds";
	}

	if ( failure.details.IsNull() ) {
		failure.details = idJson::Object();
	}
	failure.details.Set( "log", idJson::FromUTF8( setup.log.string() ) );
	return failure;
}

/*
================
idEditHelper::Ask
================
*/
editResult_t<idJson> idEditHelper::Ask( const idJson &request, double timeout,
	std::vector<std::string> &warnings ) {
	std::string  line;
	channelEnd_t end = CHANNEL_CLOSED;
	if ( process->Channel().Send( request.Write() ) ) {
		end = process->Channel().Receive( line, timeout );
	}
	if ( end != CHANNEL_LINE ) {
		return std::unexpected( Lost( end == CHANNEL_TIMED_OUT, timeout ) );
	}

	const auto answer = idJson::Parse( line );
	if ( !answer ) {
		return EditFail(
			setup.failure, "the answer of " + setup.name + " is no JSON" );
	}
	for ( const idJson &warning : answer->Find( "warnings" )->GetArray() ) {
		warnings.push_back( warning.Find( "message" )->GetText().value() );
	}
	if ( const idJson *error = answer->Find( "error" ) ) {
		return std::unexpected( EditError_FromJson( *error, setup.failure ) );
	}
	return *answer->Find( "result" );
}

/*
================
idEditHelper::Stop
================
*/
editResult_t<void> idEditHelper::Stop() {
	process->Channel().Finish();

	const auto result = process->Wait( PATIENCE );
	if ( !result || result->end != PROCESS_EXITED || result->code ) {
		return std::unexpected( Lost( !result, PATIENCE ) );
	}
	process.reset();
	return {};
}
