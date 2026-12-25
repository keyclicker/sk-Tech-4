#include <algorithm>
#include <map>
#include <numeric>

#include "../../edit/precompiled.h"

#include "../../edit/EditHistory.h"
#include "../../edit/EditMap.h"
#include "../../edit/EditMapCheck.h"
#include "../../edit/EditPatchShape.h"
#include "../../edit/EditShape.h"
#include "../../edit/EditTexture.h"
#include "../Test.h"
#include "MapCompare.h"

/*
==============================================================================

    Brushes and patches in the world: moves, turns, textures, new ones

==============================================================================
*/

// A corner of a side, or a point of a patch, and its place in the texture
struct corner_t {
	int          side;
	editVector_t xyz;
	double       st[2];
};

/*
================
CornersOf

Where the engine draws a primitive, in the world
================
*/
static std::vector<corner_t> CornersOf(
	const idEditMap &map, int entity, int primitive ) {
	std::vector<corner_t> corners;
	const idVec3          origin = map.Origin( entity );

	idDict dict;
	if ( map.HasKey( entity, "rotation" ) ) {
		dict.Set( "rotation",
			std::string( map.Value( entity, "rotation" ) ).c_str() );
	}
	const idEditTransform toWorld =
		idEditTransform::FromAxis( dict.GetMatrix( "rotation" ), origin );

	if ( map.IsPatch( entity, primitive ) ) {
		const editPatch_t patch = *map.Patch( entity, primitive );
		for ( const editPoint_t &point : patch.points ) {
			corners.push_back( { 0, toWorld.Point( EditVector( point.xyz ) ),
				{ point.st.x, point.st.y } } );
		}
		return corners;
	}

	const editBrush_t brush = *map.Brush( entity, primitive );
	const auto        windings = EditBrush_Windings( brush );

	for ( size_t i = 0; i < windings.size(); i++ ) {
		const editSide_t &side = brush.sides[i];
		idVec3            axes[2];
		idMapBrushSide::ComputeAxisBase(
			side.plane.Normal(), axes[0], axes[1] );

		for ( int j = 0; j < windings[i].GetNumPoints(); j++ ) {
			const idVec3 local = windings[i][j].ToVec3();
			corner_t    &corner = corners.emplace_back();

			corner.side = static_cast<int>( i );
			corner.xyz = toWorld.Point( EditVector( local ) );
			for ( int k = 0; k < 2; k++ ) {
				// as idMapBrushSide::GetTextureVectors
				corner.st[k] =
					side.texture[k][0] * ( axes[0] * ( local + origin ) )
					+ side.texture[k][1] * ( axes[1] * ( local + origin ) )
					+ side.texture[k][2];
			}
		}
	}
	return corners;
}

/*
================
SameCorners

Whether they are those from before, transformed. In any order: a winding starts
anywhere, and a mirror turns it around. They are cut from a polygon as large as
the world in floats, so they are off by a tenth
================
*/
static bool SameCorners( const std::vector<corner_t> &before,
	const idEditTransform &transform, const std::vector<corner_t> &after,
	bool sameTexture ) {
	const auto isNear = [&]( const corner_t &a, const corner_t &b ) {
		const editVector_t moved = transform.Point( a.xyz );

		for ( int i = 0; i < 3; i++ ) {
			if ( std::fabs( moved[i] - b.xyz[i] ) > 0.25 ) {
				return false;
			}
		}
		return a.side == b.side
			&& ( !sameTexture
				|| ( std::fabs( a.st[0] - b.st[0] ) < 0.01
					&& std::fabs( a.st[1] - b.st[1] ) < 0.01 ) );
	};

	return !before.empty() && before.size() == after.size()
		&& std::ranges::all_of( before, [&]( const corner_t &corner ) {
			   return std::ranges::any_of( after, [&]( const corner_t &other ) {
				   return isNear( corner, other );
			   } );
		   } );
}

// a wedge, whose sides look into odd directions
static editBrush_t Wedge() {
	editBrush_t brush = EditBrush_Box(
		idBounds( idVec3( -32, -16, 0 ), idVec3( 32, 48, 40 ) ), "textures/a" );
	idPlane slope;

	slope.SetNormal( idVec3( 0.6f, 0.48f, 0.64f ) );
	slope.FitThroughPoint( idVec3( 4, 5, 20 ) );
	brush.sides.push_back( EditSide( slope, "textures/slope" ) );

	for ( editSide_t &side : brush.sides ) {
		side.texture[0].Set( 0.02f, 0.003f, 0.25f );
		side.texture[1].Set( -0.004f, 0.01f, -1.5f );
	}
	return brush;
}

static editPatch_t Sheet() {
	editPatch_t patch = { .material = "textures/p", .width = 3, .height = 5 };

	for ( int i = 0; i < patch.width; i++ ) {
		for ( int j = 0; j < patch.height; j++ ) {
			patch.points.push_back( { idVec3( i * 16, j * 8, i * j ),
				idVec2( i * 0.5f, j * 0.25f ) } );
		}
	}
	return patch;
}

// the world, a door with an origin and one that is turned, a light
static std::unique_ptr<idEditMap> MakeRoom() {
	auto map = MakeMap(
		"Version 2\n{\n\"classname\" \"worldspawn\"\n}\n"
		"{\n\"classname\" \"func_door\"\n\"name\" \"door\"\n"
		"\"origin\" \"100 200 300\"\n\"angle\" \"90\"\n}\n"
		"{\n\"classname\" \"func_static\"\n\"name\" \"turned\"\n"
		"\"origin\" \"-64 0 32\"\n\"rotation\" \"0 1 0 -1 0 0 0 0 1\"\n}\n"
		"{\n\"classname\" \"light\"\n\"name\" \"light\"\n"
		"\"origin\" \"1 2 3\"\n\"light_origin\" \"4 5 6\"\n}\n" );

	for ( int i = 0; i < 3; i++ ) {
		CHECK( map->AddBrush( i, Wedge() ) == 0 );
		CHECK( map->AddPatch( i, Sheet() ) == 1 );
	}
	return map;
}

