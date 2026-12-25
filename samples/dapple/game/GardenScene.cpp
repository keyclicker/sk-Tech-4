// SPDX-License-Identifier: GPL-3.0-or-later

#include "../../../idlib/precompiled.h"

#include <cmath>

#include "GardenScene.h"

/*
==============================================================================

    The time of day

==============================================================================
*/

struct gardenDaylight_t {
	idVec3 sun; // the colour of its light, more where it comes from the side
	idVec3 sky; // of all that no sun gets to
};

static constexpr int NUM_TIMES = 3;

/*
================
Daylight

Between morning, noon and evening
================
*/
static gardenDaylight_t Daylight( float time ) {
	static const gardenDaylight_t times[NUM_TIMES] = {
		{ idVec3( 0.29f, 0.21f, 0.11f ), idVec3( 0.74f, 0.70f, 0.82f ) },
		{ idVec3( 0.18f, 0.16f, 0.10f ), idVec3( 0.70f, 0.74f, 0.82f ) },
		{ idVec3( 0.36f, 0.20f, 0.08f ), idVec3( 0.76f, 0.64f, 0.76f ) },
	};

	const float part = time * ( NUM_TIMES - 1 );
	const int   first = Min( idMath::Ftoi( part ), NUM_TIMES - 2 );

	gardenDaylight_t light;
	light.sun.Lerp( times[first].sun, times[first + 1].sun, part - first );
	light.sky.Lerp( times[first].sky, times[first + 1].sky, part - first );
	return light;
}

/*
==============================================================================

    idGardenScene

==============================================================================
*/

idGardenScene::idGardenScene( idRenderWorld *world )
	: world( world ),
	  sunModel( world, "models/dapple/sun.md5mesh" ),
	  path( world, "models/dapple/path.md5mesh" ),
	  cloudModels{ { world, "models/dapple/cloud1.md5mesh" },
		  { world, "models/dapple/cloud2.md5mesh" },
		  { world, "models/dapple/cloud1.md5mesh" },
		  { world, "models/dapple/cloud2.md5mesh" } } {
	skies[0] = declManager->FindMaterial( "dapple/sky_morning" );
	skies[1] = declManager->FindMaterial( "dapple/sky_noon" );
	skies[2] = declManager->FindMaterial( "dapple/sky_evening" );
}

idGardenScene::~idGardenScene() {
	if ( light != -1 ) {
		world->FreeLightDef( light );
	}
}

/*
================
idGardenScene::Enter
================
*/
void idGardenScene::Enter( const idGarden &garden ) {
	const bool isFirst = !island;

	// one after the other, not all at the same moment
	float delay = 0.0f;
	for ( actor_t &actor : actors ) {
		actor->Leave( delay );
		leaving.push_back( std::move( actor ) );
		delay += 0.05f;
	}
	actors.clear();

	if ( islandSize != garden.Size() ) {
		if ( island ) {
			island->Leave( 0.25f );
			leaving.push_back( std::move( island ) );
		}

		islandSize = garden.Size();
		island = std::make_unique<idGardenActor>(
			world, va( "models/dapple/island%d.md5mesh", islandSize ) );
		island->SetFacing( 0.0f );
		island->Enter( isFirst ? 0.0f : 0.45f );
	}

	delay = isFirst ? 0.35f : 0.65f;
	for ( const gardenPiece_t &piece : garden.Pieces() ) {
		actor_t &actor = actors.emplace_back(
			std::make_unique<idGardenActor>( world, piece.kind->model ) );
		actor->PlaceAt( garden.Place( piece.cell ) );
		actor->Follow( piece );
		actor->Enter( delay );
		delay += 0.07f;
	}

	if ( isFirst ) {
		sun = garden.Sun();
	}
}

/*
================
idGardenScene::Think
================
*/
void idGardenScene::Think( const idGarden &garden, const idGardenCamera &camera,
	int hovered, int held, float seconds ) {
	time += seconds;

	for ( size_t i = 0; i < actors.size(); i++ ) {
		const int index = static_cast<int>( i );

		actors[i]->Follow( garden.Pieces()[i] );
		actors[i]->SetHovered( hovered == index );
		actors[i]->SetHeld( held == index );
		actors[i]->Think( seconds );
	}
	island->Think( seconds );

	for ( const actor_t &actor : leaving ) {
		actor->Think( seconds );
	}
	std::erase_if(
		leaving, []( const actor_t &actor ) { return actor->IsGone(); } );

	ThinkSun( garden, camera, hovered == THE_SUN || held == THE_SUN, seconds );
	ThinkClouds( camera, seconds );
}

