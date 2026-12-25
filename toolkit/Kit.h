// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <deque>
#include <functional>
#include <limits>
#include <optional>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

#include "KitLayout.h"
#include "KitPlatform.h"
#include "KitTextEdit.h"
#include "KitTheme.h"
#include "KitTree.h"

/*
==============================================================================

    An interface that a program describes

    The program has a function that says what there is to see now, made from
    its own data. It is called whenever something has happened, and changes
    that data where a widget says so:

        void Describe( idKit &ui ) {
            KitCheckbox( ui, "Snap to grid", snap );
            if ( KitButton( ui, "Reset" ) ) {
                snap = true;
            }
        }

    Between two descriptions the toolkit remembers only what the program does
    not care about: which widget has the keyboard, how far a list is scrolled,
    what menu is open.

    Events are taken one by one. Each goes to the widget it is for, by the
    rectangles of the last description, and is answered during the next. When
    a widget has done something the program is asked again, so that a picture
    never shows what was true a moment ago.

    Widgets are functions around this class, see KitWidgets.h. A program
    writes its own in the same way.

==============================================================================
*/

class idKit;

// A node that is being described, the parent of all that comes until the end
// of the block that it is in
class idKitItem {
public:
	idKitItem( idKit &ui, int index ) : ui( &ui ), index( index ) {}
	idKitItem( idKitItem &&other ) noexcept
		: ui( std::exchange( other.ui, nullptr ) ), index( other.index ) {}
	~idKitItem() { Close(); }

	idKitItem( const idKitItem & ) = delete;
	idKitItem &operator=( const idKitItem & ) = delete;
	idKitItem &operator=( idKitItem && ) = delete;

	kitNode_t *operator->() const;
	kitId_t Id() const { return ( *this )->id; }

	// before the block ends
	void Close();

private:
	idKit *ui;
	int    index;
};

// What the user did with a node, by mouse or by keyboard. It is about the left
// button, with KIT_ANY_BUTTON about the one that `button` says
struct kitSignal_t {
	bool hovered = false;
	bool focused = false;
	bool held = false;     // the left button is down since it was over it
	bool pressed = false;  // it went down now
	bool released = false; // it went up now, wherever
	bool clicked = false;  // up again over it, or enter, or space
	bool dragged = false;  // moved while held, for more than a little
	bool menu = false;     // the right button went down over it

	kitButton_t button = kitButton_t::LEFT; // while held, and as it is let go

	int      clicks = 0; // of the press, 2 for a double click
	uint8_t  modifiers = 0;
	kitVec_t mouse; // pixels in the node
	kitVec_t drag;  // pixels since the press
	kitVec_t wheel; // of nodes with KIT_TRACKS
};

// what is remembered of a widget from one description to the next
struct kitMemory_t {
	bool     open = false;
	bool     known = false; // open says what the user wants, no default
	kitVec_t scroll;
	kitVec_t content;         // pixels, of what is scrolled
	float    room = 0.0f;     // pixels that there were for it
	float    width = 0.0f;    // the same across
	double   start = 0.0;     // of a value, when its drag began
	int      current = -1;    // row that the keyboard is at
	bool     changed = false; // by a drag that has not ended
};

class idKit {
public:
	using program_t = std::function<void( idKit &ui )>;

	idKit( idKitPlatform &platform, idKitTextSource &text );

	/*
	==========================================================================

	    For who owns the window

	==========================================================================
	*/

	void SetView( float width, float height, float scale );
	void SetTheme( const kitTheme_t &theme );

	void Event( kitEvent_t event );

	// Something that the interface shows has changed by itself
	void Invalidate() { stale = true; }

	// Whether to call Frame. If not, nothing would look different before
	// NextWake, in seconds of the platform's time
	bool NeedsFrame() const;
	double NextWake() const;

	// Let the program describe itself until every event is answered
	void Frame( const program_t &program );

	const idKitTree &Tree() const { return tree; }

	/*
	==========================================================================

	    Describing

	==========================================================================
	*/

