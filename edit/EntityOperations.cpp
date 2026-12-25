// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <numeric>

#include "precompiled.h"

#include "EditMapChanges.h"
#include "EditMapQuery.h"
#include "EditReferences.h"
#include "ListParms.h"
#include "MapParms.h"
#include "Operations.h"

/*
==============================================================================

    Looking at entities

==============================================================================
*/

/*
================
Summary

What a list has of an entity
================
*/
static idJson Summary( const idEditMap &map, int entity ) {
	const std::string address = map.Address( entity );
	const auto        name = map.NameOf( entity );
	idJson            json = idJson::Object( {
        { "entity", address },
        { "class", map.ClassName( entity ) },
    } );

	// the address is a number if others have the name, too
	if ( !name.empty() && name != address ) {
		json.Set( "name", name );
	}
	if ( map.HasKey( entity, "origin" ) ) {
		json.Set( "origin", map.Origin( entity ) );
	}
	if ( map.NumPrimitives( entity ) > 0 ) {
		json.Set( "brushes", map.NumPrimitives( entity ) );
	}
	return json;
}

static std::optional<std::string> GetOptional(
	const idEditParms &parms, std::string_view name ) {
	return parms.Has( name ) ? std::optional( parms.GetString( name ) )
							 : std::nullopt;
}

/*
================
EntityFind
================
*/
static editResult_t<idJson> EntityFind(
	idEditSession &session, const idEditParms &parms ) {
	return OpenMap( session, parms ).transform( [&]( const idEditMap *map ) {
		const std::vector<int> found = EditMap_FindEntities( *map,
			{
				.className = GetOptional( parms, "class" ),
				.name = GetOptional( parms, "name" ),
				.key = GetOptional( parms, "key" ),
				.value = GetOptional( parms, "value" ),
				.box = FindBox( parms ),
			} );

		idJson list = idJson::Array();
		for ( size_t i = 0; i < CountWithin( parms, found.size() ); i++ ) {
			idJson entity = Summary( *map, found[i] );
			if ( parms.Has( "key" ) ) {
				entity.Set(
					"value", map->Value( found[i], parms.GetString( "key" ) ) );
			}
			list.Append( std::move( entity ) );
		}
		return idJson::Object( {
			{ "total", found.size() },
			{ "entities", list },
		} );
	} );
}

/*
================
TargetsToJson

The keys that name another entity, and which one
================
*/
static idJson TargetsToJson( const idEditMap &map, int entity ) {
	idJson list = idJson::Array();

	for ( const auto &[key, value] : map.Keys( entity ) ) {
		if ( !EditKey_IsReference( key ) || value.empty() ) {
			continue;
		}
		for ( const int target : map.Find( value ) ) {
			list.Append( idJson::Object( {
				{ "key", key },
				{ "entity", map.Address( target ) },
			} ) );
		}
	}
	return list;
}

/*
================
EntityGet
================
*/
static editResult_t<idJson> EntityGet(
	idEditSession &session, const idEditParms &parms ) {
	return WithEntity( session, parms, []( const idEditMap &map, int entity ) {
		// of a key that is there twice the last one counts
		idJson keys = idJson::Object();
		for ( const auto &[key, value] : map.Keys( entity ) ) {
			keys.Set( idJson( key ).GetUTF8(), value );
		}

		return editResult_t<idJson>( idJson::Object( {
			{ "entity", map.Address( entity ) },
			{ "number", entity },
			{ "class", map.ClassName( entity ) },
			{ "line", map.PlaceOf( entity ).line },
			{ "keys", keys },
			{ "brushes", map.NumPrimitives( entity ) },
			{ "bounds", ToJson( EditMap_EntityBounds( map, entity ) ) },
			{ "targets", TargetsToJson( map, entity ) },
			{ "targetedBy",
				ToJson( map,
					EditMap_FindReferences( map, map.NameOf( entity ) ) ) },
		} ) );
	} );
}

/*
==============================================================================

    Keys

==============================================================================
*/

/*
================
WithRename

Tell what a new name did to the keys that had the old one
================
*/
static idJson WithRename(
	idJson json, const idEditMap &map, const editRename_t &rename ) {
	json.Set( "references", rename.numReferences );
	json.Set( "kept", ToJson( map, rename.kept ) );
	return json;
}

/*
================
EntityCreate
================
*/
static editResult_t<idJson> EntityCreate(
	idEditSession &session, const idEditParms &parms ) {
	const std::string className = parms.GetString( "class" );

	// the class can come later, so this is only a warning
	const auto isClass = MakeClassTest( session );
	if ( !isClass ) {
		return std::unexpected( isClass.error() );
	}
	if ( !( *isClass )( className ) ) {
		session.AddWarning( "there is no entityDef \"" + className + "\"" );
	}

	return OpenMap( session, parms ).and_then( [&]( idEditMap *map ) {
		return map->CreateEntity( className, parms.GetKeys( "keys" ) )
			.transform( [&]( int entity ) { return Summary( *map, entity ); } );
	} );
}

