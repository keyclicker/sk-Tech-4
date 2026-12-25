// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <numeric>

#include "precompiled.h"

#include "EditMapChanges.h"
#include "EditMapQuery.h"
#include "ListParms.h"
#include "MapParms.h"
#include "Operations.h"

/*
==============================================================================

    Brushes, and what they have in common with patches

    Both are numbered together in their entity, so what works on either of
    them is here: `brush.move` moves patches as well.

==============================================================================
*/

/*
================
Summary

What a list has of a brush or a patch
================
*/
static idJson Summary( const idEditMap &map, int entity, int primitive ) {
	idJson materials = idJson::Array();
	for ( const std::string &material :
		EditMap_Materials( map, entity, primitive ) ) {
		materials.Append( material );
	}

	return idJson::Object( {
		{ "entity", map.Address( entity ) },
		{ "brush", primitive },
		{ "type", map.IsPatch( entity, primitive ) ? "patch" : "brush" },
		{ "bounds",
			ToJson( EditMap_PrimitiveBounds( map, entity, primitive ) ) },
		{ "materials", materials },
	} );
}

/*
================
BrushFind
================
*/
static editResult_t<idJson> BrushFind(
	idEditSession &session, const idEditParms &parms ) {
	return OpenMap( session, parms )
		.and_then( [&]( const idEditMap *map ) -> editResult_t<idJson> {
			editPrimitiveQuery_t query = { .box = FindBox( parms ) };

			if ( parms.Has( "entity" ) ) {
				const auto entity =
					ResolveEntity( *map, parms.GetString( "entity" ) );
				if ( !entity ) {
					return std::unexpected( entity.error() );
				}
				query.entity = *entity;
			}
			if ( parms.Has( "material" ) ) {
				query.material = parms.GetString( "material" );
			}

			const std::vector<editPrimitiveId_t> found =
				EditMap_FindPrimitives( *map, query );
			idJson list = idJson::Array();
			for ( size_t i = 0; i < CountWithin( parms, found.size() ); i++ ) {
				list.Append( Summary( *map, found[i].first, found[i].second ) );
			}
			return idJson::Object( {
				{ "total", found.size() },
				{ "brushes", list },
			} );
		} );
}

/*
================
SidesToJson
================
*/
static idJson SidesToJson( const editBrush_t &brush ) {
	const std::vector<idFixedWinding> windings = EditBrush_Windings( brush );
	idJson                            sides = idJson::Array();

	for ( size_t i = 0; i < brush.sides.size(); i++ ) {
		const editSide_t &side = brush.sides[i];

		idJson points = idJson::Array();
		for ( int j = 0; j < windings[i].GetNumPoints(); j++ ) {
			points.Append( windings[i][j].ToVec3() );
		}

		sides.Append( idJson::Object( {
			{ "side", i },
			{ "normal", side.plane.Normal() },
			{ "distance", side.plane.Dist() + 0.0f }, // -0 is 0
			{ "material", side.material },
			{ "texture",
				idJson::Array( { side.texture[0], side.texture[1] } ) },
			{ "points", points },
		} ) );
	}
	return sides;
}

/*
================
BrushGet
================
*/
static editResult_t<idJson> BrushGet(
	idEditSession &session, const idEditParms &parms ) {
	return WithEntity( session, parms, [&]( idEditMap &map, int entity ) {
		const int primitive = parms.GetInteger( "brush" );

		return EditMap_BrushInWorld( map, entity, primitive )
			.transform( [&]( const editBrush_t &brush ) {
				idJson json = Summary( map, entity, primitive );

				json.Set( "line", map.PlaceOf( entity, primitive ).line );
				json.Set( "sides", SidesToJson( brush ) );
				return json;
			} )
			.transform_error( [&]( editError_t error ) {
				if ( map.IsPatch( entity, primitive ) ) {
					error.hint = "`sk4 patch get` shows it";
				}
				return error;
			} );
	} );
}