	// A node, the parent of what is described until it is closed. Without a
	// key its label tells it from its siblings
	[[nodiscard]] idKitItem Open(
		kitRole_t role, std::string_view label, std::string_view key = {} );

	// Groups that only place their children. Children of a row are centered,
	// those of a column are as wide as it is
	[[nodiscard]] idKitItem Row( kitLayout_t layout = {} );
	[[nodiscard]] idKitItem Column( kitLayout_t layout = {} );

	// What the next node will be in
	const kitNode_t &Parent() const { return tree[parent]; }

	// Everything until the end of the block can be seen and not used
	class idDisabled {
	public:
		idDisabled( idKit &ui, bool on ) : ui( ui ), on( on ) {
			ui.disabled += on;
		}
		~idDisabled() { ui.disabled -= on; }

		idDisabled( const idDisabled & ) = delete;
		idDisabled &operator=( const idDisabled & ) = delete;

	private:
		idKit &ui;
		bool   on;
	};
	[[nodiscard]] idDisabled Disabled( bool on ) { return { *this, on }; }

	// A copy that lives as long as the description
	std::string_view Keep( std::string_view words ) {
		return tree.Keep( words );
	}

	const kitTheme_t &Theme() const { return *theme; }
	idKitTextSource &Text() { return text; }
	idKitPlatform &Platform() { return platform; }
	float Scale() const { return view.scale; }
	float Pixels( float units ) const { return KitPixels( units, view.scale ); }
	kitVec_t ViewSize() const { return { view.width, view.height }; }
	kitTextStyle_t Style( kitFace_t face = kitFace_t::TEXT ) const;

	/*
	==========================================================================

	    For widgets

	==========================================================================
	*/

	// Make a node one that the user can do something with. The flags are of
	// kitFlag_t, KIT_HIT comes by itself
	kitSignal_t Behave( idKitItem &item, uint32_t flags = KIT_FOCUSABLE );

	// The event that is answered now, if it is this key and nobody has taken
	// it. The second is for the one that has the keyboard
	bool TakeKey( uint16_t key, uint8_t modifiers = 0 );
	bool TakeKey( kitId_t id, uint16_t key, uint8_t modifiers = 0 );

	// Whatever comes from the keyboard, for who has it. Call Used with it
	const kitEvent_t *KeyboardEvent( kitId_t id ) const;
	void Used();

	// A key that does something wherever the keyboard is, unless the widget
	// that has it wants it
	bool Shortcut( uint16_t key, uint8_t modifiers = 0 );

	// Whether a key is held now, for what goes on as long as it is
	bool IsKeyDown( uint16_t key ) const;

	// The right button or the menu key, on a node or in it. The point is
	// where a menu opens
	std::optional<kitVec_t> WantsMenu( const idKitItem &item );

	// Popups stand on each other. One belongs to a node, by which it is known
	void OpenPopup(
		kitId_t owner, kitVec_t point = {}, bool takesKeyboard = true );
	bool IsPopupOpen( kitId_t owner ) const;
	void ClosePopup( kitId_t owner ); // and those on it
	void ClosePopups();
	void ClosePopupsOn( int layer ); // 0 is the window
	bool HasPopup() const { return !popups.empty(); }

	// The popup of the item that is described, if it is open
	[[nodiscard]] std::optional<idKitItem> Popup( const idKitItem &owner,
		kitRole_t role, kitFloat_t place, std::string_view label = {} );

	// what was opened at a point is there
	kitVec_t PopupPoint( kitId_t owner ) const;

	kitMemory_t &Memory( kitId_t id ) { return memory[id]; }

	// The node as it was in the last description, null if it is new
	const kitNode_t *Last( kitId_t id ) const;
	const idKitTree &LastTree() const { return last; }

	kitId_t Focus() const { return focus; }
	void SetFocus( kitId_t id );
	bool HasFocusMoved() const { return focusMoved; } // by a key, just now
	bool IsUnderMouse( kitId_t id ) const { return under == id; }
	// a button of the mouse went down on it and is not up yet
	bool IsHeld( kitId_t id ) const { return id != KIT_NO_ID && held == id; }
	kitVec_t Mouse() const { return mouse; }

