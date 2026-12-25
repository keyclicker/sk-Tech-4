// SPDX-License-Identifier: GPL-3.0-or-later

#include "../../../idlib/precompiled.h"

#include "GardenActor.h"
#include "GardenCamera.h"

void gardenSpring_t::Follow(
	float target, float stiffness, float damping, float seconds ) {
	speed += ( ( target - value ) * stiffness - speed * damping ) * seconds;
	value += speed * seconds;
}

/*
==============================================================================

    What happens to it

==============================================================================
*/

idGardenActor::idGardenActor( idRenderWorld *world, const char *name )
	: model( world, name ), facing( idGardenCamera::FACING + 180.0f ) {
	mood.value = 1.0f;
}

void idGardenActor::Enter( float delay ) {
	wait = delay;
	size = {};
	isLeaving = false;
}

void idGardenActor::Leave( float delay ) {
	wait = delay;
	isLeaving = true;
}

void idGardenActor::PlaceAt( const idVec3 &cells ) {
	place = cells;
	stops.clear();
	nextStop = 0;

	// any number that differs from place to place
	phase = cells.x * 1.7f + cells.y * 2.9f;
	blinkIn = 1.0f + idMath::Fabs( idMath::Sin( phase * 7.0f ) ) * 3.0f;
}

void idGardenActor::Walk(
	const std::vector<gardenCell_t> &way, const idGarden &garden ) {
	if ( !IsWalking() ) {
		stops.clear();
		nextStop = 0;
	}
	for ( const gardenCell_t &cell : way ) {
		stops.push_back( garden.Place( cell ) );
	}
}

void idGardenActor::Follow( const gardenPiece_t &piece ) {
	isGrown = piece.isGrown;

	// a sprout sleeps without the sun
	isHappy = piece.kind->grown.empty() ? piece.IsHappy() : piece.isGrown;
}

void idGardenActor::Cheer( float delay ) {
	cheerIn = delay;
}

void idGardenActor::Nudge() {
	squash.speed -= 2.6f;
}

/*
==============================================================================

    What it does

==============================================================================
*/

/*
================
idGardenActor::Think
================
*/
void idGardenActor::Think( float seconds ) {
	time += seconds;
	wait -= seconds;

	if ( isLeaving && wait <= 0.0f ) {
		size.Follow( 0.0f, 260.0f, 32.0f, seconds );
	} else if ( !isLeaving && wait <= 0.0f ) {
		size.Follow( 1.0f, 190.0f, 15.0f, seconds );
	}

	Walk( seconds );

	if ( cheerIn >= 0.0f ) {
		cheerIn -= seconds;
		if ( cheerIn < 0.0f ) {
			lift.speed = 4.4f;
			squash.speed = 3.0f;
		}
	}

	const bool wasHappy = mood.value > 0.5f;
	mood.Follow( isHappy ? 1.0f : 0.0f, 120.0f, 13.0f, seconds );
	if ( wasHappy != ( mood.value > 0.5f ) ) {
		squash.speed += wasHappy ? -1.6f : 3.4f;
	}

	lift.Follow( isHeld ? 0.2f
			: isHovered ? 0.06f
						: 0.0f,
		170.0f, 13.0f, seconds );
	lift.value = Max( lift.value, 0.0f );
	squash.Follow( 0.0f, 260.0f, 11.0f, seconds );
	growth.Follow( isGrown ? 1.0f : 0.0f, 90.0f, 10.0f, seconds );

	blinkIn -= seconds;
	if ( blinkIn < -0.13f ) {
		blinkIn = 2.0f + idMath::Fabs( idMath::Sin( time * 13.0f ) ) * 3.5f;
	}

	if ( size.value < 0.02f ) {
		model.Hide();
		return;
	}
	Pose();
	model.Show( place * GARDEN_CELL, idAngles( 0.0f, facing, 0.0f ).ToMat3() );
}

/*
================
idGardenActor::Walk

From cell to cell, faster if it is far behind
================
*/
void idGardenActor::Walk( float seconds ) {
	const idVec3 before = place;

	while ( IsWalking() ) {
		const idVec3 way = stops[nextStop] - place;
		const float  left = way.Length();
		const float  speed =
			7.0f + 4.0f * static_cast<float>( stops.size() - nextStop );
		const float step = speed * seconds;

		walked += Min( step, left );
		if ( step < left ) {
			place += way * ( step / left );
			break;
		}
		place = stops[nextStop++];
		if ( !IsWalking() ) {
			squash.speed -= 2.4f; // it lands
		}
	}

	const float sideways =
		( place - before ) * idAngles( 0.0f, facing, 0.0f ).ToMat3()[1];
	lean.Follow( idMath::ClampFloat( -1.0f, 1.0f, sideways * 7.0f ), 120.0f,
		9.0f, seconds );
}