static std::vector<idEditTransform> Transforms() {
	const idVec3 about( 8, -24, 100 );

	return {
		idEditTransform::Move( idVec3( 16, -8, 0.5f ) ),
		idEditTransform::Rotate( idVec3( 0, 0, 1 ), 90, about ),
		idEditTransform::Rotate( idVec3( 1, 0, 0 ), -90, about ),
		idEditTransform::Rotate( idVec3( 1, 2, 3 ), 33, about ),
		idEditTransform::Mirror( 0, about ),
		idEditTransform::Mirror( 2, about ),
		idEditTransform::Scale( idVec3( 2, 0.5f, 1.25f ), about ),
		idEditTransform::Scale( idVec3( 2, 0.5f, 1 ), about )
			.Then( idEditTransform::Rotate( idVec3( 1, 1, 0 ), 45, about ) ),
	};
}

TEST( geometry, Transform ) {
	const auto turn =
		idEditTransform::Rotate( idVec3( 0, 0, 1 ), 90, idVec3( 1, 0, 0 ) );
	CHECK( turn.Point( { 2, 0, 5 } ) == ( editVector_t{ 1, 1, 5 } ) );
	CHECK( turn.IsRotation() && !turn.IsMove() && !turn.IsMirror() );
	CHECK( turn.Then( turn.Inverse() ).IsIdentity() );
	CHECK( idEditTransform::Mirror( 1, vec3_origin ).IsMirror() );
	CHECK( !idEditTransform::Mirror( 1, vec3_origin ).IsRotation() );
	CHECK(
		!idEditTransform::Scale( idVec3( 1, 0, 1 ), vec3_origin ).CanInvert() );

	// as the engine turns with the same angle
	const editVector_t ours =
		idEditTransform::Rotate( idVec3( 0, 0, 1 ), 30, vec3_origin )
			.Point( { 1, 2, 3 } );
	const idVec3 engine =
		idVec3( 1, 2, 3 ) * idAngles( 0.0f, 30.0f, 0.0f ).ToMat3();
	for ( int i = 0; i < 3; i++ ) {
		CHECK_NEAR( ours[i], engine[i], 1e-5 );
	}
}

TEST( geometry, Primitives ) {
	for ( const idEditTransform &transform : Transforms() ) {
		for ( int entity = 0; entity < 3; entity++ ) {
			const auto map = MakeRoom();
			const auto brush = CornersOf( *map, entity, 0 );
			const auto patch = CornersOf( *map, entity, 1 );
			const auto texture = map->Brush( entity, 0 )->sides[6].texture[0];

			CHECK( map->TransformPrimitives(
				entity, std::vector{ 0, 1 }, transform ) );
			CHECK( SameCorners(
				brush, transform, CornersOf( *map, entity, 0 ), true ) );
			CHECK( SameCorners(
				patch, transform, CornersOf( *map, entity, 1 ), true ) );
			CHECK( EditMap_Check( *map ).empty() );
			CheckSameAsMapFile( *map );

			// back again, and the textures stay in the world
			CHECK( map->TransformPrimitives(
				entity, std::vector{ 0, 1 }, transform.Inverse() ) );
			CHECK( SameCorners( brush, idEditTransform(),
				CornersOf( *map, entity, 0 ), true ) );
			const auto kept = map->Brush( entity, 0 )->sides[6].texture[0];
			CHECK( map->TransformPrimitives(
				entity, std::vector{ 0 }, transform, false ) );
			CHECK( SameCorners(
				brush, transform, CornersOf( *map, entity, 0 ), false ) );
			CHECK( map->Brush( entity, 0 )->sides[6].texture[0] == kept );
			CHECK( kept.Compare( texture, 0.001f ) );
		}
	}
}

TEST( geometry, Entities ) {
	for ( const idEditTransform &transform : Transforms() ) {
		const auto map = MakeRoom();
		const auto numKeys = map->Keys( 1 ).size();

		std::vector<corner_t> before[3][2];
		for ( int i = 0; i < 3; i++ ) {
			before[i][0] = CornersOf( *map, i, 0 );
			before[i][1] = CornersOf( *map, i, 1 );
		}

		CHECK(
			map->TransformEntities( std::vector{ 0, 1, 2, 3, 1 }, transform ) );
		for ( int i = 0; i < 3; i++ ) {
			// The texture of an entity that turns goes with the model, but
			// the origin, which the texture starts from, is not turned
			CHECK( SameCorners(
				before[i][0], transform, CornersOf( *map, i, 0 ), true ) );
			CHECK( SameCorners(
				before[i][1], transform, CornersOf( *map, i, 1 ), true ) );
		}
		CHECK_EQ( map->Keys( 1 ).size(), numKeys );
		CHECK( EditMap_Check( *map ).empty() );
		CheckSameAsFresh( *map );
		CheckSameAsMapFile( *map );
	}
}

