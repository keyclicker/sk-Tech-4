// SPDX-License-Identifier: GPL-3.0-or-later

#include <cstdlib>
#include <format>

#include "KitWidgetParts.h"

/*
==============================================================================

    Typing, for every widget that has text

==============================================================================
*/

/*
================
KitType

The user is typing into an item. Returns whether that has ended and what is
to be done with the text
================
*/
kitTyping_t KitType(
	idKit &ui, const idKitItem &item, const kitSignal_t &signal ) {
	const kitId_t  id = item.Id();
	idKitTextEdit *edit = ui.Editing( id );

	// the mouse puts the caret, and selects
	if ( signal.held ) {
		const float x = signal.mouse.x - ui.Pixels( item->layout.padding.left )
			+ std::round( edit->scroll );
		const size_t at =
			KitText_Hit( ui.Text(), edit->Text(), item->style, x );

		if ( signal.pressed && signal.clicks == 2 ) {
			edit->Select( KitUtf8_WordAt( edit->Text(), at ) );
		} else if ( signal.pressed && signal.clicks > 2 ) {
			edit->SelectAll();
		} else if ( signal.pressed ) {
			edit->MoveTo( at, signal.modifiers & KIT_SHIFT );
		} else if ( signal.dragged && signal.clicks == 1 ) {
			edit->MoveTo( at, true );
		}
	}

	if ( !signal.focused || ui.TakeKey( id, KIT_KEY_ENTER ) ) {
		return kitTyping_t::TAKE;
	}
	if ( edit->Text() != edit->Original()
		&& ui.TakeKey( id, KIT_KEY_ESCAPE ) ) {
		return kitTyping_t::GIVE_UP;
	}

	const kitEvent_t *event = ui.KeyboardEvent( id );
	if ( event ) {
		const idKitTextEdit::result_t result =
			edit->Handle( *event, ui.Platform() );
		if ( result != idKitTextEdit::result_t::IGNORED ) {
			ui.Used();
		}
		if ( result == idKitTextEdit::result_t::CHANGED ) {
			return kitTyping_t::CHANGED;
		}
	}
	return kitTyping_t::GOES_ON;
}

/*
================
KitTextField
================
*/
kitEdit_t KitTextField( idKit &ui, std::string_view label, std::string &value,
	const kitText_t &text, const kitOptions_t &options ) {
	idKitItem item = KitOpenWidget(
		ui, kitRole_t::TEXT_FIELD, label, kitLook_t::FIELD, options );
	item->cursor = kitCursor_t::TEXT;
	item->layout.padding = KitEdges( 6.0f, 0.0f );
	if ( item->layout.width.kind == kitSize_t::FIT ) {
		item->layout.width = KitGrow( 1.0f, 40.0f );
	}

	if ( text.begins && !ui.Last( item.Id() ) ) {
		ui.SetFocus( item.Id() );
	}
	const kitSignal_t signal =
		ui.Behave( item, KIT_FOCUSABLE | KIT_TAKES_TEXT );
	const kitId_t id = item.Id();
	kitEdit_t     result = KIT_EDIT_NONE;

	if ( signal.focused && !ui.Editing( id ) ) {
		idKitTextEdit &edit = ui.StartEditing( id, value );
		if ( !signal.pressed ) {
			edit.SelectAll();
		}
	}

	if ( const idKitTextEdit *edit = ui.Editing( id ) ) {
		const kitTyping_t typing = KitType( ui, item, signal );
		const bool        ends =
			typing == kitTyping_t::TAKE || typing == kitTyping_t::GIVE_UP;
		const std::string &typed =
			typing == kitTyping_t::GIVE_UP ? edit->Original() : edit->Text();

		if ( ( ends || text.live ) && value != typed ) {
			value = typed;
			result = KIT_EDIT_CHANGING;
			ui.Invalidate();
		}
		if ( ends && edit->Text() != edit->Original() ) {
			result = typing == kitTyping_t::TAKE ? KIT_EDIT_DONE
				: text.live                      ? KIT_EDIT_CHANGING
												 : KIT_EDIT_NONE;
			ui.Invalidate(); // a click beside it is still for what is there
		}

		if ( ends ) {
			ui.StopEditing();
			if ( signal.focused && text.leaves ) {
				ui.SetFocus( KIT_NO_ID );
			} else if ( signal.focused ) {
				ui.StartEditing( id, value ).SelectAll();
			}
		}
	}

	item->value = ui.Keep( value );
	if ( ui.Editing( id ) ) {
		ui.ShowEditing( item );
	} else {
		item->text = item->value;
	}
	if ( item->text.empty() ) {
		item->hint = ui.Keep( text.hint );
	}
	return result;
}

