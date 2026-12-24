// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "EditSession.h"

/*
==============================================================================

    A gesture

    Something that is tried again and again until it fits, like a drag. Each
    try takes the last one back and begins from what was there before the
    gesture. So the document always has what the user sees, nothing is rounded
    a hundred times, and it is one step of the history in the end:

        idEditGesture drag( session, "entity.move" );
        drag.Try( { { "entity.move", ... } } ); // as often as the mouse moves
        drag.Commit();                          // without it nothing happened

    Nothing else may change documents in the meantime.

==============================================================================
*/

class idEditGesture {
public:
	idEditGesture( idEditSession &session, std::string name )
		: session( session ), name( std::move( name ) ) {}
	~idEditGesture() { TakeBack(); }

	idEditGesture( const idEditGesture & ) = delete;
	idEditGesture &operator=( const idEditGesture & ) = delete;

	// If it fails, or there are no calls, everything is as before the gesture
	editAnswer_t Try( std::span<const editCall_t> calls ) {
		TakeBack();
		session.History().Begin( name, session.GetSettings().author );
		isOpen = true;

		editAnswer_t answer = session.RunAll( name, calls );
		if ( !answer.result ) {
			TakeBack();
		}
		return answer;
	}

	// Keep the last try. The next one begins from there
	void Commit() {
		if ( isOpen ) {
			isOpen = false;
			session.History().End();
		}
	}

	void TakeBack() {
		if ( isOpen ) {
			isOpen = false;
			session.History().Cancel();
		}
	}

private:
	idEditSession &session;
	std::string    name;
	bool           isOpen = false;
};
