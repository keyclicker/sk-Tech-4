// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "../edit/EditTexture.h"
#include "../toolkit/KitWidgets.h"
#include "EditorSurfaces.h"

/*
==============================================================================

    The texture of what is selected

    A part of the inspector. Numbers are those of the face that was selected
    last, and one that is changed is set for all of them. Everything else
    changes each surface from how it is.

==============================================================================
*/

class idEditorTexture {
public:
	idEditorTexture( idEditSession &session, editorDo_t change )
		: session( session ), change( std::move( change ) ) {}

	// Look at the selection again if something is new
	void Follow(
		const idEditorLevel &level, const idEditorSelection &selection );
	void Describe( idKit &ui );

	bool IsEmpty() const { return surfaces.IsEmpty(); }

	// The material of a face and how it lies there, to give to others
	bool CanCopy() const { return shown.has_value(); }
	void Copy();
	bool CanPaste() const { return copied && !surfaces.IsEmpty(); }
	void Paste();

	// Go on with it over the edges to others: from the face that was selected
	// last to all the rest, or to one more
	bool CanAlign() const { return !others.IsEmpty() && shown; }
	void Align();
	void AlignTo( const editorSurfaces_t &wanted );

private:
	// the last face
	struct face_t {
		std::string         entity; // its address
		int                 brush;
		int                 side;
		editSide_t          look;
		editTextureLayout_t layout;
	};

	idEditSession            &session;
	editorDo_t                change;
	editorSurfaces_t          surfaces;
	editorSurfaces_t          others; // without the last face
	std::optional<face_t>     shown;
	std::optional<editSide_t> copied;
	double                    times[2] = { 1.0, 1.0 }; // for Fit

	int levelRevision = -1;
	int selectionRevision = -1;

	std::optional<face_t> ReadFace(
		const idEditMap &map, const editorItem_t &item );
	void Do(
		const char *step, std::string_view operation, const idJson &parms );
	void DescribeLayout( idKit &ui );
	void DescribeFit( idKit &ui );
	void DescribeButtons( idKit &ui );
};
