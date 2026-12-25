// SPDX-License-Identifier: GPL-3.0-or-later

#include "../../edit/precompiled.h"

#include "../../edit/EditAssets.h"
#include "../Test.h"

// The references of a file as `type name @text`, where the text is what a
// rename would replace
static std::string Found( const char *path, const std::string &text ) {
	const editReferences_t references = EditAssets_InFile( path, text );
	std::string            found;

	for ( const editReference_t &reference : references.list ) {
		const std::string_view type = reference.asset.type;

		found += found.empty() ? "" : ", ";
		found += type.empty() ? std::string_view( "?" ) : type;
		found += " " + reference.asset.name;
		found += "@";
		found += reference.range.In( text );
	}
	return found + ( references.isCutOff ? " cut off" : "" );
}

TEST( assets, dictionaries ) {
	CHECK_EQ( Found( "def/a.def",
				  "a { \"inherit\" \"B\" \"model\" \"Dir/x.LWO\" "
				  "\"model_x\" \"y\" \"model2\" \"z.prt\" }" )
				  .c_str(),
		"entityDef b@B, file dir/x.lwo@Dir/x.LWO, model y@y, particle z@z" );
	CHECK_EQ( Found( "def/a.def",
				  "a { \"smoke_fly\" \"P.prt-2.5\" \"snd_x\" \"S\" "
				  "\"gui\" \"guis/a.gui\" \"gui_parm1\" \"2\" \"skin\" \"\" }" )
				  .c_str(),
		"particle p@P, sound s@S, file guis/a.gui@guis/a.gui, ? 2@2" );
}

TEST( assets, inKeys ) {
	const auto in = []( const char *key, const char *kind ) {
		return EditAsset_InKey( key, kind, "a" ).value_or( "" );
	};
	CHECK( in( "model", "model" ) == "a" );
	CHECK( in( "model_open", "particle" ) == "a.prt" );
	CHECK( in( "texture", "material" ) == "a" );
	CHECK( in( "mtr_glow", "material" ) == "a" );
	CHECK( in( "def_attach", "entityDef" ) == "a" );
	CHECK( in( "model", "material" ).empty() );
	CHECK( in( "target", "entityDef" ).empty() );
}

TEST( assets, materials ) {
	CHECK_EQ( Found( "materials/a.mtr",
				  "a {\n"
				  "\tqer_editorimage textures/e.tga\n"
				  "\tbumpmap addnormals( N.tga, heightmap( \"h\", 4 ) )\n"
				  "\trenderbump -size 1 2 a/b.tga c.lwo\n"
				  "\t{ blend diffusemap\n map scale( s, 1, -2 )\n"
				  "\t\tred ramp[ time * 2 ] }\n"
				  "\t{ blend add\n videomap loop v.roq }\n"
				  "\t{ fragmentMap 0 clamp nearest f.tga }\n"
				  "\tguisurf guis/a.gui\n"
				  "\tguisurf entity2\n"
				  "}" )
				  .c_str(),
		"image textures/e@textures/e, image n@N, image h@h, image s@s, "
		"table ramp@ramp, file v.roq@v.roq, image f@f, "
		"file guis/a.gui@guis/a.gui" );
}

TEST( assets, decls ) {
	CHECK_EQ(
		Found( "skins/a.skin", "a { model m.ase\n a \"b\"\n * c }" ).c_str(),
		"file m.ase@m.ase, material a@a, material b@b, material c@c" );
	CHECK_EQ( Found( "sound/a.sndshd",
				  "a { volume 2 altSound b\n sound/x.wav\n\"y z.ogg\" }" )
				  .c_str(),
		"sound b@b, file sound/x.wav@sound/x.wav, file y z.ogg@y z.ogg" );
	CHECK_EQ( Found( "def/a.def",
				  "model a {\n inherit b\n mesh m.md5mesh\n"
				  " anim idle i.md5anim, j.md5anim {\n"
				  "  frame 1 sound_body snd_key\n frame 2 sound bang\n"
				  "  frame 3 trigger_fx joint boom\n frame 4 melee claw\n"
				  " }\n}" )
				  .c_str(),
		"model b@b, file m.md5mesh@m.md5mesh, file i.md5anim@i.md5anim, "
		"file j.md5anim@j.md5anim, sound bang@bang, fx boom@boom, "
		"entityDef claw@claw" );
	CHECK_EQ( Found( "af/a.af",
				  "a { settings { model \"m\" skin \"\" }\n"
				  "body \"b\" { model box( ( 0, 0, 0 ) ) } }" )
				  .c_str(),
		"model m@m" );
	CHECK_EQ( Found( "fx/a.fx",
				  "fx a { { particle \"p.prt\" }\n{ light \"l\", 1 }\n"
				  "{ sound \"s\" }\n{ uselight \"l\" } }" )
				  .c_str(),
		"particle p@p, material l@l, sound s@s, ? l@l" );
}

TEST( assets, guis ) {
	CHECK_EQ( Found( "guis/a.gui",
				  "windowDef a {\n background \"b.tga\"\n"
				  " set \"w::background\" \"c\" ;\n"
				  " set \"background\" \"$gui::x\" ;\n localsound \"s\" ;\n"
				  " text \"t\"\n}" )
				  .c_str(),
		"material b@b, material c@c, ? $gui::x@$gui::x, sound s@s, ? t@t" );
	CHECK_EQ( Found( "script/a.script", "x( \"a/b\", 'c' ); // \"d\"" ).c_str(),
		"? a/b@a/b" );
}

TEST( assets, maps ) {
	const char *entity = "{\n\"classname\" \"a\"\n\"name\" \"a_1\"\n"
						 "{\n brushDef3\n {\n  ( 0 0 1 0 ) ( ( 1 0 0 ) "
						 "( 0 1 0 ) ) \"wall\" 0 0 0\n }\n}\n}\n";

	CHECK_EQ(
		Found( "maps/a.map", std::string( "Version 2\n" ) + entity ).c_str(),
		"entityDef a@a, ? a_1@a_1, material wall@wall" );
	// the folder isn't in the text, so nobody can replace it
	CHECK_EQ(
		Found( "maps/a.map", std::string( "Version 1\n" ) + entity ).c_str(),
		"entityDef a@a, ? a_1@a_1, material textures/wall@" );
	CHECK( Found( "maps/a.map", "Version 2\n{" ).ends_with( " cut off" ) );
}

TEST( assets, models ) {
	CHECK_EQ(
		Found( "models/a.md5mesh", "mesh {\n shader \"a/b.tga\"\n}" ).c_str(),
		"material a/b@" );
	CHECK_EQ( Found( "models/a.ase",
				  "*BITMAP \"\\\\\\\\pc\\Doom\\Base\\models\\A.tga\"\n"
				  "*BITMAP \"none\"\n" )
				  .c_str(),
		"material models/a@" );

	const std::string lwo( "FORM\0\0\0\x20LWO2TAGS\0\0\0\2x\0"
						   "SURF\0\0\0\6a/b\0\0\0SURF\0\0\1\0c\0",
		46 );
	CHECK_EQ(
		Found( "models/a.lwo", lwo ).c_str(), "material a/b@, material c@" );
	CHECK_EQ( Found( "models/a.lwo", "FORM" ).c_str(), "" );
}