TEST( geometry, Keys ) {
	const auto turn = []( float degrees, const idVec3 &axis ) {
		return idEditTransform::Rotate( axis, degrees, vec3_origin );
	};
	const idVec3 up( 0, 0, 1 );
	const idVec3 side( 1, 0, 0 );

	const auto map = MakeRoom();

	// a door goes the other way, and up when it is laid on its side
	CHECK( map->TransformEntities( std::vector{ 1 }, turn( 45, up ) ) );
	CHECK( map->Value( 1, "angle" ) == "135" );
	CHECK( map->TransformEntities( std::vector{ 1 }, turn( -45, up ) ) );
	CHECK( map->Value( 1, "angle" ) == "90" );
	CHECK( map->TransformEntities( std::vector{ 1 }, turn( 90, side ) ) );
	CHECK( map->Value( 1, "angle" ) == "-1" );
	CHECK( !map->HasKey( 1, "rotation" ) );
	CHECK( map->TransformEntities(
		std::vector{ 1 }, idEditTransform::Mirror( 2, vec3_origin ) ) );
	CHECK( map->Value( 1, "angle" ) == "-2" );

	// a light has no brushes
	CHECK( map->TransformEntities( std::vector{ 3 }, turn( 90, up ) ) );
	CHECK( map->Value( 3, "origin" ) == "-2 1 3" );
	CHECK( map->Value( 3, "light_origin" ) == "-5 4 6" );
	CHECK( map->Value( 3, "angle" ) == "90" );
	CHECK( map->TransformEntities( std::vector{ 3 }, turn( 90, side ) ) );
	CHECK( !map->HasKey( 3, "angle" ) );
	CHECK( map->Value( 3, "rotation" ) == "0 0 1 -1 0 0 0 -1 0" );

	// what is turned already
	CHECK( map->TransformEntities( std::vector{ 2 }, turn( 90, up ) ) );
	CHECK( map->Value( 2, "rotation" ) == "-1 0 0 0 -1 0 0 0 1" );

	// a curve, and an entity without a place
	CHECK( map->SetKey( 3, "curve_NURBS", "2 ( 0 0 0  1 2 3 )" ) );
	CHECK( map->RemoveKey( 3, "origin" ) );
	CHECK( map->TransformEntities(
		std::vector{ 3 }, idEditTransform::Move( idVec3( 1, 0.5f, -1 ) ) ) );
	CHECK( map->Value( 3, "curve_NURBS" ) == "2 ( 1 0.5 -1 2 2.5 2 )" );
	CHECK( map->Value( 3, "origin" ) == "1 0.5 -1" );

	// flat
	const std::string bytes = map->Text().Bytes();
	const auto        flat = map->TransformEntities( std::vector{ 1 },
			   idEditTransform::Scale( idVec3( 1, 1, 0 ), vec3_origin ) );
	CHECK( !flat && flat.error().code == EDIT_INVALID_PARAMETER );
	CHECK( map->Text().Bytes() == bytes );
}

TEST( geometry, Origin ) {
	const auto map = MakeRoom();

	for ( const int entity : { 1, 2 } ) {
		const auto brush = CornersOf( *map, entity, 0 );
		const auto patch = CornersOf( *map, entity, 1 );
		const auto patchText = std::string( map->PrimitiveText( entity, 1 ) );

		CHECK( map->SetOrigin( entity, idVec3( 7, 8.5f, -9 ) ) );
		CHECK( map->Value( entity, "origin" ) == "7 8.5 -9" );
		CHECK( SameCorners(
			brush, idEditTransform(), CornersOf( *map, entity, 0 ), true ) );
		CHECK( SameCorners(
			patch, idEditTransform(), CornersOf( *map, entity, 1 ), true ) );

		// points are in the world already
		CHECK( entity == 2 || map->PrimitiveText( entity, 1 ) == patchText );
	}
	CHECK( !map->SetOrigin( 0, idVec3( 1, 1, 1 ) ) );
	CheckSameAsMapFile( *map );
}

TEST( geometry, MoveBetween ) {
	const auto map = MakeRoom();
	const auto start = map->Text().Bytes();

	idEditHistory history;
	history.Attach( *map );

	int from = 0;
	for ( const int to : { 1, 2, 0 } ) {
		const auto brush = CornersOf( *map, from, 0 );
		const auto patch = CornersOf( *map, from, 1 );
		const int  first = map->NumPrimitives( to );

		CHECK( map->MovePrimitives( from, std::vector{ 0, 1 }, to ) == first );
		CHECK( SameCorners(
			brush, idEditTransform(), CornersOf( *map, to, first ), true ) );
		CHECK( SameCorners( patch, idEditTransform(),
			CornersOf( *map, to, first + 1 ), true ) );
		CheckSameAsFresh( *map );
		CheckSameAsMapFile( *map );
		from = to;
	}
	CHECK( !map->MovePrimitives( 0, std::vector{ 0 }, 0 ) );
	CHECK( !map->MovePrimitives( 0, std::vector{ 9 }, 1 ) );

	while ( history.Undo() ) {}
	CHECK( map->Text().Bytes() == start );
}

TEST( geometry, Spelling ) {
	const std::string box =
		"{\n brushDef3\n {\n"
		"  ( 0 0 1 -64.00 ) ( ( 0.0156250 0 0 ) ( 0 .015625 0 ) ) \"a\" 0 0 0\n"
		"  ( 1 -0 0 -8.0 ) ( ( 0.0156250 0 0 ) ( 0 .015625 0 ) ) \"a\" 0 0 0\n"
		" }\n}";
	const auto map = MakeMap( "Version 2\n{\n" + box + "\n}\n" );

	CHECK( map->TransformPrimitives( 0, std::vector{ 0 },
		idEditTransform::Move( idVec3( 0, 0, 16 ) ), false ) );

	std::string expected = box;
	expected.replace( expected.find( "-64.00" ), 6, "-80" );
	CHECK( map->PrimitiveText( 0, 0 ) == expected );

	CHECK( map->TransformPrimitives(
		0, std::vector{ 0 }, idEditTransform(), true ) );
	CHECK( map->PrimitiveText( 0, 0 ) == expected );
}