/*
================
FindShape

The brush that `min` and `max` or `points` describe
================
*/
static editResult_t<editBrush_t> FindShape(
	idEditSession &session, const idEditParms &parms ) {
	constexpr size_t MAX_CORNERS = 64;

	const std::string material = parms.GetString( "material" );
	const bool        hasPoints = parms.Has( "points" );

	if ( parms.Has( "min" ) != parms.Has( "max" )
		|| parms.Has( "min" ) == hasPoints ) {
		return EditFail( EDIT_INVALID_PARAMETER,
			"a brush needs either \"min\" and \"max\" or \"points\"" );
	}

	const auto size = FindTextureSize( session, material );
	if ( !size ) {
		return std::unexpected( size.error() );
	}

	if ( hasPoints ) {
		const std::vector<idVec3> points = parms.GetVectors( "points" );
		if ( points.size() > MAX_CORNERS ) {
			return EditFail( EDIT_INVALID_PARAMETER,
				"a brush can't have more than " + std::to_string( MAX_CORNERS )
					+ " corners" );
		}
		return EditBrush_Hull( points, material, *size );
	}

	const idBounds box( parms.GetVector( "min" ), parms.GetVector( "max" ) );
	for ( int i = 0; i < 3; i++ ) {
		if ( !( box[0][i] < box[1][i] ) ) {
			return EditFail( EDIT_INVALID_PARAMETER,
				"\"min\" has to be less than \"max\" on each axis" );
		}
	}
	return EditBrush_Box( box, material, *size );
}

/*
================
FindTexture

The rows of `texture`, none if it isn't given
================
*/
static editResult_t<std::vector<idVec3>> FindTexture(
	const idEditParms &parms ) {
	if ( !parms.Has( "texture" ) ) {
		return {};
	}

	std::vector<idVec3> rows = parms.GetVectors( "texture" );
	if ( rows.size() != 2 ) {
		return EditFail( EDIT_INVALID_PARAMETER,
			"\"texture\" has to be two rows of three numbers" );
	}
	return rows;
}

/*
================
BrushCreate
================
*/
static editResult_t<idJson> BrushCreate(
	idEditSession &session, const idEditParms &parms ) {
	const auto texture = FindTexture( parms );
	if ( !texture ) {
		return std::unexpected( texture.error() );
	}

	return WithEntity( session, parms, [&]( idEditMap &map, int entity ) {
		return FindShape( session, parms )
			.and_then( [&]( const editBrush_t &brush ) {
				return EditMap_AddBrushInWorld( map, entity, brush );
			} )
			.and_then( [&]( int primitive ) -> editResult_t<int> {
				if ( texture->empty() ) {
					return primitive;
				}
				return map.SetTexture( entity, primitive, -1, texture->data() )
					.transform( [&] { return primitive; } );
			} )
			.transform( [&]( int primitive ) {
				return Summary( map, entity, primitive );
			} );
	} );
}

/*
==============================================================================

    Changes of several at once

==============================================================================
*/

/*
================
ListToJson

Some brushes of an entity after a change
================
*/
static idJson ListToJson(
	const idEditMap &map, int entity, const std::vector<int> &primitives ) {
	idJson list = idJson::Array();

	for ( const int primitive : primitives ) {
		list.Append( Summary( map, entity, primitive ) );
	}
	return idJson::Object( { { "brushes", list } } );
}

static editResult_t<idJson> BrushDelete(
	idEditSession &session, const idEditParms &parms ) {
	return WithEntity( session, parms, [&]( idEditMap &map, int entity ) {
		return map.RemovePrimitives( entity, parms.GetIntegers( "brushes" ) )
			.transform( [&] {
				return idJson::Object( {
					{ "entity", map.Address( entity ) },
					{ "left", map.NumPrimitives( entity ) },
				} );
			} );
	} );
}

/*
================
BrushAssign
================
*/
static editResult_t<idJson> BrushAssign(
	idEditSession &session, const idEditParms &parms ) {
	return WithEntity( session, parms,
		[&]( idEditMap &map, int from ) -> editResult_t<idJson> {
			const auto to = ResolveEntity( map, parms.GetString( "to" ) );
			if ( !to ) {
				return std::unexpected( to.error() );
			}

			return map
				.MovePrimitives( from, parms.GetIntegers( "brushes" ), *to )
				.transform( [&]( int first ) {
					std::vector<int> moved;
					for ( int i = first; i < map.NumPrimitives( *to ); i++ ) {
						moved.push_back( i );
					}
					return ListToJson( map, *to, moved );
				} );
		} );
}

