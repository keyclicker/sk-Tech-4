// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <deque>

#include "EditorLevel.h"
#include "EditorTool.h"
#include "webgpu/EditorDrawing.h"

/*
==============================================================================

    Viewports

    Each looks at the level from somewhere, as an image in the interface that
    takes the mouse. The state belongs to whoever looks, never to the level.

==============================================================================
*/

enum class editorShading_t : uint8_t {
	LIT,
	EVEN,
	WIRE
};

// What all viewports show over the level, made again when it has changed
class idEditorOverlay {
public:
	explicit idEditorOverlay( const idKitDevice &device )
		: device( device ),
		  things( device ),
		  marks( device ),
		  selected( device ) {}

	void Update( const idEditorLevel &level, const idEditorSelection &selection,
		const kitTheme_t &theme );

	// every edge
	void AddWire( std::vector<editorLayer_t> &layers ) const;
	const idEditorLineBuffer &Marks() const { return marks; }
	const idEditorLineBuffer &Selected() const { return selected; }

	// the way out of a level that isn't closed
	void SetLeak( std::vector<idVec3> points ) {
		leak = std::move( points );
		selectionRevision = -1;
	}

	// another number is another look
	int Revision() const { return revision; }

private:
	const idKitDevice  &device;
	std::vector<idVec3> leak;

	// a part of the world
	struct block_t {
		explicit block_t( const idKitDevice &device ) : lines( device ) {}

		std::vector<editorShapePtr_t> shapes;
		idEditorLineBuffer            lines;
	};
	std::deque<block_t> blocks;
	idEditorLineBuffer  things; // edges of all but the world
	idEditorLineBuffer  marks;  // of what the engine shows nothing
	idEditorLineBuffer  selected;
	int                 levelRevision = -1;
	int                 selectionRevision = -1;
	const kitTheme_t   *theme = nullptr;
	int                 revision = 0;

	void UpdateWorld( const editorEntity_t &world );
	void UpdateLevel( const idEditorLevel &level );
	void UpdateSelection(
		const idEditorLevel &level, const idEditorSelection &selection );
};

class idEditorViewport {
public:
	idEditorViewport(
		const idKitDevice &device, kitImage_t image, editorViewKind_t kind );

	idEditorCamera  camera;
	editorShading_t shading;

	// Describe it as the rest of its parent, and do what the mouse and the
	// keys of a flight say. What it returns is for the editor, unless the
	// camera is steered with it. The function describes what is in it
	kitSignal_t Describe( idKit &ui, const idEditorLevel &level,
		const std::function<void( idKitItem &item )> &describe );
	bool IsSteering() const { return isSteering; }
	bool IsFlying() const { return isFlying; }
	float FlySpeed() const { return speed; }

	// If it would look different than the last time. True if it was drawn.
	// The window has a new picture then, which it has to hear of
	struct scene_t {
		const idEditorLevel   &level;
		const idEditorOverlay &overlay;
		const editorGrid_t    &grid;
		const idEditorLines   &tool; // its handles
		const kitTheme_t      &theme;
		float                  scale;        // pixels of a unit
		int                    milliseconds; // of materials that move
		bool                   hasMarks;     // of what has no model
	};
	bool Draw( idEditorDrawing &drawing, const scene_t &scene );

	kitId_t Node() const { return node; }
	kitImage_t Image() const { return image; }
	const idKitPicture *Picture() const { return picture.get(); }
	// the mouse, if it is over it
	std::optional<kitVec_t> Mouse() const { return mouse; }
	void Resize( int width, int height ); // the picture

private:
	const idKitDevice            &device;
	kitImage_t                    image;
	kitId_t                       node = KIT_NO_ID;
	std::unique_ptr<idKitPicture> picture;
	idEditorLineBuffer            gridLines;
	idEditorLineBuffer            toolLines;
	std::optional<kitVec_t>       mouse;

	bool     isFlying = false;
	bool     isSteering = false; // a drag moves the camera
	bool     holdsMouse = false; // so that it doesn't end at the screen
	float    speed = 400.0f;     // units in a second
	double   flownUntil = 0.0;
	kitVec_t lastDrag;
	idVec3   pivot = vec3_origin;

	// what the picture shows
	struct drawn_t {
		int             revision = -1;
		int             milliseconds = 0;
		editorShading_t shading = editorShading_t::EVEN;
		idVec3          origin = vec3_origin;
		idAngles        angles = ang_zero;
		float           zoom = 0.0f;
		float           gridSize = 0.0f;
		bool            hasMarks = true;
		const void     *theme = nullptr;

		bool operator==( const drawn_t & ) const = default;
	};
	drawn_t       drawn;
	idEditorLines drawnTool;
	bool          isStale = true;

	void Move(
		idKit &ui, const kitSignal_t &signal, const idEditorLevel &level );
	void Fly( idKit &ui );
	void MakeGrid( const scene_t &scene, idEditorLines &lines ) const;
	idVec3 PointAt( kitVec_t pixel, const idEditorLevel &level ) const;
};
