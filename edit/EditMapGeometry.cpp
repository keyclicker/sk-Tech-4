// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <numbers>

#include "precompiled.h"

#include "EditMap.h"
#include "EditReferences.h"

/*
==============================================================================

    The part of idEditMap that knows where things are

==============================================================================
*/

/*
================
idEditMap::Axis

The game turns the model of an entity by "rotation". With brushes "angle" is
the direction a mover goes, so it is not a rotation here
================
*/
idMat3 idEditMap::Axis( int entity ) const {
	idDict dict;

	if ( entity != 0 && HasKey( entity, "rotation" ) ) {
		dict.Set(
			"rotation", std::string( Value( entity, "rotation" ) ).c_str() );
	}
	return dict.GetMatrix( "rotation" );
}

idEditTransform idEditMap::ToWorld( int entity ) const {
	return idEditTransform::FromAxis( Axis( entity ), Origin( entity ) );
}

/*
================
idEditMap::MaterialToken

How the file has it, without quotes
================
*/
editResult_t<std::string> idEditMap::MaterialToken(
	std::string_view material ) const {
	constexpr std::string_view PREFIX = "textures/";

	if ( material.empty()
		|| material.find_first_of( std::string_view( "\"\n\r\0", 4 ) )
			!= std::string_view::npos ) {
		return EditFail( EDIT_INVALID_PARAMETER,
			"a material can't be empty, or have quotes or line ends in it" );
	}
	if ( version >= 2.0f ) {
		return std::string( material );
	}
	if ( !material.starts_with( PREFIX ) ) {
		return EditFail( EDIT_NOT_SUPPORTED,
			"a map before version 2 can only have materials in textures/",
			name );
	}
	return std::string( material.substr( PREFIX.size() ) );
}

/*
================
DefectError
================
*/
static std::unexpected<editError_t> DefectError( const editDefect_t &defect ) {
	return EditFail( EDIT_INVALID_PARAMETER,
		defect.message
			+ ( defect.side == -1
					? ""
					: ", side " + std::to_string( defect.side ) ) );
}

static bool IsFinite( const float *numbers, int count ) {
	return std::all_of( numbers, numbers + count,
		[]( float number ) { return std::isfinite( number ); } );
}

/*
================
idEditMap::PrepareBrush

From names of materials to what the file has. Fails for what can't be there
================
*/
editResult_t<void> idEditMap::PrepareBrush(
	editBrush_t &brush, bool checkPlanes ) const {
	if ( checkPlanes ) {
		if ( const auto defects = EditBrush_Check( brush ); !defects.empty() ) {
			return DefectError( defects.front() );
		}
	}

	for ( editSide_t &side : brush.sides ) {
		editResult_t<std::string> material = MaterialToken( side.material );
		if ( !material ) {
			return std::unexpected( std::move( material.error() ) );
		}
		side.material = std::move( *material );

		if ( !IsFinite( side.plane.ToFloatPtr(), 4 )
			|| !IsFinite( side.texture[0].ToFloatPtr(), 3 )
			|| !IsFinite( side.texture[1].ToFloatPtr(), 3 ) ) {
			return EditFail(
				EDIT_INVALID_PARAMETER, "a number of the brush is infinite" );
		}
	}
	return {};
}

// The same, and the points of the file are in the world
editResult_t<void> idEditMap::PreparePatch(
	editPatch_t &patch, const idVec3 &origin ) const {
	if ( const auto defects = EditPatch_Check( patch ); !defects.empty() ) {
		return DefectError( defects.front() );
	}
	if ( patch.points.size()
		!= static_cast<size_t>( patch.width ) * patch.height ) {
		return EditFail( EDIT_INVALID_PARAMETER,
			"a patch needs a point for each row and column" );
	}

	editResult_t<std::string> material = MaterialToken( patch.material );
	if ( !material ) {
		return std::unexpected( std::move( material.error() ) );
	}
	patch.material = std::move( *material );

	for ( editPoint_t &point : patch.points ) {
		point.xyz += origin;
		if ( !IsFinite( point.xyz.ToFloatPtr(), 3 )
			|| !IsFinite( point.st.ToFloatPtr(), 2 ) ) {
			return EditFail(
				EDIT_INVALID_PARAMETER, "a number of the patch is infinite" );
		}
	}
	return {};
}

