// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <map>

#include "EditorCamera.h"
#include "EditorGeometry.h"

/*
==============================================================================

    The scene

    A map as the renderer of the engine wants it. It is made of the document
    and follows it: Update gets what has changed, and makes only that again.

    Brushes of the world are put together in cubes. A model for each would be
    too many to draw, and one for all too large to make again while somebody
    drags a wall. There is no .proc and no portal: all that is in the view is
    drawn.

    What an entity looks like is up to the game, idGameEdit.

==============================================================================
*/

enum class editorLighting_t : uint8_t {
	LEVEL, // the lights of the map, with shadows
	EVEN   // everything can be seen
};

// What there is to see of an entity
struct editorLook_t {
	idBounds   bounds; // in its space, of its model or its size in the game
	idVec3     origin;
	idMat3     axis;
	kitColor_t color; // that its class has in editors

	bool isLight = false;
	bool isPoint = false; // it has no model, or none that is drawn
	bool isGhost = false; // brushes, and the game draws none: a trigger

	idVec3 lightRadius; // zero for one that shines on a target
	idVec3 lightTarget; // from here on relative to the origin
	idVec3 lightRight;
	idVec3 lightUp;
};

class idEditorScene {
public:
	idEditorScene() = default;

	idEditorScene( const idEditorScene & ) = delete;
	idEditorScene &operator=( const idEditorScene & ) = delete;

	void Update( const idEditMap &map, const idEditorGeometry &geometry,
		const editorChanges_t &changes );
	// Nothing in it, and a level of about that size is to come
	void Clear( const idBounds &bounds );

	// null for the world and for what is gone
	const editorLook_t *Look( int id ) const;

	// Into the frame that has begun. The time is for materials that move
	void Render( const idEditorCamera &camera, editorLighting_t lighting,
		int milliseconds ) const;

	// How far a ray gets until it hits the model of an entity
	std::optional<float> HitModel( int id, const editorRay_t &ray ) const;

	// whether the engine draws anything of it
	static bool IsDrawn( const std::string &material );

	// what an entity couldn't be shown for, and forget it
	std::vector<std::string> TakeProblems() {
		return std::exchange( problems, {} );
	}

	// how many cubes there are, and how many were made so far
	int NumCubes() const { return static_cast<int>( cubes.size() ); }
	int NumCubesMade() const { return numCubesMade; }

private:
	struct freeModel_t {
		void operator()( idRenderModel *model ) const {
			renderModelManager->FreeModel( model );
		}
	};
	using model_t = std::unique_ptr<idRenderModel, freeModel_t>;

	struct freeWorld_t {
		void operator()( idRenderWorld *gone ) const {
			renderSystem->FreeRenderWorld( gone );
		}
	};

	struct cube_t {
		std::vector<editorShapePtr_t> shapes;
		model_t                       model;
		qhandle_t                     handle = -1;
	};
	using cubeKey_t = std::array<int, 3>;

	struct shown_t {
		editorLook_t            look;
		model_t                 model; // of its brushes
		std::vector<idJointMat> joints;
		qhandle_t               entity = -1;
		qhandle_t               light = -1;
	};

	std::unique_ptr<idRenderWorld, freeWorld_t> world;
	std::map<cubeKey_t, cube_t>                 cubes;
	std::unordered_map<int, shown_t>            shown; // by id
	std::map<std::string, model_t>              posed; // by class and model
	std::vector<std::string>                    problems;
	int                                         numCubesMade = 0;

	void AddEvenLights();
	void UpdateWorld(
		const idEditorGeometry &geometry, const editorEntity_t &entity );
	void ShowEntity( const idEditMap &map, const idEditorGeometry &geometry,
		int index, shown_t &into );
	void ShowModel( const idDict &args, renderEntity_t &entity, shown_t &into );
	void ShowLight( const idDict &args, shown_t &into );
	void Hide( shown_t &gone );
	idRenderModel *Pose( const idDict &args, idRenderModel *model );

	static model_t MakeModel( const char *name,
		std::span<const editorShapePtr_t> shapes,
		const idEditorGeometry           &geometry );
};
