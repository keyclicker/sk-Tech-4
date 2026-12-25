// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include "../edit/MapParms.h"
#include "EditorTexture.h"

/*
==============================================================================

    Reading

==============================================================================
*/

std::optional<idEditorTexture::face_t> idEditorTexture::ReadFace(
	const idEditMap &map, const editorItem_t &item ) {
	const int index = map.IndexOf( item.id );
	if ( !item.IsFace() || map.IsPatch( index, item.primitive ) ) {
		return std::nullopt;
	}
	const auto brush = map.Brush( index, item.primitive );
	if ( !brush || item.side >= static_cast<int>( brush->sides.size() ) ) {
		return std::nullopt;
	}

	face_t     face = { .entity = map.Address( index ),
			.brush = item.primitive,
			.side = item.side,
			.look = brush->sides[item.side] };
	const auto size = FindTextureSize( session, face.look.material );
	if ( size && !EditTexture_IsFlat( face.look ) ) {
		face.layout =
			idEditTexture( face.look, EditBrush_Windings( *brush )[item.side],
				map.Origin( index ), *size )
				.Layout();
	}
	return face;
}

void idEditorTexture::Follow(
	const idEditorLevel &level, const idEditorSelection &selection ) {
	if ( levelRevision == level.Revision()
		&& selectionRevision == selection.Revision() ) {
		return;
	}
	levelRevision = level.Revision();
	selectionRevision = selection.Revision();

	surfaces = EditorSurfaces( level, selection );
	others = {};
	shown.reset();

	if ( !selection.HasFaces() ) {
		return;
	}
	shown = ReadFace( level.Map(), selection.Active() );

	idEditorSelection rest = selection;
	rest.Toggle( selection.Active() );
	others = EditorSurfaces( level, rest );
}

/*
==============================================================================

    Changing

==============================================================================
*/

void idEditorTexture::Do(
	const char *step, std::string_view operation, const idJson &parms ) {
	change( std::string( step ) + " of " + surfaces.Name(),
		surfaces.Calls( operation, parms ) );
}

void idEditorTexture::Copy() {
	if ( shown ) {
		copied = shown->look;
	}
}

// Points of a patch have no matrix, it gets the material
void idEditorTexture::Paste() {
	idJson look = idJson::Object( { { "material", copied->material } } );
	std::vector<editCall_t> calls =
		surfaces.Calls( "brush.set", look, editorSurfaces_t::PATCHES );

	look.Set( "texture",
		idJson::Array( { copied->texture[0], copied->texture[1] } ) );
	calls.append_range(
		surfaces.Calls( "brush.set", look, editorSurfaces_t::SIDES ) );
	change( "Paste the look on " + surfaces.Name(), std::move( calls ) );
}

void idEditorTexture::AlignTo( const editorSurfaces_t &wanted ) {
	change( "Go on with the texture on " + wanted.Name(),
		wanted.Calls( "texture.align",
			idJson::Object(
				{ { "from", shown->brush }, { "fromSide", shown->side },
					{ "fromEntity", shown->entity } } ) ) );
}

void idEditorTexture::Align() {
	AlignTo( others );
}

/*
==============================================================================

    Describing

==============================================================================
*/

