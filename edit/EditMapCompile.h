// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "EditMap.h"

/*
==============================================================================

    What the map compilers say

    dmap and the AAS compiler talk to a person at a console, and name an entity
    by its number or by its place. This finds the entity in the map again.

==============================================================================
*/

struct editCompilerProblem_t {
	std::string message;

	// -1 if it isn't about one
	int entity = -1;
	int primitive = -1;
};

class idEditCompilerLog {
public:
	explicit idEditCompilerLog( const idEditMap &map );

	// Whether nobody else has to look at a line of the output: what is about a
	// place in the map, or a leak, is remembered here
	bool Read( std::string_view line );

	// each once
	const std::vector<editCompilerProblem_t> &Problems() const {
		return problems;
	}

	// what is outside of the map can get in, and nothing was compiled
	bool HasLeaked() const { return hasLeaked; }
	// the same for monsters: there is no AAS file for them
	bool HasLeakedForAAS() const { return hasLeakedForAAS; }

	// The place that a message is about, if it says one
	editCompilerProblem_t Locate( std::string_view message ) const;

private:
	const idEditMap                   &map;
	bool                               hasPlaces;
	std::vector<editCompilerProblem_t> problems;
	bool                               hasStarted = false;
	bool                               hasLeaked = false;
	bool                               hasLeakedForAAS = false;
};

// The points of a .lin file, from the outside to an entity
std::vector<idVec3> EditCompiler_ReadLeak( const std::string &text );
// the entity where it ends, -1 if there is none
int EditCompiler_LeakEnd(
	const idEditMap &map, const std::vector<idVec3> &leak );
