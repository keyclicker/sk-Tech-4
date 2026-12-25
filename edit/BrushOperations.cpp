// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <numeric>

#include "precompiled.h"

#include "EditMapChanges.h"
#include "EditMapQuery.h"
#include "EditShape.h"
#include "EditTexture.h"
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
LayoutToJson

With the names of `texture.set`. Nothing for a texture without an extent
================
*/
static idJson LayoutToJson( const editSide_t &side,
	const idFixedWinding &winding, const editTextureSize_t &size ) {
	if ( EditTexture_IsFlat( side ) ) {
		return {};
	}
	const editTextureLayout_t layout =
		idEditTexture( side, winding, vec3_origin, size ).Layout();

	return idJson::Object( {
		{ "horizontal", layout.scale[0] },
		{ "vertical", layout.scale[1] },
		{ "degrees", layout.degrees },
		{ "right", layout.shift[0] },
		{ "up", layout.shift[1] },
	} );
}

/*
================
SidesToJson
================
*/
static editResult_t<idJson> SidesToJson(
	idEditSession &session, const editBrush_t &brush ) {
	const std::vector<idFixedWinding> windings = EditBrush_Windings( brush );
	idJson                            sides = idJson::Array();

	for ( size_t i = 0; i < brush.sides.size(); i++ ) {
		const editSide_t &side = brush.sides[i];

		const auto size = FindTextureSize( session, side.material );
		if ( !size ) {
			return std::unexpected( size.error() );
		}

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
			{ "layout", LayoutToJson( side, windings[i], *size ) },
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
			.and_then( [&]( const editBrush_t &brush ) {
				return SidesToJson( session, brush );
			} )
			.transform( [&]( const idJson &sides ) {
				idJson json = Summary( map, entity, primitive );

				json.Set( "line", map.PlaceOf( entity, primitive ).line );
				json.Set( "sides", sides );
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
SetLook

`material` and the rows of `texture`, of one brush or patch
================
*/
static editResult_t<void> SetLook( idEditMap &map, int entity, int primitive,
	const idEditParms &parms, const std::vector<idVec3> &texture ) {
	std::vector<int> sides = { -1 };

	if ( parms.Has( "sides" ) ) {
		const auto brush = map.Brush( entity, primitive );
		if ( !brush ) {
			return std::unexpected( brush.error() );
		}
		const auto found = FindSides( parms, brush->sides.size() );
		if ( !found ) {
			return std::unexpected( found.error() );
		}
		sides = *found;
	}

	editResult_t<void> done;
	for ( const int side : sides ) {
		if ( done && parms.Has( "material" ) ) {
			done = map.SetMaterial(
				entity, primitive, side, parms.GetString( "material" ) );
		}
		if ( done && !texture.empty() ) {
			done = map.SetTexture( entity, primitive, side, texture.data() );
		}
	}
	return done;
}

/*
================
BrushSet
================
*/
static editResult_t<idJson> BrushSet(
	idEditSession &session, const idEditParms &parms ) {
	const auto texture = FindTexture( parms );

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
				if ( editResult_t<void> done =
						 SetLook( map, entity, brush, parms, *texture );
					!done ) {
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

    Other shapes

==============================================================================
*/

/*
================
FromWorld

Into the space of an entity
================
*/
static editResult_t<idEditTransform> FromWorld(
	const idEditMap &map, int entity ) {
	const idEditTransform toWorld = map.ToWorld( entity );
	if ( !toWorld.CanInvert() ) {
		return EditFail( EDIT_INVALID_PARAMETER,
			"the \"rotation\" of the entity is no rotation" );
	}
	return toWorld.Inverse();
}

/*
================
idPointMove

Whatever has a corner or a control point at one of the places goes along
================
*/
class idPointMove {
public:
	idPointMove( idEditMap &map, int entity, const idEditTransform &local,
		const std::vector<idVec3> &points, const idVec3 &way )
		: map( map ),
		  entity( entity ),
		  by( local.Direction( EditVector( way ) ) ) {
		for ( const idVec3 &point : points ) {
			places.push_back( local.Point( EditVector( point ) ) );
		}
		isFound.resize( places.size(), false );
	}

	editResult_t<void> Move( int primitive ) {
		return map.IsPatch( entity, primitive ) ? MovePatch( primitive )
												: MoveBrush( primitive );
	}

	// the first that nothing has, -1 if there is none
	int FindLost() const {
		const auto lost = std::ranges::find( isFound, false );
		return lost == isFound.end()
			? -1
			: static_cast<int>( lost - isFound.begin() );
	}

private:
	// what one reads in an answer is a rounded place
	static constexpr double NEAR = 0.1;

	idEditMap                &map;
	int                       entity;
	editVector_t              by;
	std::vector<editVector_t> places; // in the space of the entity
	std::vector<bool>         isFound;

	std::vector<int> CornersAt( const editCorners_t &corners ) {
		std::vector<int> found;
		for ( size_t i = 0; i < places.size(); i++ ) {
			const int corner = corners.Find( places[i], NEAR );
			if ( corner != -1 ) {
				found.push_back( corner );
				isFound[i] = true;
			}
		}
		return found;
	}

	editResult_t<void> MoveBrush( int primitive ) {
		return map.Brush( entity, primitive )
			.and_then( [&]( const editBrush_t &brush ) {
				const std::vector<int> corners =
					CornersAt( EditBrush_Corners( brush ) );
				if ( corners.empty() ) {
					return editResult_t<void>();
				}
				return EditBrush_MoveCorners(
					brush, map.Origin( entity ), corners, by )
					.and_then( [&]( const editBrush_t &moved ) {
						return map.SetBrush( entity, primitive, moved );
					} );
			} );
	}

	editResult_t<void> MovePatch( int primitive ) {
		editPatch_t patch = *map.Patch( entity, primitive );

		for ( editPoint_t &point : patch.points ) {
			const editCorners_t one = { { EditVector( point.xyz ) }, {} };
			if ( !CornersAt( one ).empty() ) {
				point.xyz += idVec3( static_cast<float>( by[0] ),
					static_cast<float>( by[1] ), static_cast<float>( by[2] ) );
			}
		}
		return map.SetPatch( entity, primitive, patch );
	}
};

static editResult_t<void> MovePoints( idEditMap &map, int entity,
	const idEditTransform &local, const idEditParms &parms ) {
	const std::vector<idVec3> points = parms.GetVectors( "points" );
	idPointMove move( map, entity, local, points, parms.GetVector( "by" ) );

	for ( const int primitive : parms.GetIntegers( "brushes" ) ) {
		if ( editResult_t<void> done = move.Move( primitive ); !done ) {
			return done;
		}
	}
	if ( const int lost = move.FindLost(); lost != -1 ) {
		return EditFail( EDIT_NOT_FOUND,
			std::string( "none of the brushes has a corner at " )
				+ points[lost].ToString() );
	}
	return {};
}

static editResult_t<void> MoveSides( idEditMap &map, int entity,
	const idEditTransform &local, const idEditParms &parms ) {
	const editVector_t by =
		local.Direction( EditVector( parms.GetVector( "by" ) ) );

	for ( const int primitive : parms.GetIntegers( "brushes" ) ) {
		editResult_t<void> done =
			map.Brush( entity, primitive )
				.and_then( [&]( const editBrush_t &brush ) {
					return FindSides( parms, brush.sides.size() )
						.and_then( [&]( const std::vector<int> &sides ) {
							return EditBrush_MoveSides( brush, sides, by );
						} );
				} )
				.and_then( [&]( const editBrush_t &moved ) {
					return map.SetBrush( entity, primitive, moved );
				} );
		if ( !done ) {
			return done;
		}
	}
	return {};
}

/*
================
BrushReshape
================
*/
static editResult_t<idJson> BrushReshape(
	idEditSession &session, const idEditParms &parms ) {
	if ( parms.Has( "points" ) == parms.Has( "sides" ) ) {
		return EditFail( EDIT_INVALID_PARAMETER,
			"either \"points\" or \"sides\" say what moves" );
	}

	return WithEntity( session, parms, [&]( idEditMap &map, int entity ) {
		return FromWorld( map, entity )
			.and_then( [&]( const idEditTransform &local ) {
				return parms.Has( "points" )
					? MovePoints( map, entity, local, parms )
					: MoveSides( map, entity, local, parms );
			} )
			.transform( [&] {
				return ListToJson(
					map, entity, parms.GetIntegers( "brushes" ) );
			} );
	} );
}

/*
================
FindCut

The plane that `normal` and `through` describe, in the space of the entity
================
*/
static editResult_t<idPlane> FindCut(
	const idEditMap &map, int entity, const idEditParms &parms ) {
	idVec3 normal = parms.GetVector( "normal" );
	if ( normal.Normalize() == 0.0f ) {
		return EditFail(
			EDIT_INVALID_PARAMETER, "\"normal\" has no direction" );
	}

	return FromWorld( map, entity )
		.transform( [&]( const idEditTransform &local ) {
			const editVector_t turned = local.Normal( EditVector( normal ) );
			const editVector_t point =
				local.Point( EditVector( parms.GetVector( "through" ) ) );

			return idPlane( static_cast<float>( turned[0] ),
				static_cast<float>( turned[1] ),
				static_cast<float>( turned[2] ),
				static_cast<float>( -EditVector_Dot( turned, point ) ) );
		} );
}

/*
================
BrushClip
================
*/
static editResult_t<idJson> BrushClip(
	idEditSession &session, const idEditParms &parms ) {
	const std::string keep = parms.GetString( "keep" );

	return WithEntity( session, parms,
		[&]( idEditMap &map, int entity ) -> editResult_t<idJson> {
			const editResult_t<idPlane> plane = FindCut( map, entity, parms );
			if ( !plane ) {
				return std::unexpected( plane.error() );
			}

			// a material of its own
			std::optional<editSide_t> look;
			if ( parms.Has( "material" ) ) {
				const std::string material = parms.GetString( "material" );
				const auto        size = FindTextureSize( session, material );
				if ( !size ) {
					return std::unexpected( size.error() );
				}
				look = EditSide( *plane, material, *size );
			}
			const auto cut = [&]( const editBrush_t &brush,
								 const idPlane      &towards ) {
				return EditBrush_Cut( brush, map.Origin( entity ), towards,
					look ? &*look : nullptr );
			};

			std::vector<int> parts;
			for ( const int primitive : parms.GetIntegers( "brushes" ) ) {
				if ( map.IsPatch( entity, primitive ) ) {
					return EditFail( EDIT_NOT_SUPPORTED,
						"a patch can't be cut, only brushes can" );
				}
				const auto brush = map.Brush( entity, primitive );
				if ( !brush ) {
					return std::unexpected( brush.error() );
				}
				if ( EditBrush_TestCut( *brush, *plane ) != editCut_t::CUT ) {
					continue;
				}

				editResult_t<int> done = primitive;
				if ( keep != "both" ) {
					done =
						cut( *brush, keep == "front" ? -*plane : *plane )
							.and_then( [&]( const editBrush_t &part ) {
								return map.SetBrush( entity, primitive, part );
							} )
							.transform( [&] { return primitive; } );
				} else {
					done =
						cut( *brush, *plane )
							.and_then( [&]( const editBrush_t &part ) {
								return map.SetBrush( entity, primitive, part );
							} )
							.and_then( [&] { return cut( *brush, -*plane ); } )
							.and_then( [&]( const editBrush_t &part ) {
								return map.AddBrush( entity, part );
							} );
				}
				if ( !done ) {
					return std::unexpected( done.error() );
				}
				parts.push_back( primitive );
				if ( *done != primitive ) {
					parts.push_back( *done );
				}
			}

			if ( parts.empty() ) {
				return EditFail( EDIT_INVALID_PARAMETER,
					"the plane goes through none of the brushes" );
			}
			return ListToJson( map, entity, parts );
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
				"is the matrix that `brush.set` takes, and `layout` says the "
				"same as `texture.set` does.",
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
			SidesParm() },
		.needs = EDIT_NEEDS_FILES,
		.changes = true,
		.function = BrushSet,
	} );

	table.Add( {
		.name = "brush.reshape",
		.help = "Move sides or corners of brushes, and control points of "
				"patches. A side goes along its normal and the others grow and "
				"shrink with it. A corner takes the edges along, and corners "
				"that come together become one. What would break a brush is "
				"refused. The sides of a brush get new numbers if a corner "
				"makes others of them.",
		.parms = { MapParm(), EntityParm(), BrushesParm(), SidesParm(),
			{ .name = "points",
				.help = "instead of sides the places of corners and control "
						"points, as `brush.get` and `patch.get` show them. All "
						"that are there move: two for an edge",
				.type = EDIT_LIST,
				.elements = EDIT_VECTOR },
			{ .name = "by",
				.help = "how far, in the world",
				.type = EDIT_VECTOR,
				.required = true } },
		.needs = EDIT_NEEDS_FILES,
		.changes = true,
		.function = BrushReshape,
	} );

	table.Add( {
		.name = "brush.clip",
		.help = "Cut brushes in two along a plane. Those that it misses stay "
				"as they are. `brushes` are the parts: the one behind the "
				"plane has the old number, the one in front of it a new one.",
		.parms = { MapParm(), EntityParm(), BrushesParm(),
			{ .name = "normal",
				.help = "where the plane looks, in the world",
				.type = EDIT_VECTOR,
				.required = true },
			{ .name = "through",
				.help = "a point of the plane",
				.type = EDIT_VECTOR,
				.required = true },
			{ .name = "keep",
				.help = "the parts that stay",
				.type = EDIT_ENUM,
				.defaultValue = "both",
				.values = { "both", "behind", "front" } },
			{ .name = "material",
				.help = "for the sides where it was cut. They go on with the "
						"side that looks most into their direction if there "
						"is none" } },
		.needs = EDIT_NEEDS_FILES,
		.changes = true,
		.function = BrushClip,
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