TEST( geometry, OldFormats ) {
	const auto map = MakeMap(
		"Version 1\n{\n\"classname\" \"worldspawn\"\n}\n"
		"{\n\"origin\" \"64 0 0\"\n{\nbrushDef\n{\n"
		"( 0 0 8 ) ( 0 8 8 ) ( 8 0 8 ) ( ( .02 0 0 ) ( 0 .02 0 ) ) a 0 0 0\n"
		"( 0 0 0 ) ( 8 0 0 ) ( 0 8 0 ) ( ( .02 0 0 ) ( 0 .02 0 ) ) a 0 0 0\n"
		"( 0 0 0 ) ( 0 8 0 ) ( 0 0 8 ) ( ( .02 0 0 ) ( 0 .02 0 ) ) a 0 0 0\n"
		"( 8 0 0 ) ( 8 0 8 ) ( 8 8 0 ) ( ( .02 0 0 ) ( 0 .02 0 ) ) a 0 0 0\n"
		"( 0 0 0 ) ( 0 0 8 ) ( 8 0 0 ) ( ( .02 0 0 ) ( 0 .02 0 ) ) a 0 0 0\n"
		"( 0 8 0 ) ( 8 8 0 ) ( 0 8 8 ) ( ( .02 0 0 ) ( 0 .02 0 ) ) a 0 0 0\n"
		"}\n}\n{\n( 0 0 8 ) ( 0 8 8 ) ( 8 0 8 ) a 0 0 0 1 1 0 0 0\n}\n}\n" );

	for ( const idEditTransform &transform : Transforms() ) {
		const auto before = CornersOf( *map, 1, 0 );

		CHECK( map->TransformPrimitives( 1, std::vector{ 0 }, transform ) );
		CHECK(
			SameCorners( before, transform, CornersOf( *map, 1, 0 ), true ) );
		CHECK( map->TransformEntities( std::vector{ 0 }, transform ) );
		CheckSameAsMapFile( *map );
	}

	// no matrix that could keep the texture
	const auto quake = map->TransformPrimitives(
		1, std::vector{ 1 }, idEditTransform::Move( idVec3( 1, 0, 0 ) ) );
	CHECK( !quake && quake.error().code == EDIT_NOT_SUPPORTED );
	CHECK( map->TransformPrimitives( 1, std::vector{ 1 },
		idEditTransform::Move( idVec3( 1, 0, 0 ) ), false ) );

	// materials have no "textures/" here
	CHECK( map->Brush( 1, 0 )->sides[0].material == "textures/a" );
	CHECK( map->SetMaterial( 1, 0, 0, "textures/b" ) );
	CHECK( map->Brush( 1, 0 )->sides[0].material == "textures/b" );
	CHECK( map->PrimitiveText( 1, 0 ).contains( "\"b\"" ) );
	CHECK( !map->SetMaterial( 1, 0, 0, "models/b" ) );
}

TEST( geometry, Sides ) {
	const auto map = MakeRoom();

	CHECK( map->SetMaterial( 0, 0, 2, "textures/new" ) );
	CHECK( map->Brush( 0, 0 )->sides[2].material == "textures/new" );
	CHECK( map->Brush( 0, 0 )->sides[1].material == "textures/a" );
	CHECK( map->SetMaterial( 0, 0, -1, "textures/all" ) );
	CHECK( map->Brush( 0, 0 )->sides[6].material == "textures/all" );
	CHECK( map->SetMaterial( 0, 1, -1, "textures/patch" ) );
	CHECK( map->Patch( 0, 1 )->material == "textures/patch" );

	const idVec3 texture[2] = { idVec3( 1, 2, 3 ), idVec3( 4, 5, 6.5f ) };
	CHECK( map->SetTexture( 0, 0, 6, texture ) );
	CHECK( map->Brush( 0, 0 )->sides[6].texture[1] == texture[1] );
	CHECK( map->Brush( 0, 0 )->sides[5].texture[1] != texture[1] );
	CheckSameAsMapFile( *map );

	CHECK( !map->SetMaterial( 0, 0, 7, "textures/new" ) );
	CHECK( !map->SetMaterial( 0, 0, 0, "a\"b" ) );
	CHECK( !map->SetTexture( 0, 1, 0, texture ) );
}

TEST( geometry, Defects ) {
	const auto codeOf = []( const editBrush_t &brush ) {
		std::string codes;
		for ( const editDefect_t &defect : EditBrush_Check( brush ) ) {
			codes += defect.code + " " + std::to_string( defect.side ) + " ";
		}
		return codes;
	};
	CHECK_EQ( codeOf( Wedge() ).c_str(), "" );

	editBrush_t brush = Wedge();
	brush.sides.erase( brush.sides.begin() + 5 );
	CHECK_EQ( codeOf( brush ).c_str(), "open-brush -1 " );

	brush = Wedge();
	brush.sides.push_back( brush.sides[2] );
	CHECK_EQ( codeOf( brush ).c_str(), "duplicate-side 2 " );

	brush = Wedge();
	brush.sides[6].plane[3] = -1000.0f;
	CHECK_EQ( codeOf( brush ).c_str(), "unused-side 6 " );

	brush = Wedge();
	brush.sides[6].plane.Zero();
	CHECK_EQ( codeOf( brush ).c_str(), "bad-plane 6 " );

	brush = Wedge();
	brush.sides[6].plane[3] = 1000.0f;
	CHECK( codeOf( brush ).ends_with( "empty-brush -1 " ) );

	// none of them gets into a map
	const auto map = MakeRoom();
	CHECK( !map->AddBrush( 0, brush ) );
	CHECK( !map->AddBrush( 0, {} ) );
	editPatch_t patch = Sheet();
	patch.points.pop_back();
	CHECK( !map->AddPatch( 0, patch ) );
	patch.width = 2;
	CHECK( !map->AddPatch( 0, patch ) );
	patch = Sheet();
	patch.points[3].xyz.x = idMath::INFINITY;
	CHECK( !map->AddPatch( 0, patch ) == std::isinf( idMath::INFINITY ) );
}

/*
==============================================================================

    Textures over edges

==============================================================================
*/

