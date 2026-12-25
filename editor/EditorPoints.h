// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "../edit/EditSession.h"
#include "EditorLevel.h"
#include "EditorLines.h"

/*
==============================================================================

    Points of what is selected, and which of them the user has chosen

    Corners of brushes, middles of their edges, control points of patches. A
    point is its place in the world: brushes that touch have it in common and
    move together, and the choice is still there after a change.

==============================================================================
*/

struct editorPoint_t {
	enum kind_t : uint8_t {
		CORNER,
		EDGE,  // both ends of it
		CURVE, // the patch goes through it
		PULL   // and only towards this one
	};

	kind_t              kind;
	std::vector<idVec3> places;

	idVec3 Middle() const { return ( places.front() + places.back() ) * 0.5f; }
};

class idEditorPoints {
public:
	// Look again if something has changed. While they are dragged the chosen
	// ones aren't where they were, and `isBusy` keeps them
	void Follow( const idEditorLevel &level, const idEditorSelection &selection,
		bool isBusy );

	bool IsEmpty() const { return points.empty(); }
	bool HasChosen() const { return !chosen.empty(); }
	bool IsChosen( const std::vector<idVec3> &places ) const;
	idBounds ChosenBounds() const;
	std::string Name() const; // `a point`, `4 points`

	// What is at a pixel, empty if nothing is. A flat view has several behind
	// each other, and all of them are one there
	std::vector<idVec3> Hit(
		const idEditorCamera &camera, kitVec_t pixel, float scale ) const;
	std::vector<idVec3> Inside(
		const idEditorCamera &camera, const kitRect_t &rect ) const;

	void Choose( const std::vector<idVec3> &places, bool isMore );
	// away if all of them are chosen
	void Toggle( const std::vector<idVec3> &places );
	void ChooseNone() { chosen.clear(); }
	// they were moved, and are still the chosen ones
	void Moved( const idVec3 &by );

	// `brush.reshape`, one for each entity
	std::vector<editCall_t> Calls( const idVec3 &by ) const;

	// `by` is how far the chosen ones are on their way
	void AddLines( const idEditorCamera &camera, float scale, const idVec3 &by,
		idEditorLines &lines ) const;

private:
	struct brush_t {
		std::string         entity; // its address
		int                 primitive;
		std::vector<idVec3> places;
	};

	std::string                map;
	std::vector<brush_t>       brushes;
	std::vector<editorPoint_t> points;
	std::vector<idVec3>        chosen;
	int                        levelRevision = -1;
	int                        selectionRevision = -1;

	void Add( editorPoint_t::kind_t kind, std::vector<idVec3> places );
	void ReadBrush( const editBrush_t &brush, std::vector<idVec3> &places );
	void ReadPatch( const editPatch_t &patch, std::vector<idVec3> &places );
};
