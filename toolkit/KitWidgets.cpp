// SPDX-License-Identifier: GPL-3.0-or-later

#include "KitWidgets.h"

#include "KitWidgetParts.h"

/*
==============================================================================

    Text

==============================================================================
*/

static void AddText( idKit &ui, kitRole_t role, std::string_view text,
	uint32_t flags, const kitOptions_t &options ) {
	const bool      isNamed = ui.Parent().Has( KIT_NAMED );
	const idKitItem item = ui.Open( role, text, options.key );
	item->text = item->label;
	item->tip = ui.Keep( options.tip );
	item->tone = options.tone;
	item->icon = options.icon;
	item->flags |= flags;
	item->layout.width = options.width;
	item->Set( KIT_DISABLED, options.disabled || item->Has( KIT_DISABLED ) );

	// beside its name, as high as another widget would be
	if ( isNamed && !( flags & KIT_WRAP ) ) {
		item->layout.height = KitFixed( ui.Theme().rowHeight );
	}
	if ( role == kitRole_t::HEADING ) {
		item->style = ui.Style( kitFace_t::STRONG );
	}
	if ( !options.tip.empty() ) {
		item->flags |= KIT_HIT;
	}
}

void KitLabel( idKit &ui, std::string_view text, const kitOptions_t &options ) {
	AddText( ui, kitRole_t::LABEL, text, KIT_ELIDE, options );
}

void KitHeading(
	idKit &ui, std::string_view text, const kitOptions_t &options ) {
	AddText( ui, kitRole_t::HEADING, text, KIT_ELIDE, options );
}

void KitParagraph(
	idKit &ui, std::string_view text, const kitOptions_t &options ) {
	AddText( ui, kitRole_t::LABEL, text, KIT_WRAP, options );
}

void KitSpacer( idKit &ui ) {
	const idKitItem item = ui.Column();
	item->layout.width = item->layout.height = KitGrow();
}

/*
==============================================================================

    Buttons

==============================================================================
*/

idKitItem KitOpenWidget( idKit &ui, kitRole_t role, std::string_view label,
	kitLook_t look, const kitOptions_t &options ) {
	idKitItem item = ui.Open( role, label, options.key );
	item->look = look;
	item->tip = ui.Keep( options.tip );
	item->tone = options.tone;
	item->icon = options.icon;
	item->flags |= KIT_ELIDE;
	item->Set( KIT_DISABLED, options.disabled || item->Has( KIT_DISABLED ) );

	item->layout.width = options.width;
	item->layout.height = KitFixed( ui.Theme().rowHeight );
	item->layout.padding = KitEdges( KIT_WIDGET_PADDING, 0.0f );
	return item;
}

bool KitButton(
	idKit &ui, std::string_view label, const kitOptions_t &options ) {
	idKitItem item = KitOpenWidget(
		ui, kitRole_t::BUTTON, label, kitLook_t::BUTTON, options );
	item->text = item->label;
	item->textAlign = kitAlign_t::CENTER;

	return ui.Behave( item ).clicked;
}

bool KitIconButton( idKit &ui, std::string_view label, kitIcon_t icon,
	const kitOptions_t &options ) {
	idKitItem item = KitOpenWidget(
		ui, kitRole_t::BUTTON, label, kitLook_t::FLAT_BUTTON, options );
	item->icon = icon;
	item->layout.padding = KitEdges( 4.0f, 0.0f );
	item->layout.width = KitFixed( KIT_ICON_SIZE + 8.0f );
	if ( options.tip.empty() ) {
		item->tip = item->label;
	}
	return ui.Behave( item ).clicked;
}

static bool ShowToggle(
	idKit &ui, idKitItem &item, bool &value, uint32_t behavior ) {
	const bool clicked = ui.Behave( item, behavior ).clicked;
	value ^= clicked;
	item->Set( KIT_CHECKED, value );
	return clicked;
}

bool KitToggle( idKit &ui, std::string_view label, bool &value,
	const kitOptions_t &options ) {
	idKitItem item = KitOpenWidget(
		ui, kitRole_t::TOGGLE, label, kitLook_t::BUTTON, options );
	item->text = item->label;
	item->textAlign = kitAlign_t::CENTER;

	return ShowToggle( ui, item, value, KIT_FOCUSABLE );
}

