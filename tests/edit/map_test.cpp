// before idlib, which redefines functions of the C library as macros
#include <chrono>
#include <cstdlib>
#include <stdexcept>

#include "../../edit/precompiled.h"

#include "../../edit/EditHistory.h"
#include "../../edit/EditMap.h"
#include "../../edit/EditMapCheck.h"
#include "../../edit/EditReferences.h"
#include "../../framework/Unzip.h"
#include "../Test.h"
#include "MapCompare.h"

/*
==============================================================================

    Maps as documents: reading, keys, entities, names

==============================================================================
*/

static std::unique_ptr<idEditMap> MakeMap( std::string bytes ) {
	auto map = idEditMap::FromBytes( std::move( bytes ), "test.map" );

	if ( !map ) {
		CHECK_EQ( map.error().message.c_str(), "" );
		return idEditMap::New();
	}
	return std::move( *map );
}

// whatever a person or a program may have written
static const char oddMap[] =
	"\xef\xbb\xbf/* before\n the version */ Version 2 // after\r\n"
	"{ // world\r\n"
	"\t\"classname\"\t\"worldspawn\" // a \"key\" here\r\n"
	"\"message\" \"caf\xe9 \\ // no comment  \"\r\n"
	"\"twice\" \"1\"\n\"Twice\" \"2\"\n"
	"key value\n"
	"// { a comment\n"
	"{ brushDef3 { \"epair\" \"x\"\n"
	"( -0 0 -1. .5 ) ( ( 1e-2 0 - 4 ) ( 0 0.0156250 1.5e+1 ) ) "
	"\"textures/a b\" /* why */ 0 0 0\n"
	"( 0 0 1 -64 ) ( ( 1 0 0 ) ( 0 1 0 ) ) textures/test/wall // end\n"
	"}}\n"
	"/*/{ patchDef3 { \"textures/p\" ( 1 2 4 5 0 0 0 ) ( ( "
	"( 0 0 0 0 0 ) ( 1.1 2.2 3.3 4.4 5.5 ) ) ) \"a\" \"b\" unknown 5 } }\n"
	"\r\n}\n{}{}{\"classname\" \"light\"}\n"
	"{\n{\nBRUSHDEF2\n{\n( 1 0 0 0 ) ( ( 1 0 0 ) ( 0 1 0 ) ) \"m\"\n}\n}\n"
	"\"origin\" \"1 2 3\"\n"
	"} // no line end";

TEST( map, Odd ) {
	const auto map = MakeMap( oddMap );

	CHECK( map->Text().Bytes() == oddMap );
	CHECK_EQ( map->NumEntities(), 5 );
	CHECK_EQ( map->NumPrimitives( 0 ), 2 );
	CHECK( map->Value( 0, "CLASSNAME" ) == "worldspawn" );
	CHECK( map->Value( 0, "message" ) == "caf\xe9 \\ // no comment" );
	CHECK( map->Value( 0, "twice" ) == "2" );
	CHECK( map->Value( 0, "key" ) == "value" );
	CHECK( map->Value( 0, "none" ).empty() && !map->HasKey( 0, "none" ) );
	CHECK_EQ( map->Keys( 0 ).size(), 5 );
	CHECK( map->Keys( 1 ).empty() );
	CHECK( map->Origin( 4 ) == idVec3( 1.0f, 2.0f, 3.0f ) );
	CHECK_EQ( map->PlaceOf( 4 ).line, 18 );

	CheckSameAsMapFile( *map );
}

TEST( map, OurMaps ) {
	for ( const char *name : { "maps/rooms.map", "maps/classes.map" } ) {
		const std::string bytes = ReadTestData( name );
		const auto        map = MakeMap( bytes );

		CHECK( map->Text().Bytes() == bytes );
		CHECK( map->NumEntities() > 1 );
		CheckSameAsMapFile( *map );
	}
}

