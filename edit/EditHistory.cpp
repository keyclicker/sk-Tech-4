// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <ranges>

#include "precompiled.h"

#include "EditDocument.h"
#include "EditHistory.h"

const editChange_t *editStep_t::Find( const idEditDocument *document ) const {
	const auto found =
		std::ranges::find( changes, document, &editChange_t::document );
	return found != changes.end() ? &*found : nullptr;
}

bool editStep_t::SharesDocument( const editStep_t &other ) const {
	return std::ranges::any_of( changes, [&]( const editChange_t &change ) {
		return other.Find( change.document ) != nullptr;
	} );
}

/*
==============================================================================

    Documents and listeners

==============================================================================
*/

idEditHistory::~idEditHistory() {
	for ( idEditDocument *document : documents ) {
		document->history = nullptr;
	}
}

void idEditHistory::Attach( idEditDocument &document ) {
	assert( !document.history );

	document.history = this;
	documents.push_back( &document );
}

void idEditHistory::Detach( idEditDocument &document ) {
	const auto forget = [&]( editStep_t &step ) {
		std::erase_if( step.changes, [&]( const editChange_t &change ) {
			return change.document == &document;
		} );
	};

	std::ranges::for_each( steps, forget );
	std::ranges::for_each( open, forget );
	std::erase_if(
		steps, []( const editStep_t &step ) { return step.changes.empty(); } );

	std::erase( documents, &document );
	document.history = nullptr;
}

void idEditHistory::AddListener( idEditListener &listener ) {
	listeners.push_back( &listener );
}

void idEditHistory::RemoveListener( idEditListener &listener ) {
	std::erase( listeners, &listener );
}

void idEditHistory::Tell(
	const idEditDocument &document, const editHunks_t &hunks ) {
	for ( idEditListener *listener : listeners ) {
		listener->DocumentChanged( document, hunks );
	}
}

/*
==============================================================================

    Steps

==============================================================================
*/

void idEditHistory::Begin(
	std::string name, std::string author, std::string mergeKey ) {
	open.push_back(
		{ std::move( name ), std::move( author ), std::move( mergeKey ), {} } );
}

/*
================
idEditHistory::Combine

Add a step to the one before it
================
*/
void idEditHistory::Combine( editStep_t &into, const editStep_t &from ) {
	for ( const editChange_t &change : from.changes ) {
		const auto same = std::ranges::find(
			into.changes, change.document, &editChange_t::document );

		if ( same == into.changes.end() ) {
			into.changes.push_back( change );
		} else {
			same->hunks = idEditText::Combine( same->hunks, change.hunks );
			if ( change.ids ) {
				same->ids = { same->ids ? same->ids->first : change.ids->first,
					change.ids->second };
			}
		}
	}

	// there and back again is no change
	std::erase_if( into.changes,
		[]( const editChange_t &change ) { return change.hunks.empty(); } );
}

void idEditHistory::Record( editChange_t change ) {
	Tell( *change.document, change.hunks );

	editStep_t step = { .name = "change",
		.author = {},
		.mergeKey = {},
		.changes = { std::move( change ) } };

	if ( open.empty() ) {
		Append( std::move( step ) );
	} else {
		Combine( open.back(), step );
	}
}

void idEditHistory::End() {
	assert( !open.empty() );

	editStep_t step = std::move( open.back() );
	open.pop_back();

	if ( open.empty() ) {
		Append( std::move( step ) );
	} else {
		Combine( open.back(), step );
	}
}

void idEditHistory::Cancel() {
	assert( !open.empty() );

	const editStep_t step = std::move( open.back() );
	open.pop_back();

	// it was text that could be parsed, so it can't fail
	const editResult_t<void> undone = Apply( step, true );
	assert( undone );
	(void)undone;
}

