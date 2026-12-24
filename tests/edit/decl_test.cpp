// SPDX-License-Identifier: GPL-3.0-or-later

#include "../../edit/precompiled.h"

#include "../../edit/EditDeclFile.h"
#include "../../edit/EditHistory.h"
#include "../Test.h"

// operations ask for it, but none of them runs here
idDeclManager *declManager = nullptr;

static void Open(
	idEditDeclFile &file, const char *bytes, const char *path = "def/a.def" ) {
	CHECK( file.Open( idEditText( bytes ), path ).has_value() );
}

TEST( decl, folders ) {
	CHECK_EQ(
		EditDecl_FolderForPath( "materials/a.mtr" )->type, DECL_MATERIAL );
	CHECK_EQ( EditDecl_FolderForPath( "DEF/A.DEF" )->type, DECL_ENTITYDEF );

	for ( const char *path :
		{ "a.def", "def/sub/a.def", "def/a.mtr", "materials/a", "" } ) {
		CHECK( !EditDecl_FolderForPath( path ) );
	}

	CHECK_EQ( EditDecl_TypeFromName( "ENTITYDEF" ), DECL_ENTITYDEF );
	CHECK_EQ( EditDecl_TypeFromName( "nix" ), DECL_MAX_TYPES );
	CHECK_EQ( EditDecl_CanonicalName( "A\\b.C/d.tga" ).c_str(), "a/b.c/d" );
}

TEST( decl, places ) {
	idEditDeclFile file;
	Open( file,
		"// a comment with { in it\n"
		"entityDef One { \"a\" \"}\" }\n"
		"\n"
		"\"Two.x\"\n{\n\t{ }\n}\n"
		"export skipped { }\n"
		"model three { } entityDef four { }" );

	CHECK( file.Problems().empty() );
	CHECK_EQ( file.Decls().size(), 4 );

	const editDecl_t &one = file.Decls()[0];
	CHECK_EQ( one.name.c_str(), "one" );
	CHECK_EQ( one.line, 2 );
	CHECK( file.TextOf( one ) == "entityDef One { \"a\" \"}\" }" );
	CHECK( one.nameRange.In( file.Text().Bytes() ) == "One" );
	CHECK( one.body.In( file.Text().Bytes() ) == "{ \"a\" \"}\" }" );

	// without a type it is what the folder is for
	const editDecl_t &two = file.Decls()[1];
	CHECK_EQ( two.name.c_str(), "two" );
	CHECK_EQ( two.type, DECL_ENTITYDEF );
	CHECK_EQ( two.line, 4 );
	CHECK( two.nameRange.In( file.Text().Bytes() ) == "\"Two.x\"" );

	CHECK_EQ( file.Find( DECL_MODELDEF, "three" )->line, 9 );
	CHECK( !file.Find( DECL_ENTITYDEF, "three" ) );
	CHECK( file.TextOf( file.Decls()[3] ) == "entityDef four { }" );
}

// a damaged file can be opened, and tells what the engine makes of it
TEST( decl, damaged ) {
	const struct {
		const char *text;
		int         numDecls;
		int         line;
	} cases[] = {
		{ "{ }\nentityDef a { }", 1, 1 },
		{ "entityDef\n{ }\nentityDef a { }", 1, 1 },
		{ "entityDef a { }\nentityDef b", 1, 2 },
		{ "entityDef a { }\nentityDef", 1, 2 },
		{ "entityDef a\nentityDef { }", 0, 1 },
		{ "\nentityDef a { \"b\" { }", 1, 2 },
		{ "entityDef a { }\n@ entityDef b { }", 1, 2 },
		{ "entityDef a { }\nentityDef b { } }", 2, 2 },
	};

	for ( const auto &test : cases ) {
		idEditDeclFile file;

		Open( file, test.text );
		CHECK_EQ( file.Decls().size(), test.numDecls );
		CHECK( !file.Problems().empty() );
		if ( !file.Problems().empty() ) {
			CHECK_EQ( file.Problems()[0].line, test.line );
		}
	}

	idEditDeclFile file;
	Open( file, "" );
	CHECK( file.Decls().empty() && file.Problems().empty() );
}

TEST( decl, keys ) {
	idEditDeclFile file;
	Open( file,
		"entityDef a {\n"
		"\t\"key\" \"value\" // more\n"
		"\t\"long\" \"one \" \\\n\t\t\"two\"\n"
		"\n\t\"\" \"C:\\n\"\n"
		"}\n"
		"entityDef b { \"a\" \"1\" b \"2\" \"c\" \"3\" }\n"
		"entityDef c { \"a\" \"1\" \"b\" }\n" );
	const std::string &bytes = file.Text().Bytes();

	std::vector<editDeclProblem_t> problems;
	const auto keys = file.KeysOf( file.Decls()[0], &problems );

	CHECK( problems.empty() );
	CHECK_EQ( keys.size(), 3 );
	CHECK( keys[0].keyRange.In( bytes ) == "\"key\"" );
	CHECK( keys[0].valueRange.In( bytes ) == "\"value\"" );
	CHECK_EQ( keys[1].value.c_str(), "one two" );
	CHECK_EQ( keys[1].line, 3 );
	CHECK( keys[1].valueRange.In( bytes ) == "\"one \" \\\n\t\t\"two\"" );
	CHECK_EQ( keys[2].value.c_str(), "C:\\n" );
	CHECK_EQ( keys[2].line, 6 );

	CHECK_EQ( file.KeysOf( file.Decls()[1], &problems ).size(), 1 );
	CHECK_EQ( problems.size(), 1 );
	CHECK_EQ( problems.back().line, 8 );
	CHECK_EQ( file.KeysOf( file.Decls()[2], &problems ).size(), 1 );
	CHECK_EQ( problems.size(), 2 );
}

// it is a document like any other
TEST( decl, change ) {
	idEditDeclFile file;
	Open( file, "a { }\nb { }\n" );

	idEditHistory history;
	history.Attach( file );
	{
		idEditStep step( history, "rename", "me" );
		CHECK( file.Change( { { 0, "a", "\nlonger" } } ).has_value() );
		step.Commit();
	}
	CHECK_EQ( file.Decls()[0].name.c_str(), "longer" );
	CHECK_EQ( file.Decls()[1].line, 3 );

	CHECK( history.Undo().has_value() );
	CHECK_EQ( file.Decls()[0].name.c_str(), "a" );
	CHECK_EQ( file.Decls()[1].line, 2 );
}
