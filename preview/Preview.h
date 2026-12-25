// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <memory>
#include <string>
#include <vector>

#include "../host/HostPoses.h"

/*
==============================================================================

    What an asset looks like

    A small scene around a material, a model, an entity or a particle: lights
    that show what there is, and a camera that sees all of it. It draws into a
    frame of the engine, so it needs one that runs, but no level and no window.

        idPreview preview;
        const previewFacts_t facts = preview.Show( asset );
        ... begin a frame, see webgpu/PreviewDrawing.h ...
        preview.Render();

==============================================================================
*/

// What is around an asset: light enough for smoke, dark enough for fire
inline const idVec3 PREVIEW_BACKGROUND( 0.17f, 0.18f, 0.2f );

enum class previewType_t : uint8_t {
	MATERIAL,
	MODEL,  // a file, or a decl of the type `model`
	ENTITY, // an entityDef
	PARTICLE
};

struct previewAsset_t {
	previewType_t type = previewType_t::MATERIAL;
	std::string   name;

	// of a material, in units: what one repetition of it covers
	idVec2 size = idVec2( 64.0f, 64.0f );

	std::string skin;      // of a model, instead of its own
	std::string animation; // of a model, an .md5anim

	// How long it has been there: for an animation, a particle and materials
	// that move. Less than 0 is a moment at which there is something to see
	float seconds = -1.0f;
};

// What it turned out to be
struct previewFacts_t {
	idBounds bounds; // in units
	int      numTriangles = 0;

	// of a material
	std::string surface; // what it is made of, `metal`
	std::string look;    // `opaque`, `perforated`, `translucent`, `light`,
	                     // `fog`, or `hidden` if only an editor shows it

	bool isMarker = false; // there is no model, it is shown as a box
	bool isBroken = false; // the engine can't use it, there is nothing to see
	bool lacksImages = false; // some of it is black for want of an image

	idVec3 from; // where the camera is: a direction, for all but materials
};

// The same for a person, in a line that fits below a small picture
std::string Preview_Note(
	const previewAsset_t &asset, const previewFacts_t &facts );

class idPreview {
public:
	idPreview();
	~idPreview();

	idPreview( const idPreview & ) = delete;
	idPreview &operator=( const idPreview & ) = delete;

	// Set the scene up. What the engine can't do is an exception, as always.
	// The name has to be one that the engine knows
	previewFacts_t Show( const previewAsset_t &asset );

	// Into the frame that has begun, which should be square
	void Render() const;

private:
	struct freeWorld_t {
		void operator()( idRenderWorld *world ) const {
			renderSystem->FreeRenderWorld( world );
		}
	};
	class idLoudEmitter;

	// the world goes first, it has pointers to the others
	std::vector<hostModel_t>                    models;
	std::vector<idJointMat>                     joints;
	idHostPoses                                 poses;
	std::unique_ptr<idLoudEmitter>              emitter;
	std::unique_ptr<idRenderWorld, freeWorld_t> world;

	idVec3 eye;
	idMat3 axis;
	float  fov = 0.0f;
	int    milliseconds = 0;

	void Clear();
	void ShowMaterial( const previewAsset_t &asset, previewFacts_t &facts );
	void ShowSurface( const idMaterial *material, const idVec2 &size );
	void ShowLight( const idMaterial *material );
	void ShowFog( const idMaterial *material );
	void ShowModel( const previewAsset_t &asset, previewFacts_t &facts );
	void ShowEntity( const previewAsset_t &asset, previewFacts_t &facts );
	void ShowParticle( const previewAsset_t &asset, previewFacts_t &facts );
	void ShowRenderEntity( renderEntity_t &entity, previewFacts_t &facts );
	void ShowMarker( const idDict &args, previewFacts_t &facts );

	void AddModel( idRenderModel *model );
	void AddEvenLight( float strength );
	void AddLamp( const idVec3 &toLamp, float strength, bool isParallel );
	void LookAt( const std::vector<idVec3> &points, const idVec3 &from );
};