// before version 2: three points for a plane, materials without textures/
TEST( map, OldFormats ) {
	const auto map = MakeMap(
		"{\n\"classname\" \"worldspawn\"\n"
		"{\nbrushDef\n{\n"
		"( 0 0 8 ) ( 0 1 8 ) ( 1 0 8 ) ( ( 1 0 0 ) ( 0 1 0 ) ) test/a 0 0 0\n"
		"}\n}\n"
		"{\n( 0 0 8 ) ( 0 1 8 ) ( 1 0 8 ) test/b 0 0 0 0.5 0.5 0 0 0\n"
		"( 0 0 0 ) ( 1 0 0 ) ( 0 1 0 ) test/b 0 0 0 0.5 0.5\n}\n"
		"}\n{\n\"classname\" \"func_static\"\n\"origin\" \"1 2 3\"\n"
		"{\nbrushDef\n{\n"
		"( 0 0 8 ) ( 0 1 8 ) ( 1 0 8 ) ( ( 1 0 0 ) ( 0 1 0 ) ) test/a 0 0 0\n"
		"}\n}\n}\n" );

	CHECK( map->Version() == 1.0f );
	CHECK( map->Brush( 0, 1 )->sides[0].material == "textures/test/b" );
	CHECK( map->Brush( 1, 0 )->sides[0].plane
		== idPlane( 0.0f, 0.0f, 1.0f, -5.0f ) );
	CheckSameAsMapFile( *map );
}

TEST( map, Errors ) {
	const struct {
		const char *bytes;
		int         line;
		int         column;
	} damaged[] = {
		{ "Version 2\n}", 2, 1 },
		{ "Version x\n", 1, 9 },
		{ "Version 2\n{\n\"a\" \"b\"\n", 4, 1 },
		{ "{\n\"a\"\n\"b\" \"c\"\n}", 3, 1 },
		{ "{\n\"a\" \"b\n}", 2, 5 },
		{ "{\n  { mesh }\n}", 2, 5 },
		{ "{\n{ brushDef3 { ( 0 0 1 ) } }\n}", 2, 23 },
		{ "{\n{ brushDef3 {\n( 0 0 1 2 ) ( ( 1 0 0 ) ( 0 1 0 ) )\n} }\n}", 4,
			1 },
		{ "{\n{ brushDef3 {\nsmooth\n} }\n}", 3, 1 },
		{ "{\n{ brushDef3 {\n( 0 0 1 1e99 )", 3, 9 },
		{ "{\n{ brushDef3 {\n( 0 0 1 0x10 )", 3, 9 },
		{ "{\n{ brushDef3 {\n( 0 0 1 1.#IND )", 3, 9 },
		{ "{\n{ patchDef2 { \"m\" ( -3 3 0 0 0 )", 2, 32 },
		{ "{\n{ patchDef2 { \"m\" ( 1 1 0 0 0 ) ( ( ( 0 0 ) ) ) } }\n}", 2,
			43 },
		{ "{\n}\n/* ", 3, 1 },
	};

	for ( const auto &map : damaged ) {
		const auto parsed = idEditMap::FromBytes( map.bytes, "a.map" );

		CHECK( !parsed );
		if ( !parsed ) {
			CHECK( parsed.error().code == EDIT_INVALID_FILE );
			CHECK( parsed.error().file == "a.map" );
			CHECK_EQ( parsed.error().line, map.line );
			CHECK_EQ( parsed.error().column, map.column );
		}
	}
	CHECK( !idEditMap::FromBytes( std::string( "{\n\0}", 4 ) ) );

	const auto empty = idEditMap::FromBytes( "" );
	CHECK( empty && ( *empty )->NumEntities() == 0 );
}

// A damaged map is an error or reads as in the engine, and never a crash
TEST( map, Damage ) {
	const std::string bytes = oddMap;
	const std::string signs = "{}()\"/*\n -.e0a9";
	idRandom          random( 3 );
	int               numRead = 0;

	for ( int i = 0; i < 20000; i++ ) {
		std::string damaged = bytes;

		for ( int j = random.RandomInt( 3 ); j >= 0; j-- ) {
			const int at = random.RandomInt( damaged.size() );

			switch ( random.RandomInt( 4 ) ) {
				case 0: damaged.resize( at + 1 ); break;
				case 1: damaged.erase( at, 1 + random.RandomInt( 9 ) ); break;
				default:
					damaged[at] = signs[random.RandomInt( signs.size() )];
					break;
			}
		}

		const auto map = idEditMap::FromBytes( damaged );
		if ( !map ) {
			CHECK( map.error().line > 0 && map.error().column > 0 );
			continue;
		}
		numRead++;
		CHECK( ( *map )->Text().Bytes() == damaged );
		try {
			CheckSameAsMapFile( **map );
		} catch ( const std::runtime_error &error ) {
			CHECK_EQ( error.what(), damaged.c_str() );
		}
	}
	CHECK( numRead > 100 );
}

