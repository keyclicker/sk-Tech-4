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

/*
==============================================================================

    idSysProcess, which nobody can make

==============================================================================
*/

std::expected<std::unique_ptr<idSysProcess>, std::string> idSysProcess::Start(
	const sysProcessSetup_t & ) {
	return std::unexpected( "a page can't start programs" );
}

idSysProcess::~idSysProcess() = default;

std::optional<sysProcessResult_t> idSysProcess::Wait( double ) {
	return result;
}

void idSysProcess::Abort() {}

void idSysProcess::Kill() {}

std::unique_ptr<idSysLock> idSysLock::Take( const std::string & ) {
	return nullptr;
}

idSysLock::~idSysLock() = default;
