// SPDX-License-Identifier: GPL-3.0-or-later

#include <map>

#include "precompiled.h"

#include "EditTexture.h"
#include "MapParms.h"
#include "Operations.h"

/*
==============================================================================

    Textures on sides of brushes and on patches

    What lies on them is changed here, and not images. Every operation works on
    many surfaces, on each for itself.

==============================================================================
*/

using editChangeResult_t = editResult_t<editTextureChange_t>;

// what an operation does with one surface
using editFindChange_t = editChangeResult_t ( * )(
	const idEditTexture &texture, const idEditParms &parms );

/*
================
idTextureSizes

A thousand sides have few materials
================
*/
class idTextureSizes {
public:
	explicit idTextureSizes( idEditSession &session ) : session( session ) {}

	editResult_t<editTextureSize_t> Of( const std::string &material ) {
		if ( const auto known = sizes.find( material ); known != sizes.end() ) {
			return known->second;
		}
		return FindTextureSize( session, material )
			.transform( [&]( const editTextureSize_t &size ) {
				sizes.emplace( material, size );
				return size;
			} );
	}

private:
	idEditSession                           &session;
	std::map<std::string, editTextureSize_t> sizes;
};

static editResult_t<void> CheckNoSides( const idEditParms &parms ) {
	if ( parms.Has( "sides" ) ) {
		return EditFail( EDIT_INVALID_PARAMETER,
			"a patch has no sides, leave out \"sides\"" );
	}
	return {};
}

// a texture without an extent has nothing to change, a new one takes its place
static void Repair( editSide_t &side, const editTextureSize_t &size ) {
	if ( EditTexture_IsFlat( side ) ) {
		side = EditSide( side.plane, side.material, size );
	}
}

/*
================
ForEachSurface

Call a function with each of the brushes and one with each patch. They change
it and return whether that went well
================
*/
template<class brushFunction_t, class patchFunction_t>
static editResult_t<idJson> ForEachSurface( idEditMap &map, int entity,
	const idEditParms &parms, const brushFunction_t &changeBrush,
	const patchFunction_t &changePatch ) {
	const std::vector<int> primitives = parms.GetIntegers( "brushes" );

	for ( const int primitive : primitives ) {
		editResult_t<void> done;

		if ( map.IsPatch( entity, primitive ) ) {
			editPatch_t patch = *map.Patch( entity, primitive );
			done = CheckNoSides( parms )
					   .and_then( [&] { return changePatch( patch ); } )
					   .and_then( [&] {
						   return map.SetPatch( entity, primitive, patch );
					   } );
		} else {
			auto brush = map.Brush( entity, primitive );
			if ( !brush ) {
				return std::unexpected( brush.error() );
			}
			done = FindSides( parms, brush->sides.size() )
					   .and_then( [&]( const std::vector<int> &sides ) {
						   return changeBrush( *brush, sides );
					   } )
					   .and_then( [&] {
						   return map.SetBrush( entity, primitive, *brush );
					   } );
		}
		if ( !done ) {
			return std::unexpected( done.error() );
		}
	}
	return idJson::Object( {
		{ "entity", map.Address( entity ) },
		{ "brushes", parms.Get( "brushes" ) },
	} );
}

/*
================
TextureChange

What changes the numbers that are there
================
*/
template<editFindChange_t findChange>
static editResult_t<idJson> TextureChange(
	idEditSession &session, const idEditParms &parms ) {
	return WithEntity( session, parms, [&]( idEditMap &map, int entity ) {
		const idVec3   origin = map.Origin( entity );
		idTextureSizes sizes( session );

		const auto changeBrush = [&]( editBrush_t           &brush,
									 const std::vector<int> &sides ) {
			const auto windings = EditBrush_Windings( brush );

			editResult_t<void> done;
			for ( const int index : sides ) {
				editSide_t &side = brush.sides[index];

				const auto size = sizes.Of( side.material );
				if ( !size ) {
					return editResult_t<void>(
						std::unexpected( size.error() ) );
				}
				Repair( side, *size );

				done =
					findChange(
						idEditTexture( side, windings[index], origin, *size ),
						parms )
						.transform( [&]( const editTextureChange_t &change ) {
							EditTexture_Apply( side, change );
						} );
				if ( !done ) {
					return done;
				}
			}
			return done;
		};
		const auto changePatch = [&]( editPatch_t &patch ) {
			return sizes.Of( patch.material )
				.and_then( [&]( const editTextureSize_t &size ) {
					return findChange( idEditTexture( patch, size ), parms );
				} )
				.transform( [&]( const editTextureChange_t &change ) {
					EditTexture_Apply( patch, change );
				} );
		};
		return ForEachSurface( map, entity, parms, changeBrush, changePatch );
	} );
}