/*
==============================================================================

    Numbers

==============================================================================
*/

static std::string FormatNumber( double value, const kitNumber_t &number ) {
	std::string text = std::format( "{:.{}f}", value, number.decimals );

	// -0.000 is what is left of a sum that should be nothing
	if ( text.starts_with( '-' )
		&& text.find_first_not_of( "-0." ) == std::string::npos ) {
		text.erase( 0, 1 );
	}
	if ( number.isShort && text.contains( '.' ) ) {
		text.erase( text.find_last_not_of( '0' ) + 1 );
		if ( text.ends_with( '.' ) ) {
			text.pop_back();
		}
	}
	return text;
}

// with a comma as well, and with what stands behind it
static bool ParseNumber( std::string text, double &value ) {
	std::ranges::replace( text, ',', '.' );

	char        *end = nullptr;
	const double parsed = strtod( text.c_str(), &end );
	if ( end == text.c_str() || !std::isfinite( parsed ) ) {
		return false;
	}
	value = parsed;
	return true;
}

namespace {

// One description of a number field
class idNumberField {
public:
	idNumberField( idKit &ui, double &value, const kitNumber_t &number )
		: ui( ui ), value( value ), number( number ) {}

	kitEdit_t Describe( std::string_view label, const kitOptions_t &options );

private:
	idKit             &ui;
	double            &value;
	const kitNumber_t &number;
	kitEdit_t          result = KIT_EDIT_NONE;

