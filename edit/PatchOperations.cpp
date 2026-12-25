// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>

#include "precompiled.h"

#include "EditMapChanges.h"
#include "EditMapQuery.h"
#include "EditPatchShape.h"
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
FindPatchInBox

The one that `shape` and the parameters beside it describe
================
*/
static editResult_t<editPatch_t> FindPatchInBox(
	idEditSession &session, const idEditParms &parms ) {
	if ( !parms.Has( "min" ) || !parms.Has( "max" ) || parms.Has( "columns" )
		|| parms.Has( "points" ) || parms.Has( "texture" ) ) {
		return EditFail( EDIT_INVALID_PARAMETER,
			"a \"shape\" needs \"min\" and \"max\", and has its own points and "
			"texture" );
	}

	const std::string shape = parms.GetString( "shape" );
	const int         degrees = parms.GetInteger( "turn" );
	if ( degrees % 90 != 0 ) {
		return EditFail(
			EDIT_INVALID_PARAMETER, "\"turn\" has to be a right angle" );
	}

	const editPatchBox_t box = {
		.shape = shape == "bevel" ? editPatchShape_t::BEVEL
			: shape == "endcap"   ? editPatchShape_t::ENDCAP
			: shape == "cylinder" ? editPatchShape_t::CYLINDER
								  : editPatchShape_t::FLAT,
		.bounds =
			idBounds( parms.GetVector( "min" ), parms.GetVector( "max" ) ),
		.axis = parms.GetString( "axis" )[0] - 'x',
		.quarters = ( degrees / 90 % 4 + 4 ) % 4,
		.isInside = parms.GetBool( "inside" ),
	};
	for ( int i = 0; i < 3; i++ ) {
		const bool canBeFlat =
			box.shape == editPatchShape_t::FLAT && i == box.axis;
		const float size = box.bounds[1][i] - box.bounds[0][i];
		if ( size < 0.0f || ( size == 0.0f && !canBeFlat ) ) {
			return EditFail( EDIT_INVALID_PARAMETER,
				"\"min\" has to be less than \"max\" on each axis" );
		}
	}

	const std::string material = parms.GetString( "material" );
	return FindTextureSize( session, material )
		.transform( [&]( const editTextureSize_t &size ) {
			editPatch_t patch = EditPatch_InBox( box, material, size );
			patch.horzSubdivisions =
				parms.GetInteger( "horizontalSubdivisions" );
			patch.vertSubdivisions = parms.GetInteger( "verticalSubdivisions" );
			return patch;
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
	if ( parms.Has( "shape" ) ) {
		return FindPatchInBox( session, parms );
	}
	if ( !parms.Has( "columns" ) || !parms.Has( "points" ) ) {
		return EditFail( EDIT_INVALID_PARAMETER,
			"a patch needs either a \"shape\" or \"columns\" and \"points\"" );
	}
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
==============================================================================

    Changes

==============================================================================
*/

static idJson PatchesToJson(
	const idEditMap &map, int entity, const std::vector<int> &patches ) {
	idJson list = idJson::Array();

	for ( const int primitive : patches ) {
		const auto patch = map.Patch( entity, primitive );
		if ( !patch ) {
			continue;
		}
		list.Append( idJson::Object( {
			{ "entity", map.Address( entity ) },
			{ "patch", primitive },
			{ "columns", patch->width },
			{ "rows", patch->height },
			{ "bounds",
				ToJson( EditMap_PrimitiveBounds( map, entity, primitive ) ) },
		} ) );
	}
	return idJson::Object( { { "patches", list } } );
}

/*
================
ChangePatches

Call a function with each of `patches`. It changes it or fails
================
*/
template<class function_t>
static editResult_t<idJson> ChangePatches( idEditSession &session,
	const idEditParms &parms, const function_t &function ) {
	return WithEntity( session, parms,
		[&]( idEditMap &map, int entity ) -> editResult_t<idJson> {
			const std::vector<int> patches = parms.GetIntegers( "patches" );

			for ( const int primitive : patches ) {
				const editResult_t<void> done =
					map.Patch( entity, primitive )
						.and_then( [&]( editPatch_t patch ) {
							return function( patch ).and_then( [&] {
								return map.SetPatch( entity, primitive, patch );
							} );
						} );
				if ( !done ) {
					return std::unexpected( done.error() );
				}
			}
			return PatchesToJson( map, entity, patches );
		} );
}

static editResult_t<idJson> PatchFlip(
	idEditSession &session, const idEditParms &parms ) {
	return ChangePatches(
		session, parms, []( editPatch_t &patch ) -> editResult_t<void> {
			EditPatch_Flip( patch );
			return {};
		} );
}

/*
================
PatchResize
================
*/
static editResult_t<idJson> PatchResize(
	idEditSession &session, const idEditParms &parms ) {
	constexpr int MIN_SIZE = 3;
	constexpr int MAX_SIZE = 63;

	if ( !parms.Has( "columns" ) && !parms.Has( "rows" ) ) {
		return EditFail( EDIT_INVALID_PARAMETER,
			"there is nothing to change, neither \"columns\" nor \"rows\"" );
	}
	for ( const char *name : { "columns", "rows" } ) {
		const int size =
			parms.Has( name ) ? parms.GetInteger( name ) : MIN_SIZE;
		if ( size < MIN_SIZE || size > MAX_SIZE || size % 2 == 0 ) {
			return EditFail( EDIT_INVALID_PARAMETER,
				"columns and rows are odd numbers from "
					+ std::to_string( MIN_SIZE ) + " to "
					+ std::to_string( MAX_SIZE ) );
		}
	}

	return ChangePatches(
		session, parms, [&]( editPatch_t &patch ) -> editResult_t<void> {
			if ( const auto defects = EditPatch_Check( patch );
				!defects.empty() ) {
				return EditFail(
					EDIT_INVALID_PARAMETER, defects.front().message );
			}
			EditPatch_Resize( patch,
				parms.Has( "columns" ) ? parms.GetInteger( "columns" )
									   : patch.width,
				parms.Has( "rows" ) ? parms.GetInteger( "rows" )
									: patch.height );
			return {};
		} );
}

/*
================
PatchCap
================
*/
static editResult_t<idJson> PatchCap(
	idEditSession &session, const idEditParms &parms ) {
	return WithEntity( session, parms,
		[&]( idEditMap &map, int entity ) -> editResult_t<idJson> {
			std::vector<int> made;

			for ( const int primitive : parms.GetIntegers( "patches" ) ) {
				const auto patch = map.Patch( entity, primitive );
				if ( !patch ) {
					return std::unexpected( patch.error() );
				}
				const std::string material = parms.Has( "material" )
					? parms.GetString( "material" )
					: patch->material;
				const auto        size = FindTextureSize( session, material );
				if ( !size ) {
					return std::unexpected( size.error() );
				}

				const std::vector<editPatch_t> caps =
					EditPatch_Caps( *patch, parms.GetBool( "corners" ),
						map.Origin( entity ), material, *size );
				if ( caps.empty() ) {
					return EditFail( EDIT_INVALID_PARAMETER,
						"patch " + std::to_string( primitive )
							+ " is no tube, its ends have no curve to fill" );
				}
				for ( const editPatch_t &cap : caps ) {
					const auto added = map.AddPatch( entity, cap );
					if ( !added ) {
						return std::unexpected( added.error() );
					}
					made.push_back( *added );
				}
			}
			return PatchesToJson( map, entity, made );
		} );
}

static editParm_t PatchesParm() {
	return { .name = "patches",
		.help = "their numbers in the entity, from 0. Brushes count as well",
		.type = EDIT_LIST,
		.required = true,
		.positional = true,
		.elements = EDIT_INTEGER };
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
		.help = "Add a patch, a curved surface: one of the usual shapes in a "
				"box, or any by its points. It is seen from one side: if "
				"columns go to the right and rows go up, from where you look "
				"at it. A patch doesn't close the world, it needs a brush "
				"behind it. `brush.find`, `brush.set`, `brush.move`, "
				"`brush.reshape` and others of `brush` work on patches, too.",
		.parms = { MapParm(),
			{ .name = "material",
				.help = "like `textures/common/caulk`",
				.required = true,
				.positional = true },
			{ .name = "shape",
				.help = "what fills the box from `min` to `max`. A bevel is a "
						"quarter of a tube, an endcap half of one with legs",
				.type = EDIT_ENUM,
				.values = { "flat", "bevel", "endcap", "cylinder" } },
			{ .name = "min",
				.help = "the lowest corner of the box",
				.type = EDIT_VECTOR },
			{ .name = "max",
				.help = "the highest corner of the box",
				.type = EDIT_VECTOR },
			{ .name = "axis",
				.help = "along the tube, or where a flat one looks. That lies "
						"on the lower side of the box",
				.type = EDIT_ENUM,
				.defaultValue = "z",
				.values = { "x", "y", "z" } },
			{ .name = "turn",
				.help = "degrees around the axis, counterclockwise if it "
						"points at you: 0, 90, 180 or 270",
				.type = EDIT_INTEGER,
				.defaultValue = 0 },
			{ .name = "inside",
				.help = "the shape is seen from inside, as an arch is",
				.type = EDIT_BOOL,
				.defaultValue = false },
			{ .name = "columns",
				.help = "instead of a shape, how many columns of points it "
						"has. Columns and rows are odd numbers from 3",
				.type = EDIT_INTEGER },
			{ .name = "points",
				.help = "all points in the world, column by column. The curve "
						"goes through every other one, those between pull it. "
						"On a command line one `--points \"x y z\"` for each",
				.type = EDIT_LIST,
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

	table.Add( {
		.name = "patch.cap",
		.help = "Close both ends of patches that are tubes, with new patches "
				"that look out of them.",
		.parms = { MapParm(), EntityParm(), PatchesParm(),
			{ .name = "corners",
				.help = "fill what is between the curve and the corners of its "
						"box instead, as beside an arch",
				.type = EDIT_BOOL,
				.defaultValue = false },
			{ .name = "material",
				.help = "for the new ones, that of the patch if there is "
						"none" } },
		.needs = EDIT_NEEDS_FILES,
		.changes = true,
		.function = PatchCap,
	} );

	table.Add( {
		.name = "patch.flip",
		.help = "Let patches be seen from the other side.",
		.parms = { MapParm(), EntityParm(), PatchesParm() },
		.needs = EDIT_NEEDS_FILES,
		.changes = true,
		.function = PatchFlip,
	} );

	table.Add( {
		.name = "patch.resize",
		.help = "Give patches more or fewer columns and rows of points. With "
				"more the surface stays exactly as it is, with fewer it is as "
				"near to it as it can be.",
		.parms = { MapParm(), EntityParm(), PatchesParm(),
			{ .name = "columns",
				.help = "how many, an odd number from 3 to 63",
				.type = EDIT_INTEGER },
			{ .name = "rows", .help = "the same", .type = EDIT_INTEGER } },
		.needs = EDIT_NEEDS_FILES,
		.changes = true,
		.function = PatchResize,
	} );
}
