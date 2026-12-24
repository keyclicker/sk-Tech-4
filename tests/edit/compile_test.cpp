// SPDX-License-Identifier: GPL-3.0-or-later

#include "../../edit/precompiled.h"

#include "../../edit/EditMapCompile.h"
#include "../Test.h"

static std::unique_ptr<idEditMap> MakeMap( const std::string &worldKeys ) {
	auto map = idEditMap::FromBytes( "Version 2\n{\n\"classname\" "
									 "\"worldspawn\"\n"
		+ worldKeys
		+ "}\n"
		  "{\n\"classname\" \"info_x\"\n\"origin\" \"1 2 3\"\n}\n"
		  "{\n\"classname\" \"light\"\n\"origin\" \"1 2 3\"\n}\n" );
	CHECK( map.has_value() );
	return std::move( *map );
}

TEST( compile, places ) {
	const auto        map = MakeMap( "" );
	idEditCompilerLog log( *map );

	// before the compiler runs, nothing is about the map
	CHECK( log.Read( "WARNING: Couldn't load gui: 'a.gui'" ) );
	CHECK( !log.Read( "---- dmap ----" ) );
	CHECK( !log.Read( "WARNING: backwards triangle in input!" ) );

	// twice, and with a brush that the map doesn't have
	CHECK( log.Read( "Entity 1, Brush 7: duplicate plane" ) );
	CHECK( log.Read( "Entity 1, Brush 7: duplicate plane" ) );
	CHECK( !log.Read( "Entity 9, Brush 0: duplicate plane" ) );
	CHECK_EQ( log.Problems().size(), 1u );
	CHECK_EQ( log.Problems()[0].entity, 1 );
	CHECK_EQ( log.Problems()[0].primitive, -1 );

	const auto entityOf = [&]( const char *message ) {
		return log.Locate( message ).entity;
	};
	CHECK_EQ( entityOf( "patch primitive 3 on entity 2 is completely" ), 2 );
	CHECK_EQ( entityOf( "Entity 1 has surfaces, but no name key" ), 1 );
	CHECK_EQ(
		entityOf( "Light at (1.000000,2.000000,3.000000) didn't have a name" ),
		2 );
	CHECK_EQ( entityOf( "node without a volume" ), -1 );
}

TEST( compile, movedEntities ) {
	const auto              map = MakeMap( "\"removeEntities\" \"light\"\n" );
	const idEditCompilerLog log( *map );

	// the compiler has other numbers than the file
	CHECK_EQ( log.Locate( "Entity 1, Brush 0: x" ).entity, -1 );
}

TEST( compile, leaks ) {
	const auto        map = MakeMap( "" );
	idEditCompilerLog log( *map );

	log.Read( "---- dmap ----" );
	CHECK( log.Read( "WARNING: ******* leaked *******" ) );
	CHECK( log.HasLeaked() && !log.HasLeakedForAAS() );
	CHECK( log.Read( "maps/a.map has no outside=====" ) );
	CHECK( log.HasLeakedForAAS() );

	const auto leak = EditCompiler_ReadLeak( "9 9 9.5\n1.000000 2 3\n" );
	CHECK_EQ( leak.size(), 2u );
	CHECK_EQ( leak[0].z, 9.5f );
	CHECK_EQ( EditCompiler_LeakEnd( *map, leak ), 1 );
	CHECK_EQ( EditCompiler_LeakEnd( *map, {} ), -1 );
}