static editResult_t<idJson> EntitySet(
	idEditSession &session, const idEditParms &parms ) {
	return WithEntity( session, parms, [&]( idEditMap &map, int entity ) {
		const editKeys_t keys = parms.GetKeys( "keys" );

		return EditMap_SetKeys( map, entity, keys )
			.transform( [&]( const editRename_t &rename ) {
				const idJson summary = Summary( map, entity );
				const bool   hasName =
					std::ranges::any_of( keys, []( const auto &key ) {
						return EditText_Equal( key.first, "name" );
					} );
				return hasName ? WithRename( summary, map, rename ) : summary;
			} );
	} );
}

static editResult_t<idJson> EntityUnset(
	idEditSession &session, const idEditParms &parms ) {
	return WithEntity( session, parms, [&]( idEditMap &map, int entity ) {
		return EditMap_RemoveKeys( map, entity, parms.GetStrings( "keys" ) )
			.transform( [&] { return Summary( map, entity ); } );
	} );
}

static editResult_t<idJson> EntityRename(
	idEditSession &session, const idEditParms &parms ) {
	return WithEntity( session, parms, [&]( idEditMap &map, int entity ) {
		return map.RenameEntity( entity, parms.GetString( "name" ) )
			.transform( [&]( const editRename_t &rename ) {
				return WithRename( Summary( map, entity ), map, rename );
			} );
	} );
}

/*
==============================================================================

    Whole entities

==============================================================================
*/

/*
================
ChangeEntities
================
*/
template<class function_t>
static editResult_t<idJson> ChangeEntities( idEditSession &session,
	const idEditParms &parms, const function_t &function ) {
	return OpenMap( session, parms ).and_then( [&]( idEditMap *map ) {
		return FindEntities( *map, parms )
			.and_then( [&]( const std::vector<int> &entities ) {
				return function( *map, entities );
			} );
	} );
}

/*
================
EntityDelete
================
*/
static editResult_t<idJson> EntityDelete(
	idEditSession &session, const idEditParms &parms ) {
	return ChangeEntities( session, parms,
		[]( idEditMap              &map,
			const std::vector<int> &entities ) -> editResult_t<idJson> {
			std::vector<std::string> names;
			names.reserve( entities.size() );
			for ( const int entity : entities ) {
				names.emplace_back( map.NameOf( entity ) );
			}

			if ( const auto done = map.DeleteEntities( entities ); !done ) {
				return std::unexpected( done.error() );
			}

			// another entity can still have the name
			std::vector<editMention_t> dead;
			for ( const std::string &name : names ) {
				if ( map.Find( name ).empty() ) {
					dead.append_range( EditMap_FindReferences( map, name ) );
				}
			}
			return idJson::Object( {
				{ "deleted", entities.size() },
				{ "deadTargets", ToJson( map, dead ) },
			} );
		} );
}

/*
================
EntityDuplicate
================
*/
static editResult_t<idJson> EntityDuplicate(
	idEditSession &session, const idEditParms &parms ) {
	return ChangeEntities( session, parms,
		[&]( idEditMap             &map,
			const std::vector<int> &entities ) -> editResult_t<idJson> {
			const auto first = map.DuplicateEntities( entities );
			if ( !first ) {
				return std::unexpected( first.error() );
			}

			std::vector<int> copies( entities.size() );
			std::iota( copies.begin(), copies.end(), *first );
			const auto moved = map.TransformEntities( copies,
				idEditTransform::Move( parms.GetVector( "by" ) ),
				parms.GetBool( "lockTextures" ) );
			if ( !moved ) {
				return std::unexpected( moved.error() );
			}

			idJson list = idJson::Array();
			for ( size_t i = 0; i < copies.size(); i++ ) {
				idJson copy = Summary( map, copies[i] );
				copy.Set( "copyOf", map.Address( entities[i] ) );
				list.Append( std::move( copy ) );
			}
			return idJson::Object( { { "entities", list } } );
		} );
}

/*
================
EntityTransform
================
*/
template<editFindTransform_t findTransform>
static editResult_t<idJson> EntityTransform(
	idEditSession &session, const idEditParms &parms ) {
	return ChangeEntities( session, parms,
		[&]( idEditMap &map, const std::vector<int> &entities ) {
			idBounds bounds;
			bounds.Clear();
			for ( const int entity : entities ) {
				bounds.AddBounds( EditMap_EntityBounds( map, entity ) );
			}

			return findTransform( parms, bounds )
				.and_then( [&]( const idEditTransform &transform ) {
					return map.TransformEntities(
						entities, transform, parms.GetBool( "lockTextures" ) );
				} )
				.transform( [&] {
					idJson list = idJson::Array();
					for ( const int entity : entities ) {
						list.Append( Summary( map, entity ) );
					}
					return idJson::Object( { { "entities", list } } );
				} );
		} );
}

/*
==============================================================================

    The table

==============================================================================
*/

static editParm_t KeysParm( bool required ) {
	editParm_t parm = { .name = "keys",
		.help = "keys and their values, like `\"origin=0 0 64\" "
				"target=door_1`",
		.type = EDIT_KEYS,
		.required = required,
		.positional = true };
	if ( !required ) {
		parm.defaultValue = idJson::Object();
	}
	return parm;
}