static editPair_t Directions(
	const idEditParms &parms, const char *first, const char *second ) {
	return { parms.GetNumber( first ), parms.GetNumber( second ) };
}

static editChangeResult_t FindMove(
	const idEditTexture &texture, const idEditParms &parms ) {
	return texture.Move( Directions( parms, "right", "up" ) );
}

static editChangeResult_t FindRotation(
	const idEditTexture &texture, const idEditParms &parms ) {
	return texture.Rotate( parms.GetNumber( "degrees" ) );
}

static editChangeResult_t FindScale(
	const idEditTexture &texture, const idEditParms &parms ) {
	const editPair_t factors = Directions( parms, "horizontal", "vertical" );
	if ( factors[0] == 0.0 || factors[1] == 0.0 ) {
		return EditFail( EDIT_INVALID_PARAMETER, "a scale can't be 0" );
	}
	return texture.Scale( factors );
}

static editChangeResult_t FindFit(
	const idEditTexture &texture, const idEditParms &parms ) {
	const editPair_t times = Directions( parms, "horizontal", "vertical" );
	if ( times[0] <= 0.0 || times[1] <= 0.0 ) {
		return EditFail( EDIT_INVALID_PARAMETER,
			"the number of images has to be more than 0" );
	}
	return texture.Fit( times );
}

/*
================
TextureSet

What isn't given stays as it is
================
*/
static editResult_t<idJson> TextureSet(
	idEditSession &session, const idEditParms &parms ) {
	return WithEntity( session, parms, [&]( idEditMap &map, int entity ) {
		const idVec3   origin = map.Origin( entity );
		idTextureSizes sizes( session );

		const auto set = [&]( const char *name, double &number ) {
			if ( parms.Has( name ) ) {
				number = parms.GetNumber( name );
			}
			return parms.Has( name );
		};

		const auto lay =
			[&]( editSide_t &side, const idFixedWinding &winding,
				const editTextureSize_t &size ) -> editResult_t<void> {
			Repair( side, size );
			const idEditTexture before( side, winding, origin, size );
			editTextureLayout_t layout = before.Layout();

			const bool isScaled = set( "horizontal", layout.scale[0] );
			const bool isStretched = set( "vertical", layout.scale[1] );
			const bool isTurned = set( "degrees", layout.degrees );
			if ( layout.scale[0] == 0.0 || layout.scale[1] == 0.0 ) {
				return EditFail( EDIT_INVALID_PARAMETER, "a scale can't be 0" );
			}
			if ( isScaled || isStretched || isTurned ) {
				EditTexture_Apply( side, before.Lay( layout ) );
			}

			// from where it is now, so an image never jumps by a whole one
			const idEditTexture after( side, winding, origin, size );
			const editPair_t    now = after.Layout().shift;
			editPair_t          wanted = now;
			const bool          isMovedRight = set( "right", wanted[0] );
			const bool          isMovedUp = set( "up", wanted[1] );
			if ( isMovedRight || isMovedUp ) {
				EditTexture_Apply( side,
					after.Slide( { wanted[0] - now[0], wanted[1] - now[1] } ) );
			}
			return {};
		};

		const auto changeBrush =
			[&]( editBrush_t           &brush,
				const std::vector<int> &sides ) -> editResult_t<void> {
			const auto windings = EditBrush_Windings( brush );

			for ( const int index : sides ) {
				editSide_t &side = brush.sides[index];

				const editResult_t<void> done =
					sizes.Of( side.material )
						.and_then( [&]( const editTextureSize_t &size ) {
							return lay( side, windings[index], size );
						} );
				if ( !done ) {
					return done;
				}
			}
			return {};
		};
		const auto changePatch = []( editPatch_t & ) -> editResult_t<void> {
			return EditFail( EDIT_NOT_SUPPORTED,
				"each point of a patch has its own place in the texture, so "
				"it can only be moved, turned, scaled, fitted and reset" );
		};
		return ForEachSurface( map, entity, parms, changeBrush, changePatch );
	} );
}