/*
==============================================================================

    Keys

==============================================================================
*/

TEST( map, Keys ) {
	const auto map = MakeMap( "Version 2\n"
							  "{\n"
							  "  \"classname\" \"worldspawn\" // the world\n"
							  "  \"a\" \"1  \"\n"
							  "// brushes\n"
							  "}\n" );

	CHECK( map->SetKey( 0, "b", "2" ).has_value() );
	CHECK( map->SetKey( 0, "A", "3" ).has_value() );
	CHECK( map->Text().Bytes()
		== "Version 2\n"
		   "{\n"
		   "  \"classname\" \"worldspawn\" // the world\n"
		   "  \"a\" \"3\"\n"
		   "  \"b\" \"2\"\n"
		   "// brushes\n"
		   "}\n" );

	CHECK( map->RemoveKey( 0, "a" ).has_value() );
	CHECK( map->RenameKey( 0, "b", "c" ).has_value() );
	CHECK( map->RemoveKey( 0, "classname" ).has_value() );
	CHECK( map->Text().Bytes()
		== "Version 2\n"
		   "{\n"
		   "   // the world\n"
		   "  \"c\" \"2\"\n"
		   "// brushes\n"
		   "}\n" );
	CheckSameAsFresh( *map );

	const std::string before = map->Text().Bytes();
	CHECK( map->RemoveKey( 0, "a" ).error().code == EDIT_NOT_FOUND );
	CHECK( map->SetKey( 1, "a", "b" ).error().code == EDIT_NOT_FOUND );
	CHECK( map->SetKey( -1, "a", "b" ).error().code == EDIT_NOT_FOUND );
	CHECK( !map->SetKey( 0, "", "b" ) );
	CHECK( !map->SetKey( 0, "a", "b\"" ) );
	CHECK( !map->SetKey( 0, "a", "b\nc" ) );
	CHECK( !map->SetKey( 0, "a ", "b" ) );
	CHECK( map->SetKey( 0, "d", "" ).has_value() );
	CHECK( map->RenameKey( 0, "d", "c" ).error().code == EDIT_ALREADY_EXISTS );
	CHECK( map->RemoveKey( 0, "d" ).has_value() );
	CHECK( map->Text().Bytes() == before );
}

// one line, CRLF, equal keys, keys without quotes, keys after the brushes
TEST( map, OddKeys ) {
	auto map = MakeMap( "{}\r\n{ \"a\" \"b\" }" );
	CHECK( map->SetKey( 0, "x", "y" ).has_value() );
	CHECK( map->SetKey( 1, "x", "y" ).has_value() );
	CHECK( map->Text().Bytes()
		== "{\r\n\"x\" \"y\"\r\n}\r\n{ \"a\" \"b\"\r\n\"x\" \"y\"\r\n }" );

	map = MakeMap( oddMap );
	CHECK( map->SetKey( 0, "twice", "3" ).has_value() );
	CHECK( map->Value( 0, "twice" ) == "3" );
	CHECK( map->Text().Bytes().contains( "\"twice\" \"1\"\n\"Twice\" \"3\"" ) );
	CHECK( map->RemoveKey( 0, "twice" ).has_value() );
	CHECK( !map->HasKey( 0, "twice" ) );
	CHECK( map->SetKey( 0, "key", "other" ).has_value() );
	CHECK( map->Text().Bytes().contains( "\nkey \"other\"\n" ) );

	// a value that stays the same keeps its spaces
	const std::string before = map->Text().Bytes();
	CHECK(
		map->SetKey( 0, "message", "caf\xe9 \\ // no comment" ).has_value() );
	CHECK( map->Text().Bytes() == before );

	// before the brush, not behind it with the origin
	CHECK( map->SetKey( 4, "x", "y" ).has_value() );
	CheckSameAsFresh( *map );
	CheckSameAsMapFile( *map );
}

/*
==============================================================================

    Entities

==============================================================================
*/