// two surfaces have the same texture wherever they touch
static void CheckSeamless( const std::vector<corner_t> &corners, int numShared,
	int sideA, int sideB ) {
	int found = 0;

	for ( const corner_t &a : corners ) {
		for ( const corner_t &b : corners ) {
			if ( a.side != sideA || b.side != sideB
				|| std::hypot( a.xyz[0] - b.xyz[0], a.xyz[1] - b.xyz[1],
					   a.xyz[2] - b.xyz[2] )
					> 0.25 ) {
				continue;
			}
			found++;
			CHECK_NEAR( a.st[0], b.st[0], 0.01 );
			CHECK_NEAR( a.st[1], b.st[1], 0.01 );
		}
	}
	CHECK_EQ( found, numShared );
}

TEST( geometry, TextureOverEdges ) {
	const idVec3 origin( 16, 8, 0 );

	const auto map = MakeMap( "Version 2\n{\n\"classname\" \"worldspawn\"\n}\n"
							  "{\n\"classname\" \"a\"\n\"name\" \"a\"\n"
							  "\"origin\" \"16 8 0\"\n}\n" );
	CHECK_EQ( *map->AddBrush( 1, Wedge() ), 0 );

	// from the top around the wedge, side by side
	const int numSides = static_cast<int>( map->Brush( 1, 0 )->sides.size() );
	for ( int from = 0; from < numSides; from++ ) {
		for ( int to = 0; to < numSides; to++ ) {
			editBrush_t brush = *map->Brush( 1, 0 );
			const auto  windings = EditBrush_Windings( brush );

			brush.sides[from].texture[0].Set( 0.01f, 0.004f, 0.3f );
			brush.sides[from].texture[1].Set( -0.003f, 0.02f, 0.1f );
			EditTexture_Continue( brush.sides[to], origin,
				EditTexture_Source(
					brush.sides[from], origin, windings[from].GetCenter() ) );
			CHECK( map->SetBrush( 1, 0, brush ).has_value() );

			// neighbours have two corners in common
			int numShared = 0;
			for ( int i = 0; i < windings[from].GetNumPoints(); i++ ) {
				for ( int j = 0; j < windings[to].GetNumPoints(); j++ ) {
					numShared += windings[from][i].ToVec3().Compare(
									 windings[to][j].ToVec3(), 0.25f )
						? 1
						: 0;
				}
			}
			if ( numShared == 2 ) {
				CheckSeamless( CornersOf( *map, 1, 0 ), 2, from, to );
			}
		}
	}
}

TEST( geometry, TextureOntoPatch ) {
	const editSide_t wall =
		EditSide( idPlane( 0, -1, 0, 0 ), "textures/wall", {} );
	const editTextureSource_t source =
		EditTexture_Source( wall, vec3_origin, idVec3( -64, 0, 32 ) );

	// a quarter of a tube, which leaves the wall where x is 0
	editPatch_t patch = { .material = "textures/b", .width = 3, .height = 3 };
	for ( const idVec3 &foot :
		{ idVec3( 0, 0, 0 ), idVec3( 32, 0, 0 ), idVec3( 32, 32, 0 ) } ) {
		for ( int row = 0; row < 3; row++ ) {
			patch.points.push_back(
				{ foot + idVec3( 0, 0, 32.0f * row ), idVec2( 0, 0 ) } );
		}
	}
	EditTexture_Continue( patch, vec3_origin, source );

	CHECK( patch.material == "textures/wall" );
	for ( int column = 0; column < 3; column++ ) {
		for ( int row = 0; row < 3; row++ ) {
			const editPoint_t &point = patch.points[column * 3 + row];
			CHECK_NEAR( point.st.x, column * 0.5, 1e-5 );
			CHECK_NEAR( point.st.y, row * -0.5, 1e-5 );
		}
	}

	// flat on the wall it is a part of it
	for ( editPoint_t &point : patch.points ) {
		point.xyz.y = 0.0f;
	}
	EditTexture_Continue( patch, vec3_origin, source );
	CHECK_NEAR( patch.points.back().st.x, 0.5, 1e-5 );
}

/*
==============================================================================

    Other shapes

==============================================================================
*/

// of pyramids from the middle to each side
static double VolumeOf( const editBrush_t &brush ) {
	const editCorners_t corners = EditBrush_Corners( brush );
	double              volume = 0.0;

	for ( size_t i = 0; i < corners.sides.size(); i++ ) {
		const std::vector<int> &side = corners.sides[i];
		for ( size_t j = 2; j < side.size(); j++ ) {
			volume += std::fabs( EditVector_Dot( corners.places[side[0]],
						  EditVector_Cross( corners.places[side[j - 1]],
							  corners.places[side[j]] ) ) )
				/ 6.0;
		}
	}
	return volume;
}

// around the origin, as VolumeOf wants it
static editBrush_t Cube() {
	return EditBrush_Box(
		idBounds( idVec3( -32, -32, -32 ), idVec3( 32, 32, 32 ) ),
		"textures/a" );
}

static int CornerAt( const editBrush_t &brush, const editVector_t &place ) {
	return EditBrush_Corners( brush ).Find( place, 0.01 );
}

