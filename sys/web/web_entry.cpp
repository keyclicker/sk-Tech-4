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

In addition, the Doom 3 Source Code is also subject to certain additional terms. You should have received a copy of these additional terms immediately following the terms and conditions of the GNU General Public License which accompanied the Doom 3 Source Code.  If not, please request a copy in writing from id Software at the address below.

If you have questions concerning this license or the applicable additional terms, you may contact in writing id Software LLC, c/o ZeniMax Media Inc., Suite 120, Rockville, Maryland 20850 USA.

===========================================================================
*/

#include "../../idlib/precompiled.h"
#include "../posix/posix_public.h"

#ifdef SKTECH4_WEBGPU
#include "../../renderer/webgpu/webgpu_public.h"
#endif

#include <string>
#include <vector>

// alone in its file: the golden tests link the engine and bring their own

// those of main are gone when it has returned
static std::vector<std::string>	commandLine;

/*
================
Web_Start
================
*/
static void Web_Start( void ) {
	std::vector<const char *> args;

	for ( const std::string &arg : commandLine ) {
		args.push_back( arg.c_str() );
	}

	common->Init( args.size(), args.data(), NULL );

	Posix_LateInit();
}

/*
================
main
================
*/
int main( int argc, char **argv ) {
	Posix_EarlyInit();

	commandLine.assign( argv + 1, argv + argc );

	// Both return to the browser, which keeps the engine alive. It hands out
	// a graphics device only after that.
#ifdef SKTECH4_WEBGPU
	WebGPU_RequestDevice( Web_Start );
#else
	Web_Start();
#endif
}