static const char *const twoDoors = "Version 2\n"
									"// entity 0\n"
									"{\n"
									"\"classname\" \"worldspawn\"\n"
									"}\n"
									"// the door\n"
									"// entity 1\n"
									"{\n"
									"\"classname\" \"func_door\"\n"
									"\"name\" \"door_a\"\n"
									"\"model\" \"door_a\"\n"
									"\"target1\" \"DOOR_B\"\n"
									"\"target\" \"door_a\"\n"
									"}\n"
									"// entity 2\n"
									"{\n"
									"\"classname\" \"func_door\"\n"
									"\"name\" \"door_b\"\n"
									"\"buddy\" \"door_a\"\n"
									"\"clipmodel\" \"door_a\"\n"
									"\"text\" \"door_a\"\n"
									"\"bind\" \"worldspawn\"\n"
									"}\n";

TEST( map, CreateAndDelete ) {
	const auto map = MakeMap( twoDoors );

	const auto created =
		map->CreateEntity( "light", { { "origin", "1 2 3" } } );
	CHECK( created && *created == 3 );
	CHECK( map->Text().Bytes()
		== std::string( twoDoors )
			+ "// entity 3\n{\n\"classname\" \"light\"\n"
			  "\"name\" \"light_1\"\n\"origin\" \"1 2 3\"\n}\n" );
	CHECK( map->CreateEntity( "light" ).has_value() );
	CHECK( map->NameOf( 4 ) == "light_2" );
	CHECK( map->CreateEntity( "light", { { "Name", "door_A" } } ).error().code
		== EDIT_ALREADY_EXISTS );
	CHECK( !map->CreateEntity( "" ) );
	CHECK( !map->CreateEntity( "a\"b" ) );

	const int which[] = { 4, 3, 1, 3 };
	CHECK( map->DeleteEntities( which ).has_value() );
	CHECK_EQ( map->NumEntities(), 2 );
	CHECK( map->NameOf( 1 ) == "door_b" );
	CHECK( map->Text().Bytes().contains( "}\n// the door\n// entity 2\n{" ) );
	CheckSameAsFresh( *map );

	CHECK( !map->DeleteEntities( std::vector{ 1, 0 } ) );
	CHECK( !map->DeleteEntities( std::vector{ 1, 2 } ) );
	CHECK_EQ( map->NumEntities(), 2 );

	const auto created2 = idEditMap::New();
	CHECK( created2->CreateEntity( "light" ).has_value() );
	CheckSameAsMapFile( *created2 );
}

TEST( map, Duplicate ) {
	const auto map = MakeMap( twoDoors );

	const auto first = map->DuplicateEntities( std::vector{ 1, 2 } );
	CHECK( first && *first == 3 );
	CHECK( map->Text().Bytes().starts_with( twoDoors ) );
	CHECK( map->NameOf( 3 ) == "func_door_1" );
	CHECK( map->NameOf( 4 ) == "func_door_2" );

	// among the copies, and out of them
	CHECK( map->Value( 3, "model" ) == "func_door_1" );
	CHECK( map->Value( 3, "target" ) == "func_door_1" );
	CHECK( map->Value( 3, "target1" ) == "func_door_2" );
	CHECK( map->Value( 4, "buddy" ) == "func_door_1" );
	CHECK( map->Value( 4, "text" ) == "door_a" );
	CHECK( map->Value( 4, "bind" ) == "worldspawn" );

	CHECK( map->DuplicateEntities( std::vector{ 2 } ).has_value() );
	CHECK( map->NameOf( 5 ) == "func_door_3" );
	CHECK( map->Value( 5, "buddy" ) == "door_a" );
	CHECK( !map->DuplicateEntities( std::vector{ 0 } ) );
	CheckSameAsFresh( *map );

	// without a name and a line end
	const auto odd = MakeMap( "{}{\"classname\" \"light\"}" );
	CHECK( odd->DuplicateEntities( std::vector{ 1 } ).has_value() );
	CHECK( odd->NameOf( 2 ) == "light_1" );
	CheckSameAsMapFile( *odd );
}