	bool HasRange() const {
		return number.min > -1e30 && number.max < 1e30
			&& number.max > number.min;
	}
	void Change( double to, kitEdit_t how );
	void Step( double steps );
	void Drag( const idKitItem &item, const kitSignal_t &signal );
	void TakeKeys( const idKitItem &item );
	void Type( const idKitItem &item, const kitSignal_t &signal );
};

void idNumberField::Change( double to, kitEdit_t how ) {
	to = std::clamp( to, number.min, number.max );
	if ( to != value ) {
		value = to;
		result = how;
		ui.Invalidate();
	}
}

void idNumberField::Step( double steps ) {
	// on a step, whatever it was before
	const double to =
		std::round( ( value + steps * number.step ) / number.step )
		* number.step;
	Change( to, KIT_EDIT_DONE );
}

/*
================
idNumberField::Drag

With a range the field is a slider and the number follows the mouse, without
one each pixel is a step
================
*/
void idNumberField::Drag( const idKitItem &item, const kitSignal_t &signal ) {
	constexpr double FINE = 0.1;
	constexpr double ROUND = 10.0; // steps

	kitMemory_t &memory = ui.Memory( item.Id() );
	if ( signal.pressed ) {
		memory.start = value;
		memory.changed = false;
	}

	if ( signal.dragged && !signal.released ) {
		const kitNode_t *before = ui.Last( item.Id() );
		const double     width = before ? before->rect.w : 1.0;
		const double perPixel = HasRange() ? ( number.max - number.min ) / width
										   : number.step / ui.Scale();

		double way = signal.drag.x * perPixel;
		if ( signal.modifiers & KIT_SHIFT ) {
			way *= FINE;
		}
		double       to = memory.start + way;
		const double grid = signal.modifiers & KIT_CTRL ? number.step * ROUND
			: signal.modifiers & KIT_SHIFT              ? number.step * FINE
														: number.step;
		to = std::round( to / grid ) * grid;

		Change( to, KIT_EDIT_CHANGING );
		memory.changed |= result != KIT_EDIT_NONE;
	}
	if ( signal.released && std::exchange( memory.changed, false ) ) {
		result = KIT_EDIT_DONE;
	}
	if ( !signal.clicked || signal.dragged ) {
		return;
	}

	// a click on the arrows at the ends steps, one between them types
	const kitNode_t *before = ui.Last( item.Id() );
	const float      arrow = ui.Pixels( KIT_ICON_SIZE );
	if ( before && signal.mouse.x < arrow ) {
		Step( -1.0 );
	} else if ( before && signal.mouse.x >= before->rect.w - arrow ) {
		Step( 1.0 );
	} else {
		ui.StartEditing( item.Id(), FormatNumber( value, number ) ).SelectAll();
	}
}

void idNumberField::TakeKeys( const idKitItem &item ) {
	const kitId_t id = item.Id();

	for ( const auto &[key, way] :
		{ std::pair( KIT_KEY_LEFT, -1.0 ), std::pair( KIT_KEY_RIGHT, 1.0 ) } ) {
		if ( ui.TakeKey( id, key ) ) {
			Step( way );
		}
		if ( ui.TakeKey( id, key, KIT_CTRL ) ) {
			Step( way * 10.0 );
		}
	}

	if ( ui.TakeKey( id, KIT_KEY_ENTER ) ) {
		ui.StartEditing( id, FormatNumber( value, number ) ).SelectAll();
	} else if ( ui.TakeKey( id, KIT_KEY_BACKSPACE )
		|| ui.TakeKey( id, KIT_KEY_DELETE ) ) {
		ui.StartEditing( id, "" );
	}

	// the first character of a number begins it
	const kitEvent_t *event = ui.KeyboardEvent( id );
	if ( event
		&& ( event->type == kitEventType_t::PASTE
			|| ( event->type == kitEventType_t::TEXT
				&& event->text.find_first_of( "0123456789+-.," ) == 0 ) ) ) {
		ui.StartEditing( id, "" );
	}
	if ( event && event->type == kitEventType_t::KEY_DOWN && event->key == 'V'
		&& event->modifiers == KIT_CTRL ) {
		ui.Platform().RequestPaste();
		ui.Used();
	}
	if ( event && event->type == kitEventType_t::KEY_DOWN && event->key == 'C'
		&& event->modifiers == KIT_CTRL ) {
		ui.Platform().SetClipboard( FormatNumber( value, number ) );
		ui.Used();
	}
}

void idNumberField::Type( const idKitItem &item, const kitSignal_t &signal ) {
	const kitId_t id = item.Id();

	for ( const auto &[key, way] :
		{ std::pair( KIT_KEY_UP, 1.0 ), std::pair( KIT_KEY_DOWN, -1.0 ) } ) {
		if ( ui.TakeKey( id, key ) ) {
			ParseNumber( ui.Editing( id )->Text(), value );
			Step( way );
			ui.StartEditing( id, FormatNumber( value, number ) ).SelectAll();
			return;
		}
	}

	const kitTyping_t typing = KitType( ui, item, signal );
	if ( typing == kitTyping_t::TAKE ) {
		double typed = value;
		if ( ui.Editing( id )->Text() != ui.Editing( id )->Original()
			&& ParseNumber( ui.Editing( id )->Text(), typed ) ) {
			Change( typed, KIT_EDIT_DONE );
		}
	}
	if ( typing == kitTyping_t::TAKE || typing == kitTyping_t::GIVE_UP
		|| ui.TakeKey( id, KIT_KEY_ESCAPE ) ) {
		ui.StopEditing();
		ui.Invalidate();
	}
}

kitEdit_t idNumberField::Describe(
	std::string_view label, const kitOptions_t &options ) {
	const bool isNamed = ui.Parent().Has( KIT_NAMED );
	idKitItem  item = KitOpenWidget(
        ui, kitRole_t::NUMBER, label, kitLook_t::NUMBER, options );
	item->cursor = kitCursor_t::RESIZE_X;
	item->layout.padding = KitEdges( KIT_ICON_SIZE, 0.0f );
	if ( item->layout.width.kind == kitSize_t::FIT ) {
		item->layout.width = KitGrow( 1.0f, 40.0f );
	}

	const kitSignal_t signal =
		ui.Behave( item, KIT_FOCUSABLE | KIT_TAKES_TEXT );
	if ( !ui.Editing( item.Id() ) ) {
		Drag( item, signal );
		TakeKeys( item );
	}
	if ( ui.Editing( item.Id() ) ) {
		Type( item, signal );
	}

	const std::string shown = FormatNumber( value, number );
	item->value = ui.Keep( shown + std::string( number.unit ) );
	if ( HasRange() ) {
		item->fraction = static_cast<float>(
			( value - number.min ) / ( number.max - number.min ) );
	}

	if ( ui.Editing( item.Id() ) ) {
		item->cursor = kitCursor_t::TEXT;
		ui.ShowEditing( item );
	} else {
		// with its name, unless that is beside it already
		item->text = isNamed ? item->value : item->label;
		item->textAlign = isNamed ? kitAlign_t::END : kitAlign_t::START;
		item->Set( KIT_SHOWS_VALUE, !isNamed );
	}
	return result;
}

} // namespace