	// It moved, rather than something else that came to be below it
	bool HasMouseMoved() const {
		return event && !used && event->type == kitEventType_t::MOUSE_MOVE;
	}

	// Scroll whatever is around it until it can be seen
	void Reveal( kitId_t id ) { reveal = id; }

	// The text of the widget that has the keyboard. It is there until the
	// widget ends it, also when the keyboard has gone: what was typed is
	// taken over then
	idKitTextEdit *Editing( kitId_t id );
	idKitTextEdit &StartEditing( kitId_t id, std::string_view text );
	void StopEditing() { edited = KIT_NO_ID; }

	// What shows it, for the painter and the input method
	void ShowEditing( const idKitItem &item );

private:
	friend class idKitItem;

	struct popup_t {
		kitId_t  owner = KIT_NO_ID;
		kitId_t  node = KIT_NO_ID; // the popup itself
		kitId_t  focusBefore = KIT_NO_ID;
		kitVec_t point;
		bool     isNew = true; // the keyboard has not gone into it yet
		bool     old = false;  // there was a description since it was opened
		bool     seen = false; // and this one had it
	};

	idKitPlatform    &platform;
	idKitTextSource  &text;
	const kitTheme_t *theme = &KitTheme_Dark();
	kitLayoutView_t   view;

	idKitTree tree;
	idKitTree last;
	int       parent = KIT_NO_NODE; // of what is described next
	int       disabled = 0;

	std::unordered_map<kitId_t, kitMemory_t> memory;

	std::deque<kitEvent_t> events;
	const kitEvent_t      *event = nullptr; // is answered now
	bool                   used = false;
	bool                   onlyShortcuts = false;
	bool                   hasShortcuts = false;
	bool                   stale = true;

	// the mouse
	kitVec_t    mouse = { -1.0f, -1.0f };
	kitId_t     under = KIT_NO_ID;   // it, whatever that is
	kitId_t     hovered = KIT_NO_ID; // the same, if it can be used now
	kitId_t     held = KIT_NO_ID;
	kitButton_t heldButton = kitButton_t::LEFT;
	kitVec_t    pressPoint;
	int         clicks = 0;
	bool        dragging = false;

	// the keyboard
	kitId_t focus = KIT_NO_ID;
	bool    focusShown = false;
	bool    focusMoved = false;
	kitId_t reveal = KIT_NO_ID;

	std::vector<uint16_t> keysDown;

	std::vector<popup_t> popups;

	kitId_t       edited = KIT_NO_ID;
	idKitTextEdit edit;

	// the tip of what the mouse rests on
	double hoveredSince = 0.0;
	bool   tipAllowed = false; // not after it was pressed
	bool   tipShown = false;

	// what the platform was told last
	kitCursor_t              cursor = kitCursor_t::ARROW;
	std::optional<kitRect_t> textInput;

	void Describe( const program_t &program, const kitEvent_t *answered );
	void Settle( const program_t &program );
	void Handle( const kitEvent_t &event, const program_t &program );
	void DescribeTip();
	void FinishDescription();
	void TellPlatform();

	// KitInput.cpp
	bool Route( const kitEvent_t &event );
	bool RouteMove( kitVec_t position );
	bool RoutePress( const kitEvent_t &event );
	bool RouteWheel( const kitEvent_t &event );
	void DefaultKey( const kitEvent_t &event );
	void FindHovered();
	int TipNode() const;
	int GroupOf( int node ) const;
	void CollectStops( std::vector<int> &stops ) const;
	void MoveFocus( bool forward );
	void MoveToNextArea( bool forward );
	bool MoveInGroup( const kitEvent_t &event );
	bool MoveBySight( const kitEvent_t &event );
	void FocusByKey( int node );
	void ScrollByKey( const kitEvent_t &event );
	void CheckPopups();
	void RevealWanted();
};
