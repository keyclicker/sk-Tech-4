// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include <algorithm>

#include "EditMapCompile.h"

/*
================
idEditCompilerLog::idEditCompilerLog

Some keys of the world take entities out of the map, or move their brushes,
before a compiler counts them. Then its numbers are not ours
================
*/
idEditCompilerLog::idEditCompilerLog( const idEditMap &map ) : map( map ) {
	hasPlaces = std::ranges::none_of( map.Keys( 0 ), []( const auto &pair ) {
		const std::string &key = pair.first;
		return !idStr::Icmpn( key.c_str(), "removeEntities", 14 )
			|| !idStr::Icmp( key.c_str(), "moveFuncGroups" );
	} );
}

/*
================
EntityAt

The first entity with this origin, and with this class if there is one
================
*/
static int EntityAt( const idEditMap &map, const idVec3 &origin,
	std::string_view className = {} ) {
	// the compilers print six digits behind the point
	constexpr float EPSILON = 0.001f;

	for ( int i = 1; i < map.NumEntities(); i++ ) {
		if ( ( className.empty() || map.ClassName( i ) == className )
			&& map.Origin( i ).Compare( origin, EPSILON ) ) {
			return i;
		}
	}
	return -1;
}

/*
================
idEditCompilerLog::Locate
================
*/
editCompilerProblem_t idEditCompilerLog::Locate(
	std::string_view message ) const {
	editCompilerProblem_t problem = { .message = std::string( message ) };
	const char           *text = problem.message.c_str();

	int    entity = -1;
	int    primitive = -1;
	idVec3 origin;

	if ( sscanf( text, "Light at (%f,%f,%f)", &origin.x, &origin.y, &origin.z )
		== 3 ) {
		problem.entity = EntityAt( map, origin, "light" );
		return problem;
	}

	const bool isFound =
		sscanf( text, "Entity %d, Brush %d:", &entity, &primitive ) == 2
		|| sscanf(
			   text, "brush primitive %d on entity %d", &primitive, &entity )
			== 2
		|| sscanf(
			   text, "patch primitive %d on entity %d", &primitive, &entity )
			== 2
		|| sscanf( text, "Entity %d has", &entity ) == 1;

	if ( isFound && hasPlaces && entity >= 0 && entity < map.NumEntities() ) {
		problem.entity = entity;
		if ( primitive >= 0 && primitive < map.NumPrimitives( entity ) ) {
			problem.primitive = primitive;
		}
	}
	return problem;
}

/*
================
idEditCompilerLog::Read
================
*/
bool idEditCompilerLog::Read( std::string_view line ) {
	constexpr std::string_view warningMark = "WARNING: ";

	// what the game says when it starts is not about the map
	if ( !hasStarted ) {
		hasStarted = line.contains( "---- dmap ----" );
		return line.starts_with( warningMark );
	}

	if ( line.contains( "******* leaked *******" ) ) {
		hasLeaked = true;
		return true;
	}
	if ( line.contains( " has no outside" ) ) {
		hasLeakedForAAS = true;
		return true;
	}

	// dmap only prints most of them
	if ( line.starts_with( warningMark ) ) {
		line.remove_prefix( warningMark.size() );
	}
	editCompilerProblem_t problem = Locate( line );
	if ( problem.entity == -1 ) {
		return false;
	}

	const bool isKnown = std::ranges::contains(
		problems, problem.message, &editCompilerProblem_t::message );
	if ( !isKnown ) {
		problems.push_back( std::move( problem ) );
	}
	return true;
}

/*
==============================================================================

    Leaks

==============================================================================
*/

std::vector<idVec3> EditCompiler_ReadLeak( const std::string &text ) {
	std::vector<idVec3> points;
	std::istringstream  in( text );

	for ( idVec3 point; in >> point.x >> point.y >> point.z; ) {
		points.push_back( point );
	}
	return points;
}

int EditCompiler_LeakEnd(
	const idEditMap &map, const std::vector<idVec3> &leak ) {
	return leak.empty() ? -1 : EntityAt( map, leak.back() );
}