TEST( map, Rename ) {
	const auto map = MakeMap( twoDoors );

	auto renamed = map->RenameEntity( 1, "gate" );
	CHECK( renamed.has_value() );
	CHECK( map->NameOf( 1 ) == "gate" );
	CHECK( map->Value( 1, "model" ) == "gate" );
	CHECK( map->Value( 1, "target" ) == "gate" );
	CHECK( map->Value( 1, "target1" ) == "DOOR_B" );
	CHECK( map->Value( 2, "buddy" ) == "gate" );
	CHECK( map->Value( 2, "clipmodel" ) == "gate" );
	CHECK( map->Value( 2, "text" ) == "door_a" );
	CHECK( renamed && renamed->numReferences == 3 );
	CHECK( renamed
		&& renamed->kept == ( std::vector<editMention_t>{ { 2, "text" } } ) );

	CHECK(
		map->RenameEntity( 1, "Door_b" ).error().code == EDIT_ALREADY_EXISTS );
	CHECK( map->RenameEntity( 1, "Gate" ).has_value() );
	CHECK( map->Value( 2, "buddy" ) == "Gate" );
	CHECK( !map->RenameEntity( 1, " " ) );
	CHECK( !map->RenameEntity( 7, "x" ) );

	// of two with one name, the other keeps the references
	CHECK( map->SetKey( 2, "name", "Gate" ).has_value() );
	renamed = map->RenameEntity( 1, "first" );
	CHECK( renamed && renamed->numReferences == 0 );
	CHECK( map->Value( 1, "model" ) == "first" );
	CHECK( map->Value( 2, "buddy" ) == "Gate" );
	CheckSameAsFresh( *map );
}

TEST( map, Addresses ) {
	const auto map = MakeMap( twoDoors );
	CHECK( map->CreateEntity( "light" ).has_value() );
	CHECK( map->RemoveKey( 3, "name" ).has_value() );

	CHECK( map->Address( 0 ) == "#0" );
	CHECK( map->Address( 1 ) == "door_a" );
	CHECK( map->Address( 3 ) == "#3" );
	CHECK( map->Resolve( "DOOR_a" ) == 1 );
	CHECK( map->Resolve( "#3" ) == 3 );
	for ( const char *wrong : { "", "#", "#4", "#-1", "#1x", "door" } ) {
		CHECK( map->Resolve( wrong ).error().code == EDIT_NOT_FOUND );
	}

	CHECK( map->Find( "door_a" ).size() == 1 && map->Find( "x" ).empty() );
	CHECK( map->SetKey( 2, "name", "Door_A" ).has_value() );
	CHECK( map->Find( "door_a" ) == ( std::vector{ 1, 2 } ) );
	CHECK( map->Resolve( "door_a" ).error().code == EDIT_AMBIGUOUS );
	CHECK( map->Address( 1 ) == "#1" && map->Address( 2 ) == "#2" );

	CHECK( map->SetKey( 2, "name", "#1" ).has_value() );
	CHECK( map->Address( 2 ) == "#2" && map->Resolve( "#1" ) == 1 );
}

// an id is the entity, not its place, its name or its text
TEST( map, Ids ) {
	const auto    map = MakeMap( twoDoors );
	idEditHistory history;
	history.Attach( *map );

	const int a = map->IdOf( 1 );
	const int b = map->IdOf( 2 );
	CHECK( a != b && map->IdOf( 3 ) == -1 && map->IndexOf( 99 ) == -1 );

	CHECK( map->RenameEntity( 1, "gate" ).has_value() );
	CHECK( map->DeleteEntities( std::vector{ 1 } ).has_value() );
	CHECK( map->IndexOf( a ) == -1 && map->IndexOf( b ) == 1 );

	CHECK( map->CreateEntity( "light" ).has_value() );
	const int light = map->IdOf( 2 );
	CHECK( light != a && light != b );

	{
		// one step that takes one away and makes one
		idEditStep step( history, "swap", "user" );
		CHECK( map->DeleteEntities( std::vector{ 1 } ).has_value() );
		CHECK( map->CreateEntity( "light" ).has_value() );
		step.Commit();
	}
	const int second = map->IdOf( 2 );

	CHECK( history.Undo().has_value() );
	CHECK( map->IdOf( 1 ) == b && map->IdOf( 2 ) == light );
	CHECK( history.Undo().has_value() );
	CHECK( history.Undo().has_value() );
	CHECK( map->IdOf( 1 ) == a && map->IdOf( 2 ) == b );
	CHECK( history.Undo().has_value() );
	CHECK( map->Text().Bytes() == twoDoors && map->IndexOf( a ) == 1 );

	while ( history.Redo() ) {}
	CHECK( map->IdOf( 1 ) == light && map->IdOf( 2 ) == second );

	// what is canceled leaves no trace
	{
		const idEditStep canceled( history, "delete", "user" );
		CHECK( map->DeleteEntities( std::vector{ 1, 2 } ).has_value() );
	}
	CHECK( map->IndexOf( light ) == 1 && map->IndexOf( second ) == 2 );
}

