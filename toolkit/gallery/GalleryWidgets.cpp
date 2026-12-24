// SPDX-License-Identifier: GPL-3.0-or-later

#include <cstdio>

#include "../KitMenus.h"
#include "Gallery.h"

void idGallery::DescribeWidgets( idKit &ui ) {
	static constexpr std::string_view PAGES[] = { "Controls", "Text", "Dense" };
	KitTabs( ui, "Page", page, PAGES );

	switch ( page ) {
		case PAGE_CONTROLS: DescribeControls( ui ); break;
		case PAGE_TEXT: DescribeText( ui ); break;
		default: {
			const idKitScrollArea area( ui, "Dense",
				{ .width = KitGrow(),
					.height = KitGrow(),
					.padding = KitEdges( ui.Theme().padding ) } );
			DescribeDense( ui );
		}
	}
}

/*
==============================================================================

    Every control, as it is, chosen and disabled

==============================================================================
*/

void idGallery::DescribeControls( idKit &ui ) {
	static constexpr std::string_view AXES[] = { "X", "Y", "Z" };
	static constexpr std::string_view TOOLS[] = { "Select", "Move", "Rotate",
		"Scale" };
	static constexpr std::string_view QUALITIES[] = { "Draft", "Low", "Medium",
		"High", "Ultra" };

	const kitTheme_t &theme = ui.Theme();
	const kitLayout_t line = { .width = KitGrow(), .gap = theme.gap };

	const idKitScrollArea area( ui, "Controls",
		{ .width = KitGrow(),
			.height = KitGrow(),
			.padding = KitEdges( 6.0f ),
			.gap = theme.gap } );

	if ( const idKitSection section( ui, "Buttons" ); section ) {
		{
			const idKitItem row = ui.Row( line );
			if ( KitButton( ui, "Build",
					 { .tip = "Count another build",
						 .tone = kitTone_t::ACCENT } ) ) {
				clicks++;
				status = "Built " + std::to_string( clicks )
					+ ( clicks == 1 ? " time" : " times" );
			}
			if ( KitButton( ui, "Add", { .icon = kitIcon_t::PLUS } ) ) {
				count++;
			}
			if ( KitButton( ui, "Remove",
					 { .tone = kitTone_t::BAD, .disabled = count < 1.0 } ) ) {
				count--;
			}
			KitButton( ui, "Can't now", { .disabled = true } );
		}
		{
			const idKitItem row = ui.Row( line );
			KitToggle( ui, "Snap", snap, { .tip = "Move in steps of 8" } );
			KitToggle( ui, "Grid", grid );
			KitToggle( ui, "On for good", yes, { .disabled = true } );
		}
		KitChoice( ui, "Tool", tool, TOOLS );
	}

	if ( const idKitSection section( ui, "Choices" ); section ) {
		{
			const idKitItem row = KitProperty( ui, "Quality" );
			KitDropdown(
				ui, "Quality", quality, QUALITIES, { .width = KitGrow() } );
		}
		{
			const idKitItem row = KitProperty( ui, "Axis" );
			KitChoice( ui, "Axis", axis, AXES, { .width = KitGrow() } );
		}
		{
			const idKitItem row = KitProperty( ui, "Options" );
			const idKitItem options =
				ui.Column( { .width = KitGrow(), .gap = 1.0f } );
			KitCheckbox( ui, "Snap to the grid", snap );
			KitCheckbox( ui, "Show the grid", grid );
			KitCheckbox(
				ui, "Decided by the project", yes, { .disabled = true } );
		}
		{
			const idKitItem row = KitProperty( ui, "Not now" );
			int             none = 0;
			KitDropdown( ui, "Not now", none, QUALITIES,
				{ .width = KitGrow(), .disabled = true } );
		}
	}

	if ( const idKitSection section( ui, "Numbers" ); section ) {
		const kitOptions_t wide = { .width = KitGrow() };
		{
			const idKitItem row = KitProperty( ui, "Strength" );
			KitNumber( ui, "Strength", strength,
				{ .min = 0.0, .max = 1.0, .step = 0.005, .decimals = 2 },
				{ .tip = "Drag it, or type into it. The arrows step it.",
					.width = KitGrow() } );
		}
		{
			const idKitItem row = KitProperty( ui, "Angle" );
			KitNumber( ui, "Angle", angle,
				{ .step = 1.0, .decimals = 1, .unit = "°" }, wide );
		}
		{
			const idKitItem row = KitProperty( ui, "Count" );
			KitNumber( ui, "Count", count,
				{ .min = 0.0, .max = 64.0, .step = 0.2, .decimals = 0 }, wide );
		}
		{
			const idKitItem row = KitProperty( ui, "Offset" );
			KitNumber( ui, "Offset", offset,
				{ .step = 0.001, .decimals = 4, .unit = " m" }, wide );
		}
		const idKitItem row = KitProperty( ui, "Not now" );
		KitNumber( ui, "Not now", strength, { .min = 0.0, .max = 1.0 },
			{ .width = KitGrow(), .disabled = true } );
	}

	if ( const idKitSection section( ui, "Text and color" ); section ) {
		{
			const idKitItem row = KitProperty( ui, "Name" );
			KitTextField( ui, "Entity name", name, {}, { .width = KitGrow() } );
		}
		{
			const idKitItem row = KitProperty( ui, "Note" );
			KitTextField( ui, "Note", note, { .hint = "Нотатка чи note" },
				{ .width = KitGrow() } );
		}
		{
			const idKitItem row = KitProperty( ui, "Color" );
			KitSwatch( ui, "Glow", color, { .width = KitGrow() } );
		}
		const idKitItem row = KitProperty( ui, "Not now" );
		KitTextField( ui, "Read only", name, {},
			{ .width = KitGrow(), .disabled = true } );
	}
}