editResult_t<int> idEditMap::AddBrush( int entity, const editBrush_t &brush ) {
	editBrush_t inFile = brush;

	return PrepareBrush( inFile, true ).and_then( [&] {
		return AddPrimitives(
			entity, std::vector{ EditBrush_ToText( inFile ) } );
	} );
}

editResult_t<int> idEditMap::AddPatch( int entity, const editPatch_t &patch ) {
	editPatch_t inFile = patch;

	return PreparePatch( inFile, Origin( entity ) ).and_then( [&] {
		return AddPrimitives(
			entity, std::vector{ EditPatch_ToText( inFile ) } );
	} );
}

/*
==============================================================================

    Transformations

==============================================================================
*/

/*
================
idEditMap::TransformHunks

Add the hunks that put a primitive somewhere else
================
*/
editResult_t<void> idEditMap::TransformHunks( int entity, int primitive,
	const editPlacement_t &placement, editHunks_t &hunks ) const {
	const std::string_view   primitiveText = PrimitiveText( entity, primitive );
	const mapPrimitiveBody_t body = Body( primitiveText );

	std::optional<editHunks_t> transformed =
		EditPrimitive_Transform( primitiveText, body, placement );
	if ( transformed ) {
		const size_t begin = PrimitiveOffset( entity, primitive );

		for ( editHunk_t &hunk : *transformed ) {
			hunk.offset += begin;
			hunks.push_back( std::move( hunk ) );
		}
		return {};
	}
	if ( placement.lockTexture && !body.IsPatch() && !body.HasMatrix() ) {
		return EditFail( EDIT_NOT_SUPPORTED,
			"primitive " + std::to_string( primitive )
				+ " is a brush of Quake, its textures can't be locked",
			name );
	}
	return EditFail( EDIT_INVALID_PARAMETER,
		"primitive " + std::to_string( primitive )
			+ " would leave the range of numbers",
		name );
}

/*
================
Unique
================
*/
static std::vector<int> Unique( std::span<const int> which ) {
	std::vector<int> once;

	for ( const int index : which ) {
		if ( !std::ranges::contains( once, index ) ) {
			once.push_back( index );
		}
	}
	return once;
}

static std::unexpected<editError_t> FlatError() {
	return EditFail( EDIT_INVALID_PARAMETER,
		"the transformation makes everything flat, no scale can be 0" );
}

editResult_t<int> idEditMap::MovePrimitives(
	int from, std::span<const int> which, int to ) {
	const std::vector<int> moved = Unique( which );

	editResult_t<void> found = CheckEntity( from );
	if ( found ) {
		found = CheckEntity( to );
	}
	for ( const int primitive : moved ) {
		if ( found ) {
			found = CheckPrimitive( from, primitive );
		}
	}
	if ( found && from == to ) {
		found = EditFail( EDIT_INVALID_PARAMETER,
			"the brushes are in this entity already", name );
	}
	if ( !found ) {
		return std::unexpected( std::move( found.error() ) );
	}

	const idEditTransform newSpace = ToWorld( to );
	if ( !newSpace.CanInvert() ) {
		return EditFail( EDIT_INVALID_PARAMETER,
			"the \"rotation\" of the entity is no rotation", name );
	}
	const bool sameSpace =
		Axis( from ) == Axis( to ) && Origin( from ) == Origin( to );
	const editPlacement_t placement = {
		.local = sameSpace ? idEditTransform()
						   : ToWorld( from ).Then( newSpace.Inverse() ),
		.origin = Origin( from ),
		.newOrigin = Origin( to ),
		// nothing to lock if only the origin is another one
		.lockTexture = Axis( from ) != Axis( to ),
	};

	editHunks_t              hunks;
	std::vector<std::string> texts;

	for ( const int primitive : moved ) {
		editHunks_t transformed;
		found = TransformHunks( from, primitive, placement, transformed );
		if ( !found ) {
			return std::unexpected( std::move( found.error() ) );
		}

		const size_t length = PrimitiveText( from, primitive ).size();
		idEditText   copy{ std::string( PrimitiveText( from, primitive ) ) };
		const size_t begin = PrimitiveOffset( from, primitive );
		for ( editHunk_t &hunk : transformed ) {
			hunk.offset -= begin;
		}
		copy.Replace( transformed );

		hunks.push_back( RemoveBlock( { begin, begin + length } ) );
		texts.push_back( copy.Bytes() );
	}

	const int first = NumPrimitives( to );
	AddPrimitiveHunks( to, texts, hunks );

	if ( editResult_t<void> changed = ChangeUnsorted( std::move( hunks ) );
		!changed ) {
		return std::unexpected( std::move( changed.error() ) );
	}
	return first;
}

