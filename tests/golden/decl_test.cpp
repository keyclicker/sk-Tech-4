#include "../../idlib/precompiled.h"

#include <string>

#include "../../renderer/tr_local.h"

#include "Golden.h"

/*
==============================================================================

    Parsers of the declarations, with the files for them in tests/data

==============================================================================
*/

/*
================
Text

The text of a decl, as it is in its file or as it was generated
================
*/
static idStr Text( const idDecl *decl ) {
	idStr text;

	text.Fill( ' ', decl->GetTextLength() );
	decl->GetText( &text[0] );
	return text;
}

/*
================
Describe
================
*/
static idStr Describe( const idDict &dict ) {
	idStr text;

	for ( int i = 0; i < dict.GetNumKeyVals(); i++ ) {
		const idKeyValue *pair = dict.GetKeyVal( i );
		text += va(
			"\t%s = %s\n", pair->GetKey().c_str(), pair->GetValue().c_str() );
	}
	return text;
}

TEST( decl, entityDef ) {
	idStr text;

	for ( const char *name :
		{ "test_base", "test_middle", "test_derived", "test_orphan" } ) {
		const idDeclEntityDef *def = static_cast<const idDeclEntityDef *>(
			declManager->FindType( DECL_ENTITYDEF, name ) );

		text += va( "%s\n%s", name, Describe( def->dict ).c_str() );
	}

	CHECK_GOLDEN( "entitydef.txt", text );
}

TEST( decl, table ) {
	idStr text;

	for ( const char *name : { "test_ramp", "test_steps", "test_clamped" } ) {
		const idDeclTable *table = static_cast<const idDeclTable *>(
			declManager->FindType( DECL_TABLE, name ) );

		text += va( "%s\n", name );
		for ( float index = -0.5f; index <= 1.5f; index += 0.125f ) {
			text += va( "\t%g = %.9g\n", index, table->TableLookup( index ) );
		}
	}

	CHECK_GOLDEN( "table.txt", text );
}

TEST( decl, material ) {
	idStr text;

	for ( const char *name : { "test/everything", "test/clip",
			  "test/syntax_error", "textures/test/wall",
			  "textures/editor/visportal", "test/not_there" } ) {
		const idMaterial *material = declManager->FindMaterial( name );

		text += va( "%s\n", name );
		text += va( "\tstate %d description \"%s\"\n", material->GetState(),
			material->GetDescription() );
		text += va( "\tcontents 0x%x surface 0x%x sort %g cull %d\n",
			material->GetContentFlags(), material->GetSurfaceFlags(),
			material->GetSort(), material->GetCullType() );
		text += va( "\tcoverage %d deform %d polygon offset %g spectrum %d\n",
			material->Coverage(), material->Deform(),
			material->GetPolygonOffset(), material->Spectrum() );

		// what the expressions come to
		float     entityParms[MAX_ENTITY_SHADER_PARMS] = { 1, 1, 1, 0.5f, 1 };
		viewDef_t view = {};
		view.floatTime = 3;

		idList<float> registers;
		registers.SetNum( material->GetNumRegisters() );
		material->EvaluateRegisters( registers.Ptr(), entityParms, &view );

		for ( int i = 0; i < material->GetNumStages(); i++ ) {
			const shaderStage_t *stage = material->GetStage( i );
			const int           *color = stage->color.registers;

			text += va( "\tstage %d lighting %d state 0x%x\n", i,
				stage->lighting, stage->drawStateBits );
			text += va( "\t\tcondition %g color %g %g %g %g\n",
				registers[stage->conditionRegister], registers[color[0]],
				registers[color[1]], registers[color[2]], registers[color[3]] );

			if ( stage->texture.hasMatrix ) {
				const auto &matrix = stage->texture.matrix;
				text += va( "\t\tmatrix %g %g %g / %g %g %g\n",
					registers[matrix[0][0]], registers[matrix[0][1]],
					registers[matrix[0][2]], registers[matrix[1][0]],
					registers[matrix[1][1]], registers[matrix[1][2]] );
			}
		}
	}

	CHECK_GOLDEN( "material.txt", text );
}

TEST( decl, skin ) {
	const idDeclSkin *skin = declManager->FindSkin( "test/box" );
	const idMaterial *box = declManager->FindMaterial( "textures/test/box" );
	const idMaterial *wall = declManager->FindMaterial( "textures/test/wall" );
	const idMaterial *curve =
		declManager->FindMaterial( "textures/test/curve" );
	const idMaterial *noDraw =
		declManager->FindMaterial( "textures/test/nodraw" );

	CHECK_EQ( skin->RemapShaderBySkin( box )->GetName(), wall->GetName() );
	CHECK_EQ(
		skin->RemapShaderBySkin( curve )->GetName(), "textures/test/floor" );

	// what is not drawn has no skin
	CHECK_EQ( skin->RemapShaderBySkin( noDraw )->GetName(), noDraw->GetName() );
	CHECK( !skin->RemapShaderBySkin( nullptr ) );

	CHECK_EQ( skin->GetNumModelAssociations(), 1 );
	CHECK_EQ( skin->GetAssociatedModel( 0 ), "box_1" );
}