/*
================
idEditHistory::ForgetUndone

A new change makes the undone steps of its documents impossible, and what was
built on them
================
*/
void idEditHistory::ForgetUndone( const editStep_t &step ) {
	std::vector<editStep_t> gone = { step };

	std::erase_if( steps, [&]( editStep_t &old ) {
		if ( !old.undone
			|| std::ranges::none_of( gone, [&]( const editStep_t &other ) {
				   return old.SharesDocument( other );
			   } ) ) {
			return false;
		}
		gone.push_back( old );
		return true;
	} );
}

void idEditHistory::Append( editStep_t step ) {
	if ( step.changes.empty() ) {
		return;
	}
	ForgetUndone( step );

	if ( !steps.empty() && !step.mergeKey.empty() ) {
		editStep_t &last = steps.back();

		if ( !last.undone && last.mergeKey == step.mergeKey
			&& last.name == step.name && last.author == step.author ) {
			Combine( last, step );
			if ( last.changes.empty() ) {
				steps.pop_back();
			}
			return;
		}
	}
	steps.push_back( std::move( step ) );
}

/*
==============================================================================

    Undo and redo

==============================================================================
*/

editResult_t<void> idEditHistory::Apply(
	const editChange_t &change, bool back ) {
	const editHunks_t hunks =
		back ? idEditText::Inverse( change.hunks ) : change.hunks;

	editResult_t<void> applied = change.document->Apply( hunks );
	if ( applied ) {
		if ( change.ids ) {
			change.document->RestoreIds(
				back ? change.ids->first : change.ids->second );
		}
		Tell( *change.document, hunks );
	}
	return applied;
}

editResult_t<void> idEditHistory::Apply( const editStep_t &step, bool back ) {
	for ( size_t i = 0; i < step.changes.size(); i++ ) {
		editResult_t<void> applied = Apply( step.changes[i], back );

		if ( !applied ) {
			// all documents or none
			while ( i-- > 0 ) {
				const editResult_t<void> undone =
					Apply( step.changes[i], !back );
				assert( undone );
				static_cast<void>( undone );
			}
			return applied;
		}
	}
	return {};
}

editResult_t<void> idEditHistory::Undo( const idEditDocument *document ) {
	if ( !open.empty() ) {
		return EditFail( EDIT_STEP_BLOCKED, "a step has not ended yet" );
	}

	const auto wanted = [&]( const editStep_t &step ) {
		return !step.undone && ( !document || step.Find( document ) );
	};
	const auto last =
		std::ranges::find_if( steps.rbegin(), steps.rend(), wanted );
	if ( last == steps.rend() ) {
		return EditFail( EDIT_NOTHING_TO_UNDO, "there is nothing to undo" );
	}

	for ( auto later = steps.rbegin(); later != last; ++later ) {
		if ( !later->undone && later->SharesDocument( *last ) ) {
			return EditFail( EDIT_STEP_BLOCKED,
				"undo \"" + later->name + "\" first, it came after \""
					+ last->name + "\" in another document" );
		}
	}

	editResult_t<void> applied = Apply( *last, true );
	if ( applied ) {
		last->undone = true;
	}
	return applied;
}

editResult_t<void> idEditHistory::Redo( const idEditDocument *document ) {
	if ( !open.empty() ) {
		return EditFail( EDIT_STEP_BLOCKED, "a step has not ended yet" );
	}

	const auto wanted = [&]( const editStep_t &step ) {
		return step.undone && ( !document || step.Find( document ) );
	};
	const auto next = std::ranges::find_if( steps, wanted );
	if ( next == steps.end() ) {
		return EditFail( EDIT_NOTHING_TO_UNDO, "there is nothing to redo" );
	}

	for ( auto earlier = steps.begin(); earlier != next; ++earlier ) {
		if ( earlier->undone && earlier->SharesDocument( *next ) ) {
			return EditFail( EDIT_STEP_BLOCKED,
				"redo \"" + earlier->name + "\" first, it came before \""
					+ next->name + "\" in another document" );
		}
	}

	editResult_t<void> applied = Apply( *next, false );
	if ( applied ) {
		next->undone = false;
	}
	return applied;
}
