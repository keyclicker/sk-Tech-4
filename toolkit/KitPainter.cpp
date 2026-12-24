// SPDX-License-Identifier: GPL-3.0-or-later

#include "KitPainter.h"

/*
================
idKitPainter::Paint
================
*/
void idKitPainter::Paint(
	const idKitTree &newTree, const kitTheme_t &newTheme, float newScale ) {
	tree = &newTree;
	theme = &newTheme;
	scale = newScale;

	int numLayers = 0;
	for ( int i = 0; i < tree->Num(); i++ ) {
		numLayers = std::max( numLayers, ( *tree )[i].layer + 1 );
	}

	// If the atlas was full, letters that are drawn already are gone. The
	// second time there is only what this picture needs
	for ( int attempt = 0; attempt < 2; attempt++ ) {
		const int generation = fonts.Atlas().Generation();

		list.Clear();
		for ( int layer = 0; layer < numLayers; layer++ ) {
			for ( int i = 0; i < tree->Num(); i++ ) {
				if ( ( *tree )[i].layer == layer ) {
					PaintNode( ( *tree )[i] );
				}
			}
		}
		if ( generation == fonts.Atlas().Generation() ) {
			break;
		}
	}
	fonts.EndPicture();
}

// what can be seen of the node itself. Popups are in the window only
kitRect_t idKitPainter::Clip( const kitNode_t &node ) const {
	if ( node.parent == KIT_NO_NODE || node.Has( KIT_FLOAT ) ) {
		return ( *tree )[0].rect;
	}
	return ( *tree )[node.parent].clip;
}

void idKitPainter::PaintNode( const kitNode_t &node ) {
	const kitRect_t clip = Clip( node );
	if ( clip.Intersect( node.rect ).IsEmpty() ) {
		return;
	}
	list.SetClip( clip );

	switch ( node.look ) {
		case kitLook_t::NONE: break;

		case kitLook_t::WINDOW:
		case kitLook_t::PANEL:
		case kitLook_t::HEADER:
		case kitLook_t::STRIP:
		case kitLook_t::POPUP:
		case kitLook_t::TOOLTIP:
		case kitLook_t::SEPARATOR: PaintSurface( node ); break;

		case kitLook_t::NUMBER: PaintNumber( node ); break;
		case kitLook_t::CHECKBOX: PaintCheckbox( node ); break;
		case kitLook_t::SCROLL_BAR: PaintScrollBar( node ); break;

		case kitLook_t::IMAGE:
			if ( node.image != KIT_NO_IMAGE ) {
				list.Image( node.rect, node.image, 0.0f );
			}
			break;

		default: PaintWidget( node ); break;
	}

	PaintContent( node );
	if ( node.Has( KIT_FOCUS_SHOWN ) ) {
		PaintFocus( node );
	}
}

/*
==============================================================================

    What is below a text

==============================================================================
*/

void idKitPainter::PaintSurface( const kitNode_t &node ) {
	const float radius = Pixels( theme->radius );
	const float line = Pixels( 1.0f );

	switch ( node.look ) {
		case kitLook_t::WINDOW:
			list.Box( node.rect, { .fill = theme->ground } );
			break;
		case kitLook_t::PANEL:
			list.Box( node.rect, { .fill = theme->panel } );
			break;

		case kitLook_t::STRIP:
			list.Box( node.rect, { .fill = theme->header } );
			break;

		// a corner that is cut off, as on a sheet of steel
		case kitLook_t::HEADER:
			list.Box( node.rect,
				{ .fill = theme->header,
					.corner = Pixels( theme->cut ),
					.corners = 0,
					.cuts = KIT_TOP_RIGHT } );
			break;

		case kitLook_t::POPUP:
		case kitLook_t::TOOLTIP: {
			const float softness = Pixels( 10.0f );
			kitRect_t   below = node.rect;
			below.y += Pixels( 3.0f );

			list.Shadow( below, theme->shadow, softness, radius );
			list.Box( node.rect,
				{ .fill = theme->popup,
					.line = theme->line,
					.lineWidth = line,
					.corner = radius } );
			break;
		}

		// a line in the middle of its distance
		case kitLook_t::SEPARATOR: {
			kitRect_t rect = node.rect;
			if ( rect.w > rect.h ) {
				rect.y += std::floor( ( rect.h - line ) * 0.5f );
				rect.h = line;
			} else {
				rect.x += std::floor( ( rect.w - line ) * 0.5f );
				rect.w = line;
			}
			list.Box( rect, { .fill = theme->rule } );
			break;
		}

		default: break;
	}
}

