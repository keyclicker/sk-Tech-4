// SPDX-License-Identifier: GPL-3.0-or-later

#include "../../../idlib/precompiled.h"

#include "GardenEdit.h"
#include "GardenGame.h"

/*
==============================================================================

    Entities, for the compiler of maps and the editor

==============================================================================
*/

void idGardenEdit::ParseSpawnArgsToRenderLight(
	const idDict *args, renderLight_t *light ) {
	*light = {};
	light->axis = mat3_identity;
	light->origin = args->GetVector( "origin" );
	light->pointLight = true;
	light->lightRadius = args->GetVector( "light_radius", "300 300 300" );

	const idVec3 color = args->GetVector( "_color", "1 1 1" );
	for ( int i = 0; i < 3; i++ ) {
		light->shaderParms[i] = color[i];
	}
	light->shader = declManager->FindMaterial(
		args->GetString( "texture", "lights/dapple/sun" ) );
}

/*
================
idGardenEdit::ParseSpawnArgsToRenderEntity
================
*/
void idGardenEdit::ParseSpawnArgsToRenderEntity(
	const idDict *args, renderEntity_t *entity ) {
	*entity = {};
	entity->origin = args->GetVector( "origin" );
	entity->axis = idAngles( 0.0f, args->GetFloat( "angle" ), 0.0f ).ToMat3();
	for ( int i = SHADERPARM_RED; i <= SHADERPARM_ALPHA; i++ ) {
		entity->shaderParms[i] = 1.0f;
	}

	if ( const char *model = args->GetString( "model" ); model[0] ) {
		entity->hModel = renderModelManager->FindModel( model );
		entity->bounds = entity->hModel->Bounds();
	}
}

const idDict *idGardenEdit::FindEntityDefDict(
	const char *name, bool makeDefault ) const {
	const auto *def = static_cast<const idDeclEntityDef *>(
		declManager->FindType( DECL_ENTITYDEF, name, makeDefault ) );

	return def ? &def->dict : nullptr;
}

idRenderModel *idGardenEdit::ANIM_GetModelFromEntityDef(
	const char *classname ) {
	return ANIM_GetModelFromEntityDef( FindEntityDefDict( classname, false ) );
}

idRenderModel *idGardenEdit::ANIM_GetModelFromEntityDef( const idDict *args ) {
	return args ? ANIM_GetModelFromName( args->GetString( "model" ) ) : nullptr;
}

idRenderModel *idGardenEdit::ANIM_GetModelFromName( const char *name ) {
	return renderModelManager->CheckModel( name );
}

/*
==============================================================================

    The running game, for sk4

==============================================================================
*/

/*
================
idGardenEdit::HandleRequest
================
*/
void idGardenEdit::HandleRequest(
	const char *operation, const char *parms, idStr &answer ) {
	const auto fail = [&]( const char *code, const char *message ) {
		answer = idJson::Object( {
									 { "error",
										 idJson::Object( {
											 { "code", code },
											 { "message", message },
										 } ) },
								 } )
					 .Write()
					 .c_str();
	};
	const auto succeed = [&]( idJson result ) {
		answer = idJson::Object( { { "result", std::move( result ) } } )
					 .Write()
					 .c_str();
	};

	if ( idStr::Cmp( operation, "game.state" ) == 0 ) {
		succeed( game.State() );
		return;
	}
	if ( idStr::Cmp( operation, "game.get" ) == 0 ) {
		const auto    request = idJson::Parse( parms );
		const idJson *entity = request ? request->Find( "entity" ) : nullptr;
		const std::string name = entity ? entity->GetText().value_or( "" ) : "";

		if ( auto piece = game.PieceState( name.c_str() ) ) {
			succeed( *std::move( piece ) );
		} else {
			fail( "not-found",
				va( "there is no piece \"%s\" in the garden", name.c_str() ) );
		}
		return;
	}
	fail(
		"unknown-operation", va( "the game doesn't know \"%s\"", operation ) );
}
