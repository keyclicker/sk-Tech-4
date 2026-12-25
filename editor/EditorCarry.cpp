// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include <algorithm>

#include "EditorCarry.h"

static bool IsSame( const editCall_t &a, const editCall_t &b ) {
	return a.operation == b.operation && a.parms.Write() == b.parms.Write();
}

void idEditorCarry::Want( std::vector<editCall_t> calls ) {
	if ( isGivenUp || std::ranges::equal( calls, wanted, IsSame ) ) {
		return;
	}
	wanted = std::move( calls );
	isWaiting = true;
}

bool idEditorCarry::Apply() {
	if ( !std::exchange( isWaiting, false ) ) {
		return false;
	}
	results.reset();
	if ( wanted.empty() ) {
		gesture.TakeBack();
		return true;
	}

	const editAnswer_t answer = gesture.Try( wanted );
	if ( answer.result ) {
		results = *answer.result->Find( "results" );
	} else {
		error = answer.result.error();
	}
	return true;
}

std::optional<idJson> idEditorCarry::Finish() {
	Apply();
	if ( results ) {
		gesture.Commit();
	}
	return std::exchange( results, {} );
}

void idEditorCarry::GiveUp() {
	Want( {} );
	Apply();
	isGivenUp = true;
}
