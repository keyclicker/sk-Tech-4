/*
===========================================================================

Doom 3 GPL Source Code
Copyright (C) 1999-2011 id Software LLC, a ZeniMax Media company.

This file is part of the Doom 3 GPL Source Code (?Doom 3 Source Code?).

Doom 3 Source Code is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

Doom 3 Source Code is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Doom 3 Source Code.  If not, see <http://www.gnu.org/licenses/>.

In addition, the Doom 3 Source Code is also subject to certain additional terms.
You should have received a copy of these additional terms immediately following
the terms and conditions of the GNU General Public License which accompanied the
Doom 3 Source Code.  If not, please request a copy in writing from id Software
at the address below.

If you have questions concerning this license or the applicable additional
terms, you may contact in writing id Software LLC, c/o ZeniMax Media Inc., Suite
120, Rockville, Maryland 20850 USA.

===========================================================================
*/

// 64-bit and portability fixes from dhewm3, https://github.com/dhewm/dhewm3

#include "../idlib/precompiled.h"
#pragma hdrstop

#include "tr_local.h"

/*
==============================================================================

    Vertex and fragment programs.

    They are ARB assembly in glprogs/, for every backend. A program is known
    by its slot, a program_t or a number from PROG_USER up.

==============================================================================
*/

typedef struct {
	programType_t type;
	int           ident;
	char          name[64];
} progDef_t;

static const int MAX_GLPROGS = 200;

// a single file can have both a vertex program and a fragment program
static progDef_t progs[MAX_GLPROGS] = {
	{ programType_t::VERTEX, VPROG_TEST, "test.vfp" },
	{ programType_t::FRAGMENT, FPROG_TEST, "test.vfp" },
	{ programType_t::VERTEX, VPROG_INTERACTION, "interaction.vfp" },
	{ programType_t::FRAGMENT, FPROG_INTERACTION, "interaction.vfp" },
	{ programType_t::VERTEX, VPROG_BUMPY_ENVIRONMENT, "bumpyEnvironment.vfp" },
	{ programType_t::FRAGMENT, FPROG_BUMPY_ENVIRONMENT,
		"bumpyEnvironment.vfp" },
	{ programType_t::VERTEX, VPROG_AMBIENT, "ambientLight.vfp" },
	{ programType_t::FRAGMENT, FPROG_AMBIENT, "ambientLight.vfp" },
	{ programType_t::VERTEX, VPROG_STENCIL_SHADOW, "shadow.vp" },
	{ programType_t::VERTEX, VPROG_ENVIRONMENT, "environment.vfp" },
	{ programType_t::FRAGMENT, FPROG_ENVIRONMENT, "environment.vfp" },
	{ programType_t::VERTEX, VPROG_GLASSWARP, "arbVP_glasswarp.txt" },
	{ programType_t::FRAGMENT, FPROG_GLASSWARP, "arbFP_glasswarp.txt" },

	// additional programs can be dynamically specified in materials
};

/*
=================
R_LoadARBProgram
=================
*/
static void R_LoadARBProgram( int progIndex ) {
	progDef_t  &prog = progs[progIndex];
	const idStr fullPath = idStr( "glprogs/" ) + prog.name;

	common->Printf( "%s", fullPath.c_str() );

	// load the program even if we don't support it, so
	// fs_copyfiles can generate cross-platform data dumps
	char *buffer;
	fileSystem->ReadFile( fullPath.c_str(), (void **)&buffer, NULL );
	if ( !buffer ) {
		common->Printf( ": File not found\n" );
		return;
	}

	if ( !glConfig.isInitialized ) {
		fileSystem->FreeFile( buffer );
		return;
	}

	if ( prog.ident == 0 ) {
		// allocate a new identifier for this program
		prog.ident = PROG_USER + progIndex;
	}

	// vertex and fragment programs can both be present in a single file, so
	// scan for the proper header to be the start point, and stamp a 0 in after
	// the end
	char *start = strstr(
		buffer, prog.type == programType_t::VERTEX ? "!!ARBvp" : "!!ARBfp" );
	char *end = start ? strstr( start, "END" ) : NULL;

	if ( !start ) {
		common->Printf( ": !!ARB not found\n" );
	} else if ( !end ) {
		common->Printf( ": END not found\n" );
	} else {
		end[3] = 0;

		if ( backend->LoadProgram( prog.type, prog.ident, start ) ) {
			common->Printf( "\n" );
		}
	}

	fileSystem->FreeFile( buffer );
}

/*
==================
R_FindARBProgram

Returns the slot of a program, parsing a text file if it hasn't already
been loaded.
==================
*/
int R_FindARBProgram( programType_t type, const char *program ) {
	int   i;
	idStr stripped = program;

	stripped.StripFileExtension();

	// see if it is already loaded
	for ( i = 0; i < MAX_GLPROGS && progs[i].name[0]; i++ ) {
		if ( progs[i].type != type ) {
			continue;
		}

		idStr compare = progs[i].name;
		compare.StripFileExtension();

		if ( !idStr::Icmp( stripped.c_str(), compare.c_str() ) ) {
			return progs[i].ident;
		}
	}

	if ( i == MAX_GLPROGS ) {
		common->Error( "R_FindARBProgram: MAX_GLPROGS" );
	}

	// add it to the list and load it
	progs[i].ident = PROG_INVALID; // will be set by R_LoadARBProgram
	progs[i].type = type;
	idStr::Copynz( progs[i].name, program, sizeof( progs[i].name ) );

	R_LoadARBProgram( i );

	return progs[i].ident;
}

/*
==================
R_ReloadARBPrograms_f
==================
*/
void R_ReloadARBPrograms_f( const idCmdArgs &args ) {
	common->Printf( "----- R_ReloadARBPrograms -----\n" );
	for ( int i = 0; i < MAX_GLPROGS && progs[i].name[0]; i++ ) {
		R_LoadARBProgram( i );
	}
	common->Printf( "-------------------------------\n" );
}