TEST( geometry, MoveCorners ) {
	const editBrush_t cube = Cube();
	const int         corner = CornerAt( cube, { 32, 32, 32 } );

	// three sides are folded, and each half has the texture of the whole
	const auto pulled =
		EditBrush_MoveCorners( cube, vec3_origin, { corner }, { 8, 8, 8 } );
	CHECK_EQ( pulled->sides.size(), 9 );
	CHECK( CornerAt( *pulled, { 40, 40, 40 } ) != -1 );
	CHECK_NEAR( VolumeOf( *pulled ), 64.0 * 64 * 64 + 3 * 8 * 64 * 64 / 3, 1 );

	const auto pushed = EditBrush_MoveCorners(
		cube, vec3_origin, { corner }, { -16, -16, -16 } );
	CHECK_EQ( pushed->sides.size(), 9 );
	CHECK( !EditBrush_MoveCorners(
		cube, vec3_origin, { corner }, { -32, -32, -32 } ) );
	CHECK( !EditBrush_MoveCorners(
		cube, vec3_origin, { corner }, { 0, 0, -65 } ) );

	// onto its neighbour: the side is a triangle, and nothing else is new
	const auto joined =
		EditBrush_MoveCorners( cube, vec3_origin, { corner }, { 0, 0, -64 } );
	CHECK_EQ( EditBrush_Corners( *joined ).places.size(), 7 );

	// an edge of the top goes down: a wedge with the sides it had
	const std::vector<int> edge = { corner, CornerAt( cube, { 32, -32, 32 } ) };
	const auto             ramp =
		EditBrush_MoveCorners( cube, vec3_origin, edge, { 0, 0, -32 } );
	CHECK_EQ( ramp->sides.size(), 6 );
	CHECK_NEAR( VolumeOf( *ramp ), 64.0 * 64 * 48, 1 );
	CHECK( ramp->sides[0].plane == cube.sides[0].plane );

	const auto wedge =
		EditBrush_MoveCorners( cube, vec3_origin, edge, { 0, 0, -64 } );
	CHECK_EQ( wedge->sides.size(), 5 );

	// all of them is a move, and none is nothing
	std::vector<int> all( 8 );
	std::iota( all.begin(), all.end(), 0 );
	const auto moved =
		EditBrush_MoveCorners( cube, vec3_origin, all, { 1.5, 2, 3 } );
	CHECK_EQ( moved->sides.size(), 6 );
	CHECK( CornerAt( *moved, { 33.5, 34, 35 } ) != -1 );
}

// Whatever comes out is a brush with the corners it should have
// a ramp is as high as one made it, and not 64.008
TEST( geometry, SharpWindings ) {
	const editBrush_t box = EditBrush_Box(
		idBounds( idVec3( 40, 24, 0 ), idVec3( 168, 104, 64 ) ), "a" );
	const editCorners_t    corners = EditBrush_Corners( box );
	const std::vector<int> edge = { corners.Find( { 40, 24, 64 }, 0.01 ),
		corners.Find( { 40, 104, 64 }, 0.01 ) };
	const auto             ramp =
		EditBrush_MoveCorners( box, vec3_origin, edge, { 0, 0, -48 } );
	CHECK( ramp.has_value() );

	idBounds bounds;
	bounds.Clear();
	for ( const idFixedWinding &winding : EditBrush_SharpWindings( *ramp ) ) {
		for ( int i = 0; i < winding.GetNumPoints(); i++ ) {
			bounds.AddPoint( winding[i].ToVec3() );
		}
	}
	CHECK( bounds == idBounds( idVec3( 40, 24, 0 ), idVec3( 168, 104, 64 ) ) );
}

TEST( geometry, MoveCornersAtRandom ) {
	idRandom random( 7 );
	int      numDone = 0;

	editBrush_t brush = Cube();
	for ( int i = 0; i < 3000; i++ ) {
		const editCorners_t before = EditBrush_Corners( brush );
		const int           corner = random.RandomInt( before.places.size() );
		const auto number = [&] { return random.RandomInt( 33 ) - 16.0; };
		const editVector_t by = { number(), number(), number() };

		const auto moved =
			EditBrush_MoveCorners( brush, vec3_origin, { corner }, by );
		if ( !moved ) {
			continue;
		}
		numDone++;
		CHECK( EditBrush_Check( *moved ).empty() );

		const editCorners_t after = EditBrush_Corners( *moved );
		CHECK( after.places.size() <= before.places.size() );
		for ( const editVector_t &place : after.places ) {
			const editVector_t old =
				EditVector_Add( place, EditVector_Multiply( by, -1.0 ) );
			CHECK( before.Find( place, 0.1 ) != -1
				|| before.Find( old, 0.1 ) == corner );
		}
		brush = after.places.size() > 6 && moved->sides.size() < 30 ? *moved
																	: Cube();
	}
	CHECK( numDone > 500 );
}

TEST( geometry, MoveSides ) {
	const editBrush_t cube = Cube();

	// the second one is the top, and sideways is no way for it
	const auto higher = EditBrush_MoveSides( cube, { 1 }, { 5, 0, 16 } );
	CHECK_NEAR( VolumeOf( *higher ), 64.0 * 64 * 80, 1 );
	CHECK( !EditBrush_MoveSides( cube, { 1 }, { 0, 0, -64 } ) );
}

TEST( geometry, Cut ) {
	idRandom random( 5 );

	for ( int i = 0; i < 300; i++ ) {
		idVec3 normal( random.CRandomFloat(), random.CRandomFloat(),
			random.CRandomFloat() );
		normal.Normalize();
		const idPlane     plane( normal, random.CRandomFloat() * 40.0f );
		const editBrush_t cube = Cube();
		if ( EditBrush_TestCut( cube, plane ) != editCut_t::CUT ) {
			continue;
		}

		const auto behind = EditBrush_Cut( cube, vec3_origin, plane );
		const auto front = EditBrush_Cut( cube, vec3_origin, -plane );
		CHECK( behind && front );

		const editCorners_t corners = EditBrush_Corners( *behind );
		for ( const editVector_t &place : corners.places ) {
			CHECK( EditVector_Dot( EditVector( normal ), place ) + plane[3]
				< 0.01 );
		}
		CHECK( EditBrush_TestCut( *front, plane ) == editCut_t::FRONT );
	}

	const idPlane aside( 1, 0, 0, -32 );
	CHECK( EditBrush_TestCut( Cube(), aside ) == editCut_t::BEHIND );
}

/*
==============================================================================

    Shapes of patches

==============================================================================
*/