editResult_t<void> idEditMap::TransformPrimitives( int entity,
	std::span<const int> which, const idEditTransform &transform,
	bool lockTextures ) {
	if ( editResult_t<void> found = CheckEntity( entity ); !found ) {
		return found;
	}
	const idEditTransform toWorld = ToWorld( entity );
	if ( !transform.CanInvert() || !toWorld.CanInvert() ) {
		return FlatError();
	}

	const bool            isTurned = Axis( entity ) != mat3_identity;
	const editPlacement_t placement = {
		// without the way there and back a move stays exact
		.local = !isTurned && transform.IsMove()
			? transform
			: toWorld.Then( transform ).Then( toWorld.Inverse() ),
		.origin = Origin( entity ),
		.newOrigin = Origin( entity ),
		.lockTexture = lockTextures,
	};

	editHunks_t hunks;
	for ( const int primitive : Unique( which ) ) {
		editResult_t<void> done = CheckPrimitive( entity, primitive );

		if ( done ) {
			done = TransformHunks( entity, primitive, placement, hunks );
		}
		if ( !done ) {
			return done;
		}
	}
	return ChangeUnsorted( std::move( hunks ) );
}

/*
==============================================================================

    Keys with places and directions

==============================================================================
*/

/*
================
ReadNumbers

All of them, whatever is between
================
*/
static std::vector<double> ReadNumbers( const std::string &value ) {
	std::vector<double> numbers;
	const char         *at = value.c_str();

	while ( *at ) {
		char        *end;
		const double number = strtod( at, &end );

		if ( end == at ) {
			at++;
		} else {
			numbers.push_back( number );
			at = end;
		}
	}
	return numbers;
}

/*
================
TransformPointsIn

The points of "x y z" or of a curve, "2 ( x y z x y z )". Empty if it is
neither
================
*/
static std::string TransformPointsIn(
	std::string_view value, const idEditTransform &transform ) {
	const size_t open = value.find( '(' );
	std::string  text;

	if ( open != std::string_view::npos ) {
		text = std::string( value.substr( 0, open ) ) + "( ";
		value.remove_prefix( open + 1 );
	}

	std::vector<double> numbers = ReadNumbers( std::string( value ) );
	if ( numbers.empty() || numbers.size() % 3 != 0 ) {
		return {};
	}
	for ( size_t i = 0; i < numbers.size(); i += 3 ) {
		const editVector_t point =
			transform.Point( { numbers[i], numbers[i + 1], numbers[i + 2] } );
		std::ranges::copy( point, numbers.begin() + i );
	}

	text += EditText_Numbers( numbers );
	return open == std::string_view::npos ? text : text + " )";
}