kitColor_t idKitPainter::ButtonColor( const kitNode_t &node ) const {
	const bool on = node.Has( KIT_CHECKED ) || node.tone == kitTone_t::ACCENT;

	if ( node.Has( KIT_DISABLED ) ) {
		return ( on ? theme->accent : theme->button ).WithAlpha( 90 );
	}
	if ( node.Has( KIT_HELD ) ) {
		return on ? theme->accent : theme->buttonHeld;
	}
	if ( node.Has( KIT_HOVERED ) ) {
		return on ? theme->accentHover : theme->buttonHover;
	}
	return on ? theme->accent : theme->button;
}

void idKitPainter::PaintWidget( const kitNode_t &node ) {
	const float radius = Pixels( theme->radius );
	const float line = Pixels( 1.0f );
	const bool  hovered = node.Has( KIT_HOVERED );

	kitBox_t box = { .corner = radius, .corners = node.corners };

	switch ( node.look ) {
		case kitLook_t::BUTTON:
		case kitLook_t::DROPDOWN: box.fill = ButtonColor( node ); break;

		case kitLook_t::FLAT_BUTTON:
			if ( hovered
				|| node.Has( KIT_CHECKED | KIT_HELD | KIT_EXPANDED ) ) {
				box.fill = ButtonColor( node );
			}
			break;

		case kitLook_t::FIELD:
			box.fill = hovered ? theme->fieldHover : theme->field;
			box.line = node.Has( KIT_FOCUSED ) ? theme->focus : theme->line;
			box.lineWidth = line;
			break;

		case kitLook_t::SWATCH:
			box.fill = node.color;
			box.line = hovered ? theme->text : theme->line;
			box.lineWidth = line;
			break;

		// where the keyboard is, which the mouse takes along
		case kitLook_t::MENU_TITLE:
			box.fill = node.Has( KIT_EXPANDED ) ? theme->popup
				: hovered                       ? theme->buttonHover
												: kitColor_t{};
			break;
		case kitLook_t::MENU_ITEM:
			if ( node.Has( KIT_FOCUSED | KIT_EXPANDED ) ) {
				box.fill = theme->accent;
			}
			break;

		case kitLook_t::TAB:
			box.corner = Pixels( theme->cut );
			box.corners = 0;
			box.cuts = KIT_TOP_RIGHT;
			box.fill = node.Has( KIT_SELECTED ) ? theme->panel
				: hovered                       ? theme->buttonHover
												: kitColor_t{};
			break;

		case kitLook_t::SECTION:
			box.fill = hovered ? theme->buttonHover : theme->header;
			break;

		case kitLook_t::ROW:
			box.corner = 0.0f;
			box.fill = node.Has( KIT_SELECTED ) ? theme->chosen
				: hovered                       ? theme->rule
												: kitColor_t{};
			break;

		case kitLook_t::PREVIEW:
			box.fill = theme->accent.WithAlpha( 140 );
			break;
		case kitLook_t::SPLITTER:
			if ( hovered || node.Has( KIT_HELD ) ) {
				box.fill = theme->accent;
			}
			break;

		default: break;
	}
	list.Box( node.rect, box );

	// more behind it: a list below, a menu beside
	if ( node.look == kitLook_t::DROPDOWN
		|| ( node.look == kitLook_t::MENU_ITEM
			&& node.Has( KIT_EXPANDABLE ) ) ) {
		const float    size = Pixels( KIT_ICON_SIZE );
		const kitVec_t start = { node.rect.Right() - size - Pixels( 4.0f ),
			node.rect.y + std::floor( ( node.rect.h - size ) * 0.5f ) };
		const bool     isMenu = node.look == kitLook_t::MENU_ITEM;

		fonts.DrawIcon( list,
			isMenu ? kitIcon_t::CHEVRON_RIGHT : kitIcon_t::CHEVRON_DOWN, start,
			static_cast<int>( size ), Ink( node ) );
	}
}