/*
==============================================================================

    Text

==============================================================================
*/

void idGallery::DescribeText( idKit &ui ) {
	const idKitScrollArea area( ui, "Text",
		{ .width = KitGrow(),
			.height = KitGrow(),
			.padding = KitEdges( 12.0f ),
			.gap = 8.0f } );

	KitHeading( ui, "Щастям б'ється жук їх глицю в фон й ґедзь пріє" );
	KitParagraph( ui,
		"The letters are fitted to the pixels vertically, so that a line of "
		"text has sharp edges at the base line and at the height of an x, "
		"whatever the scale of the screen is. Their width and their distance "
		"stay as the designer of the font has drawn them." );
	KitParagraph( ui,
		"Вертикально літери вирівняно за пікселями, тож рядок має чіткі краї "
		"за будь-якого масштабу екрана. Ширина та відстань між ними лишаються "
		"такими, як їх намалював автор шрифту." );
	KitSeparator( ui );
	KitLabel( ui, "AVATAR To Ty We. Кернінг: ГА Та У. Д'Артаньян" );
	KitLabel( ui, "0123456789 +−×÷ 12.50° 100 % © № € ₴ „“ «» — …" );
	KitSeparator( ui );
	KitLabel( ui, "Normal, for what is read most" );
	KitLabel( ui, "Muted, for what explains", { .tone = kitTone_t::MUTED } );
	KitLabel( ui, "Good, it has worked", { .tone = kitTone_t::GOOD } );
	KitLabel( ui, "Bad, it has not", { .tone = kitTone_t::BAD } );
	KitLabel( ui, "Disabled, it can't be used", { .disabled = true } );
	KitSeparator( ui );
	{
		const idKitItem code = ui.Column( { .gap = 2.0f } );
		for ( const char *text : { "if ( entity.IsLocked() ) {",
				  "    return false; // 0O 1lI", "}" } ) {
			const idKitItem line = ui.Open( kitRole_t::LABEL, text );
			line->text = line->label;
			line->style = ui.Style( kitFace_t::MONO );
		}
	}
}

