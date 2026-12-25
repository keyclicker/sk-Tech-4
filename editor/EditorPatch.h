// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "../toolkit/KitWidgets.h"
#include "EditorSurfaces.h"

/*
==============================================================================

    What the inspector has for patches

    Columns and rows of the last one, and the changes that all of them take.

==============================================================================
*/

class idEditorPatch {
public:
	explicit idEditorPatch( editorDo_t change )
		: change( std::move( change ) ) {}

	// Look at the selection again if something is new
	void Follow(
		const idEditorLevel &level, const idEditorSelection &selection );
	void Describe( idKit &ui );

private:
	editorDo_t       change;
	editorSurfaces_t surfaces;
	bool             hasPatches = false;
	double           columns = 0.0;
	double           rows = 0.0;

	int levelRevision = -1;
	int selectionRevision = -1;

	void Do( const std::string &step, std::string_view operation,
		const idJson &parms = idJson::Object() );
};
