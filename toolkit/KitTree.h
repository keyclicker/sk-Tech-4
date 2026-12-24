// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "KitPlatform.h"
#include "KitText.h"
#include "KitTypes.h"

/*
==============================================================================

    The interface as data

    A program describes its interface again for every picture, and what it
    describes becomes a tree of nodes. The layout gives them rectangles, the
    painter draws them, the input looks for what is under the mouse. Tests
    and agents find a widget here by its role and label, and read its value.

    A node is in the list before its children and after the node before it, so
    the order of the list is the order of reading.

==============================================================================
*/

// Made of the parent's id, the role and the key of a node. It is the same in
// every description, as long as those are. An area has its own key only
using kitId_t = uint64_t;
constexpr kitId_t KIT_NO_ID = 0;

// what a node is to a person
enum class kitRole_t : uint8_t {
	WINDOW,
	GROUP, // of others, nothing by itself
	LABEL,
	HEADING,
	IMAGE,
	SEPARATOR,

	BUTTON,
	TOGGLE,
	CHECKBOX,
	NUMBER,
	TEXT_FIELD,
	DROPDOWN,
	SWATCH,

	MENU_BAR,
	MENU,
	MENU_ITEM,
	TOOLTIP,

	TAB_LIST,
	TAB,
	SECTION,
	LIST,
	ROW,
	SCROLL_AREA,
	SCROLL_BAR,
	AREA,
	SPLITTER,

	COUNT
};
const char *KitRole_Name( kitRole_t role );

enum kitFlag_t : uint32_t {
	// what is true of it
	KIT_DISABLED = 1 << 0,
	KIT_CHECKED = 1 << 1,
	KIT_SELECTED = 1 << 2,
	KIT_EXPANDABLE = 1 << 3,
	KIT_EXPANDED = 1 << 4,

	// what the user does with it. idKit sets these
	KIT_HOVERED = 1 << 5,
	KIT_HELD = 1 << 6, // a button of the mouse went down on it
	KIT_FOCUSED = 1 << 7,
	KIT_FOCUS_SHOWN = 1 << 8, // the user goes by keyboard

	// what it does with input
	KIT_HIT = 1 << 9,        // the mouse finds it, not what is below
	KIT_FOCUSABLE = 1 << 10, // the keyboard finds it
	KIT_ROVING = 1 << 11,    // tab goes to one of its nodes, arrows to others
	KIT_TRACKS = 1 << 12,    // wants to hear of every move of the mouse
	KIT_TAKES_TEXT = 1 << 13,

	// how it is placed
	KIT_CLIP = 1 << 14,  // cuts off what sticks out of it
	KIT_FLOAT = 1 << 15, // over the others, see kitFloat_t
	KIT_WRAP = 1 << 16,  // its text may have several lines
	KIT_ELIDE = 1 << 17, // its text may be cut short

	KIT_SHOWS_VALUE = 1 << 18, // at the end, behind its text
	KIT_NAMED = 1 << 19,       // its first child is the name of the others

	KIT_ANY_BUTTON = 1 << 20 // of the mouse does something with it
};

/*
==============================================================================

    Layout, see KitLayout.h

==============================================================================
*/

enum class kitAxis_t : uint8_t {
	X,
	Y
};

enum class kitAlign_t : uint8_t {
	START,
	CENTER,
	END,
	STRETCH
};

// how large a node is along one axis, in units
struct kitSize_t {
	enum kind_t : uint8_t {
		FIT,   // its content
		FIXED, // value
		GROW   // a share of what is left, value is its weight
	};

	kind_t kind = FIT;
	float  value = 0.0f;
	float  min = 0.0f;
	float  max = 1e9f;
};

constexpr kitSize_t KitFit( float min = 0.0f, float max = 1e9f ) {
	return { kitSize_t::FIT, 0.0f, min, max };
}
constexpr kitSize_t KitFixed( float value ) {
	return { kitSize_t::FIXED, value, value, value };
}
constexpr kitSize_t KitGrow( float weight = 1.0f, float min = 0.0f ) {
	return { kitSize_t::GROW, weight, min, 1e9f };
}

struct kitEdges_t {
	float left = 0.0f;
	float top = 0.0f;
	float right = 0.0f;
	float bottom = 0.0f;
};

constexpr kitEdges_t KitEdges( float all ) {
	return { all, all, all, all };
}
constexpr kitEdges_t KitEdges( float x, float y ) {
	return { x, y, x, y };
}

struct kitLayout_t {
	kitAxis_t  axis = kitAxis_t::Y; // of the children
	kitSize_t  width;
	kitSize_t  height;
	kitEdges_t padding;
	float      gap = 0.0f;                  // between children
	kitAlign_t align = kitAlign_t::STRETCH; // across the axis
	kitAlign_t justify = kitAlign_t::START; // along it
	bool       scrollX = false;
	bool       scrollY = false;
};

// where a node with KIT_FLOAT is: beside its parent or at a point, moved to
// fit into the window
struct kitFloat_t {
	enum side_t : uint8_t {
		BELOW,
		RIGHT,
		POINT
	};

	side_t   side = BELOW;
	kitVec_t point; // pixels
	bool     asWideAsParent = false;
};

/*
==============================================================================

    Look, see KitPainter.h

==============================================================================
*/

