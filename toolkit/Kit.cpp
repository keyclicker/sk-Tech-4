// SPDX-License-Identifier: GPL-3.0-or-later

#include "Kit.h"

// a widget that has done something changes what others show, and that can
// change more. A program that never comes to rest is an animation
constexpr int MAX_DESCRIPTIONS = 4;

constexpr float TIP_WIDTH = 320.0f; // units

/*
==============================================================================

    idKitItem

==============================================================================
*/

kitNode_t *idKitItem::operator->() const {
	return &ui->tree[index];
}

void idKitItem::Close() {
	if ( ui ) {
		ui->parent = ui->tree[index].parent;
		ui = nullptr;
	}
}

/*
==============================================================================

    Frames

==============================================================================
*/

idKit::idKit( idKitPlatform &platform, idKitTextSource &text )
	: platform( platform ), text( text ) {}

void idKit::SetView( float width, float height, float scale ) {
	view = { width, height, scale };
	stale = true;
}

void idKit::SetTheme( const kitTheme_t &newTheme ) {
	theme = &newTheme;
	stale = true;
}

void idKit::Event( kitEvent_t newEvent ) {
	// only where the mouse is now matters, not how it came there
	const bool isMove = newEvent.type == kitEventType_t::MOUSE_MOVE;

	if ( isMove && !events.empty() && events.back().type == newEvent.type ) {
		events.back() = std::move( newEvent );
	} else {
		events.push_back( std::move( newEvent ) );
	}
}

bool idKit::NeedsFrame() const {
	return stale || !events.empty() || NextWake() <= platform.Time();
}

void idKit::Frame( const program_t &program ) {
	if ( NextWake() <= platform.Time() ) {
		tipShown = true;
		stale = true;
	}
	Settle( program );

	while ( !events.empty() ) {
		const kitEvent_t next = std::move( events.front() );
		events.pop_front();

		Handle( next, program );
		Settle( program );
	}

	TellPlatform();
}

void idKit::Settle( const program_t &program ) {
	for ( int i = 0; stale && i < MAX_DESCRIPTIONS; i++ ) {
		stale = false;
		Describe( program, nullptr );
	}
}

/*
================
idKit::Handle

One event: to who it is for, then to the shortcuts, then to what a key does
if nobody wants it. Escape closes a popup before a shortcut gets it
================
*/
void idKit::Handle( const kitEvent_t &next, const program_t &program ) {
	if ( !Route( next ) ) {
		return;
	}
	Describe( program, &next );

	if ( next.type == kitEventType_t::KEY_DOWN ) {
		const bool closes = next.key == KIT_KEY_ESCAPE && HasPopup();
		if ( !used && hasShortcuts && !closes ) {
			onlyShortcuts = true;
			Describe( program, &next );
			onlyShortcuts = false;
		}
		if ( !used ) {
			DefaultKey( next );
		}
	}

	if ( next.type == kitEventType_t::MOUSE_UP ) {
		held = KIT_NO_ID;
		dragging = false;
		FindHovered();
		stale = true;
	}
}

/*
================
idKit::Describe
================
*/
void idKit::Describe( const program_t &program, const kitEvent_t *answered ) {
	std::swap( tree, last );
	tree.Clear();

	event = answered;
	used = false;
	hasShortcuts = false;
	disabled = 0;
	for ( popup_t &popup : popups ) {
		popup.old = true;
		popup.seen = false;
	}

	parent = KIT_NO_NODE;
	{
		const idKitItem window = Open( kitRole_t::WINDOW, "" );
		window->look = kitLook_t::WINDOW;
		window->flags |= KIT_HIT;

		program( *this );
	}
	event = nullptr;
	focusMoved = false;

	if ( tipShown ) {
		DescribeTip();
	}
	FinishDescription();
}

void idKit::FinishDescription() {
	KitLayout( tree, text, view );

	for ( int i = 0; i < tree.Num(); i++ ) {
		const kitNode_t &node = tree[i];
		if ( !node.layout.scrollX && !node.layout.scrollY ) {
			continue;
		}

		// The bar, and a list that describes only what can be seen, were
		// made from the numbers before
		kitMemory_t &remembered = memory[node.id];
		if ( node.scrolled != node.scroll || remembered.content != node.content
			|| remembered.room != node.rect.h
			|| remembered.width != node.rect.w ) {
			stale = true;
		}

		// a widget may have scrolled it since it was described
		if ( remembered.scroll == node.scroll ) {
			remembered.scroll = node.scrolled;
		}
		remembered.content = node.content;
		remembered.room = node.rect.h;
		remembered.width = node.rect.w;
	}

	if ( tree.caret.node != KIT_NO_NODE ) {
		const kitNode_t &node = tree[tree.caret.node];
		const kitRect_t  inner = KitInnerRect( node, view.scale );
		kitRect_t       &rect = tree.caret.rect;

		rect.h = text.LineHeight( node.style );
		rect.x += inner.x - tree.caret.scroll;
		rect.y = inner.y + std::floor( ( inner.h - rect.h ) * 0.5f );
	}

	CheckPopups();
	if ( tree.Find( focus ) == KIT_NO_NODE ) {
		focus = KIT_NO_ID;
	}
	if ( tree.Find( edited ) == KIT_NO_NODE ) {
		edited = KIT_NO_ID;
	}
	RevealWanted();

	// what is under the mouse has changed without it moving
	const kitId_t before = under;
	FindHovered();
	if ( under != before ) {
		stale = true;
	}
}