/*
================
TextureReset
================
*/
static editResult_t<idJson> TextureReset(
	idEditSession &session, const idEditParms &parms ) {
	return WithEntity( session, parms, [&]( idEditMap &map, int entity ) {
		idTextureSizes sizes( session );

		const auto changeBrush =
			[&]( editBrush_t           &brush,
				const std::vector<int> &sides ) -> editResult_t<void> {
			for ( const int index : sides ) {
				editSide_t &side = brush.sides[index];

				const auto size = sizes.Of( side.material );
				if ( !size ) {
					return std::unexpected( size.error() );
				}
				side = EditSide( side.plane, side.material, *size );
			}
			return {};
		};
		const auto changePatch = [&]( editPatch_t &patch ) {
			return sizes.Of( patch.material )
				.transform( [&]( const editTextureSize_t &size ) {
					EditPatch_SetNaturalTexture( patch, size );
				} );
		};
		return ForEachSurface( map, entity, parms, changeBrush, changePatch );
	} );
}

/*
================
FindSource

The side that `from`, `fromSide` and `fromEntity` name
================
*/
static editResult_t<editTextureSource_t> FindSource(
	const idEditMap &map, int entity, const idEditParms &parms ) {
	const int primitive = parms.GetInteger( "from" );
	const int index = parms.GetInteger( "fromSide" );
	int       owner = entity;

	if ( parms.Has( "fromEntity" ) ) {
		const auto found =
			ResolveEntity( map, parms.GetString( "fromEntity" ) );
		if ( !found ) {
			return std::unexpected( found.error() );
		}
		owner = *found;
	}

	// a texture is laid out in the world, but not turned with its entity
	const idVec3 origin = map.Origin( owner );
	if ( map.Value( owner, "rotation" ) != map.Value( entity, "rotation" ) ) {
		return EditFail( EDIT_NOT_SUPPORTED,
			"the two entities are turned by another \"rotation\"" );
	}

	return map.Brush( owner, primitive )
		.and_then( [&]( const editBrush_t &brush )
					   -> editResult_t<editTextureSource_t> {
			if ( index < 0
				|| index >= static_cast<int>( brush.sides.size() ) ) {
				return EditFail( EDIT_NOT_FOUND,
					"there is no side " + std::to_string( index ) );
			}
			const editSide_t &side = brush.sides[index];
			if ( EditTexture_IsFlat( side ) ) {
				return EditFail( EDIT_INVALID_PARAMETER,
					"the texture to go on with has no extent" );
			}

			const idFixedWinding winding = EditBrush_Windings( brush )[index];
			const idVec3         middle = winding.GetNumPoints() > 0
						? winding.GetCenter()
						: side.plane.Normal() * side.plane.Dist();
			return EditTexture_Source( side, origin, middle );
		} );
}

/*
================
TextureAlign
================
*/
static editResult_t<idJson> TextureAlign(
	idEditSession &session, const idEditParms &parms ) {
	return WithEntity( session, parms, [&]( idEditMap &map, int entity ) {
		return FindSource( map, entity, parms )
			.and_then( [&]( const editTextureSource_t &source ) {
				const idVec3 origin = map.Origin( entity );

				const auto changeBrush =
					[&]( editBrush_t           &brush,
						const std::vector<int> &sides ) -> editResult_t<void> {
					for ( const int index : sides ) {
						EditTexture_Continue(
							brush.sides[index], origin, source );
					}
					return {};
				};
				const auto changePatch =
					[&]( editPatch_t &patch ) -> editResult_t<void> {
					EditTexture_Continue( patch, origin, source );
					return {};
				};
				return ForEachSurface(
					map, entity, parms, changeBrush, changePatch );
			} );
	} );
}

