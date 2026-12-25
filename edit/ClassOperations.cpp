// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include <algorithm>

#include "EditReferences.h"
#include "EditSession.h"
#include "Operations.h"

/*
==============================================================================

    What an entityDef says to the editor

    Keys that begin with `editor_`. One with a second word is about the key of
    that name: `"editor_float delay" "seconds to wait"`. The others are about
    the entity: its color, its size, how to use it.

==============================================================================
*/

static constexpr std::string_view EDITOR_PREFIX = "editor_";
static constexpr std::string_view USAGE_PREFIX = "editor_usage";

struct classKeyType_t {
	std::string_view word;
	const char      *type;
};

// other words are types already, like `bool` and `color`
static constexpr classKeyType_t classKeyTypes[] = {
	{ "var", "string" },
	{ "float", "number" },
	{ "int", "number" },
	{ "snd", "sound" },
	{ "mat", "material" },
};

// ParseSpawnArgsToRenderLight reads them, and no entityDef describes them
struct lightKey_t {
	const char *key;
	const char *type;
	const char *help;
};

static constexpr lightKey_t lightKeys[] = {
	{ "_color", "color",
		"red, green and blue of the light from 0 to 1, not `color`" },
	{ "light_radius", "vector",
		"how far a point light reaches along each axis, 300 300 300 if there "
		"is none" },
	{ "light_center", "vector",
		"where a point light shines from, relative to its middle" },
	{ "light_target", "vector",
		"makes a projected light with `light_right` and `light_up`: the "
		"middle of its far end, relative to the origin" },
	{ "light_right", "vector",
		"from the middle of the far end to its right edge" },
	{ "light_up", "vector",
		"from the middle of the far end to its upper edge" },
	{ "light_start", "vector", "where a projected light begins" },
	{ "light_end", "vector",
		"where a projected light ends, `light_target` if there is none" },
	{ "parallel", "bool", "shines in one direction, like the sun" },
	{ "noshadows", "bool", "nothing throws a shadow in it" },
	{ "nospecular", "bool", "makes no highlights" },
};

struct classKey_t {
	std::string key;
	std::string type;
	std::string help;

	const editInheritedKey_t *value = nullptr;
	const editInheritedKey_t *described = nullptr;

	// "engine" if no entityDef has it
	std::string From() const {
		return value ? value->from : described ? described->from : "engine";
	}
};

static bool HasPrefix( const std::string &key, std::string_view prefix ) {
	return idStr::Icmpn( key.c_str(), prefix.data(), prefix.size() ) == 0;
}

static std::string TypeOfKey( std::string_view word ) {
	const auto known = std::ranges::find_if( classKeyTypes,
		[&]( const auto &type ) { return EditText_Equal( type.word, word ); } );
	return known != std::end( classKeyTypes ) ? known->type
											  : std::string( word );
}

/*
================
JoinUsage

The text goes on in `editor_usage1` and so on. Those below that have a smaller
number come first, whatever the order in the file
================
*/
static std::string JoinUsage( std::vector<const editInheritedKey_t *> lines ) {
	std::string usage;

	std::ranges::sort( lines, {}, []( const editInheritedKey_t *line ) {
		return atoi( line->key.c_str() + USAGE_PREFIX.size() );
	} );
	for ( const editInheritedKey_t *line : lines ) {
		usage += usage.empty() || line->value.empty() ? "" : " ";
		usage += line->value;
	}
	return usage;
}

/*
================
ClassShow
================
*/
static editResult_t<idJson> ClassShow(
	idEditSession &session, const idEditParms &parms ) {
	const auto decls = session.Decls();
	if ( !decls ) {
		return std::unexpected( decls.error() );
	}

	const std::string      name = parms.GetString( "name" );
	const editDeclPlace_t *place = ( *decls )->Find( DECL_ENTITYDEF, name );
	if ( !place ) {
		return std::unexpected( editError_t{ .code = EDIT_NOT_FOUND,
			.message = "there is no entityDef \"" + name + "\"",
			.hint = "`sk4 decl list --type entityDef <pattern>` looks for "
					"one" } );
	}

	const editInheritance_t inheritance = ( *decls )->Inherit( *place );
	std::vector<classKey_t> keys;

	const auto keyNamed = [&]( std::string_view key ) -> classKey_t & {
		const auto known = std::ranges::find_if( keys,
			[&]( const auto &old ) { return EditText_Equal( old.key, key ); } );
		return known != keys.end()
			? *known
			: keys.emplace_back( classKey_t{ .key = std::string( key ) } );
	};

	std::vector<const editInheritedKey_t *> usage;
	idJson                                  editor = idJson::Object();

	for ( const editInheritedKey_t &key : inheritance.keys ) {
		const size_t space = key.key.find( ' ' );

		if ( !HasPrefix( key.key, EDITOR_PREFIX ) ) {
			keyNamed( key.key ).value = &key;
		} else if ( space != std::string::npos ) {
			classKey_t &described =
				keyNamed( std::string_view( key.key ).substr( space + 1 ) );

			described.type = TypeOfKey( std::string_view( key.key ).substr(
				EDITOR_PREFIX.size(), space - EDITOR_PREFIX.size() ) );
			described.help = key.value;
			described.described = &key;
		} else if ( HasPrefix( key.key, USAGE_PREFIX ) ) {
			usage.push_back( &key );
		} else {
			editor.Set( key.key.substr( EDITOR_PREFIX.size() ), key.value );
		}
	}

	const auto spawnClass =
		std::ranges::find( keys, "spawnclass", &classKey_t::key );
	if ( spawnClass != keys.end() && spawnClass->value
		&& spawnClass->value->value == "idLight" ) {
		for ( const lightKey_t &light : lightKeys ) {
			classKey_t &key = keyNamed( light.key );

			if ( key.type.empty() ) {
				key.type = light.type;
				key.help = light.help;
			}
		}
	}

	idJson list = idJson::Array();
	for ( const classKey_t &key : keys ) {
		idJson entry = idJson::Object( { { "key", key.key } } );

		if ( !key.type.empty() ) {
			entry.Set( "type", key.type );
			entry.Set( "help", key.help );
		}
		if ( key.value ) {
			entry.Set( "value", key.value->value );
		}
		entry.Set( "from", key.From() );
		list.Append( std::move( entry ) );
	}

	idJson ancestors = idJson::Array();
	for ( const std::string &ancestor : inheritance.ancestors ) {
		ancestors.Append( ancestor );
	}
	return idJson::Object( {
		{ "name", place->decl->name },
		{ "file", place->source->path },
		{ "line", place->decl->line },
		{ "usage", JoinUsage( std::move( usage ) ) },
		{ "ancestors", std::move( ancestors ) },
		{ "editor", std::move( editor ) },
		{ "keys", std::move( list ) },
	} );
}

/*
================
Class_AddOperations
================
*/
void Class_AddOperations( idEditOperationTable &table ) {
	table.Add( {
		.name = "class.show",
		.help = "What can be set on an entity of a class: the keys of its "
				"entityDef and of those it inherits from, with their types "
				"and help. A key that nobody has described has no type. "
				"`from` is `engine` for one that only the engine knows.",
		.parms = {
			{ .name = "name",
				.help = "the classname, like `light`",
				.required = true,
				.positional = true },
		},
		.needs = EDIT_NEEDS_FILES,
		.function = ClassShow,
		.text = "keys",
	} );
}
