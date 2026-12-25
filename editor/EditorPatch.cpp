// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include <ranges>

#include "EditorPatch.h"

void idEditorPatch::Follow(
	const idEditorLevel &level, const idEditorSelection &selection ) {
	if ( levelRevision == level.Revision()
		&& selectionRevision == selection.Revision() ) {
		return;
	}
	levelRevision = level.Revision();
	selectionRevision = selection.Revision();

	surfaces = EditorSurfaces( level, selection );
	hasPatches = false;

	const idEditMap &map = level.Map();
	for ( const auto &surface : surfaces.brushes | std::views::reverse ) {
		if ( !surface.isPatch ) {
			continue;
		}
		if ( const auto patch = map.Patch(
				 *map.Resolve( surface.entity ), surface.primitive ) ) {
			hasPatches = true;
			columns = patch->width;
			rows = patch->height;
			return;
		}
	}
}

void idEditorPatch::Do(
	const std::string &step, std::string_view operation, const idJson &parms ) {
	change(
		step, surfaces.Calls( operation, parms, editorSurfaces_t::PATCHES ) );
}

void idEditorPatch::Describe( idKit &ui ) {
	if ( !hasPatches ) {
		return;
	}
	const idKitSection section( ui, "Patch" );
	if ( !section ) {
		return;
	}

	{
		const idKitItem row = KitProperty( ui, "Points" );
		const auto      number = [&]( std::string_view label, const char *parm,
                                double &value, std::string_view tip ) {
            if ( KitNumber( ui, label, value,
						  { .min = 3.0, .step = 2.0, .decimals = 0 },
						  { .tip = tip, .width = KitGrow() } )
                == KIT_EDIT_DONE ) {
                Do( "Resize a patch", "patch.resize",
						 idJson::Object( { { parm, value } } ) );
            }
		};
		number( "Columns", "columns", columns,
			"An odd number. More of them keep the shape, fewer may not" );
		number( "Rows", "rows", rows,
			"An odd number. More of them keep the shape, fewer may not" );
	}

	const idKitItem line =
		ui.Row( { .width = KitGrow(), .gap = ui.Theme().gap } );
	const auto button = [&]( std::string_view label, std::string_view tip ) {
		return KitButton( ui, label, { .tip = tip, .width = KitGrow() } );
	};
	if ( button( "Flip", "It is seen from its other side" ) ) {
		Do( "Flip a patch", "patch.flip" );
	}
	if ( button( "Cap", "Close both ends of a tube, a bevel or an end cap" ) ) {
		Do( "Cap a patch", "patch.cap" );
	}
	if ( button( "Cap corners",
			 "Fill what is between the curve and the corners of its box" ) ) {
		Do( "Cap the corners of a patch", "patch.cap",
			idJson::Object( { { "corners", true } } ) );
	}
}