/*
==============================================================================

    Many widgets

==============================================================================
*/

void idGallery::DescribeDense( idKit &ui ) {
	constexpr int ROWS = 60;
	constexpr int COLUMNS = 34;

	static constexpr std::string_view NAMES[] = { "Off", "Low", "High" };

	if ( cells.empty() ) {
		cells.resize( ROWS * COLUMNS );
		for ( size_t i = 0; i < cells.size(); i++ ) {
			cells[i] = { .number = static_cast<double>( i ) * 0.37,
				.on = i % 3 == 0,
				.chosen = static_cast<int>( i % 3 ) };
		}
	}

	const idKitItem table = ui.Column( { .width = KitGrow(), .gap = 1.0f } );
	for ( int y = 0; y < ROWS; y++ ) {
		const idKitItem row = ui.Row( { .width = KitGrow(), .gap = 2.0f } );
		for ( int x = 0; x < COLUMNS; x++ ) {
			cell_t &cell = cells[y * COLUMNS + x];

			char label[16];
			snprintf( label, sizeof( label ), "%c%d",
				x < 26 ? 'A' + x : 'a' + x - 26, y + 1 );
			const kitOptions_t options = { .width = KitGrow() };

			switch ( x % 5 ) {
				case 0: KitLabel( ui, label, options ); break;
				case 1:
					KitNumber( ui, label, cell.number,
						{ .min = 0.0, .max = 1000.0, .decimals = 1 }, options );
					break;
				case 2: KitCheckbox( ui, label, cell.on, options ); break;
				case 3:
					KitDropdown( ui, label, cell.chosen, NAMES, options );
					break;
				default: KitToggle( ui, label, cell.on, options ); break;
			}
		}
	}
}

/*
==============================================================================

    The theme, and whether it can be read

==============================================================================
*/

void idGallery::DescribeTheme( idKit &ui ) {
	kitTheme_t &theme = themes[isLight];

	const idKitScrollArea area( ui, "Colors",
		{ .width = KitGrow(),
			.height = KitGrow(),
			.padding = KitEdges( 6.0f ),
			.gap = theme.gap } );

	// text on what it is most often on
	struct pair_t {
		std::string_view name;
		kitColor_t       ink;
		kitColor_t       ground;
	};
	const pair_t pairs[] = {
		{ "Text", theme.text, theme.panel },
		{ "Muted", theme.muted, theme.panel },
		{ "On accent", theme.accentInk, theme.accent },
		{ "On chosen", theme.chosenInk, theme.chosen },
		{ "Bad", theme.bad, theme.panel },
	};

	if ( const idKitSection section( ui, "Contrast" ); section ) {
		for ( const pair_t &pair : pairs ) {
			const idKitItem row = KitProperty( ui, pair.name );
			const float contrast = KitTheme_Contrast( pair.ink, pair.ground );
			const bool  good = contrast >= 4.5f;

			char text[48];
			snprintf( text, sizeof( text ), good ? "%.1f" : "%.1f, needs 4.5",
				static_cast<double>( contrast ) );
			KitLabel( ui, text,
				{ .key = pair.name,
					.tip = "Of 21, as WCAG counts it",
					.width = KitGrow(),
					.tone = good ? kitTone_t::GOOD : kitTone_t::BAD } );
		}
	}

	if ( const idKitSection section( ui, "Colors" ); section ) {
		for ( const kitThemeColor_t &entry : KitTheme_Colors() ) {
			const idKitItem row = KitProperty( ui, entry.name );
			KitSwatch(
				ui, entry.name, theme.*entry.color, { .width = KitGrow() } );
		}
		if ( KitButton( ui, "Reset colors" ) ) {
			theme = isLight ? KitTheme_Light() : KitTheme_Dark();
		}
	}
}