bool KitCheckbox( idKit &ui, std::string_view label, bool &value,
	const kitOptions_t &options ) {
	idKitItem item = KitOpenWidget(
		ui, kitRole_t::CHECKBOX, label, kitLook_t::CHECKBOX, options );
	item->text = item->label;
	item->layout.padding = { .left = KIT_ICON_SIZE + 6.0f };

	return ShowToggle( ui, item, value, KIT_FOCUSABLE );
}

bool KitChoice( idKit &ui, std::string_view label, int &chosen,
	std::span<const std::string_view> names, const kitOptions_t &options ) {
	const idKitItem group = ui.Open( kitRole_t::GROUP, label, options.key );
	group->flags |= KIT_ROVING;
	group->tip = ui.Keep( options.tip );
	group->layout = {
		.axis = kitAxis_t::X, .width = options.width, .gap = 1.0f
	};

	const auto disabled = ui.Disabled( options.disabled );
	const int  before = chosen;
	const int  num = static_cast<int>( names.size() );

	for ( int i = 0; i < num; i++ ) {
		idKitItem item = KitOpenWidget( ui, kitRole_t::TOGGLE, names[i],
			kitLook_t::BUTTON, { .width = KitGrow() } );
		item->text = item->label;
		item->textAlign = kitAlign_t::CENTER;

		// only the ends are round, so that they are one
		const int left = i == 0 ? KIT_TOP_LEFT | KIT_BOTTOM_LEFT : 0;
		const int right = i == num - 1 ? KIT_TOP_RIGHT | KIT_BOTTOM_RIGHT : 0;
		item->corners = static_cast<uint8_t>( left | right );

		if ( ui.Behave( item ).clicked ) {
			chosen = i;
		}
		item->Set( KIT_CHECKED, i == chosen );
	}
	return chosen != before;
}

/*
==============================================================================

    Others

==============================================================================
*/

void KitSeparator( idKit &ui ) {
	constexpr float THICKNESS = 7.0f; // units, most of it is distance

	const bool      isInRow = ui.Parent().layout.axis == kitAxis_t::X;
	const idKitItem item = ui.Open( kitRole_t::SEPARATOR, "" );
	item->look = kitLook_t::SEPARATOR;
	if ( isInRow ) {
		item->layout.width = KitFixed( THICKNESS );
		item->layout.height = KitGrow();
	} else {
		item->layout.height = KitFixed( THICKNESS );
	}
}

void KitImage(
	idKit &ui, std::string_view label, kitImage_t image, kitLayout_t layout ) {
	const idKitItem item = ui.Open( kitRole_t::IMAGE, label );
	item->look = kitLook_t::IMAGE;
	item->image = image;
	item->layout = layout;
}

idKitItem KitProperty( idKit &ui, std::string_view label ) {
	constexpr float NAMES = 0.4f; // of the width

	idKitItem row = ui.Row( { .width = KitGrow(),
		.gap = ui.Theme().padding,
		.align = kitAlign_t::START } );
	row->flags |= KIT_NAMED;

	const idKitItem name = ui.Open( kitRole_t::LABEL, label );
	name->text = name->label;
	name->tone = kitTone_t::MUTED;
	name->textAlign = kitAlign_t::END;
	name->flags |= KIT_ELIDE;
	name->layout.width = KitGrow( NAMES / ( 1.0f - NAMES ) );
	name->layout.height = KitFixed( ui.Theme().rowHeight );
	return row;
}

/*
==============================================================================

    Sections and tabs

==============================================================================
*/

idKitSection::idKitSection( idKit &ui, std::string_view label, bool open )
	: frame( ui.Open( kitRole_t::GROUP, label ) ) {
	idKitItem head =
		KitOpenWidget( ui, kitRole_t::SECTION, label, kitLook_t::SECTION, {} );
	head->text = head->label;
	head->style = ui.Style( kitFace_t::STRONG );
	head->layout.padding = KitEdges( 5.0f, 0.0f );

	kitMemory_t &memory = ui.Memory( head.Id() );
	if ( !memory.known ) {
		memory.open = open;
		memory.known = true;
	}

	if ( ui.Behave( head ).clicked ) {
		memory.open = !memory.open;
	}
	if ( memory.open && ui.TakeKey( head.Id(), KIT_KEY_LEFT ) ) {
		memory.open = false;
	}
	if ( !memory.open && ui.TakeKey( head.Id(), KIT_KEY_RIGHT ) ) {
		memory.open = true;
	}

	head->Set( KIT_EXPANDABLE );
	head->Set( KIT_EXPANDED, memory.open );
	head->icon =
		memory.open ? kitIcon_t::CHEVRON_DOWN : kitIcon_t::CHEVRON_RIGHT;
	const bool isOpen = memory.open;
	head.Close();

	if ( isOpen ) {
		const kitTheme_t &theme = ui.Theme();
		body.emplace( ui.Column( {
			.padding = KitEdges( theme.padding, theme.padding - 2.0f ),
			.gap = theme.gap,
		} ) );
	}
}