kitEdit_t KitNumber( idKit &ui, std::string_view label, double &value,
	const kitNumber_t &number, const kitOptions_t &options ) {
	return idNumberField( ui, value, number ).Describe( label, options );
}

/*
==============================================================================

    Colors

==============================================================================
*/

kitEdit_t KitSwatch( idKit &ui, std::string_view label, kitColor_t &color,
	const kitOptions_t &options ) {
	idKitItem item = KitOpenWidget(
		ui, kitRole_t::SWATCH, label, kitLook_t::SWATCH, options );
	if ( item->layout.width.kind == kitSize_t::FIT ) {
		item->layout.width = KitGrow( 1.0f, 40.0f );
	}
	if ( ui.Behave( item ).clicked ) {
		ui.OpenPopup( item.Id() );
	}

	kitEdit_t result = KIT_EDIT_NONE;
	if ( const auto popup = ui.Popup( item, kitRole_t::MENU, {}, label ) ) {
		const kitTheme_t &theme = ui.Theme();
		( *popup )->layout = { .width = KitFixed( 180.0f ),
			.padding = KitEdges( theme.padding ),
			.gap = theme.gap };

		for ( const auto &[name, part] :
			{ std::pair( "Red", &color.r ), std::pair( "Green", &color.g ),
				std::pair( "Blue", &color.b ) } ) {
			double          value = *part;
			const kitEdit_t edit = KitNumber( ui, name, value,
				{ .min = 0.0, .max = 255.0, .step = 1.0, .decimals = 0 } );
			if ( edit != KIT_EDIT_NONE ) {
				*part = static_cast<uint8_t>( std::lround( value ) );
				result = edit;
			}
		}

		std::string text =
			std::format( "#{:02x}{:02x}{:02x}", color.r, color.g, color.b );
		if ( KitTextField( ui, "Hex", text ) == KIT_EDIT_DONE ) {
			const char *digits = text.c_str() + text.starts_with( '#' );
			char       *end = nullptr;
			const auto  rgb = strtoul( digits, &end, 16 );
			if ( end - digits == 6 && *end == '\0' ) {
				const uint8_t alpha = color.a;
				color = kitColor_t::Hex( static_cast<uint32_t>( rgb ) )
							.WithAlpha( alpha );
				result = KIT_EDIT_DONE;
			}
		}
	}

	item->color = color;
	item->value = ui.Keep(
		std::format( "#{:02x}{:02x}{:02x}", color.r, color.g, color.b ) );
	return result;
}