/*
================
idKitPainter::PaintNumber

A field that is filled as far as its number is on the way from the smallest to
the largest
================
*/
void idKitPainter::PaintNumber( const kitNode_t &node ) {
	const bool typed = tree->caret.node != KIT_NO_NODE
		&& &( *tree )[tree->caret.node] == &node;
	const bool  hovered = node.Has( KIT_HOVERED | KIT_HELD );
	const float line = Pixels( 1.0f );

	kitBox_t box = { .fill = hovered ? theme->fieldHover : theme->field,
		.line = typed ? theme->focus : theme->line,
		.lineWidth = line,
		.corner = Pixels( theme->radius ) };
	if ( node.Has( KIT_DISABLED ) ) {
		box.fill.a = 90;
		box.line.a = 90;
	}
	list.Box( node.rect, box );

	const bool disabled = node.Has( KIT_DISABLED );
	if ( node.fraction > 0.0f && !typed && !disabled ) {
		kitRect_t filled = node.rect.Inset( line );
		filled.w = std::round( filled.w * std::min( node.fraction, 1.0f ) );
		list.Box(
			filled, { .fill = theme->chosen, .corner = box.corner - line } );
	}

	// it can be dragged, and stepped with the arrows
	if ( hovered && !typed && !disabled ) {
		const int   size = static_cast<int>( Pixels( 10.0f ) );
		const float y = node.rect.y
			+ std::floor( ( node.rect.h - static_cast<float>( size ) ) * 0.5f );
		fonts.DrawIcon( list, kitIcon_t::CHEVRON_LEFT, { node.rect.x, y }, size,
			theme->muted );
		fonts.DrawIcon( list, kitIcon_t::CHEVRON_RIGHT,
			{ node.rect.Right() - static_cast<float>( size ), y }, size,
			theme->muted );
	}
}

void idKitPainter::PaintCheckbox( const kitNode_t &node ) {
	const float     size = Pixels( KIT_ICON_SIZE );
	const kitRect_t square = { node.rect.x,
		node.rect.y + std::floor( ( node.rect.h - size ) * 0.5f ), size, size };
	const bool      on = node.Has( KIT_CHECKED );
	const bool      hovered = node.Has( KIT_HOVERED );

	kitBox_t box = { .fill = hovered ? theme->fieldHover : theme->field,
		.line = hovered ? theme->muted : theme->line,
		.lineWidth = Pixels( 1.0f ),
		.corner = Pixels( theme->radius ) };
	if ( on ) {
		box.fill = hovered ? theme->accentHover : theme->accent;
		box.line = {};
	}
	if ( node.Has( KIT_DISABLED ) ) {
		box.fill = on ? theme->disabled : theme->field.WithAlpha( 90 );
		box.line.a = box.line.a / 2;
	}
	list.Box( square, box );

	if ( on ) {
		fonts.DrawIcon( list, kitIcon_t::CHECK, { square.x, square.y },
			static_cast<int>( size ), theme->accentInk );
	}
}