/*
================
TurnDirection

An angle of the game: degrees, or -1 for up and -2 for down. Nothing if the
new direction is none that it can write
================
*/
static std::optional<double> TurnDirection(
	double angle, const idEditTransform &transform ) {
	constexpr double EPSILON = 1e-5;

	editVector_t direction = { 0.0, 0.0, angle == -1.0 ? 1.0 : -1.0 };
	if ( angle != -1.0 && angle != -2.0 ) {
		direction =
			idEditTransform::Rotate( idVec3( 0, 0, 1 ), angle, vec3_zero )
				.Direction( { 1.0, 0.0, 0.0 } );
	}
	direction = transform.Direction( direction );

	const double flat = std::hypot( direction[0], direction[1] );
	const double up = direction[2];
	if ( flat < EPSILON * std::fabs( up ) ) {
		return up > 0.0 ? -1.0 : -2.0;
	}
	if ( std::fabs( up ) > EPSILON * flat ) {
		return std::nullopt;
	}

	double degrees =
		std::atan2( direction[1], direction[0] ) * ( 180.0 / std::numbers::pi );
	degrees = std::round( degrees * 1e4 ) / 1e4;
	return degrees < 0.0 ? degrees + 360.0 : degrees;
}

/*
================
idEditMap::TurnHunks

The keys of an entity that say how it is turned
================
*/
void idEditMap::TurnHunks(
	int entity, const idEditTransform &transform, editHunks_t &hunks ) const {
	const auto turnedAxis = [&]( const idMat3 &axis ) {
		std::array<double, 9> numbers;

		for ( int i = 0; i < 3; i++ ) {
			const editVector_t row =
				transform.Direction( EditVector( axis[i] ) );
			for ( int j = 0; j < 3; j++ ) {
				numbers[i * 3 + j] = std::fabs( row[j] ) < 1e-7 ? 0.0 : row[j];
			}
		}
		return EditText_Numbers( numbers );
	};
	const auto turnDirection = [&]( const char *key ) {
		if ( !HasKey( entity, key ) ) {
			return;
		}
		const double angle =
			atof( std::string( Value( entity, key ) ).c_str() );
		const std::optional<double> turned = TurnDirection( angle, transform );

		if ( turned && *turned != angle ) {
			SetKeyHunk( entity, key,
				EditText_Numbers( std::span( &*turned, 1 ) ), hunks );
		}
	};

	if ( transform.IsRotation() && HasKey( entity, "light_rotation" ) ) {
		idDict dict;
		dict.Set( "rotation",
			std::string( Value( entity, "light_rotation" ) ).c_str() );
		SetKeyHunk( entity, "light_rotation",
			turnedAxis( dict.GetMatrix( "rotation" ) ), hunks );
	}

	turnDirection( "movedir" );

	const bool hasBrushes = NumPrimitives( entity ) > 0;
	if ( HasKey( entity, "rotation" ) ) {
		if ( transform.IsRotation() ) {
			SetKeyHunk(
				entity, "rotation", turnedAxis( Axis( entity ) ), hunks );
		}
		return;
	}
	if ( hasBrushes ) {
		turnDirection( "angle" );
		return;
	}
	if ( !transform.IsRotation() ) {
		return;
	}

	// a yaw stays one as long as it can. Without a key it is 0
	const std::string value( Value( entity, "angle" ) );
	const double      yaw = atof( value.c_str() );
	if ( const std::optional<double> turned = TurnDirection( yaw, transform );
		turned && *turned >= 0.0
		&& transform.Direction( { 0.0, 0.0, 1.0 } )[2] > 1.0 - 1e-9 ) {
		if ( *turned != yaw ) {
			SetKeyHunk( entity, "angle",
				EditText_Numbers( std::span( &*turned, 1 ) ), hunks );
		}
		return;
	}
	if ( yaw == -1.0 || yaw == -2.0 ) {
		turnDirection( "angle" );
		return;
	}
	SetKeyHunk( entity, "rotation",
		turnedAxis(
			idAngles( 0.0f, static_cast<float>( yaw ), 0.0f ).ToMat3() ),
		hunks );
	RemoveKeyHunks( entity, "angle", hunks );
}

