// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "../edit/EditSession.h"
#include "EditorPicking.h"
#include "EditorScene.h"
#include "EditorSelection.h"

/*
==============================================================================

    The level that is open

    Its document belongs to the session. Here is what is made of it, and that
    always follows: nobody changes a shape or a model but by an operation on
    the document.

==============================================================================
*/

class idEditorLevel final : private idEditListener {
public:
	explicit idEditorLevel( idEditSession &session );
	~idEditorLevel() override;

	idEditorLevel( const idEditorLevel & ) = delete;
	idEditorLevel &operator=( const idEditorLevel & ) = delete;

	// `maps/a.map`. If it fails the old one stays open
	editResult_t<void> Open( std::string_view newPath );

	bool IsOpen() const { return map != nullptr; }
	const std::string &Path() const { return path; }
	const idEditMap &Map() const { return *map; }
	const idEditorGeometry &Geometry() const { return geometry; }
	const idEditorScene &Scene() const { return scene; }

	// A face in the world: its corners, or those of the triangles of a patch.
	// Null if it is gone
	struct face_t {
		const editorEntity_t  &entity;
		const editorSurface_t &surface;
		bool                   isPatch;

		idVec3 Point( int vertex ) const {
			return entity.ToWorld( surface.vertexes[vertex].xyz );
		}
		idVec3 Normal() const {
			return surface.vertexes[0].normal * entity.axis;
		}
	};
	std::optional<face_t> Face( const editorItem_t &item ) const;

	// Look whether the document has changed, and follow it. The selection does
	// too
	void Follow( idEditorSelection &selection );

	// Of all that is made of the document. Another number is another look
	int Revision() const { return revision; }

	// Everything that can be seen
	idBounds Bounds() const;
	idBounds Bounds( const idEditorSelection &selection ) const;

	// How far it is to a wall, or to anything else that is drawn and made of
	// brushes
	std::optional<float> Distance( const editorRay_t &ray ) const;
	// the same, and where it faces
	struct surface_t {
		float  distance;
		idVec3 normal;
	};
	std::optional<surface_t> Surface( const editorRay_t &ray ) const;

	// What the user can see at a pixel, the nearest first
	struct sight_t {
		const idEditorCamera &camera;
		bool                  isWire;
		bool                  hasMarks; // of what has no model
	};
	std::vector<editorItem_t> Pick(
		const sight_t &sight, kitVec_t pixel ) const;
	// Faces on the way of a ray. Those that the game doesn't draw come behind
	// all others, nobody sees them
	std::vector<editorItem_t> PickFaces( const editorRay_t &ray ) const;
	// All that is wholly in a rectangle, hidden or not
	std::vector<editorItem_t> PickInside(
		const sight_t &sight, const kitRect_t &rect ) const;

	// The feet of the player at the start, or the middle of the level
	idBounds Start() const;

	// Where the player starts, or somewhere to see the level from
	void Enter( idEditorCamera &camera ) const;

	// how long the last Follow took, in milliseconds
	double FollowTime() const { return followTime; }

private:
	idEditSession   &session;
	std::string      path;
	const idEditMap *map = nullptr;
	idEditorGeometry geometry;
	idEditorScene    scene;
	int              revision = 0;
	double           followTime = 0.0;
	bool             changed = false; // the document, since the last Follow

	void DocumentChanged(
		const idEditDocument &document, const editHunks_t &hunks ) override;
	void Remake( idEditorSelection &selection );
	void ForgetFaces( idEditorSelection &selection ) const;
	std::vector<editorHit_t> DrawnHits( const editorRay_t &ray ) const;
	std::vector<editorItem_t> PickSurfaces(
		const sight_t &sight, const editorRay_t &ray ) const;
	std::vector<editorItem_t> PickLines(
		const sight_t &sight, kitVec_t pixel ) const;
	editorItem_t ItemAt( editorPlace_t place ) const;
};