/*
================
idKit::TellPlatform
================
*/
void idKit::TellPlatform() {
	const int  pointed = tree.Find( held != KIT_NO_ID ? held : hovered );
	const bool usable =
		pointed != KIT_NO_NODE && !tree[pointed].Has( KIT_DISABLED );
	const kitCursor_t wanted =
		usable ? tree[pointed].cursor : kitCursor_t::ARROW;

	if ( wanted != cursor ) {
		cursor = wanted;
		platform.SetCursor( cursor );
	}

	std::optional<kitRect_t> caret;
	const int                focused = tree.Find( focus );
	if ( tree.caret.node != KIT_NO_NODE ) {
		caret = tree.caret.rect;
	} else if ( focused != KIT_NO_NODE
		&& tree[focused].Has( KIT_TAKES_TEXT ) ) {
		caret = tree[focused].rect; // it begins with the first letter
	}
	if ( caret != textInput ) {
		textInput = caret;
		platform.SetTextInput( textInput ? &*textInput : nullptr );
	}
}

/*
==============================================================================

    Describing

==============================================================================
*/

idKitItem idKit::Open(
	kitRole_t role, std::string_view label, std::string_view key ) {
	const int index = tree.Add( parent, role, key.empty() ? label : key );

	kitNode_t &node = tree[index];
	node.label = tree.Keep( label );
	node.style = Style();
	node.Set( KIT_DISABLED, disabled > 0 );

	parent = index;
	return { *this, index };
}

idKitItem idKit::Row( kitLayout_t layout ) {
	layout.axis = kitAxis_t::X;
	if ( layout.align == kitAlign_t::STRETCH ) {
		layout.align = kitAlign_t::CENTER;
	}

	idKitItem item = Open( kitRole_t::GROUP, "" );
	item->layout = layout;
	return item;
}

idKitItem idKit::Column( kitLayout_t layout ) {
	layout.axis = kitAxis_t::Y;

	idKitItem item = Open( kitRole_t::GROUP, "" );
	item->layout = layout;
	return item;
}

kitTextStyle_t idKit::Style( kitFace_t face ) const {
	const float size =
		face == kitFace_t::MONO ? theme->monoSize : theme->textSize;
	return { face, size * view.scale };
}

/*
==============================================================================

    For widgets

==============================================================================
*/

const kitNode_t *idKit::Last( kitId_t id ) const {
	const int index = last.Find( id );
	return index != KIT_NO_NODE ? &last[index] : nullptr;
}

kitSignal_t idKit::Behave( idKitItem &item, uint32_t flags ) {
	kitSignal_t signal;

	// it still covers what is below, and has a tip
	item->flags |= KIT_HIT;
	if ( item->Has( KIT_DISABLED ) ) {
		return signal;
	}
	item->flags |= flags;

	const kitId_t id = item.Id();
	signal.focused = focus == id;
	signal.hovered = hovered == id;
	signal.button = heldButton;
	signal.held = held == id
		&& ( heldButton == kitButton_t::LEFT || ( flags & KIT_ANY_BUTTON ) );
	signal.dragged = signal.held && dragging;

	item->Set( KIT_FOCUSED, signal.focused );
	item->Set( KIT_FOCUS_SHOWN, signal.focused && focusShown );
	item->Set( KIT_HOVERED, signal.hovered );
	item->Set( KIT_HELD, signal.held && ( signal.hovered || dragging ) );

	if ( const kitNode_t *before = Last( id ) ) {
		signal.mouse = mouse - kitVec_t{ before->rect.x, before->rect.y };
	}
	if ( signal.held ) {
		signal.clicks = clicks;
		signal.drag = mouse - pressPoint;
	}

	if ( !event || used || onlyShortcuts ) {
		return signal;
	}
	signal.modifiers = event->modifiers;

	switch ( event->type ) {
		case kitEventType_t::MOUSE_DOWN:
			signal.pressed = signal.held;
			signal.menu = signal.hovered && event->button == kitButton_t::RIGHT;
			break;

		case kitEventType_t::MOUSE_UP:
			signal.released = signal.held;
			signal.clicked = signal.held && signal.hovered;
			break;

		case kitEventType_t::KEY_DOWN:
			signal.clicked = signal.focused && !item->Has( KIT_TAKES_TEXT )
				&& ( event->key == KIT_KEY_ENTER
					|| event->key == KIT_KEY_SPACE )
				&& ( event->modifiers & ( KIT_CTRL | KIT_ALT ) ) == 0;
			break;

		case kitEventType_t::WHEEL:
			if ( signal.hovered && ( flags & KIT_TRACKS ) ) {
				signal.wheel = event->wheel;
			}
			break;

		default: break;
	}

	if ( signal.clicked || signal.released ) {
		Used();
	}
	return signal;
}

