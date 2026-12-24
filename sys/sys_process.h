// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <functional>
#include <string>
#include <string_view>
#include <vector>

/*
==============================================================================

    Another program that we start, watch and wait for

==============================================================================
*/

enum sysProcessEnd_t {
	PROCESS_EXITED,
	PROCESS_CRASHED,    // a signal ended it
	PROCESS_TIMED_OUT,  // we ended it
	PROCESS_NOT_STARTED // see the error
};

struct sysProcessResult_t {
	sysProcessEnd_t end;
	int             code = 0; // the exit code, or the signal
	std::string     error;    // of the system
};

// Run a program with its arguments and no input. It gives its output, normal
// and errors together, to a function line by line. It ends when we do, or
// after `timeout` seconds, 0 for no limit
sysProcessResult_t Sys_RunProcess( const std::vector<std::string> &command,
	double                                                         timeout,
	const std::function<void( std::string_view line )>            &output );
