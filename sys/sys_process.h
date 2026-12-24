// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "sys_channel.h"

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

/*
==============================================================================

    Another program that runs beside us and obeys

    There is a channel to it, see sys_channel.h. What it prints goes into a
    file, so nobody has to read it meanwhile.

==============================================================================
*/

struct sysProcessSetup_t {
	std::vector<std::string> command;
	std::vector<std::string> environment; // `NAME=value`, beside our own
	std::string              log;
};

class idSysProcess {
public:
	// an error of the system if it can't
	static std::expected<std::unique_ptr<idSysProcess>, std::string> Start(
		const sysProcessSetup_t &setup );

	// kills it if it is still there
	~idSysProcess();

	idSysProcess( const idSysProcess & ) = delete;
	idSysProcess &operator=( const idSysProcess & ) = delete;

	idSysChannel &Channel() { return channel; }

	// How it ended, nothing if it runs for longer than so many seconds
	std::optional<sysProcessResult_t> Wait( double timeout );

	// End it as a crash does: an engine tells where it was
	void Abort();
	void Kill();

private:
	intptr_t     id;
	idSysChannel channel;

	// how it ended, once somebody has asked
	std::optional<sysProcessResult_t> result;

	idSysProcess( intptr_t id, int channel ) : id( id ), channel( channel ) {}
};

/*
==============================================================================

    A file that belongs to one program at a time

    It is free again when the program ends, however it ends.

==============================================================================
*/

class idSysLock {
public:
	// nullptr if another one has it, or it can't be made
	static std::unique_ptr<idSysLock> Take( const std::string &path );
	~idSysLock();

	idSysLock( const idSysLock & ) = delete;
	idSysLock &operator=( const idSysLock & ) = delete;

private:
	int file;

	explicit idSysLock( int file ) : file( file ) {}
};