bool KitTabs( idKit &ui, std::string_view label, int &chosen,
	std::span<const std::string_view> names ) {
	const idKitItem list = ui.Open( kitRole_t::TAB_LIST, label );
	list->flags |= KIT_ROVING;
	list->look = kitLook_t::STRIP;
	list->layout = { .axis = kitAxis_t::X,
		.width = KitGrow(),
		.padding = { .left = ui.Theme().padding, .top = 2.0f },
		.gap = 1.0f };

	const int before = chosen;
	for ( int i = 0; i < static_cast<int>( names.size() ); i++ ) {
		idKitItem tab =
			KitOpenWidget( ui, kitRole_t::TAB, names[i], kitLook_t::TAB, {} );
		tab->text = tab->label;
		tab->layout.padding = { .left = 10.0f, .right = 12.0f };
		tab->layout.height = KitFixed( ui.Theme().rowHeight + 2.0f );

		// going to a tab with the arrows shows it
		const kitSignal_t signal = ui.Behave( tab );
		if ( signal.clicked || ( signal.focused && ui.HasFocusMoved() ) ) {
			chosen = i;
		}
		tab->Set( KIT_SELECTED, i == chosen );
	}
	if ( chosen != before ) {
		ui.Invalidate();
	}
	return chosen != before;
}

/*
==============================================================================

    idKitScrollArea

==============================================================================
*/

void KitScrollBar( idKit &ui, kitId_t scrolled ) {
	idKitItem bar = ui.Open( kitRole_t::SCROLL_BAR, "" );
	bar->look = kitLook_t::SCROLL_BAR;
	bar->layout.width = KitFixed( ui.Theme().scrollBar );
	bar->layout.height = KitGrow();

	kitMemory_t &memory = ui.Memory( scrolled );
	const float  room = memory.room;
	const float  hidden = std::max( 0.0f, memory.content.y - room );
	if ( hidden == 0.0f ) {
		return;
	}
	bar->bar = { .part = room / memory.content.y,
		.position = memory.scroll.y / hidden };

	const kitSignal_t signal = ui.Behave( bar, 0 );
	if ( !signal.held ) {
		return;
	}
	const kitThumb_t thumb = KitThumb( room, bar->bar, ui.Scale() );
	kitMemory_t     &drag = ui.Memory( bar.Id() );

	// beside the thumb it jumps there first
	if ( signal.pressed ) {
		const bool onThumb = signal.mouse.y >= thumb.begin
			&& signal.mouse.y < thumb.begin + thumb.length;
		drag.start =
			onThumb ? signal.mouse.y - thumb.begin : thumb.length * 0.5f;
	}
	const float travel = std::max( 1.0f, room - thumb.length );
	const float wanted = std::clamp(
		( signal.mouse.y - static_cast<float>( drag.start ) ) / travel, 0.0f,
		1.0f );

	if ( std::round( wanted * hidden ) != memory.scroll.y ) {
		memory.scroll.y = std::round( wanted * hidden );
		ui.Used();
	}
}

static idKitItem OpenScrolled( idKit &ui, std::string_view label ) {
	idKitItem item = ui.Open( kitRole_t::SCROLL_AREA, label );
	item->flags |= KIT_CLIP | KIT_HIT;
	item->scroll = ui.Memory( item.Id() ).scroll;
	return item;
}

idKitScrollArea::idKitScrollArea(
	idKit &ui, std::string_view label, kitLayout_t layout )
	: ui( ui ),
	  frame( ui.Row( { .width = layout.width,
		  .height = layout.height,
		  .align = kitAlign_t::START } ) ),
	  content( OpenScrolled( ui, label ) ) {
	layout.axis = kitAxis_t::Y;
	layout.scrollY = true;
	layout.width = layout.height = KitGrow();
	content->layout = layout;
}

idKitScrollArea::~idKitScrollArea() {
	const kitId_t id = content.Id();
	content.Close();
	KitScrollBar( ui, id );
}