/*
================
idGardenScene::ThinkSun

Its face, its path and its light. The light is where the sun is seen, so the
shadows point away from it
================
*/
void idGardenScene::ThinkSun( const idGarden &garden,
	const idGardenCamera &camera, bool isTouched, float seconds ) {
	sun += ( garden.Sun() - sun ) * ( 1.0f - idMath::Exp( -16.0f * seconds ) );
	const idVec3 origin = garden.SunPosition( sun ) * GARDEN_CELL;

	// it faces the camera
	const idMat3 facing(
		-camera.Axis()[0], -camera.Axis()[1], camera.Axis()[2] );

	sunSize.Follow( isTouched ? 1.22f : 1.0f, 200.0f, 14.0f, seconds );
	const float breath = 0.02f * idMath::Sin( time * 2.0f );
	const float blink = idMath::Sin( time * 1.1f ) > 0.995f ? 0.1f : 1.0f;

	sunModel.ResetPose();
	sunModel.Root().scale *= Max( sunSize.value + breath, 0.01f );
	sunModel.Joint( "rays" ).turn =
		idAngles( 0.0f, 0.0f, time * 14.0f ).ToMat3();
	sunModel.Joint( "eyes" ).scale.z = blink;
	sunModel.Joint( "sad" ).scale *= 0.01f;
	sunModel.Show( origin, facing );

	// little dots, those close to the sun make way
	pathSize.Follow( isTouched ? 1.5f : 1.0f, 120.0f, 14.0f, seconds );
	path.ResetPose();
	for ( int i = 0; i < NUM_DOTS; i++ ) {
		const float part = static_cast<float>( i ) / ( NUM_DOTS - 1 );
		const float room = idMath::Fabs( part - sun ) * 9.0f;

		gardenJoint_t &dot = path.Joint( va( "dot%d", i ) );
		dot.offset = garden.SunPosition( part ) * GARDEN_CELL;
		dot.scale *=
			pathSize.value * idMath::ClampFloat( 0.01f, 1.0f, room - 0.45f );
	}
	path.Show( vec3_origin, mat3_identity );

	const gardenDaylight_t day = Daylight( sun );
	renderLight_t          parms = {};
	parms.axis = mat3_identity;
	parms.origin = origin;
	parms.pointLight = true;
	parms.lightRadius = idVec3( 1.0f, 1.0f, 1.0f ) * GARDEN_CELL * 24.0f;
	parms.shader = declManager->FindMaterial( "lights/dapple/sun" );
	for ( int i = 0; i < 3; i++ ) {
		parms.shaderParms[i] = day.sun[i];
	}
	parms.shaderParms[SHADERPARM_ALPHA] = 1.0f;

	if ( light == -1 ) {
		light = world->AddLightDef( &parms );
	} else {
		world->UpdateLightDef( light, &parms );
	}
}

/*
================
idGardenScene::ThinkClouds

They drift from left to right, below the island and behind it
================
*/
void idGardenScene::ThinkClouds( const idGardenCamera &camera, float seconds ) {
	// where on the screen, how deep behind the middle, how fast
	static const struct {
		float start, up, depth, speed, size;
	} clouds[] = {
		{ 0.10f, 0.17f, 9.0f, 0.0065f, 1.0f },
		{ 0.62f, 0.86f, 5.0f, 0.0100f, 1.25f },
		{ 0.85f, 0.30f, 11.0f, 0.0050f, 0.85f },
		{ 0.24f, 0.78f, 7.0f, 0.0080f, 0.9f },
	};

	const idMat3 facing(
		-camera.Axis()[0], -camera.Axis()[1], camera.Axis()[2] );

	for ( size_t i = 0; i < std::size( clouds ); i++ ) {
		const auto &cloud = clouds[i];
		const float across =
			std::fmod( cloud.start + time * cloud.speed, 1.0f );

		// a little more than the screen, so nobody sees one appear
		const idVec2 screen( across * 1.6f - 0.3f, cloud.up );
		const idVec3 place = camera.PlaceBehind( screen, cloud.depth );

		cloudModels[i].ResetPose();
		cloudModels[i].Root().scale *= cloud.size;
		cloudModels[i].Show( place, facing );
	}
}

/*
==============================================================================

    Drawing

==============================================================================
*/

/*
================
idGardenScene::DrawSky

One picture over the other
================
*/
void idGardenScene::DrawSky() const {
	const float shares[NUM_TIMES] = { 1.0f, Min( sun * 2.0f, 1.0f ),
		Max( sun * 2.0f - 1.0f, 0.0f ) };

	for ( int i = 0; i < NUM_TIMES; i++ ) {
		renderSystem->SetColor4( 1.0f, 1.0f, 1.0f, shares[i] );
		renderSystem->DrawStretchPic( 0.0f, 0.0f, SCREEN_WIDTH, SCREEN_HEIGHT,
			0.0f, 0.0f, 1.0f, 1.0f, skies[i] );
	}
}

void idGardenScene::Draw( const idGardenCamera &camera, int milliseconds ) {
	DrawSky();

	renderView_t view = {};
	camera.ToRenderView( view );
	view.time = milliseconds;

	const idVec3 sky = Daylight( sun ).sky;
	for ( int i = 0; i < 3; i++ ) {
		view.shaderParms[i] = sky[i];
	}
	view.shaderParms[3] = 1.0f;
	world->RenderScene( &view );
}