TEST( map, References ) {
	for ( const char *key : { "target", "Target12", "targetname", "bind",
			  "guiTarget3", "floorDoor_2", "alt_path1", "trigger" } ) {
		CHECK( EditKey_IsReference( key ) );
	}
	for ( const char *key :
		{ "", "name", "model", "tar", "binding", "classname", "alt_path" } ) {
		CHECK( !EditKey_IsReference( key ) );
	}
}

/*
==============================================================================

    Primitives as text

==============================================================================
*/

TEST( map, Primitives ) {
	const auto map = MakeMap( twoDoors );
	const auto box = EditBrush_ToText( EditBrush_Box(
		idBounds( idVec3( 0, 0, 0 ), idVec3( 64, 32, 0.1f ) ), "textures/a" ) );

	CHECK_EQ( box.c_str(),
		"{\n brushDef3\n {\n"
		"  ( 0 0 -1 0 ) ( ( 0.015625 0 0 ) ( 0 0.015625 0 ) ) "
		"\"textures/a\" 0 0 0\n"
		"  ( 0 0 1 -0.1000000015 ) ( ( 0.015625 0 0 ) ( 0 0.015625 0 ) ) "
		"\"textures/a\" 0 0 0\n"
		"  ( 0 -1 0 0 ) ( ( 0.015625 0 0 ) ( 0 0.015625 0 ) ) "
		"\"textures/a\" 0 0 0\n"
		"  ( 1 0 0 -64 ) ( ( 0.015625 0 0 ) ( 0 0.015625 0 ) ) "
		"\"textures/a\" 0 0 0\n"
		"  ( 0 1 0 -32 ) ( ( 0.015625 0 0 ) ( 0 0.015625 0 ) ) "
		"\"textures/a\" 0 0 0\n"
		"  ( -1 0 0 0 ) ( ( 0.015625 0 0 ) ( 0 0.015625 0 ) ) "
		"\"textures/a\" 0 0 0\n"
		" }\n}\n" );

	editPatch_t patch = { .material = "textures/p", .width = 1, .height = 2 };
	patch.points = { { idVec3( 1, 2, 3 ), idVec2( 0, 0.5f ) },
		{ idVec3( 4, 5, 6 ), idVec2( 1, 1 ) } };
	patch.keys = { { "a", "b" } };
	CHECK_EQ( EditPatch_ToText( patch ).c_str(),
		"{\n patchDef2\n {\n  \"textures/p\"\n  ( 1 2 0 0 0 )\n  (\n"
		"   (  ( 1 2 3 0 0.5 ) ( 4 5 6 1 1 ) )\n"
		"  )\n  \"a\" \"b\"\n }\n}\n" );

	// the world has no model, a door gets one with its first brush
	CHECK(
		map->AddPrimitives( 0, std::vector{ box, EditPatch_ToText( patch ) } )
		== 0 );
	CHECK( !map->HasKey( 0, "model" ) );
	CHECK( map->Text().Bytes().contains(
		"\"worldspawn\"\n// primitive 0\n{\n brushDef3" ) );
	CHECK( map->Text().Bytes().contains( "}\n// primitive 1\n{\n patchDef2" ) );
	CHECK( map->AddPrimitives( 2, std::vector{ box } ) == 0 );
	CHECK( map->Value( 2, "model" ) == "door_b" );
	CHECK( map->IsPatch( 0, 1 ) && !map->IsPatch( 0, 0 ) );
	CheckSameAsFresh( *map );
	CheckSameAsMapFile( *map );

	CHECK( map->ReplacePrimitive( 0, 1, box ).has_value() );
	CHECK( !map->IsPatch( 0, 1 ) );
	CHECK( map->RemovePrimitives( 0, std::vector{ 0 } ).has_value() );
	CHECK_EQ( map->NumPrimitives( 0 ), 1 );
	CHECK( map->RemovePrimitives( 0, std::vector{ 0 } ).has_value() );
	CHECK( map->RemovePrimitives( 2, std::vector{ 0 } ).has_value() );
	CHECK( map->RemoveKey( 2, "model" ).has_value() );
	CHECK( map->Text().Bytes() == twoDoors );

	// text that would close the entity, or is damaged
	CHECK( !map->AddPrimitives( 0, std::vector<std::string>{ box + "}" } ) );
	CHECK( !map->AddPrimitives( 0, std::vector<std::string>{ box + box } ) );
	const auto damaged = map->AddPrimitives(
		0, std::vector<std::string>{ "{\nbrushDef3\n{\n( 1 2 )" } );
	CHECK( !damaged && damaged.error().line == 4 );
	CHECK( !map->RemovePrimitives( 0, std::vector{ 0 } ) );
	CHECK( map->Text().Bytes() == twoDoors );
}