// where the surface is, with columns and rows from 0 to 1
static idVec3 PointAt( const editPatch_t &patch, float column, float row ) {
	const auto bend = []( const idVec3 &a, const idVec3 &b, const idVec3 &c,
						  float part ) {
		const float rest = 1.0f - part;
		return a * rest * rest + b * 2.0f * rest * part + c * part * part;
	};
	const auto segment = []( float &part, int size ) {
		const int num = ( size - 1 ) / 2;
		const int index = std::min( static_cast<int>( part * num ), num - 1 );
		part = part * num - index;
		return index * 2;
	};
	const int c = segment( column, patch.width );
	const int r = segment( row, patch.height );

	idVec3 across[3];
	for ( int i = 0; i < 3; i++ ) {
		const editPoint_t *points = &patch.points[( c + i ) * patch.height + r];
		across[i] = bend( points[0].xyz, points[1].xyz, points[2].xyz, row );
	}
	return bend( across[0], across[1], across[2], column );
}

static idVec3 NormalAt( const editPatch_t &patch, float column, float row ) {
	constexpr float STEP = 0.01f;

	const idVec3 at = PointAt( patch, column, row );
	idVec3       normal = ( PointAt( patch, column + STEP, row ) - at )
						.Cross( PointAt( patch, column, row + STEP ) - at );
	normal.Normalize();
	return normal;
}

TEST( geometry, PatchShapes ) {
	const idBounds box( idVec3( -32, -32, -32 ), idVec3( 32, 32, 32 ) );

	for ( int axis = 0; axis < 3; axis++ ) {
		for ( int quarters = 0; quarters < 4; quarters++ ) {
			for ( const auto shape :
				{ editPatchShape_t::FLAT, editPatchShape_t::BEVEL,
					editPatchShape_t::ENDCAP, editPatchShape_t::CYLINDER } ) {
				editPatch_t patch = EditPatch_InBox( { .shape = shape,
														 .bounds = box,
														 .axis = axis,
														 .quarters = quarters },
					"textures/a" );
				CHECK( EditPatch_Check( patch ).empty() );

				if ( shape == editPatchShape_t::FLAT ) {
					CHECK_NEAR( NormalAt( patch, 0.4f, 0.4f )[axis], 1, 1e-3 );
					CHECK( EditPatch_Caps( patch, false, vec3_origin, "a" )
							.empty() );
					continue;
				}

				// away from the middle of the box
				idVec3 out = PointAt( patch, 0.4f, 0.4f );
				out[axis] = 0.0f;
				CHECK( NormalAt( patch, 0.4f, 0.4f ) * out > 0.0f );
				EditPatch_Flip( patch );
				CHECK( NormalAt( patch, 0.4f, 0.4f ) * out < 0.0f );

				// one or more for each end, and they look out of it
				for ( const bool isCorner : { false, true } ) {
					const auto caps = EditPatch_Caps(
						patch, isCorner, vec3_origin, "textures/b" );
					const size_t num = !isCorner            ? 1
						: shape == editPatchShape_t::BEVEL  ? 1
						: shape == editPatchShape_t::ENDCAP ? 2
															: 4;
					CHECK_EQ( caps.size(), num * 2 );
					for ( const editPatch_t &cap : caps ) {
						const float end = cap.points[0].xyz[axis];
						CHECK_NEAR( idMath::Fabs( end ), 32, 0 );
						CHECK_NEAR( NormalAt( cap, 0.4f, 0.4f )[axis],
							end > 0 ? 1 : -1, 1e-3 );
					}
				}
			}
		}
	}
}

TEST( geometry, ResizePatch ) {
	editPatch_t patch = EditPatch_InBox(
		{ .shape = editPatchShape_t::ENDCAP,
			.bounds = idBounds( idVec3( 0, 0, 0 ), idVec3( 64, 48, 96 ) ) },
		"textures/a" );
	const editPatch_t before = patch;
	patch.points[7].xyz += idVec3( 3, 5, 7 );
	const editPatch_t bent = patch;

	// the surface is the same, and the way back is exact
	EditPatch_Resize( patch, 9, 7 );
	CHECK_EQ( patch.width * patch.height, 63 );
	for ( const float row : { 0.0f, 1.0f } ) {
		CHECK( PointAt( patch, 0.5f, row )
				.Compare( PointAt( bent, 0.5f, row ), 0.01f ) );
	}
	EditPatch_Resize( patch, 5, 3 );
	for ( size_t i = 0; i < patch.points.size(); i++ ) {
		CHECK( patch.points[i].xyz.Compare( bent.points[i].xyz, 0.01f ) );
		CHECK( patch.points[i].st.Compare( before.points[i].st, 0.001f ) );
	}
}

/*
==============================================================================

    Random changes

    Always the same ones. After each the document is what a fresh one would
    read, and undo gives the bytes back.

==============================================================================
*/

class idRandomEditor {
public:
	explicit idRandomEditor( idEditMap &map ) : map( map ), random( 4 ) {}

	void Change();

	int numDone = 0;

private:
	idEditMap &map;
	idRandom   random;

	int Entity() { return random.RandomInt( map.NumEntities() ); }
	int EntityWithPrimitives();
	std::vector<int> Some( int count );
	idVec3 Place();
	idEditTransform Transform();
};

int idRandomEditor::EntityWithPrimitives() {
	const int start = Entity();

	for ( int i = 0; i < map.NumEntities(); i++ ) {
		const int entity = ( start + i ) % map.NumEntities();
		if ( map.NumPrimitives( entity ) > 0 ) {
			return entity;
		}
	}
	return start;
}

// a few of so many, one maybe twice
std::vector<int> idRandomEditor::Some( int count ) {
	std::vector<int> some;

	for ( int i = random.RandomInt( 3 ); i >= 0 && count > 0; i-- ) {
		some.push_back( random.RandomInt( count ) );
	}
	return some;
}