enum class kitLook_t : uint8_t {
	NONE, // only text and icon
	WINDOW,
	PANEL,
	HEADER,
	STRIP, // for tabs, below a header
	POPUP,
	TOOLTIP,
	SEPARATOR,

	BUTTON,
	FLAT_BUTTON, // looks like one under the mouse
	DROPDOWN,
	CHECKBOX,
	FIELD,
	NUMBER,
	SWATCH,
	MENU_TITLE,
	MENU_ITEM,
	TAB,
	SECTION,
	ROW,
	SCROLL_BAR,
	SPLITTER,
	PREVIEW, // of what a drag would do
	IMAGE
};

enum class kitTone_t : uint8_t {
	NORMAL,
	MUTED,
	ACCENT, // of the one button that matters most
	GOOD,
	BAD
};

enum class kitIcon_t : uint8_t {
	NONE,
	CHECK,
	DASH,
	CHEVRON_DOWN,
	CHEVRON_RIGHT,
	CHEVRON_LEFT,
	CLOSE,
	PLUS,
	SEARCH,
	MENU,
	SPLIT_X,
	SPLIT_Y,
	DOT,

	COUNT
};

/*
==============================================================================

    Nodes

==============================================================================
*/

constexpr int KIT_NO_NODE = -1;

// of a scroll bar, both of 1
struct kitBar_t {
	float part = 1.0f; // of the content that can be seen
	float position = 0.0f;
};

struct kitNode_t {
	kitId_t   id = KIT_NO_ID;
	kitRole_t role = kitRole_t::GROUP;
	kitLook_t look = kitLook_t::NONE;
	uint32_t  flags = 0;
	int       layer = 0; // 0 is the window, popups are above

	int parent = KIT_NO_NODE;
	int firstChild = KIT_NO_NODE;
	int lastChild = KIT_NO_NODE;
	int next = KIT_NO_NODE; // of the same parent

	// for whoever reads the tree
	std::string_view label;
	std::string_view value;
	std::string_view tip;

	// what there is to see
	std::string_view text;
	std::string_view hint; // if there is no text
	kitTextStyle_t   style;
	int              depth = 0;             // in a tree, of a row
	uint8_t          corners = KIT_CORNERS; // that are round
	kitAlign_t       textAlign = kitAlign_t::START;
	kitTone_t        tone = kitTone_t::NORMAL;
	kitIcon_t        icon = kitIcon_t::NONE;
	kitCursor_t      cursor = kitCursor_t::ARROW;
	float            fraction = -1.0f; // how full, if it can be
	kitBar_t         bar;
	kitColor_t       color; // if it has one of its own
	kitImage_t       image = KIT_NO_IMAGE;

	kitLayout_t layout;
	kitFloat_t  floating;
	kitVec_t    scroll; // pixels, how far the program wants it to be

	// what the layout found out
	kitRect_t rect;
	kitRect_t clip;     // what can be seen of its children
	kitVec_t  content;  // size of them all, larger than rect if it scrolls
	kitVec_t  scrolled; // how far it can be, of what was wanted

	bool Has( uint32_t flag ) const { return ( flags & flag ) != 0; }
	void Set( uint32_t flag, bool on = true ) {
		flags = on ? flags | flag : flags & ~flag;
	}
};

// How the text of the node that is typed into is shown
struct kitCaret_t {
	int       node = KIT_NO_NODE;
	kitRect_t rect; // of the caret, pixels
	float     selectionBegin = 0.0f;
	float     selectionEnd = 0.0f;
	float     composedBegin = 0.0f;
	float     composedEnd = 0.0f;
	float     scroll = 0.0f; // all of them are from the start of the text
};

class idKitTree {
public:
	// Forget everything, but keep the memory
	void Clear();

	// The new node is the last child of its parent. The key tells apart what
	// has the same role in the same parent: the label, usually. Two equal
	// keys are told apart by their order
	int Add( int parent, kitRole_t role, std::string_view key );

	int Num() const { return static_cast<int>( nodes.size() ); }
	kitNode_t &operator[]( int index ) { return nodes[index]; }
	const kitNode_t &operator[]( int index ) const { return nodes[index]; }

	kitCaret_t caret;

	// A copy of a text that lives as long as the nodes
	std::string_view Keep( std::string_view text );

	int Find( kitId_t id ) const; // KIT_NO_NODE if there is none

	// By a path of labels, "Transform > X". Each step is somewhere inside of
	// the one before, and may name a role as well: "number:X". The topmost
	// layer comes first. KIT_NO_NODE if there is none
	int Find( std::string_view path ) const;

	bool IsInside( int node, int ancestor ) const;

	// Everything that has a meaning as JSON, groups without a label are
	// left out. One object with "role", "label", "value", "rect", "state"
	// and "children"
	std::string ToJson() const;

private:
	std::vector<kitNode_t> nodes;

	// index of a node by its id, a power of two of slots
	std::vector<int> slots;

	std::vector<std::unique_ptr<char[]>> blocks;
	size_t                               block = 0; // the one in use
	size_t                               used = 0;  // bytes of it
	std::vector<std::unique_ptr<char[]>> large;     // texts beyond a block

	size_t Slot( kitId_t id ) const;
	void Grow();
};