editResult_t<void> idEditMap::TransformEntities( std::span<const int> which,
	const idEditTransform &transform, bool lockTextures ) {
	if ( !transform.CanInvert() ) {
		return FlatError();
	}

	editHunks_t hunks;
	for ( const int entity : Unique( which ) ) {
		if ( editResult_t<void> found = CheckEntity( entity ); !found ) {
			return found;
		}

		const bool hasBrushes = NumPrimitives( entity ) > 0;
		idVec3     newOrigin = Origin( entity );

		if ( entity != 0 ) {
			// brushes without an origin are in the world, and stay so
			if ( HasKey( entity, "origin" ) || HasKey( entity, "rotation" )
				|| !hasBrushes ) {
				const editVector_t moved =
					transform.Point( EditVector( newOrigin ) );
				const std::string value = EditText_Numbers( moved );

				// as the text has it, brushes are relative to that
				for ( int i = 0; i < 3; i++ ) {
					newOrigin[i] = static_cast<float>( moved[i] );
				}
				if ( newOrigin != Origin( entity ) ) {
					SetKeyHunk( entity, "origin", value, hunks );
				}
			}

			const editKeys_t places = Keys( entity );
			for ( size_t i = 0; i < places.size(); i++ ) {
				const auto &[key, value] = places[i];
				// of equal keys the last one counts
				const bool isRepeated = std::any_of( places.begin() + i + 1,
					places.end(), [&]( const auto &other ) {
						return EditText_Equal( other.first, key );
					} );

				if ( !isRepeated
					&& ( EditText_Equal( key, "light_origin" )
						|| EditText_Equal( key.substr( 0, 6 ), "curve_" ) ) ) {
					if ( const std::string moved =
							 TransformPointsIn( value, transform );
						!moved.empty() ) {
						SetKeyHunk( entity, key, moved, hunks );
					}
				}
			}
			if ( !transform.IsMove() ) {
				TurnHunks( entity, transform, hunks );
			}
		}
		if ( !hasBrushes ) {
			continue;
		}

		// what "rotation" does already is not done to the brushes
		const idEditTransform turn =
			idEditTransform::FromAxis( Axis( entity ), vec3_origin );
		const bool byKey = entity != 0 && transform.IsRotation()
			&& HasKey( entity, "rotation" );
		const idEditTransform newSpace =
			turn.Then( idEditTransform::Move( newOrigin ) );
		if ( !newSpace.CanInvert() ) {
			return EditFail( EDIT_INVALID_PARAMETER,
				"the \"rotation\" of the entity is no rotation", name );
		}

		// how far the brushes move beyond the origin, exactly 0 if they don't
		idEditTransform local;
		if ( transform.IsMove() && Axis( entity ) == mat3_identity ) {
			if ( newOrigin == Origin( entity ) ) {
				local = transform;
			}
		} else if ( !byKey ) {
			local = turn.Then( idEditTransform::Move( Origin( entity ) ) )
						.Then( transform )
						.Then( newSpace.Inverse() );
		}

		const editPlacement_t placement = {
			.local = local,
			.origin = Origin( entity ),
			.newOrigin = newOrigin,
			.lockTexture = lockTextures,
		};
		for ( int i = 0; i < NumPrimitives( entity ); i++ ) {
			if ( editResult_t<void> done =
					 TransformHunks( entity, i, placement, hunks );
				!done ) {
				return done;
			}
		}
	}
	return ChangeUnsorted( std::move( hunks ) );
}

editResult_t<void> idEditMap::SetOrigin( int entity, const idVec3 &origin ) {
	if ( editResult_t<void> found = CheckEntity( entity ); !found ) {
		return found;
	}
	if ( entity == 0 ) {
		return EditFail(
			EDIT_INVALID_PARAMETER, "the world has no origin", name );
	}
	if ( !IsFinite( origin.ToFloatPtr(), 3 ) ) {
		return EditFail( EDIT_INVALID_PARAMETER, "the origin is infinite" );
	}

	const idEditTransform oldSpace = ToWorld( entity );
	const idEditTransform newSpace =
		idEditTransform::FromAxis( Axis( entity ), origin );
	if ( !newSpace.CanInvert() ) {
		return EditFail( EDIT_INVALID_PARAMETER,
			"the \"rotation\" of the entity is no rotation", name );
	}

	const bool            isTurned = Axis( entity ) != mat3_identity;
	const editPlacement_t placement = {
		.local = isTurned ? oldSpace.Then( newSpace.Inverse() )
						  : idEditTransform::Move( Origin( entity ) - origin ),
		.origin = Origin( entity ),
		.newOrigin = origin,
		.lockTexture = isTurned,
	};

	editHunks_t                 hunks;
	const std::array<double, 3> numbers = EditVector( origin );
	SetKeyHunk( entity, "origin", EditText_Numbers( numbers ), hunks );

	for ( int i = 0; i < NumPrimitives( entity ); i++ ) {
		if ( editResult_t<void> done =
				 TransformHunks( entity, i, placement, hunks );
			!done ) {
			return done;
		}
	}
	return ChangeUnsorted( std::move( hunks ) );
}