/*
================
BrushSet
================
*/
static editResult_t<idJson> BrushSet(
	idEditSession &session, const idEditParms &parms ) {
	const int  side = parms.Has( "side" ) ? parms.GetInteger( "side" ) : -1;
	const auto texture = FindTexture( parms );

	if ( parms.Has( "side" ) && side < 0 ) {
		return EditFail(
			EDIT_INVALID_PARAMETER, "\"side\" can't be less than 0" );
	}
	if ( !texture ) {
		return std::unexpected( texture.error() );
	}
	if ( !parms.Has( "material" ) && texture->empty() ) {
		return EditFail( EDIT_INVALID_PARAMETER,
			"there is nothing to set, neither \"material\" nor \"texture\"" );
	}

	return WithEntity( session, parms,
		[&]( idEditMap &map, int entity ) -> editResult_t<idJson> {
			const std::vector<int> brushes = parms.GetIntegers( "brushes" );

			for ( const int brush : brushes ) {
				editResult_t<void> done;

				if ( parms.Has( "material" ) ) {
					done = map.SetMaterial(
						entity, brush, side, parms.GetString( "material" ) );
				}
				if ( done && !texture->empty() ) {
					done =
						map.SetTexture( entity, brush, side, texture->data() );
				}
				if ( !done ) {
					return std::unexpected( done.error() );
				}
			}
			return ListToJson( map, entity, brushes );
		} );
}

/*
================
BrushTransform
================
*/
template<editFindTransform_t findTransform>
static editResult_t<idJson> BrushTransform(
	idEditSession &session, const idEditParms &parms ) {
	return WithEntity( session, parms, [&]( idEditMap &map, int entity ) {
		const std::vector<int> brushes = parms.GetIntegers( "brushes" );

		idBounds bounds;
		bounds.Clear();
		for ( const int brush : brushes ) {
			bounds.AddBounds( EditMap_PrimitiveBounds( map, entity, brush ) );
		}

		return findTransform( parms, bounds )
			.and_then( [&]( const idEditTransform &transform ) {
				return map.TransformPrimitives( entity, brushes, transform,
					parms.GetBool( "lockTextures" ) );
			} )
			.transform( [&] { return ListToJson( map, entity, brushes ); } );
	} );
}

/*
================
BrushDuplicate
================
*/
static editResult_t<idJson> BrushDuplicate(
	idEditSession &session, const idEditParms &parms ) {
	return WithEntity( session, parms,
		[&]( idEditMap &map, int entity ) -> editResult_t<idJson> {
			std::vector<std::string> texts;
			for ( const int brush : parms.GetIntegers( "brushes" ) ) {
				if ( brush < 0 || brush >= map.NumPrimitives( entity ) ) {
					return EditFail( EDIT_NOT_FOUND,
						map.Address( entity ) + " has no brush "
							+ std::to_string( brush ) );
				}
				texts.emplace_back( map.PrimitiveText( entity, brush ) );
			}

			return map.AddPrimitives( entity, texts )
				.and_then( [&]( int first ) {
					std::vector<int> copies( texts.size() );
					std::iota( copies.begin(), copies.end(), first );

					return map
						.TransformPrimitives( entity, copies,
							idEditTransform::Move( parms.GetVector( "by" ) ),
							parms.GetBool( "lockTextures" ) )
						.transform(
							[&] { return ListToJson( map, entity, copies ); } );
				} );
		} );
}

/*
==============================================================================

    The table

==============================================================================
*/

static editParm_t TextureParm() {
	return { .name = "texture",
		.help = "the matrix from places on a side to the texture, two rows of "
				"three numbers: a scale and a shear, and a shift. "
				"`\"0.015625 0 0\" \"0 0.015625 0\"` repeats it every 64 "
				"units. Without it a new brush has two texels of the image "
				"in a unit, as id's maps do. An option for each row on a "
				"command line",
		.type = EDIT_LIST,
		.elements = EDIT_VECTOR };
}

static editParm_t BrushesParm() {
	return { .name = "brushes",
		.help = "their numbers in the entity, from 0. Patches count as well",
		.type = EDIT_LIST,
		.required = true,
		.positional = true,
		.elements = EDIT_INTEGER };
}