/*
==============================================================================

    Checks

==============================================================================
*/

TEST( map, Check ) {
	const auto map = MakeMap( twoDoors );
	CHECK( EditMap_Check( *map ).empty() );

	CHECK( map->SetKey( 1, "target1", "gone" ).has_value() );
	CHECK( map->SetKey( 1, "trigger", "1" ).has_value() );
	CHECK(
		map->CreateEntity( "lihgt", { { "focus", "player1" } } ).has_value() );
	CHECK( map->SetKey( 3, "name", "Door_A" ).has_value() );
	CHECK( map->CreateEntity( "worldspawn" ).has_value() );

	const auto findings = EditMap_Check( *map, []( std::string_view name ) {
		return name == "func_door" || name == "worldspawn";
	} );
	CHECK_EQ( findings.size(), 4 );
	if ( findings.size() == 4 ) {
		CHECK( findings[0].code == "dead-target" && findings[0].entity == 1 );
		CHECK_EQ( findings[0].line, map->PlaceOf( 1 ).line );
		CHECK( findings[1].code == "duplicate-name" );
		CHECK( findings[2].code == "unknown-class" );
		CHECK_EQ( findings[2].line, map->PlaceOf( 3 ).line );
		CHECK( findings[3].code == "no-world" && findings[3].entity == 4 );
	}

	const auto odd = EditMap_Check( *MakeMap( oddMap ) );
	CHECK_EQ( odd.size(), 4 );
	CHECK( odd[0].code == "duplicate-key" );
	CHECK( odd[1].code == "no-class" );
	CHECK( EditMap_Check( *MakeMap( "" ) )[0].code == "no-world" );
}

/*
==============================================================================

    The maps of the demo, with SKTECH4_DATA

==============================================================================
*/

/*
================
ReadDemoMaps
================
*/
static std::vector<std::string> ReadDemoMaps() {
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

TEST( demo, Maps ) {
	for ( const std::string &bytes : ReadDemoMaps() ) {
		const auto start = std::chrono::steady_clock::now();
		const auto map = MakeMap( bytes );
		const std::chrono::duration<double, std::milli> time =
			std::chrono::steady_clock::now() - start;

		printf( "%d entities, %.1f MB in %.0f ms\n", map->NumEntities(),
			bytes.size() / 1e6, time.count() );
		CHECK( map->Text().Bytes() == bytes );
		CheckSameAsMapFile( *map );

		// every name goes, and undo gives them back
		idEditHistory history;
		history.Attach( *map );
		const auto startRename = std::chrono::steady_clock::now();
		int        numRenamed = 0;
		for ( int i = 1; i < map->NumEntities(); i += 20 ) {
			CHECK( map->RenameEntity( i, va( "renamed_%d", i ) ).has_value() );
			numRenamed++;
		}
		const std::chrono::duration<double, std::milli> timeRename =
			std::chrono::steady_clock::now() - startRename;
		printf( "a rename in %.1f ms\n", timeRename.count() / numRenamed );

		CheckSameAsFresh( *map );
		CheckSameAsMapFile( *map );
		while ( history.Undo() ) {}
		CHECK( map->Text().Bytes() == bytes );
	}
}