idVec3 idRandomEditor::Place() {
	idVec3 place;
	for ( int i = 0; i < 3; i++ ) {
		place[i] = static_cast<float>( random.RandomInt( 512 ) - 256 );
	}
	return place;
}

idEditTransform idRandomEditor::Transform() {
	switch ( random.RandomInt( 5 ) ) {
		case 0:
			return idEditTransform::Mirror( random.RandomInt( 3 ), Place() );
		case 1:
			return idEditTransform::Rotate(
				idVec3( 0, 0, 1 ), 90.0 * random.RandomInt( 4 ), Place() );
		case 2:
			return idEditTransform::Rotate( Place() + idVec3( 0.5f, 0, 0 ),
				random.RandomInt( 360 ), Place() );
		case 3:
			return idEditTransform::Scale(
				idVec3( 1.5f, 0.75f, 1.0f ), Place() );
		default: return idEditTransform::Move( Place() );
	}
}

/*
================
idRandomEditor::Change

One that is refused is fine, if it changes nothing
================
*/
void idRandomEditor::Change() {
	const std::string before = map.Text().Bytes();
	const int         entity = Entity();
	const int         solid = EntityWithPrimitives();
	const auto        which = Some( map.NumPrimitives( solid ) );
	const std::string number = std::to_string( random.RandomInt( 20 ) );
	const auto        done = [&]( const auto &result ) {
        numDone += result.has_value();
        CHECK( result || map.Text().Bytes() == before );
	};

	switch ( random.RandomInt( 17 ) ) {
		case 0: done( map.SetKey( entity, "key" + number, number ) ); break;
		case 1:
			if ( !map.Keys( entity ).empty() ) {
				const auto  keys = map.Keys( entity );
				const auto &key =
					keys[random.RandomInt( static_cast<int>( keys.size() ) )];
				if ( key.first != "rotation" ) {
					done( map.RemoveKey( entity, key.first ) );
				}
			}
			break;
		case 2:
			done( map.RenameKey( entity, "key" + number, "other" + number ) );
			break;
		case 3:
			done( map.CreateEntity( "light", { { "origin", "1 2 3" } } ) );
			break;
		case 4:
			if ( entity != 0 ) {
				done( map.DeleteEntities( std::vector{ entity } ) );
			}
			break;
		case 5:
			if ( entity != 0 ) {
				done( map.DuplicateEntities( std::vector{ entity } ) );
			}
			break;
		case 6: done( map.RenameEntity( entity, "name" + number ) ); break;
		case 7: done( map.AddBrush( entity, Wedge() ) ); break;
		case 8: done( map.AddPatch( entity, Sheet() ) ); break;
		case 9: done( map.RemovePrimitives( solid, which ) ); break;
		case 10:
		case 11: done( map.MovePrimitives( solid, which, entity ) ); break;
		case 12:
			done( map.TransformPrimitives(
				solid, which, Transform(), random.RandomInt( 2 ) == 0 ) );
			break;
		case 13:
		case 14:
			done( map.TransformEntities( Some( map.NumEntities() ), Transform(),
				random.RandomInt( 2 ) == 0 ) );
			break;
		case 15: done( map.SetOrigin( entity, Place() ) ); break;
		case 16:
			if ( !which.empty() ) {
				done( map.SetMaterial(
					solid, which[0], -1, "textures/random" + number ) );
			}
			break;
	}
}

static std::vector<int> IdsOf( const idEditMap &map ) {
	std::vector<int> ids;
	ids.reserve( map.NumEntities() );
	for ( int i = 0; i < map.NumEntities(); i++ ) {
		ids.push_back( map.IdOf( i ) );
	}
	return ids;
}

static void ChangeAtRandom(
	const std::string &bytes, int count, int checkEvery ) {
	const auto    map = MakeMap( bytes );
	idEditHistory history;
	history.Attach( *map );

	const std::vector<int> ids = IdsOf( *map );
	idRandomEditor         editor( *map );

	for ( int i = 0; i < count; i++ ) {
		editor.Change();

		if ( i % checkEvery == 0 || i == count - 1 ) {
			CheckSameAsFresh( *map );
			CheckSameAsMapFile( *map );
		}
	}
	CHECK( editor.numDone > count / 2 );

	const std::string      changed = map->Text().Bytes();
	const std::vector<int> changedIds = IdsOf( *map );
	while ( history.Undo() ) {}
	CHECK( map->Text().Bytes() == bytes );
	CHECK( IdsOf( *map ) == ids );
	CheckSameAsFresh( *map );

	while ( history.Redo() ) {}
	CHECK( map->Text().Bytes() == changed );
	CHECK( IdsOf( *map ) == changedIds );
	CheckSameAsFresh( *map );
}

TEST( geometry, Random ) {
	const std::string rooms = ReadTestData( "maps/rooms.map" );
	ChangeAtRandom( rooms, 1000, 1 );

	std::string windows;
	for ( const char sign : rooms ) {
		windows += sign == '\n' ? "\r\n" : std::string( 1, sign );
	}
	ChangeAtRandom( windows, 300, 10 );
}

TEST( demo, Random ) {
	for ( const std::string &bytes : ReadDemoMaps() ) {
		ChangeAtRandom( bytes, 200, 50 );
	}
}

// Maps that shipped were compiled, so a check that finds much is wrong
TEST( demo, Check ) {
	for ( const std::string &bytes : ReadDemoMaps() ) {
		const auto                 map = MakeMap( bytes );
		std::map<std::string, int> counts;

		for ( const editFinding_t &finding : EditMap_Check( *map ) ) {
			counts[finding.code]++;
		}
		for ( const auto &[code, count] : counts ) {
			printf( "%d %s\n", count, code.c_str() );
		}
		CHECK_EQ( counts["open-brush"], 0 );
	}
}