void idKitPainter::PaintScrollBar( const kitNode_t &node ) {
	if ( node.bar.part >= 1.0f ) {
		return;
	}
	const kitThumb_t thumb = KitThumb( node.rect.h, node.bar, scale );
	const float      margin = Pixels( 2.0f );
	const kitRect_t  rect = { node.rect.x + margin,
		 node.rect.y + thumb.begin + margin, node.rect.w - 2.0f * margin,
		 thumb.length - 2.0f * margin };

	list.Box( rect,
		{ .fill =
				node.Has( KIT_HOVERED | KIT_HELD ) ? theme->muted : theme->line,
			.corner = std::floor( rect.w * 0.5f ) } );
}

/*
================
idKitPainter::PaintFocus

A ring around what the keyboard is at, with a gap, so that it can be seen
whatever color there is inside
================
*/
void idKitPainter::PaintFocus( const kitNode_t &node ) {
	const float width = Pixels( 1.5f );

	switch ( node.look ) {
		// a menu shows it by its color
		case kitLook_t::MENU_ITEM: return;

		// no room around it
		case kitLook_t::ROW:
		case kitLook_t::NONE:
		case kitLook_t::SPLITTER:
			list.Box( node.rect, { .line = theme->focus, .lineWidth = width } );
			return;

		default: {
			const float gap = Pixels( 1.0f );
			list.Box( node.rect.Inset( -gap - width ),
				{ .line = theme->focus,
					.lineWidth = width,
					.corner = Pixels( theme->radius ) + gap + width } );
		}
	}
}

/*
==============================================================================

    Text and icon

==============================================================================
*/

kitColor_t idKitPainter::Ink( const kitNode_t &node ) const {
	if ( node.Has( KIT_DISABLED ) ) {
		return theme->disabled;
	}

	const bool isButton =
		node.look == kitLook_t::BUTTON || node.look == kitLook_t::FLAT_BUTTON;
	if ( isButton
		&& ( node.Has( KIT_CHECKED ) || node.tone == kitTone_t::ACCENT ) ) {
		return theme->accentInk;
	}
	if ( node.look == kitLook_t::MENU_ITEM
		&& node.Has( KIT_FOCUSED | KIT_EXPANDED ) ) {
		return theme->accentInk;
	}
	if ( node.look == kitLook_t::ROW && node.Has( KIT_SELECTED ) ) {
		return theme->chosenInk;
	}
	if ( node.look == kitLook_t::TAB && !node.Has( KIT_SELECTED ) ) {
		return node.Has( KIT_HOVERED ) ? theme->text : theme->muted;
	}

	switch ( node.tone ) {
		case kitTone_t::MUTED: return theme->muted;
		case kitTone_t::GOOD: return theme->good;
		case kitTone_t::BAD: return theme->bad;
		default: return theme->text;
	}
}

// in the middle of the room by its capitals, which is what the eye sees
void idKitPainter::PaintText( const kitNode_t &node, std::string_view text,
	kitRect_t room, kitAlign_t align, kitColor_t color ) {
	const float width = std::ceil( fonts.Width( text, node.style ) );
	const float left = room.w - width;

	std::string short_;
	if ( left < 0.0f && node.Has( KIT_ELIDE ) ) {
		short_ = KitText_Elide( fonts, text, node.style, room.w );
		text = short_;
	}

	kitVec_t start = { room.x, room.y };
	if ( left > 0.0f && align == kitAlign_t::CENTER ) {
		start.x += std::floor( left * 0.5f );
	} else if ( left > 0.0f && align == kitAlign_t::END ) {
		start.x += left;
	}
	start.y += std::ceil( ( room.h + fonts.CapHeight( node.style ) ) * 0.5f );
	fonts.Draw( list, text, node.style, start, color );
}

