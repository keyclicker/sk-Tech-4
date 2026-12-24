// SPDX-License-Identifier: GPL-3.0-or-later

#include "KitTextEdit.h"

#include <algorithm>
#include <utility>

idKitTextEdit::idKitTextEdit( std::string_view text )
	: original( text ),
	  text( text ),
	  caret( text.size() ),
	  anchor( text.size() ) {}

kitTextRange_t idKitTextEdit::Selection() const {
	return { std::min( caret, anchor ), std::max( caret, anchor ) };
}

std::string_view idKitTextEdit::SelectedText() const {
	const kitTextRange_t range = Selection();
	return std::string_view( text ).substr(
		range.begin, range.end - range.begin );
}

void idKitTextEdit::MoveTo( size_t position, bool extend ) {
	caret = std::min( position, text.size() );
	if ( !extend ) {
		anchor = caret;
	}
	typing = false;
}

void idKitTextEdit::Select( kitTextRange_t range ) {
	anchor = range.begin;
	caret = range.end;
	typing = false;
}

/*
==============================================================================

    Changes, and taking them back

==============================================================================
*/

// Call before a change. Letters typed in a row are one step
void idKitTextEdit::Remember( bool joins ) {
	if ( !( joins && typing ) ) {
		done.push_back( { text, caret, anchor } );
	}
	undone.clear();
	typing = joins;
}

void idKitTextEdit::Insert( std::string_view piece ) {
	// one line: what is pasted from a file has breaks and tabs
	std::string line;
	for ( const char c : piece ) {
		if ( static_cast<unsigned char>( c ) >= 0x20 && c != 0x7f ) {
			line += c;
		} else if ( ( c == '\n' || c == '\t' ) && !line.empty() ) {
			line += ' ';
		}
	}
	while ( line.ends_with( ' ' ) && !piece.ends_with( ' ' ) ) {
		line.pop_back();
	}

	const kitTextRange_t range = Selection();
	if ( line.empty() && range.begin == range.end ) {
		return;
	}

	const bool isLetter = range.begin == range.end && line != " "
		&& KitUtf8_Next( line, 0 ) == line.size();
	Remember( isLetter );

	text.replace( range.begin, range.end - range.begin, line );
	caret = anchor = range.begin + line.size();
}

// the selection, or up to a position if there is none
void idKitTextEdit::Erase( size_t to ) {
	kitTextRange_t range = Selection();
	if ( range.begin == range.end ) {
		range = { std::min( caret, to ), std::max( caret, to ) };
	}
	if ( range.begin == range.end ) {
		return;
	}

	Remember( false );
	text.erase( range.begin, range.end - range.begin );
	caret = anchor = range.begin;
}

bool idKitTextEdit::Restore(
	std::vector<state_t> &from, std::vector<state_t> &to ) {
	if ( from.empty() ) {
		return false;
	}
	to.push_back( { text, caret, anchor } );

	state_t state = std::move( from.back() );
	from.pop_back();

	text = std::move( state.text );
	caret = state.caret;
	anchor = state.anchor;
	typing = false;
	return true;
}

bool idKitTextEdit::Undo() {
	return Restore( done, undone );
}

bool idKitTextEdit::Redo() {
	return Restore( undone, done );
}

/*
==============================================================================

    Events

==============================================================================
*/

idKitTextEdit::result_t idKitTextEdit::Handle(
	const kitEvent_t &event, idKitPlatform &platform ) {
	switch ( event.type ) {
		case kitEventType_t::TEXT:
			composition.clear();
			Insert( event.text );
			return result_t::CHANGED;

		case kitEventType_t::PASTE:
			typing = false; // a step of its own, a single letter as well
			Insert( event.text );
			return result_t::CHANGED;

		case kitEventType_t::COMPOSE:
			if ( !event.text.empty() ) {
				Erase( caret ); // the selection, as typing would
			}
			composition = event.text;
			compositionCaret = std::min( event.caret, composition.size() );
			return result_t::MOVED;

		case kitEventType_t::KEY_DOWN:
			// they belong to the input method
			return composition.empty() ? HandleKey( event, platform )
									   : result_t::MOVED;

		default: return result_t::IGNORED;
	}
}

idKitTextEdit::result_t idKitTextEdit::HandleKey(
	const kitEvent_t &event, idKitPlatform &platform ) {
	const bool byWord = event.modifiers & KIT_CTRL;
	const bool extend = event.modifiers & KIT_SHIFT;

	const kitTextRange_t range = Selection();
	const bool           selected = range.begin != range.end;

	const size_t before = byWord ? KitUtf8_PreviousWord( text, caret )
								 : KitUtf8_Previous( text, caret );
	const size_t after =
		byWord ? KitUtf8_NextWord( text, caret ) : KitUtf8_Next( text, caret );

	switch ( event.key ) {
		case KIT_KEY_LEFT:
			// an arrow leaves a selection at its end
			MoveTo(
				selected && !extend && !byWord ? range.begin : before, extend );
			return result_t::MOVED;

		case KIT_KEY_RIGHT:
			MoveTo(
				selected && !extend && !byWord ? range.end : after, extend );
			return result_t::MOVED;

		case KIT_KEY_HOME: MoveTo( 0, extend ); return result_t::MOVED;
		case KIT_KEY_END: MoveTo( text.size(), extend ); return result_t::MOVED;

		case KIT_KEY_BACKSPACE: Erase( before ); return result_t::CHANGED;
		case KIT_KEY_DELETE: Erase( after ); return result_t::CHANGED;

		default: break;
	}

	if ( event.modifiers & KIT_CTRL ) {
		return HandleCommand( event, platform );
	}

	// a key that types something is no shortcut now, its text comes next
	const bool types = event.key >= KIT_KEY_SPACE && event.key < KIT_KEY_ENTER
		&& !( event.modifiers & KIT_ALT );
	return types ? result_t::MOVED : result_t::IGNORED;
}

idKitTextEdit::result_t idKitTextEdit::HandleCommand(
	const kitEvent_t &event, idKitPlatform &platform ) {
	const kitTextRange_t range = Selection();
	const bool           selected = range.begin != range.end;

	switch ( event.key ) {
		case 'A': SelectAll(); return result_t::MOVED;

		case 'C':
			if ( selected ) {
				platform.SetClipboard( SelectedText() );
			}
			return result_t::MOVED;

		case 'X':
			if ( !selected ) {
				return result_t::MOVED;
			}
			platform.SetClipboard( SelectedText() );
			Erase( caret );
			return result_t::CHANGED;

		case 'V': platform.RequestPaste(); return result_t::MOVED;

		case 'Z':
			if ( event.modifiers & KIT_SHIFT ) {
				Redo();
			} else {
				Undo();
			}
			return result_t::CHANGED;

		case 'Y': Redo(); return result_t::CHANGED;

		default: return result_t::IGNORED;
	}
}