/*
==============================================================================

    Sides

==============================================================================
*/

editResult_t<void> idEditMap::SetMaterial(
	int entity, int primitive, int side, std::string_view material ) {
	if ( editResult_t<void> found = CheckPrimitive( entity, primitive );
		!found ) {
		return found;
	}
	editResult_t<std::string> token = MaterialToken( material );
	if ( !token ) {
		return std::unexpected( std::move( token.error() ) );
	}
	const mapPrimitiveBody_t body = Body( PrimitiveText( entity, primitive ) );
	if ( side < -1 || side >= static_cast<int>( body.faces.size() ) ) {
		return EditFail( EDIT_NOT_FOUND,
			"there is no side " + std::to_string( side ), name );
	}

	const size_t begin = PrimitiveOffset( entity, primitive );
	editHunks_t  hunks;
	const auto   set = [&]( const mapRange_t &range ) {
        const std::string_view old =
            range.In( PrimitiveText( entity, primitive ) );

        if ( EditText_Unquoted( old ) != *token ) {
            hunks.push_back( Hunk( begin + range.begin, begin + range.end,
				  "\"" + *token + "\"" ) );
        }
	};

	if ( body.IsPatch() ) {
		set( body.material );
	}
	for ( int i = 0; i < static_cast<int>( body.faces.size() ); i++ ) {
		if ( side == -1 || side == i ) {
			set( body.faces[i].material );
		}
	}
	return Change( std::move( hunks ) );
}

editResult_t<void> idEditMap::SetTexture(
	int entity, int primitive, int side, const idVec3 texture[2] ) {
	if ( editResult_t<void> found = CheckPrimitive( entity, primitive );
		!found ) {
		return found;
	}
	const mapPrimitiveBody_t body = Body( PrimitiveText( entity, primitive ) );
	if ( !body.HasMatrix() || body.IsPatch() ) {
		return EditFail( EDIT_NOT_SUPPORTED,
			"only a side of a brush has a texture matrix, and not in the "
			"format of Quake",
			name );
	}
	if ( side < -1 || side >= static_cast<int>( body.faces.size() ) ) {
		return EditFail( EDIT_NOT_FOUND,
			"there is no side " + std::to_string( side ), name );
	}
	if ( !IsFinite( texture[0].ToFloatPtr(), 3 )
		|| !IsFinite( texture[1].ToFloatPtr(), 3 ) ) {
		return EditFail( EDIT_INVALID_PARAMETER, "the matrix is infinite" );
	}

	const size_t begin = PrimitiveOffset( entity, primitive );
	editHunks_t  hunks;

	for ( int i = 0; i < static_cast<int>( body.faces.size() ); i++ ) {
		if ( side != -1 && side != i ) {
			continue;
		}
		for ( int j = 0; j < 6; j++ ) {
			NumberHunk(
				begin, body.faces[i].matrix[j], texture[j / 3][j % 3], hunks );
		}
	}
	return Change( std::move( hunks ) );
}

/*
==============================================================================

    All of a brush or a patch

==============================================================================
*/

/*
================
idEditMap::NumberHunk
================
*/
void idEditMap::NumberHunk( size_t begin, const mapNumber_t &old, float number,
	editHunks_t &hunks ) const {
	if ( number != old.value ) {
		std::string spelling;
		EditText_AppendNumber( spelling, number );
		hunks.push_back(
			Hunk( begin + old.range.begin, begin + old.range.end, spelling ) );
	}
}