/*
================
idEditorTexture::DescribeLayout

What `texture.set` takes, by its names
================
*/
void idEditorTexture::DescribeLayout( idKit &ui ) {
	const auto number = [&]( std::string_view label, const char *parm,
							double value, const kitNumber_t &range,
							std::string_view tip ) {
		if ( KitNumber(
				 ui, label, value, range, { .tip = tip, .width = KitGrow() } )
			== KIT_EDIT_DONE ) {
			Do( "Texture", "texture.set",
				idJson::Object( { { parm, value } } ) );
		}
	};
	const kitNumber_t scale = { .step = 0.05, .decimals = 4, .isShort = true };
	const kitNumber_t units = { .step = 1.0, .decimals = 3, .isShort = true };

	{
		const idKitItem row = KitProperty( ui, "Scale" );
		number( "Width", "horizontal", shown->layout.scale[0], scale,
			"1 as on a new brush, two texels in a unit" );
		number( "Height", "vertical", shown->layout.scale[1], scale,
			"1 as on a new brush, two texels in a unit" );
	}
	{
		const idKitItem row = KitProperty( ui, "Turned" );
		number( "Degrees", "degrees", shown->layout.degrees,
			{ .step = 1.0, .decimals = 3, .isShort = true },
			"Counterclockwise" );
	}
	{
		const idKitItem row = KitProperty( ui, "Moved" );
		number( "Right", "right", shown->layout.shift[0], units,
			"Units along the image. The arrow keys move it by the grid" );
		number( "Up", "up", shown->layout.shift[1], units,
			"Units along the image. The arrow keys move it by the grid" );
	}
}

void idEditorTexture::DescribeFit( idKit &ui ) {
	const kitNumber_t count = {
		.min = 0.01, .step = 0.5, .decimals = 3, .isShort = true
	};

	const idKitItem row = KitProperty( ui, "Fit" );
	KitNumber( ui, "Across", times[0], count,
		{ .tip = "Images side by side", .width = KitGrow() } );
	KitNumber( ui, "Upwards", times[1], count,
		{ .tip = "Images one above the other", .width = KitGrow() } );
	if ( KitButton( ui, "Fit",
			 { .tip = "Stretch it so that so many images cover the "
					  "surface" } ) ) {
		Do( "Fit the texture", "texture.fit",
			idJson::Object(
				{ { "horizontal", times[0] }, { "vertical", times[1] } } ) );
	}
}

void idEditorTexture::DescribeButtons( idKit &ui ) {
	const kitLayout_t line = { .width = KitGrow(), .gap = ui.Theme().gap };
	const auto        change = [&]( std::string_view label, const char *step,
                            const char *operation, const idJson &parms,
                            std::string_view tip ) {
        if ( KitButton( ui, label, { .tip = tip, .width = KitGrow() } ) ) {
            Do( step, operation, parms );
        }
	};

	{
		const idKitItem row = ui.Row( line );
		change( "Turn", "Turn the texture", "texture.rotate",
			idJson::Object( { { "degrees", 90 } } ),
			"By 90 degrees, counterclockwise" );
		change( "Mirror", "Mirror the texture", "texture.scale",
			idJson::Object( { { "horizontal", -1 } } ), "Left to right" );
		change( "Upend", "Upend the texture", "texture.scale",
			idJson::Object( { { "vertical", -1 } } ), "Top to bottom" );
		change( "Reset", "Reset the texture", "texture.reset", idJson::Object(),
			"As on a new brush or patch" );
	}
	if ( !shown ) {
		return;
	}

	const idKitItem row = ui.Row( line );
	if ( KitButton( ui, "Copy",
			 { .tip = "The material and how it lies there. Ctrl+C",
				 .width = KitGrow() } ) ) {
		Copy();
	}
	if ( KitButton( ui, "Paste",
			 { .tip = "Onto all that is selected. Ctrl+V",
				 .width = KitGrow(),
				 .disabled = !CanPaste() } ) ) {
		Paste();
	}
	if ( KitButton( ui, "Align",
			 { .tip = "Go on with the texture of the last face on the others, "
					  "over the edges between them. Ctrl+click does it for "
					  "one more face",
				 .width = KitGrow(),
				 .disabled = !CanAlign() } ) ) {
		Align();
	}
}

void idEditorTexture::Describe( idKit &ui ) {
	const idKitSection section( ui, "Texture" );
	if ( !section ) {
		return;
	}
	if ( shown ) {
		DescribeLayout( ui );
	}
	DescribeFit( ui );
	DescribeButtons( ui );
}