/*
==============================================================================

    Its pose

==============================================================================
*/

void idGardenActor::Pose() {
	model.ResetPose();

	const float tall = 1.0f + squash.value * 0.5f;
	const float wide = 1.0f / idMath::Sqrt( Max( tall, 0.2f ) );
	const float hop = IsWalking()
		? 0.16f * idMath::Fabs( idMath::Sin( walked * idMath::PI ) )
		: 0.0f;

	model.Root().offset.z = ( lift.value + hop ) * GARDEN_CELL;
	model.Root().scale = idVec3( wide, wide, tall ) * size.value;

	// what grows out of its cell lies under it and doesn't jump
	model.Joint( "ground" ).offset.z = -model.Root().offset.z / tall;

	PoseHead( "crown", 1.0f );
	PoseHead( "cap", 0.8f );
	PoseHead( "head", 1.0f );
	if ( model.HasJoint( "petal0" ) ) {
		PosePetals();
	}
	if ( model.HasJoint( "leaf" ) ) {
		PoseSprout();
	}

	// the legs of a sheep on its way
	for ( int i = 0; IsWalking() && i < 4; i++ ) {
		const float side = i == 0 || i == 3 ? 28.0f : -28.0f;

		model.Joint( va( "leg%d", i ) ).turn =
			idAngles( side * idMath::Sin( walked * 9.0f ), 0.0f, 0.0f )
				.ToMat3();
	}

	PoseFace( model.HasJoint( "petal0" ) ? "head" : nullptr );
}

// what is on top sways, and stays behind when it is moved
void idGardenActor::PoseHead( const char *joint, float amount ) {
	const float sway = idMath::Sin( time * 1.3f + phase ) * 1.6f
		+ idMath::Sin( time * 2.3f + phase * 2.0f ) * 0.8f;
	const float nod = idMath::Sin( time * 1.7f + phase * 1.3f ) * 1.2f;
	const float roll = sway + lean.value * 14.0f;

	model.Joint( joint ).turn =
		idAngles( nod * amount, 0.0f, roll * amount ).ToMat3();
}

/*
================
idGardenActor::PosePetals

A flower without sun closes them, around a middle that looks up at the camera
================
*/
void idGardenActor::PosePetals() {
	const idMat3 middle = idAngles( 52.0f, 0.0f, 0.0f ).ToMat3();
	const float  closed = Max( 1.0f - mood.value, -0.2f );

	for ( int i = 0; i < 9; i++ ) {
		const idVec3 outward =
			idAngles( 0.0f, i * 40.0f, 0.0f ).ToForward() * middle;
		const idVec3 hinge = outward.Cross( middle[2] );

		gardenJoint_t &petal = model.Joint( va( "petal%d", i ) );
		petal.turn = idRotation( vec3_origin, hinge, closed * -58.0f ).ToMat3();
		petal.scale *= 1.0f - 0.18f * Max( closed, 0.0f );
	}
}

/*
================
idGardenActor::PoseSprout

The stem was made one cell high
================
*/
void idGardenActor::PoseSprout() {
	const float grown = Max( growth.value, 0.0f );
	const float height = 1.13f * grown;

	model.Joint( "stem" ).scale.z = 0.02f + height;
	model.Joint( "top" ).offset.z = height * GARDEN_CELL;
	PoseHead( "leaf", 0.7f );
	model.Joint( "leaf" ).scale *= 0.3f + 0.7f * grown;
}

/*
================
idGardenActor::PoseFace

`joint` is what the face hangs on, if that isn't the body
================
*/
void idGardenActor::PoseFace( const char *joint ) {
	const float glad = idMath::ClampFloat( 0.0f, 1.0f, mood.value );
	const float open = blinkIn < 0.0f ? 0.12f : 1.0f;
	const bool  smiles = glad > 0.5f;

	// one that isn't happy has its eyes half closed
	model.Joint( "eyes" ).scale.z = open * ( 0.45f + 0.55f * glad );
	model.Joint( "glad" ).scale *= smiles ? 1.0f : 0.01f;
	model.Joint( "sad" ).scale *= smiles ? 0.01f : 1.0f;

	if ( joint ) {
		model.Joint( joint ).turn *=
			idAngles( ( 1.0f - glad ) * 14.0f, 0.0f, 0.0f ).ToMat3();
	}
}
