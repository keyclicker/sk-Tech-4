// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "../edit/EditGesture.h"
#include "EditorHandles.h"
#include "EditorLevel.h"
#include "EditorSurfaces.h"

/*
==============================================================================

    The tool in the hand of the user

    From a press in a viewport, or a key, to an operation on the document. All
    the way it is done as one step that is not finished, so what is seen is
    what the document has. See idEditGesture.

==============================================================================
*/

struct editorGrid_t {
	float size = 8.0f; // units, a power of two
	bool  isShown = true;
	bool  isSnapping = true;

	static constexpr float MIN = 0.125f;
	static constexpr float MAX = 256.0f;
	void SetSize( float newSize ) {
		size = idMath::ClampFloat( MIN, MAX, newSize );
	}
};

// what an operation on the selection is told, in the names of the document
struct editorSubject_t {
	std::string      map;
	std::vector<int> brushes;  // of the world
	idJson           entities; // addresses
	int              numEntities = 0;

	// the only thing there is, a light whose size are the keys of it
	bool isLight = false;
	bool hasSize = false; // brushes, or a light. A model can't be stretched

	idBounds bounds;
	idVec3   pivot;     // it turns around
	idVec3   reference; // lies on the grid

	bool IsEmpty() const { return brushes.empty() && numEntities == 0; }
	std::string Name() const; // `light_1`, `3 things`

	// The same operation for the entities and for the brushes. `parms` has
	// what they have in common
	std::vector<editCall_t> Calls(
		std::string_view verb, const idJson &parms ) const;
};

editorSubject_t EditorSubject(
	const idEditorLevel &level, const idEditorSelection &selection );

class idEditorTool {
public:
	explicit idEditorTool( idEditSession &session ) : session( session ) {}

	editorTool_t kind = editorTool_t::MOVE;

	// where the mouse is, and what is there
	struct view_t {
		const idEditorLevel     &level;
		const idEditorSelection &selection;
		const idEditorCamera    &camera;
		const editorGrid_t      &grid;
		float                    scale; // pixels of a unit of the interface
	};

	//
	// With the button held
	//

	// False if there is nothing here for the tool, then the press is free for
	// something else
	bool Press( const view_t &view, kitVec_t pixel );
	void Drag( const view_t &view, kitVec_t pixel, bool isFree );
	// whether a pixel is for what is selected, and not for what is near
	static bool IsOnSelection( const view_t &view, kitVec_t pixel );

	//
	// With a key, until it is finished: the mouse need not be held
	//

	void Begin( const view_t &view, editorTool_t what, kitVec_t pixel );
	// X, Y or Z: only that one, the same again is all of them again
	void Limit( const view_t &view, int axis );
	void Type( char letter );
	void EraseTyped();

	//
	// Both
	//

	bool IsBusy() const { return drag.has_value() || isDrawing; }
	bool IsByKey() const { return isByKey; }

	// Do what the mouse has asked for since the last time. It may be often, and
	// once for a picture is enough. True if the document is another one
	bool Apply();

	// Keep it. The name of the step, empty if nothing was done
	std::string Finish();
	void Cancel();

	// a brush that was drawn, once
	std::optional<int> TakeDrawn() { return std::exchange( drawn, {} ); }
	// what a new brush is made of
	std::string material;
	// Where one begins and ends along the view: like a brush that the user has
	// looked at, or around something else
	void WorkAt( const idBounds &bounds, bool isBrush );
	const idVec3 &LastMiddle() const { return lastMiddle; }

	// `Move 32 0 0`, for the user to see
	std::string Text() const;
	std::string TakeError() { return std::exchange( error, {} ); }

	// over a viewport
	void AddLines( const view_t &view, std::optional<kitVec_t> mouse,
		idEditorLines &lines ) const;

private:
	idEditSession &session;

	std::unique_ptr<idEditGesture> gesture;
	editorTool_t                   doing = editorTool_t::MOVE;
	editorSubject_t                subject;
	editorSurfaces_t               surfaces; // instead, for a face
	std::string                    name;     // of what it has a hold of
	std::optional<idEditorDrag>    drag;
	editorMotion_t                 motion;
	kitVec_t                       from;
	kitVec_t                       mouse;
	bool                           isByKey = false;
	std::string                    typed;

	// a new brush, two corners of it
	bool     isDrawing = false;
	idVec3   corners[2];
	int      depthAxis = 2;
	idBounds lastBrush = idBounds( vec3_origin, idVec3( 64, 64, 64 ) );
	idVec3   lastMiddle = vec3_origin; // of what the user has looked at
	std::optional<int> drawn;

	bool        isWaiting = false; // for Apply
	bool        hasDone = false;   // the last try did something
	std::string error;

	// a brush that was drawn can be made larger at once
	editorTool_t HandleKind() const {
		return kind == editorTool_t::BRUSH ? editorTool_t::SCALE
			: kind == editorTool_t::FACE   ? editorTool_t::MOVE
										   : kind;
	}
	bool HasHandles( const editorSubject_t &of ) const;
	void Start( const view_t &view, editorTool_t what, editorGrip_t grip,
		kitVec_t pixel, const idVec3 &anchor );
	bool PressFace( const view_t &view, kitVec_t pixel );
	void StartFace( const view_t &view, const editorItem_t &item,
		kitVec_t pixel, const std::optional<idVec3> &anchor );
	void Want( const editorMotion_t &wanted );
	editorGrip_t DefaultGrip( const view_t &view ) const;
	std::vector<editCall_t> Calls() const;
	std::optional<idVec3> PointUnder(
		const view_t &view, kitVec_t pixel ) const;
	void StartBrush( const view_t &view, kitVec_t pixel );
	void DrawBrush( const view_t &view, kitVec_t pixel, bool isFree );
	idBounds BrushBounds() const;
	void Forget();
};