/*
================
Entity_AddOperations
================
*/
void Entity_AddOperations( idEditOperationTable &table ) {
	table.Add( {
		.name = "entity.find",
		.help = "List entities of a map, those that everything given fits to. "
				"`brushes` counts patches as well. In a pattern `*` is any "
				"text and `?` any character.",
		.parms = { MapParm(),
			{ .name = "class", .help = "a pattern, like `light*`" },
			{ .name = "name", .help = "a pattern" },
			{ .name = "key",
				.help = "a key that they have, like `target0`. The answer has "
						"its `value`" },
			{ .name = "value",
				.help = "a pattern for the value of `key`, or of any key if "
						"there is none" },
			BoxMinParm(), BoxMaxParm(), LimitParm() },
		.needs = EDIT_NEEDS_FILES,
		.function = EntityFind,
		.text = "entities",
	} );

	table.Add( {
		.name = "entity.get",
		.help = "Show an entity: its keys, where its brushes and patches are, "
				"which entities it names and which ones name it. `bounds` is "
				"only its origin if it has no brushes, the size of a model is "
				"not known.",
		.parms = { MapParm(), EntityParm() },
		.needs = EDIT_NEEDS_FILES,
		.function = EntityGet,
	} );

	table.Add( {
		.name = "entity.create",
		.help = "Add an entity to a map. Without a `name` it gets a free one, "
				"which is in the result. For a door or another entity with a "
				"shape, make its brushes with `brush.create --entity`.",
		.parms = { MapParm(),
			{ .name = "class",
				.help = "the name of an entityDef, like `light`. "
						"`sk4 class show` has the keys of one",
				.required = true,
				.positional = true },
			KeysParm( false ) },
		.needs = EDIT_NEEDS_FILES,
		.changes = true,
		.function = EntityCreate,
	} );

	table.Add( {
		.name = "entity.set",
		.help = "Set keys of an entity, new ones or those it has. `name` does "
				"what `entity.rename` does. `origin` moves an entity, but "
				"leaves its brushes where they are: `entity.move` takes them "
				"along.",
		.parms = { MapParm(), EntityParm(), KeysParm( true ) },
		.needs = EDIT_NEEDS_FILES,
		.changes = true,
		.function = EntitySet,
	} );

	table.Add( {
		.name = "entity.unset",
		.help = "Remove keys of an entity, so that those of its class count. "
				"Its brushes stay where they are if `origin` goes.",
		.parms = { MapParm(), EntityParm(),
			{ .name = "keys",
				.help = "the names of the keys",
				.type = EDIT_LIST,
				.required = true,
				.positional = true } },
		.needs = EDIT_NEEDS_FILES,
		.changes = true,
		.function = EntityUnset,
	} );

	table.Add( {
		.name = "entity.rename",
		.help = "Rename an entity, and the keys of others that name it. "
				"`references` counts those. `kept` has keys with the old name "
				"that may mean something else, look at them. Scripts are not "
				"changed: search them for the old name.",
		.parms = { MapParm(), EntityParm(),
			{ .name = "name",
				.help = "the new name, which no other entity has",
				.required = true,
				.positional = true } },
		.needs = EDIT_NEEDS_FILES,
		.changes = true,
		.function = EntityRename,
	} );

	table.Add( {
		.name = "entity.delete",
		.help = "Delete entities with their brushes. `deadTargets` has the "
				"keys that still name them. The numbers of entities behind "
				"them change.",
		.parms = { MapParm(), EntitiesParm() },
		.needs = EDIT_NEEDS_FILES,
		.changes = true,
		.function = EntityDelete,
	} );

	table.Add( {
		.name = "entity.duplicate",
		.help = "Copy entities with their brushes. Copies get free names, and "
				"those that name each other do so among the copies.",
		.parms = WithMoveParms( { MapParm(), EntitiesParm() } ),
		.needs = EDIT_NEEDS_FILES,
		.changes = true,
		.function = EntityDuplicate,
	} );

	table.Add( {
		.name = "entity.move",
		.help = "Move entities with their brushes, curves and centers of "
				"light.",
		.parms = WithMoveParms( { MapParm(), EntitiesParm() } ),
		.needs = EDIT_NEEDS_FILES,
		.changes = true,
		.function = EntityTransform<FindMove>,
	} );

	table.Add( {
		.name = "entity.rotate",
		.help = "Turn entities with their brushes, one without brushes by its "
				"`angle` or `rotation`.",
		.parms = WithRotateParms( { MapParm(), EntitiesParm() } ),
		.needs = EDIT_NEEDS_FILES,
		.changes = true,
		.function = EntityTransform<FindRotation>,
	} );

	table.Add( {
		.name = "entity.scale",
		.help = "Scale or mirror entities with their brushes. One without "
				"brushes only gets another place: a light keeps its radius "
				"and a model its size.",
		.parms = WithScaleParms( { MapParm(), EntitiesParm() } ),
		.needs = EDIT_NEEDS_FILES,
		.changes = true,
		.function = EntityTransform<FindScale>,
	} );
}