void idKit::Used() {
	used = true;
	stale = true;
}

bool idKit::TakeKey( uint16_t key, uint8_t modifiers ) {
	const bool mine = event && !used && !onlyShortcuts
		&& event->type == kitEventType_t::KEY_DOWN && event->key == key
		&& event->modifiers == modifiers;
	if ( mine ) {
		Used();
	}
	return mine;
}

bool idKit::TakeKey( kitId_t id, uint16_t key, uint8_t modifiers ) {
	return focus == id && TakeKey( key, modifiers );
}

const kitEvent_t *idKit::KeyboardEvent( kitId_t id ) const {
	if ( focus != id || !event || used || onlyShortcuts ) {
		return nullptr;
	}

	switch ( event->type ) {
		case kitEventType_t::KEY_DOWN:
		case kitEventType_t::TEXT:
		case kitEventType_t::COMPOSE:
		case kitEventType_t::PASTE: return event;
		default: return nullptr;
	}
}

bool idKit::Shortcut( uint16_t key, uint8_t modifiers ) {
	hasShortcuts = true;

	const bool pressed = onlyShortcuts && !used && !disabled
		&& event->key == key && event->modifiers == modifiers;
	if ( pressed ) {
		Used();
	}
	return pressed;
}

std::optional<kitVec_t> idKit::WantsMenu( const idKitItem &item ) {
	if ( !event || used || onlyShortcuts || item->Has( KIT_DISABLED ) ) {
		return std::nullopt;
	}
	const int node = last.Find( item.Id() );
	if ( node == KIT_NO_NODE ) {
		return std::nullopt;
	}

	const auto isInside = [&]( kitId_t id ) {
		const int inner = last.Find( id );
		return inner != KIT_NO_NODE && last.IsInside( inner, node );
	};

	const bool byMouse = event->type == kitEventType_t::MOUSE_DOWN
		&& event->button == kitButton_t::RIGHT && isInside( hovered );
	const bool byKey = event->type == kitEventType_t::KEY_DOWN
		&& event->key == KIT_KEY_MENU && isInside( focus );
	if ( !byMouse && !byKey ) {
		return std::nullopt;
	}

	Used();
	if ( byMouse ) {
		return mouse;
	}
	const kitRect_t &rect = Last( focus )->rect;
	return kitVec_t{ rect.x, std::min( rect.Bottom(), view.height ) };
}

/*
==============================================================================

    Popups

==============================================================================
*/

void idKit::OpenPopup( kitId_t owner, kitVec_t point, bool takesKeyboard ) {
	const int index = tree.Find( owner );
	ClosePopupsOn( index != KIT_NO_NODE ? tree[index].layer : 0 );

	popups.push_back( { .owner = owner,
		.focusBefore = focus,
		.point = point,
		.isNew = takesKeyboard } );
	tipAllowed = tipShown = false;
	stale = true;
}

bool idKit::IsPopupOpen( kitId_t owner ) const {
	return std::ranges::find( popups, owner, &popup_t::owner ) != popups.end();
}

kitVec_t idKit::PopupPoint( kitId_t owner ) const {
	const auto popup = std::ranges::find( popups, owner, &popup_t::owner );
	return popup != popups.end() ? popup->point : kitVec_t{};
}

void idKit::ClosePopup( kitId_t owner ) {
	const auto popup = std::ranges::find( popups, owner, &popup_t::owner );
	if ( popup != popups.end() ) {
		ClosePopupsOn( static_cast<int>( popup - popups.begin() ) );
	}
}

void idKit::ClosePopups() {
	ClosePopupsOn( 0 );
}

void idKit::ClosePopupsOn( int layer ) {
	if ( layer >= static_cast<int>( popups.size() ) ) {
		return;
	}
	focus = popups[layer].focusBefore;
	popups.resize( layer );
	stale = true;
}

