// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include "EditMapChanges.h"
#include "EditMapQuery.h"
#include "MapParms.h"
#include "Operations.h"

/*
==============================================================================

    Patches, as far as they are not like brushes

==============================================================================
*/

/*
================
PatchGet

With the names and the order that PatchCreate takes
================
*/
static editResult_t<idJson> PatchGet(
	idEditSession &session, const idEditParms &parms ) {
	return WithEntity( session, parms, [&]( idEditMap &map, int entity ) {
		const int primitive = parms.GetInteger( "patch" );

		return EditMap_PatchInWorld( map, entity, primitive )
			.transform( [&]( const editPatch_t &patch ) {
				idJson points = idJson::Array();
				idJson texture = idJson::Array();
				for ( const editPoint_t &point : patch.points ) {
					points.Append( point.xyz );
					texture.Append( point.st.x );
					texture.Append( point.st.y );
				}

				return idJson::Object( {
					{ "entity", map.Address( entity ) },
					{ "patch", primitive },
					{ "line", map.PlaceOf( entity, primitive ).line },
					{ "material", patch.material },
					{ "bounds",
						ToJson( EditMap_PrimitiveBounds(
							map, entity, primitive ) ) },
					{ "columns", patch.width },
					{ "rows", patch.height },
					{ "horizontalSubdivisions", patch.horzSubdivisions },
					{ "verticalSubdivisions", patch.vertSubdivisions },
					{ "points", points },
					{ "texture", texture },
				} );
			} )
			.transform_error( [&]( editError_t error ) {
				if ( error.code == EDIT_INVALID_PARAMETER ) {
					error.hint = "`sk4 brush get` shows it";
				}
				return error;
			} );
	} );
}

/*
================
FindPatch

The patch that the parameters describe
================
*/
static editResult_t<editPatch_t> FindPatch(
	idEditSession &session, const idEditParms &parms ) {
	const std::vector<idVec3> points = parms.GetVectors( "points" );
	const int                 numPoints = static_cast<int>( points.size() );

	editPatch_t patch = {
		.material = parms.GetString( "material" ),
		.width = parms.GetInteger( "columns" ),
		.horzSubdivisions = parms.GetInteger( "horizontalSubdivisions" ),
		.vertSubdivisions = parms.GetInteger( "verticalSubdivisions" ),
	};
	if ( patch.width < 1 || numPoints % patch.width != 0 ) {
		return EditFail( EDIT_INVALID_PARAMETER,
			std::to_string( numPoints ) + " points don't make "
				+ std::to_string( patch.width ) + " columns" );
	}
	if ( patch.horzSubdivisions < 0 || patch.vertSubdivisions < 0 ) {
		return EditFail(
			EDIT_INVALID_PARAMETER, "a number of subdivisions is negative" );
	}
	patch.height = numPoints / patch.width;

	for ( const idVec3 &point : points ) {
		patch.points.push_back( { point, idVec2( 0.0f, 0.0f ) } );
	}
	if ( !parms.Has( "texture" ) ) {
		return FindTextureSize( session, patch.material )
			.transform( [&]( const editTextureSize_t &size ) {
				EditPatch_SetNaturalTexture( patch, size );
				return patch;
			} );
	}

	const std::vector<double> texture = parms.GetNumbers( "texture" );
	if ( texture.size() != points.size() * 2 ) {
		return EditFail( EDIT_INVALID_PARAMETER,
			"\"texture\" has to have two numbers for each point" );
	}
	for ( size_t i = 0; i < points.size(); i++ ) {
		patch.points[i].st = idVec2( static_cast<float>( texture[i * 2] ),
			static_cast<float>( texture[i * 2 + 1] ) );
	}
	return patch;
}

/*
================
PatchCreate
================
*/
static editResult_t<idJson> PatchCreate(
	idEditSession &session, const idEditParms &parms ) {
	return WithEntity( session, parms, [&]( idEditMap &map, int entity ) {
		return FindPatch( session, parms )
			.and_then( [&]( const editPatch_t &patch ) {
				return EditMap_AddPatchInWorld( map, entity, patch );
			} )
			.transform( [&]( int primitive ) {
				return idJson::Object( {
					{ "entity", map.Address( entity ) },
					{ "patch", primitive },
					{ "bounds",
						ToJson( EditMap_PrimitiveBounds(
							map, entity, primitive ) ) },
				} );
			} );
	} );
}

/*
================
SubdivisionsParm
================
*/
static editParm_t SubdivisionsParm( const char *name ) {
	return { .name = name,
		.help = "how finely it is divided, 0 leaves it to the engine",
		.type = EDIT_INTEGER,
		.defaultValue = 0 };
}

/*
================
Patch_AddOperations
================
*/
void Patch_AddOperations( idEditOperationTable &table ) {
	table.Add( {
		.name = "patch.get",
		.help = "Show a patch, a curved surface, as `patch.create` takes it. "
				"`points` are in the world.",
		.parms = { MapParm(), EntityParm(),
			{ .name = "patch",
				.help = "its number in the entity, from 0. Brushes count as "
						"well",
				.type = EDIT_INTEGER,
				.required = true,
				.positional = true } },
		.needs = EDIT_NEEDS_FILES,
		.function = PatchGet,
	} );

	table.Add( {
		.name = "patch.create",
		.help = "Add a patch, a curved surface. It is seen from one side: if "
				"columns go to the right and rows go up, from where you look "
				"at it. A patch doesn't close the world, it needs a brush "
				"behind it. `brush.find`, `brush.set`, `brush.move`, "
				"`brush.rotate`, `brush.scale`, `brush.assign` and "
				"`brush.delete` work on patches, too.",
		.parms = { MapParm(),
			{ .name = "material",
				.help = "like `textures/common/caulk`",
				.required = true,
				.positional = true },
			{ .name = "columns",
				.help = "how many columns of points it has. Columns and rows "
						"are odd numbers from 3",
				.type = EDIT_INTEGER,
				.required = true },
			{ .name = "points",
				.help = "all points in the world, column by column. The curve "
						"goes through every other one, those between pull it. "
						"On a command line one `--points \"x y z\"` for each",
				.type = EDIT_LIST,
				.required = true,
				.elements = EDIT_VECTOR },
			{ .name = "texture",
				.help = "texture coordinates, two numbers for each point. "
						"Without them the texture follows the length of the "
						"surface, as large as on a new brush",
				.type = EDIT_LIST,
				.elements = EDIT_NUMBER },
			SubdivisionsParm( "horizontalSubdivisions" ),
			SubdivisionsParm( "verticalSubdivisions" ), OwnerParm() },
		.needs = EDIT_NEEDS_FILES,
		.changes = true,
		.function = PatchCreate,
	} );
}
