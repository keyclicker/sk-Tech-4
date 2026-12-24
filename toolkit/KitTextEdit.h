// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "KitPlatform.h"
#include "KitUtf8.h"

/*
==============================================================================

    A line of text while somebody types into it

    The program's own text changes only when a widget hands this one over.
    There is one at a time, for the widget that has the keyboard, with an undo
    of its own that ends with it.

==============================================================================
*/

class idKitTextEdit {
public:
	enum class result_t : uint8_t {
		IGNORED, // the event is for somebody else
		MOVED,   // caret and selection, or nothing at all
		CHANGED
	};

	idKitTextEdit() = default;
	explicit idKitTextEdit( std::string_view text );

	const std::string &Text() const { return text; }
	const std::string &Original() const { return original; }
	size_t Caret() const { return caret; }
	kitTextRange_t Selection() const;
	std::string_view SelectedText() const;

	// keys, typed text, the clipboard and the input method
	result_t Handle( const kitEvent_t &event, idKitPlatform &platform );

	// The other end of the selection stays where it is if it extends
	void MoveTo( size_t position, bool extend );
	void Select( kitTextRange_t range );
	void SelectAll() { Select( { 0, text.size() } ); }

	// Replace the selection
	void Insert( std::string_view piece );

	bool Undo();
	bool Redo();

	// Unfinished text of an input method. It is shown at the caret, and is
	// not a part of the text yet
	const std::string &Composition() const { return composition; }
	size_t CompositionCaret() const { return compositionCaret; }

	float scroll = 0.0f; // pixels, for who shows it

private:
	struct state_t {
		std::string text;
		size_t      caret = 0;
		size_t      anchor = 0;
	};

	std::string original;
	std::string text;
	size_t      caret = 0;
	size_t      anchor = 0; // the other end of the selection

	std::string composition;
	size_t      compositionCaret = 0;

	std::vector<state_t> undone;
	std::vector<state_t> done;
	bool                 typing = false; // the next letter joins the last step

	void Remember( bool joins );
	void Erase( size_t to );
	result_t HandleKey( const kitEvent_t &event, idKitPlatform &platform );
	result_t HandleCommand( const kitEvent_t &event, idKitPlatform &platform );
	bool Restore( std::vector<state_t> &from, std::vector<state_t> &to );
};