std::optional<idKitItem> idKit::Popup( const idKitItem &owner, kitRole_t role,
	kitFloat_t place, std::string_view label ) {
	const auto popup = std::ranges::find( popups, owner.Id(), &popup_t::owner );
	if ( popup == popups.end() ) {
		return std::nullopt;
	}
	popup->seen = true;

	idKitItem item = Open( role, label, "popup" );
	popup->node = item.Id();
	item->look = kitLook_t::POPUP;
	item->layer = static_cast<int>( popup - popups.begin() ) + 1;
	item->flags |= KIT_FLOAT | KIT_CLIP | KIT_HIT;
	item->floating = place;
	return item;
}

// after a description
void idKit::CheckPopups() {
	// one whose owner is gone takes those on it along
	const auto gone = std::ranges::find_if( popups,
		[]( const popup_t &popup ) { return popup.old && !popup.seen; } );
	if ( gone != popups.end() ) {
		ClosePopupsOn( static_cast<int>( gone - popups.begin() ) );
	}

	if ( popups.empty() || !popups.back().isNew || !popups.back().seen ) {
		return;
	}
	popups.back().isNew = false;

	std::vector<int> stops;
	CollectStops( stops );

	// a list of choices begins at the one that is chosen now, a context menu
	// has none
	const int  popup = tree.Find( popups.back().node );
	const bool hasChoices =
		popup != KIT_NO_NODE && tree[popup].floating.side != kitFloat_t::POINT;
	const auto chosen = std::ranges::find_if( stops, [&]( int stop ) {
		return tree[stop].Has( KIT_SELECTED | KIT_CHECKED );
	} );
	if ( hasChoices && chosen != stops.end() ) {
		SetFocus( tree[*chosen].id );
	} else if ( !stops.empty() ) {
		SetFocus( tree[stops.front()].id );
	}
}

/*
==============================================================================

    Tips

==============================================================================
*/

int idKit::TipNode() const {
	int node = tipAllowed ? tree.Find( under ) : KIT_NO_NODE;
	while ( node != KIT_NO_NODE && tree[node].tip.empty() ) {
		node = tree[node].parent;
	}
	return node;
}

double idKit::NextWake() const {
	constexpr double DELAY = 0.5;

	if ( tipShown || held != KIT_NO_ID || TipNode() == KIT_NO_NODE ) {
		return std::numeric_limits<double>::infinity();
	}
	return hoveredSince + DELAY;
}

void idKit::DescribeTip() {
	const int owner = TipNode();
	if ( owner == KIT_NO_NODE ) {
		return;
	}
	const std::string_view tip = tree[owner].tip;

	parent = owner;
	const idKitItem item = Open( kitRole_t::TOOLTIP, "", "tip" );
	item->label = item->text = tip;
	item->look = kitLook_t::TOOLTIP;
	item->layer = static_cast<int>( popups.size() ) + 1;
	item->flags = KIT_FLOAT | KIT_WRAP;
	item->floating.side = kitFloat_t::BELOW;
	item->layout.padding = KitEdges( 8.0f, 5.0f );
	item->layout.width = KitFit( 0.0f, TIP_WIDTH );
}

/*
==============================================================================

    Text that is typed

==============================================================================
*/

idKitTextEdit *idKit::Editing( kitId_t id ) {
	return id == edited ? &edit : nullptr;
}

idKitTextEdit &idKit::StartEditing( kitId_t id, std::string_view start ) {
	edited = id;
	edit = idKitTextEdit( start );
	return edit;
}

/*
================
idKit::ShowEditing

The composition is a part of the text that is shown. The rectangle of the
caret follows from the layout, the painter puts it there
================
*/
void idKit::ShowEditing( const idKitItem &item ) {
	std::string shown = edit.Text();
	shown.insert( edit.Caret(), edit.Composition() );
	item->text = tree.Keep( shown );

	const std::span<const float> carets = text.Carets( shown, item->style );
	const kitTextRange_t         selection = edit.Selection();

	kitCaret_t &caret = tree.caret;
	caret.node = tree.Find( item.Id() );
	caret.selectionBegin = carets[selection.begin];
	caret.selectionEnd = carets[selection.end];
	caret.composedBegin = carets[edit.Caret()];
	caret.composedEnd = carets[edit.Caret() + edit.Composition().size()];

	// the caret stays in what can be seen of the text
	const float at = carets[edit.Caret() + edit.CompositionCaret()];
	if ( const kitNode_t *before = Last( item.Id() ) ) {
		const float padding = Pixels( item->layout.padding.left )
			+ Pixels( item->layout.padding.right );
		const float room = before->rect.w - padding - Pixels( 1.0f );

		edit.scroll = std::clamp( edit.scroll, at - room, at );
		edit.scroll = std::clamp(
			edit.scroll, 0.0f, std::max( 0.0f, carets.back() - room ) );
	}
	caret.scroll = std::round( edit.scroll );
	caret.rect = { std::round( at ), 0.0f, Pixels( 1.0f ), 0.0f };
}
