// SPDX-License-Identifier: GPL-3.0-or-later

#include <algorithm>
#include <map>
#include <set>

#include "precompiled.h"

#include "EditMap.h"
#include "EditMapCheck.h"
#include "EditMapQuery.h"
#include "EditReferences.h"

class idEditMapChecker {
public:
	idEditMapChecker( const idEditMap &map, const editClassTest_t &isClass,
		const editMaterialTest_t &isMaterial )
		: map( map ), isClass( isClass ), isMaterial( isMaterial ) {}

	std::vector<editFinding_t> Run();

private:
	// without regard to case
	struct less_t {
		bool operator()( const std::string &a, const std::string &b ) const {
			return idStr::Icmp( a.c_str(), b.c_str() ) < 0;
		}
	};

	const idEditMap           &map;
	const editClassTest_t     &isClass;
	const editMaterialTest_t  &isMaterial;
	std::vector<editFinding_t> findings;

	std::map<std::string, int, less_t> names;     // to the first entity
	std::set<std::string, less_t>      materials; // those we have looked for

	void Add( const char *code, std::string message, int entity );
	void CheckClass( int entity );
	void CheckKeys( int entity );
	void CheckPrimitives( int entity );
	void CheckMaterials( int entity, int primitive );
	void FindLines();
};

void idEditMapChecker::Add(
	const char *code, std::string message, int entity ) {
	findings.push_back( {
		.code = code,
		.message = std::move( message ),
		.entity = entity,
	} );
}

static std::string Quoted( std::string_view text ) {
	return "\"" + std::string( text ) + "\"";
}

void idEditMapChecker::CheckClass( int entity ) {
	const std::string_view className = map.ClassName( entity );
	const bool             isWorld = EditText_Equal( className, "worldspawn" );

	if ( className.empty() ) {
		Add( "no-class", "the entity has no classname", entity );
	} else if ( isWorld != ( entity == 0 ) ) {
		Add( "no-world",
			isWorld ? "a second worldspawn, the game wants one and first"
					: "the first entity has to be the worldspawn",
			entity );
	} else if ( isClass && !isClass( className ) ) {
		Add( "unknown-class", "there is no entityDef " + Quoted( className ),
			entity );
	}
}

/*
================
IsRuntimeName

Entities the game makes by itself
================
*/
static bool IsRuntimeName( std::string_view name ) {
	return EditText_Equal( name, "world" )
		|| EditText_Equal( name, "worldspawn" )
		|| EditText_Equal( name.substr( 0, 6 ), "player" );
}

void idEditMapChecker::CheckKeys( int entity ) {
	std::set<std::string, less_t> known;

	for ( const auto &[key, value] : map.Keys( entity ) ) {
		if ( !known.insert( key ).second ) {
			Add( "duplicate-key",
				Quoted( key ) + " is there twice, the last one counts",
				entity );
		}

		// "trigger" "1" and "targetsOnly" "1" are switches
		const bool isNumber =
			value.find_first_not_of( "0123456789" ) == std::string::npos;

		if ( EditKey_IsReference( key ) && !isNumber && !names.contains( value )
			&& !IsRuntimeName( value ) ) {
			Add( "dead-target",
				Quoted( key ) + " is " + Quoted( value )
					+ ", there is no such entity",
				entity );
		}
	}
}

void idEditMapChecker::CheckPrimitives( int entity ) {
	for ( int i = 0; i < map.NumPrimitives( entity ); i++ ) {
		const std::vector<editDefect_t> defects = map.IsPatch( entity, i )
			? EditPatch_Check( *map.Patch( entity, i ) )
			: EditBrush_Check( *map.Brush( entity, i ) );

		for ( const editDefect_t &defect : defects ) {
			findings.push_back( {
				.code = defect.code,
				.message = defect.message,
				.entity = entity,
				.primitive = i,
				.side = defect.side,
			} );
		}
		if ( isMaterial ) {
			CheckMaterials( entity, i );
		}
	}
}

void idEditMapChecker::CheckMaterials( int entity, int primitive ) {
	for ( const std::string &material :
		EditMap_Materials( map, entity, primitive ) ) {
		if ( materials.insert( material ).second && !isMaterial( material ) ) {
			findings.push_back( {
				.code = "no-material",
				.message = "there is no material " + Quoted( material )
					+ ", and no image",
				.entity = entity,
				.primitive = primitive,
			} );
		}
	}
}

/*
================
idEditMapChecker::FindLines

The findings are in the order of the file, so one pass over it is enough
================
*/
void idEditMapChecker::FindLines() {
	const std::string_view text = map.Text().Bytes();
	size_t                 counted = 0;
	int                    line = 1;

	for ( editFinding_t &finding : findings ) {
		if ( finding.entity == -1 ) {
			continue;
		}

		const std::string_view part = finding.primitive == -1
			? map.EntityText( finding.entity )
			: map.PrimitiveText( finding.entity, finding.primitive );
		const size_t           offset = part.data() - text.data();

		line += static_cast<int>( std::ranges::count(
			text.substr( counted, offset - counted ), '\n' ) );
		counted = offset;
		finding.line = line;
	}
}

std::vector<editFinding_t> idEditMapChecker::Run() {
	if ( map.NumEntities() == 0 ) {
		Add( "no-world", "the map is empty", -1 );
	}

	for ( int i = 0; i < map.NumEntities(); i++ ) {
		const std::string_view name = map.NameOf( i );

		if ( name.empty() ) {
			continue;
		}
		if ( const auto [first, isNew] =
				 names.try_emplace( std::string( name ), i );
			!isNew ) {
			Add( "duplicate-name",
				"entity " + std::to_string( first->second ) + " is "
					+ Quoted( name ) + " as well",
				i );
		}
	}

	for ( int i = 0; i < map.NumEntities(); i++ ) {
		CheckClass( i );
		CheckKeys( i );
		CheckPrimitives( i );
	}

	std::ranges::stable_sort( findings, {}, []( const editFinding_t &finding ) {
		return std::pair( finding.entity, finding.primitive );
	} );
	FindLines();
	return std::move( findings );
}

std::vector<editFinding_t> EditMap_Check( const idEditMap &map,
	const editClassTest_t &isClass, const editMaterialTest_t &isMaterial ) {
	return idEditMapChecker( map, isClass, isMaterial ).Run();
}

bool EditFinding_IsError( const editFinding_t &finding ) {
	static constexpr std::string_view warnings[] = {
		"dead-target",
		"duplicate-key",
		"duplicate-side",
		"missing-asset",
		"no-material",
		"unknown-class",
		"unused-side",
	};
	return !std::ranges::contains( warnings, finding.code );
}
