// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <string>
#include <vector>

#include "EditDecls.h"

/*
==============================================================================

    What a decl of the type `model` has, with what it inherits

    From the text alone, so neither the game nor the renderer has to run.

==============================================================================
*/

struct editAnimation_t {
	std::string name;
	std::string file; // the first one, others are picked by chance
};

// The mesh, empty if there is none or no such decl
std::string EditModel_MeshOf( const idEditDecls &decls, std::string name );

// Its own ones first, each name once
std::vector<editAnimation_t> EditModel_AnimationsOf(
	const idEditDecls &decls, std::string name );