/*
==============================================================================

    The table

==============================================================================
*/

static editParms_t WithSurfaces( editParms_t parms ) {
	parms.insert( parms.begin(),
		{ MapParm(), EntityParm(), BrushesParm(), SidesParm() } );
	return parms;
}

static editParm_t NumberParm(
	const char *name, const char *help, idJson defaultValue = {} ) {
	return { .name = name,
		.help = help,
		.type = EDIT_NUMBER,
		.defaultValue = std::move( defaultValue ) };
}

/*
================
Texture_AddOperations
================
*/
void Texture_AddOperations( idEditOperationTable &table ) {
	const auto add = [&]( const char *name, const char *help, editParms_t parms,
						 editFunction_t function ) {
		table.Add( {
			.name = name,
			.help = help,
			.parms = WithSurfaces( std::move( parms ) ),
			.needs = EDIT_NEEDS_FILES,
			.changes = true,
			.function = function,
		} );
	};

	add( "texture.set",
		"Lay the texture of sides out. What isn't given stays as it is, and "
		"with another scale or angle the middle of the side keeps its place in "
		"the image. `layout` of `brush.get` has the same numbers. Not for "
		"patches.",
		{ NumberParm( "horizontal",
			  "the scale, 1 as on a new brush: two texels in a unit. A "
			  "negative one mirrors" ),
			NumberParm( "vertical", "the same from top to bottom" ),
			NumberParm( "degrees", "how far it is turned, counterclockwise" ),
			NumberParm( "right",
				"how far it is moved along its own edges, in units and less "
				"than one image" ),
			NumberParm( "up", "the same" ) },
		TextureSet );

	add( "texture.move",
		"Move the texture on sides and patches. Right and up are as you look "
		"at a side, and along the image on a patch.",
		{ NumberParm( "right", "how far, in units", 0 ),
			NumberParm( "up", "the same", 0 ) },
		TextureChange<FindMove> );

	add( "texture.rotate",
		"Turn the texture on sides and patches, around the middle of each.",
		{ { .name = "degrees",
			.help = "counterclockwise, as you look at it",
			.type = EDIT_NUMBER,
			.required = true } },
		TextureChange<FindRotation> );

	add( "texture.scale",
		"Make the texture on sides and patches larger or smaller, from the "
		"middle of each.",
		{ NumberParm( "horizontal",
			  "how many times as wide, -1 mirrors it from left to right", 1 ),
			NumberParm( "vertical",
				"how many times as high, -1 mirrors it from top to bottom",
				1 ) },
		TextureChange<FindScale> );

	add( "texture.fit",
		"Stretch the texture on sides and patches so that whole images fit "
		"onto each, turned as they are.",
		{ NumberParm( "horizontal", "how many side by side", 1 ),
			NumberParm( "vertical", "how many one above the other", 1 ) },
		TextureChange<FindFit> );

	add( "texture.reset",
		"Lay the texture on sides and patches out as on new ones: two texels "
		"in a unit, and on a patch along the length of its surface.",
		{}, TextureReset );

	add( "texture.align",
		"Go on with the material and the texture of a side on others, over the "
		"edges between them, as if all were one sheet that is folded there. A "
		"patch that begins at an edge of the side is unrolled from there. On a "
		"parallel side the texture is where it was.",
		{ { .name = "from",
			  .help = "the brush whose side it is",
			  .type = EDIT_INTEGER,
			  .required = true },
			{ .name = "fromSide",
				.help = "the side, as `brush.get` numbers them",
				.type = EDIT_INTEGER,
				.required = true },
			{ .name = "fromEntity",
				.help = "the entity of that brush, the same one if there is "
						"none" } },
		TextureAlign );
}
