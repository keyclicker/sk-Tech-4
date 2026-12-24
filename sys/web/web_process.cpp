// SPDX-License-Identifier: GPL-3.0-or-later

#include "../../idlib/precompiled.h"

#include "../sys_process.h"

/*
================
Sys_RunProcess
================
*/
sysProcessResult_t Sys_RunProcess( const std::vector<std::string> &, double,
	const std::function<void( std::string_view )> & ) {
	return { PROCESS_NOT_STARTED, 0, "a page can't start programs" };
}
