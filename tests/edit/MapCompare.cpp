#include <cstdlib>
#include <memory>

#include "../../edit/precompiled.h"

#include "../../edit/EditMap.h"
#include "../../framework/Unzip.h"
#include "../Test.h"
#include "MapCompare.h"

/*
================
ToDict

As idMapEntity::Parse does it
================
*/
static idDict ToDict( const editKeys_t &keys ) {
	idDict dict;

	for ( const auto &[key, value] : keys ) {
		dict.Set( key.c_str(), value.c_str() );
	}
	return dict;
}

static bool SameKeys( const idDict &a, const idDict &b ) {
	if ( a.GetNumKeyVals() != b.GetNumKeyVals() ) {
		return false;
	}
	for ( int i = 0; i < a.GetNumKeyVals(); i++ ) {
		if ( a.GetKeyVal( i )->GetKey() != b.GetKeyVal( i )->GetKey()
			|| a.GetKeyVal( i )->GetValue() != b.GetKeyVal( i )->GetValue() ) {
			return false;
		}
	}
	return true;
}

static bool SameBrush( const editBrush_t &ours, const idMapBrush &engine ) {
	if ( static_cast<int>( ours.sides.size() ) != engine.GetNumSides()
		|| !SameKeys( ToDict( ours.keys ), engine.epairs ) ) {
		return false;
	}

	for ( int i = 0; i < engine.GetNumSides(); i++ ) {
		const editSide_t &side = ours.sides[i];
		idVec3            texture[2];
		engine.GetSide( i )->GetTextureMatrix( texture[0], texture[1] );

		if ( side.plane != engine.GetSide( i )->GetPlane()
			|| side.material != engine.GetSide( i )->GetMaterial()
			|| side.texture[0] != texture[0]
			|| side.texture[1] != texture[1] ) {
			return false;
		}
	}
	return true;
}

static bool SamePatch( const editPatch_t &ours, const idMapPatch &engine ) {
	if ( ours.width != engine.GetWidth() || ours.height != engine.GetHeight()
		|| ours.material != engine.GetMaterial()
		|| ours.horzSubdivisions != engine.GetHorzSubdivisions()
		|| ours.vertSubdivisions != engine.GetVertSubdivisions()
		|| !SameKeys( ToDict( ours.keys ), engine.epairs ) ) {
		return false;
	}

	for ( int i = 0; i < ours.width; i++ ) {
		for ( int j = 0; j < ours.height; j++ ) {
			const editPoint_t &point = ours.points[i * ours.height + j];
			const idDrawVert  &vertex = engine[j * ours.width + i];

			if ( point.xyz != vertex.xyz || point.st != vertex.st ) {
				return false;
			}
		}
	}
	return true;
}

std::unique_ptr<idEditMap> MakeMap( std::string bytes ) {
	auto map = idEditMap::FromBytes( std::move( bytes ), "test.map" );

	if ( !map ) {
		CHECK_EQ( map.error().message.c_str(), "" );
		return idEditMap::New();
	}
	return std::move( *map );
}

void CheckSameAsMapFile( const idEditMap &map ) {
	idMapFile engine;

	Test_WriteFile( "maps/compare.map", map.Text().Bytes().c_str() );
	CHECK( engine.Parse( "maps/compare.map", true ) );
	CHECK_EQ( map.NumEntities(), engine.GetNumEntities() );
	if ( map.NumEntities() != engine.GetNumEntities() ) {
		return;
	}

	int numDifferent = 0;
	for ( int i = 0; i < map.NumEntities(); i++ ) {
		const idMapEntity *entity = engine.GetEntity( i );

		CHECK( SameKeys( ToDict( map.Keys( i ) ), entity->epairs ) );
		CHECK_EQ( map.NumPrimitives( i ), entity->GetNumPrimitives() );
		if ( map.NumPrimitives( i ) != entity->GetNumPrimitives() ) {
			return;
		}

		for ( int j = 0; j < map.NumPrimitives( i ); j++ ) {
			const idMapPrimitive *primitive = entity->GetPrimitive( j );
			const bool            isPatch =
				primitive->GetType() == idMapPrimitive::TYPE_PATCH;

			if ( map.IsPatch( i, j ) != isPatch ) {
				numDifferent++;
			} else if ( isPatch ) {
				numDifferent += !SamePatch( *map.Patch( i, j ),
					*static_cast<const idMapPatch *>( primitive ) );
			} else {
				numDifferent += !SameBrush( *map.Brush( i, j ),
					*static_cast<const idMapBrush *>( primitive ) );
			}
		}
	}
	CHECK_EQ( numDifferent, 0 );
}

void CheckSameAsFresh( const idEditMap &map ) {
	const auto fresh = idEditMap::FromBytes( map.Text().Bytes() );

	CHECK( fresh.has_value() );
	if ( !fresh ) {
		return;
	}
	CHECK_EQ( map.NumEntities(), ( *fresh )->NumEntities() );
	if ( map.NumEntities() != ( *fresh )->NumEntities() ) {
		return;
	}

	for ( int i = 0; i < map.NumEntities(); i++ ) {
		bool same = map.EntityText( i ) == ( *fresh )->EntityText( i )
			&& map.Keys( i ) == ( *fresh )->Keys( i )
			&& map.NumPrimitives( i ) == ( *fresh )->NumPrimitives( i );

		for ( int j = 0; same && j < map.NumPrimitives( i ); j++ ) {
			same =
				map.PrimitiveText( i, j ) == ( *fresh )->PrimitiveText( i, j )
				&& map.IsPatch( i, j ) == ( *fresh )->IsPatch( i, j );
		}
		CHECK( same );
	}
}

std::string ReadTestData( const char *name ) {
	std::ifstream file(
		std::string( EDIT_TEST_DATA "/base/" ) + name, std::ios::binary );
	CHECK( file.is_open() );
	return { std::istreambuf_iterator<char>( file ), {} };
}

/*
================
ReadDemoMaps
================
*/
std::vector<std::string> ReadDemoMaps() {
	std::vector<std::string> maps;

	const char *data = getenv( "SKTECH4_DATA" );
	if ( !data ) {
		printf( "SKTECH4_DATA is not set\n" );
		return maps;
	}

	const std::string pk4 = std::string( data ) + "/demo/demo00.pk4";
	const auto        entries = ReadZipDirectory( pk4.c_str() );
	CHECK( entries.has_value() );
	if ( !entries ) {
		return maps;
	}

	for ( const zipEntry_t &entry : *entries ) {
		idStr extension;
		entry.name.ExtractFileExtension( extension );
		if ( extension.Icmp( "map" ) != 0 ) {
			continue;
		}

		std::string &bytes = maps.emplace_back( entry.size, '\0' );
		const auto   stream = idZipStream::Open( pk4.c_str(), entry );
		CHECK( stream
			&& stream->Read( bytes.data(), static_cast<int>( entry.size ) )
				== static_cast<int>( entry.size ) );
	}
	CHECK( !maps.empty() );
	return maps;
}
