// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "EditorLevel.h"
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

struct editorGrid_t {
	float size = 8.0f; // units, a power of two
	bool  isShown = true;

	static constexpr float MIN = 0.125f;
	static constexpr float MAX = 256.0f;
	void SetSize( float newSize ) {
		size = idMath::ClampFloat( MIN, MAX, newSize );
	}
};

// What all viewports show over the level, made again when it has changed
class idEditorOverlay {
public:
	explicit idEditorOverlay( const idKitDevice &device )
		: wire( device ), marks( device ), selected( device ) {}

	void Update( const idEditorLevel &level, const idEditorSelection &selection,
		const kitTheme_t &theme );

	const idEditorLineBuffer &Wire() const { return wire; }
	const idEditorLineBuffer &Marks() const { return marks; }
	const idEditorLineBuffer &Selected() const { return selected; }

	// another number is another look
	int Revision() const { return revision; }

private:
	idEditorLineBuffer wire;  // every edge
	idEditorLineBuffer marks; // of what the engine shows nothing
	idEditorLineBuffer selected;
	int                levelRevision = -1;
	int                selectionRevision = -1;
	const kitTheme_t  *theme = nullptr;
	int                revision = 0;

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
	// camera is steered with it
	kitSignal_t Describe( idKit &ui, const idEditorLevel &level );
	bool IsSteering() const { return isSteering; }
	bool IsFlying() const { return isFlying; }
	float FlySpeed() const { return speed; }

	// If it would look different than the last time. True if it was drawn.
	// The window has a new picture then, which it has to hear of
	struct scene_t {
		const idEditorLevel   &level;
		const idEditorOverlay &overlay;
		const editorGrid_t    &grid;
		const kitTheme_t      &theme;
		float                  scale;        // pixels of a unit
		int                    milliseconds; // of materials that move
		bool                   hasMarks;     // of what has no model
	};
	bool Draw( idEditorDrawing &drawing, const scene_t &scene );

	kitId_t Node() const { return node; }
	kitImage_t Image() const { return image; }
	const idKitPicture *Picture() const { return picture.get(); }
	void Resize( int width, int height ); // the picture

private:
	const idKitDevice            &device;
	kitImage_t                    image;
	kitId_t                       node = KIT_NO_ID;
	std::unique_ptr<idKitPicture> picture;
	idEditorLineBuffer            gridLines;

	bool     isFlying = false;
	bool     isSteering = false; // a drag moves the camera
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
	drawn_t drawn;
	bool    isStale = true;

	void Move(
		idKit &ui, const kitSignal_t &signal, const idEditorLevel &level );
	void Fly( idKit &ui );
	void MakeGrid( const scene_t &scene, idEditorLines &lines ) const;
	idVec3 PointAt( kitVec_t pixel, const idEditorLevel &level ) const;
};
