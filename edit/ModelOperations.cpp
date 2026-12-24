// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include "../renderer/ModelManager.h"
#include "EditAssets.h"
#include "EditLexer.h"
#include "EditSession.h"
#include "MapParms.h"
#include "Operations.h"

/*
================
MeshOf

The mesh of a `model` decl, or of the one that it inherits. Empty if it has
none
================
*/
static std::string MeshOf( const idEditDecls &decls, std::string name ) {
	constexpr int MAX_DEPTH = 32; // one can inherit from itself

	for ( int i = 0; i < MAX_DEPTH; i++ ) {
		const editDeclPlace_t *place = decls.Find( DECL_MODELDEF, name );
		if ( !place ) {
			break;
		}

		std::string            parent;
		const editReferences_t uses =
			EditAssets_InDecl( *place->source->file, *place->decl );
		for ( const editReference_t &reference : uses.list ) {
			if ( !idStr::Icmp( reference.key.c_str(), "mesh" ) ) {
				return reference.asset.name;
			}
			if ( !idStr::Icmp( reference.key.c_str(), "inherit" ) ) {
				parent = reference.asset.name;
			}
		}
		name = std::move( parent );
	}
	return {};
}

static idJson Surface(
	std::string_view material, int numVerts, int numTriangles ) {
	return idJson::Object( {
		{ "material", material },
		{ "vertices", numVerts },
		{ "triangles", numTriangles },
	} );
}

/*
================
MeshesOf

The renderer makes the surfaces of an MD5 when it draws them, so they are from
the file, which it could read
================
*/
static idJson MeshesOf( const std::string &text ) {
	idEditLexer src( text, 0, text.size() );
	idToken     token;
	idJson      meshes = idJson::Array();
	std::string material;
	int         numVerts = 0;

	while ( src.Read( token ) ) {
		if ( token == "shader" && src.Read( token ) ) {
			material = token.c_str();
		} else if ( token == "numverts" && src.Read( token ) ) {
			numVerts = token.GetIntValue();
		} else if ( token == "numtris" && src.Read( token ) ) {
			meshes.Append( Surface( material, numVerts, token.GetIntValue() ) );
		}
	}
	return meshes;
}

static idJson SurfacesOf( const idRenderModel &model ) {
	idJson surfaces = idJson::Array();

	for ( int i = 0; i < model.NumSurfaces(); i++ ) {
		const modelSurface_t &surface = *model.Surface( i );

		surfaces.Append( Surface( surface.shader->GetName(),
			surface.geometry->numVerts, surface.geometry->numIndexes / 3 ) );
	}
	return surfaces;
}

static idJson JointsOf( const idRenderModel &model ) {
	const std::span joints( model.GetJoints(), model.NumJoints() );
	idJson          list = idJson::Array();

	for ( const idMD5Joint &joint : joints ) {
		list.Append( idJson::Object( {
			{ "name", joint.name },
			{ "parent",
				joint.parent ? idJson( joint.parent->name ) : idJson() },
		} ) );
	}
	return list;
}

/*
================
ModelInfo
================
*/
static editResult_t<idJson> ModelInfo(
	idEditSession &session, const idEditParms &parms ) {
	const auto decls = session.Decls();
	if ( !decls ) {
		return std::unexpected( decls.error() );
	}

	// as the game does it: a decl comes first
	const std::string name = parms.GetString( "name" );
	const std::string mesh = MeshOf( **decls, name );
	const std::string path =
		mesh.empty() ? EditAsset_Make( ASSET_FILE, name ).name : mesh;

	const std::unique_ptr<idFile> file = EditFiles_Open( path );
	if ( !file ) {
		return std::unexpected( editError_t{ .code = EDIT_NOT_FOUND,
			.message = "there is no model \"" + path + "\"",
			.hint = "`sk4 decl list --type model` and `sk4 file find "
					"\"models/*.lwo\"` look for one" } );
	}

	// it makes a box from a file that it can't read
	const idRenderModel *model = renderModelManager->CheckModel( path.c_str() );
	if ( !model ) {
		return EditFail(
			EDIT_INVALID_FILE, "the engine can't use it as a model", path );
	}

	idJson result = idJson::Object( {
		{ "path", path },
		{ "origin", EditFiles_Origin( *file ).ToJson() },
		{ "bounds", ToJson( model->Bounds() ) },
	} );

	if ( model->NumJoints() == 0 ) {
		result.Set( "surfaces", SurfacesOf( *model ) );
		return result;
	}
	return EditFiles_Read( *file ).transform( [&]( const std::string &text ) {
		result.Set( "surfaces", MeshesOf( text ) );
		result.Set( "joints", JointsOf( *model ) );
		return result;
	} );
}

/*
================
Model_AddOperations
================
*/
void Model_AddOperations( idEditOperationTable &table ) {
	table.Add( {
		.name = "model.info",
		.help = "The surfaces of a model with their materials, its bounds, "
				"and the joints if it is animated. The numbers are those of "
				"the engine, which merges vertices and doubles a surface that "
				"is seen from both sides.",
		.parms = { { .name = "name",
			.help = "a file like `models/a.lwo`, or a decl of the type "
					"`model`",
			.required = true,
			.positional = true } },
		.needs = EDIT_NEEDS_DECLS,
		.function = ModelInfo,
	} );
}