void idKitPainter::PaintContent( const kitNode_t &node ) {
	kitRect_t inner = KitInnerRect( node, scale );

	const bool typed = tree->caret.node != KIT_NO_NODE
		&& &( *tree )[tree->caret.node] == &node;
	if ( typed ) {
		PaintTyped( node, inner );
		return;
	}
	if ( node.text.empty() && !node.hint.empty() ) {
		PaintText( node, node.hint, inner, node.textAlign, theme->muted );
		return;
	}
	if ( node.text.empty() && node.icon == kitIcon_t::NONE ) {
		return;
	}
	const kitColor_t ink = Ink( node );

	if ( node.icon != kitIcon_t::NONE ) {
		const float size = Pixels( KIT_ICON_SIZE );
		kitVec_t    start = { inner.x,
			   inner.y + std::floor( ( inner.h - size ) * 0.5f ) };
		if ( node.text.empty() && node.textAlign == kitAlign_t::CENTER ) {
			start.x += std::floor( ( inner.w - size ) * 0.5f );
		}
		fonts.DrawIcon( list, node.icon, start, static_cast<int>( size ), ink );

		const float used = size + Pixels( KIT_ICON_GAP );
		inner.x += used;
		inner.w -= used;
	}
	if ( node.text.empty() ) {
		return;
	}

	if ( node.Has( KIT_WRAP ) ) {
		PaintLines( node, inner );
		return;
	}
	if ( node.Has( KIT_SHOWS_VALUE ) && !node.value.empty() ) {
		const bool isNumber = node.look == kitLook_t::NUMBER;
		const bool quiet = isNumber || ink == theme->text;

		// the number matters more than its name, the menu item more than its
		// shortcut
		const kitColor_t calm = quiet ? theme->muted : ink;
		PaintText(
			node, node.value, inner, kitAlign_t::END, isNumber ? ink : calm );
		inner.w -= std::ceil( fonts.Width( node.value, node.style ) )
			+ Pixels( KIT_ICON_GAP );
		// a number without its name says more than three dots
		if ( isNumber && inner.w < Pixels( 20.0f ) ) {
			return;
		}
		const bool onFill = isNumber && node.fraction > 0.0f;
		PaintText( node, node.text, inner, node.textAlign,
			isNumber && !onFill ? calm : ink );
		return;
	}
	PaintText( node, node.text, inner, node.textAlign, ink );
}

void idKitPainter::PaintLines( const kitNode_t &node, const kitRect_t &inner ) {
	const float height = fonts.LineHeight( node.style );
	kitRect_t   line = { inner.x, inner.y, inner.w, height };

	for ( const std::string_view text :
		KitText_Wrap( fonts, node.text, node.style, inner.w ) ) {
		PaintText( node, text, line, node.textAlign, Ink( node ) );
		line.y += height;
	}
}

/*
================
idKitPainter::PaintTyped

The text with its selection and caret, scrolled to where the caret is
================
*/
void idKitPainter::PaintTyped( const kitNode_t &node, const kitRect_t &inner ) {
	const kitCaret_t &caret = tree->caret;
	const float       start = inner.x - caret.scroll;
	const kitRect_t   clip = Clip( node );

	// the caret may stand at the very end
	kitRect_t shown = inner;
	shown.w += Pixels( 2.0f );
	list.SetClip( clip.Intersect( shown ) );

	const auto stretch = [&]( float begin, float end ) {
		return kitRect_t{ std::round( start + begin ), caret.rect.y,
			std::round( end ) - std::round( begin ), caret.rect.h };
	};

	const bool selected = caret.selectionEnd > caret.selectionBegin;
	if ( selected ) {
		list.Box( stretch( caret.selectionBegin, caret.selectionEnd ),
			{ .fill = theme->chosen } );
	}

	kitRect_t line = inner;
	line.x = start;
	line.w = 1e6f;
	PaintText( node, node.text.empty() ? node.hint : node.text, line,
		kitAlign_t::START, node.text.empty() ? theme->muted : theme->text );

	if ( caret.composedEnd > caret.composedBegin ) {
		kitRect_t under = stretch( caret.composedBegin, caret.composedEnd );
		under.y = under.Bottom() - Pixels( 1.0f );
		under.h = Pixels( 1.0f );
		list.Box( under, { .fill = theme->text } );
	}

	list.Box( caret.rect, { .fill = theme->focus } );
	list.SetClip( clip );
}