editResult_t<void> idEditMap::SetBrush(
	int entity, int primitive, const editBrush_t &brush ) {
	const editResult_t<editBrush_t> old = Brush( entity, primitive );
	if ( !old ) {
		return std::unexpected( old.error() );
	}
	const size_t numSides = brush.sides.size();
	const bool   isSameSize = numSides == old->sides.size();

	bool hasNewPlanes = !isSameSize;
	bool hasNewTextures = !isSameSize;
	for ( size_t i = 0; i < numSides && isSameSize; i++ ) {
		const editSide_t &from = old->sides[i];
		const editSide_t &to = brush.sides[i];

		hasNewPlanes |= from.plane != to.plane;
		hasNewTextures |= from.texture[0] != to.texture[0]
			|| from.texture[1] != to.texture[1];
	}

	editBrush_t inFile = brush;
	if ( editResult_t<void> done = PrepareBrush( inFile, hasNewPlanes );
		!done ) {
		return done;
	}

	const mapPrimitiveBody_t body = Body( PrimitiveText( entity, primitive ) );
	if ( !isSameSize || ( hasNewPlanes && body.HasPoints() )
		|| ( hasNewTextures && !body.HasMatrix() ) ) {
		return ReplacePrimitive(
			entity, primitive, EditBrush_ToText( inFile ) );
	}

	const size_t begin = PrimitiveOffset( entity, primitive );
	editHunks_t  hunks;
	for ( size_t i = 0; i < numSides; i++ ) {
		const editSide_t &side = inFile.sides[i];
		const mapFace_t  &face = body.faces[i];

		for ( int j = 0; j < 4 && hasNewPlanes; j++ ) {
			NumberHunk( begin, face.place[j], side.plane[j], hunks );
		}
		for ( int j = 0; j < 6 && hasNewTextures; j++ ) {
			NumberHunk(
				begin, face.matrix[j], side.texture[j / 3][j % 3], hunks );
		}
		if ( brush.sides[i].material != old->sides[i].material ) {
			hunks.push_back( Hunk( begin + face.material.begin,
				begin + face.material.end, "\"" + side.material + "\"" ) );
		}
	}
	return Change( std::move( hunks ) );
}

editResult_t<void> idEditMap::SetPatch(
	int entity, int primitive, const editPatch_t &patch ) {
	const editResult_t<editPatch_t> old = Patch( entity, primitive );
	if ( !old ) {
		return std::unexpected( old.error() );
	}

	editPatch_t inFile = patch;
	if ( editResult_t<void> done = PreparePatch( inFile, Origin( entity ) );
		!done ) {
		return done;
	}
	if ( patch.width != old->width || patch.height != old->height
		|| patch.horzSubdivisions != old->horzSubdivisions
		|| patch.vertSubdivisions != old->vertSubdivisions ) {
		return ReplacePrimitive(
			entity, primitive, EditPatch_ToText( inFile ) );
	}

	const mapPrimitiveBody_t body = Body( PrimitiveText( entity, primitive ) );
	const size_t             begin = PrimitiveOffset( entity, primitive );
	editHunks_t              hunks;

	if ( patch.material != old->material ) {
		hunks.push_back( Hunk( begin + body.material.begin,
			begin + body.material.end, "\"" + inFile.material + "\"" ) );
	}
	for ( size_t i = 0; i < patch.points.size(); i++ ) {
		const mapNumber_t *numbers = &body.points[i * 5];

		// the way to the origin and back is not exact
		for ( int j = 0; j < 3; j++ ) {
			if ( patch.points[i].xyz[j] != old->points[i].xyz[j] ) {
				NumberHunk( begin, numbers[j], inFile.points[i].xyz[j], hunks );
			}
		}
		for ( int j = 0; j < 2; j++ ) {
			NumberHunk( begin, numbers[3 + j], inFile.points[i].st[j], hunks );
		}
	}
	return Change( std::move( hunks ) );
}