TEST( decl, sound ) {
	const idSoundShader      *shader = declManager->FindSound( "test_beep" );
	const soundShaderParms_t *parms = shader->GetParms();

	CHECK_EQ( shader->GetDescription(), "never heard" );
	CHECK_EQ( shader->GetMinDistance(), 2 );
	CHECK_EQ( shader->GetMaxDistance(), 20 );
	CHECK_EQ( parms->volume, -6 );
	CHECK_EQ( parms->soundClass, 1 );
	CHECK_EQ( parms->soundShaderFlags, SSF_LOOPING | SSF_NO_OCCLUSION );
	CHECK_EQ( shader->GetNumSounds(), 1 );
	CHECK_EQ( shader->GetSound( 0 ), "sound/test/beep.wav" );
}

TEST( decl, fx ) {
	const idDeclFX *fx = static_cast<const idDeclFX *>(
		declManager->FindType( DECL_FX, "test_fx" ) );
	idStr text = va( "join \"%s\"\n", fx->joint.c_str() );

	for ( int i = 0; i < fx->events.Num(); i++ ) {
		const idFXSingleAction &action = fx->events[i];

		text += va( "event %d type %d name \"%s\" data \"%s\"\n", i,
			action.type, action.name.c_str(), action.data.c_str() );
		text += va( "\tdelay %g duration %g restart %g fade %g %g\n",
			action.delay, action.duration, action.restart, action.fadeInTime,
			action.fadeOutTime );
		text += va( "\tcolor %s radius %g offset %s axis %s\n",
			action.lightColor.ToString(), action.lightRadius,
			action.offset.ToString(), action.axis.ToString() );
	}

	CHECK_GOLDEN( "fx.txt", text );
}

/*
================
decl.roundTrip

The decls the editors write back: parsing what was written has to write
the same again
================
*/
TEST( decl, roundTrip ) {
	idDeclAF *figure = const_cast<idDeclAF *>( static_cast<const idDeclAF *>(
		declManager->FindType( DECL_AF, "figure" ) ) );
	idDeclParticle *smoke =
		const_cast<idDeclParticle *>( static_cast<const idDeclParticle *>(
			declManager->FindType( DECL_PARTICLE, "test_smoke" ) ) );

	figure->Save();
	smoke->Save();
	const idStr figureText = Text( figure );
	const idStr smokeText = Text( smoke );
	CHECK_GOLDEN( "figure.af", figureText );
	CHECK_GOLDEN( "smoke.prt", smokeText );

	figure->Invalidate();
	smoke->Invalidate();
	declManager->FindType( DECL_AF, "figure" );
	declManager->FindType( DECL_PARTICLE, "test_smoke" );
	CHECK_EQ( figure->GetState(), DS_PARSED );
	CHECK_EQ( smoke->GetState(), DS_PARSED );

	figure->Save();
	smoke->Save();
	CHECK_EQ( Text( figure ), figureText );
	CHECK_EQ( Text( smoke ), smokeText );
}

TEST( decl, Names ) {
	// the case, the slashes and an extension don't matter
	const idDecl *decl = declManager->FindType( DECL_SKIN, "Test\\A.B.Skin" );
	CHECK( idStr( decl->GetName() ) == "test/a.b" );
	CHECK( decl == declManager->FindType( DECL_SKIN, "test/a.b.other" ) );

	// longer than any buffer for it
	const std::string name( 5000, 'x' );
	CHECK( declManager->FindType( DECL_SKIN, name.c_str() ) != nullptr );
}

TEST( decl, CreateSaveAndReload ) {
	const char *fileName = "skins/created.skin";

	idDecl *decl =
		declManager->CreateNewDecl( DECL_SKIN, "test/created", fileName );
	CHECK( decl != nullptr );
	CHECK( decl
		== declManager->CreateNewDecl( DECL_SKIN, "test/created", fileName ) );

	decl->SetText( "skin test/created { a b }" );
	CHECK( decl->ReplaceSourceFileText() );
	CHECK( idGolden::ReadFile( fileName ) == "skin test/created { a b }" );

	// the file grows and shrinks with the text
	decl->SetText( "skin test/created { }" );
	CHECK( decl->ReplaceSourceFileText() );
	CHECK( idGolden::ReadFile( fileName ) == "skin test/created { }" );

	// somebody else deletes it: what is loaded stays
	fileSystem->RemoveFile( fileName );
	declManager->ReloadFile( fileName, true );
	CHECK( Text( decl ) == "skin test/created { }" );
}

TEST( decl, EmptyTable ) {
	idDecl *table = declManager->CreateNewDecl(
		DECL_TABLE, "test_empty_table", "materials/empty.mtr" );
	table->SetText( "table test_empty_table { }" );
	table->Invalidate();
	declManager->FindType( DECL_TABLE, "test_empty_table" );
	CHECK_EQ( table->GetState(), DS_DEFAULTED );
}