/*
================
Brush_AddOperations
================
*/
void Brush_AddOperations( idEditOperationTable &table ) {
	editParm_t searchedEntity = OwnerParm();
	searchedEntity.help = "only those of this entity, `#0` is the world";
	searchedEntity.defaultValue = {};

	table.Add( {
		.name = "brush.find",
		.help = "List brushes and patches of a map, those that everything "
				"given fits to. `brush` is the number in the entity, which "
				"holds until one of the entity is deleted. `bounds` is in the "
				"world.",
		.parms = { MapParm(), searchedEntity,
			{ .name = "material",
				.help = "a pattern for the material of a side, `*` is any "
						"text and `?` any character" },
			BoxMinParm(), BoxMaxParm(), LimitParm() },
		.needs = EDIT_NEEDS_FILES,
		.function = BrushFind,
		.text = "brushes",
	} );

	table.Add( {
		.name = "brush.get",
		.help = "Show a brush with its sides. `normal`, `distance` and "
				"`points`, the corners of a side, are in the world. `texture` "
				"is the matrix that `brush.set` takes.",
		.parms = { MapParm(), EntityParm(),
			{ .name = "brush",
				.help = "its number in the entity, from 0",
				.type = EDIT_INTEGER,
				.required = true,
				.positional = true } },
		.needs = EDIT_NEEDS_FILES,
		.function = BrushGet,
	} );

	table.Add( {
		.name = "brush.create",
		.help = "Add a brush: a box from `min` to `max`, or any convex shape "
				"by its corners. Places are in the world, whatever entity it "
				"is for. The world has to be closed for a level to compile: "
				"walls of a room touch or overlap.",
		.parms = { MapParm(),
			{ .name = "material",
				.help = "for all sides, like `textures/common/caulk`",
				.required = true,
				.positional = true },
			{ .name = "min",
				.help = "the lowest corner of the box",
				.type = EDIT_VECTOR },
			{ .name = "max",
				.help = "the highest corner of the box",
				.type = EDIT_VECTOR },
			{ .name = "points",
				.help = "the corners instead of a box, 4 to 64 in any order. "
						"On a command line one `--points \"x y z\"` for each",
				.type = EDIT_LIST,
				.elements = EDIT_VECTOR },
			TextureParm(), OwnerParm() },
		.needs = EDIT_NEEDS_FILES,
		.changes = true,
		.function = BrushCreate,
	} );

	table.Add( {
		.name = "brush.set",
		.help = "Change the material or the texture of brushes, and the "
				"material of patches.",
		.parms = { MapParm(), EntityParm(), BrushesParm(),
			{ .name = "material", .help = "the new one" }, TextureParm(),
			{ .name = "side",
				.help = "only this side of a brush, as `brush.get` numbers "
						"them. All of them if there is none",
				.type = EDIT_INTEGER } },
		.needs = EDIT_NEEDS_FILES,
		.changes = true,
		.function = BrushSet,
	} );

	table.Add( {
		.name = "brush.assign",
		.help = "Give brushes and patches to another entity. They stay where "
				"they are in the world, and get new numbers.",
		.parms = { MapParm(), EntityParm(), BrushesParm(),
			{ .name = "to",
				.help = "the entity that gets them, `#0` for the world",
				.required = true } },
		.needs = EDIT_NEEDS_FILES,
		.changes = true,
		.function = BrushAssign,
	} );

	table.Add( {
		.name = "brush.delete",
		.help = "Delete brushes and patches of an entity. Those behind them "
				"get new numbers. `left` is how many it still has.",
		.parms = { MapParm(), EntityParm(), BrushesParm() },
		.needs = EDIT_NEEDS_FILES,
		.changes = true,
		.function = BrushDelete,
	} );

	table.Add( {
		.name = "brush.duplicate",
		.help = "Copy brushes and patches of an entity. The copies come "
				"behind the others.",
		.parms = WithMoveParms( { MapParm(), EntityParm(), BrushesParm() } ),
		.needs = EDIT_NEEDS_FILES,
		.changes = true,
		.function = BrushDuplicate,
	} );

	table.Add( {
		.name = "brush.move",
		.help = "Move brushes and patches of an entity.",
		.parms = WithMoveParms( { MapParm(), EntityParm(), BrushesParm() } ),
		.needs = EDIT_NEEDS_FILES,
		.changes = true,
		.function = BrushTransform<FindMove>,
	} );

	table.Add( {
		.name = "brush.rotate",
		.help = "Turn brushes and patches of an entity.",
		.parms = WithRotateParms( { MapParm(), EntityParm(), BrushesParm() } ),
		.needs = EDIT_NEEDS_FILES,
		.changes = true,
		.function = BrushTransform<FindRotation>,
	} );

	table.Add( {
		.name = "brush.scale",
		.help = "Scale or mirror brushes and patches of an entity.",
		.parms = WithScaleParms( { MapParm(), EntityParm(), BrushesParm() } ),
		.needs = EDIT_NEEDS_FILES,
		.changes = true,
		.function = BrushTransform<FindScale>,
	} );
}
