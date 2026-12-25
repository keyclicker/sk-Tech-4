// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "../edit/EditPrimitive.h"
#include "../edit/EditSession.h"
#include "EditorLevel.h"
#include "EditorLines.h"

/*
==============================================================================

    A cut through the brushes that are selected

    The user draws a line, and the cut goes along it straight into the picture:
    along the view of a flat one, and into the face that the line is on in the
    camera.

==============================================================================
*/

// what stays, seen from the beginning of the line to its end
enum class editorKeep_t : uint8_t {
	BOTH,
	LEFT,
	RIGHT
};

class idEditorCut {
public:
	// Remember the brushes as they are. False if there are none
	bool Take( const idEditorLevel &level, const idEditorSelection &selection );

	// the paper that the line is on, seen from the side where its normal is
	void Begin( const idPlane &newPaper, const idVec3 &point, float grid );
	void Draw( const idVec3 &point, float grid );
	const idPlane &Paper() const { return paper; }

	// `brush.clip` for those that the line goes through
	std::vector<editCall_t> Calls( editorKeep_t keep ) const;
	bool IsLine() const;
	std::string Text() const; // `Cut 2 brushes`

	void AddLines( kitColor_t color, idEditorLines &lines ) const;

private:
	struct brush_t {
		std::string entity; // its address
		int         primitive;
		editBrush_t shape; // in the world
	};

	std::string          map;
	std::vector<brush_t> brushes;
	idBounds             bounds;
	idPlane              paper;
	idVec3               from = vec3_origin;
	idVec3               to = vec3_origin;

	idVec3 OnPaper( idVec3 point, float grid ) const;
	idPlane Plane() const; // its front is to the right of the line
	std::vector<const brush_t *> Hit() const;
};
