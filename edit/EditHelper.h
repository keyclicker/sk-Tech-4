// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

#include "../sys/sys_process.h"
#include "EditResult.h"

/*
==============================================================================

    A program of ours that answers

    It has the engine in it and runs as a process of its own, so a crash there
    is an answer and not the end of whoever asked. A request is a line of JSON,
    and what comes back is an answer as sk4 gives one.

==============================================================================
*/

struct editHelperSetup_t {
	std::string              name;    // for messages, `the game`
	editErrorCode_t          failure; // the code if it crashes or ends
	std::vector<std::string> command;
	std::vector<std::string> environment; // `NAME=value`, beside our own
	std::filesystem::path    log;         // what it prints
};

class idEditHelper {
public:
	static editResult_t<std::unique_ptr<idEditHelper>> Start(
		editHelperSetup_t setup );

	~idEditHelper();

	idEditHelper( const idEditHelper & ) = delete;
	idEditHelper &operator=( const idEditHelper & ) = delete;

	const std::filesystem::path &GetLog() const { return setup.log; }

	// Wait so many seconds for an answer, 0 is for ever. What the engine warned
	// about meanwhile is added to `warnings`
	editResult_t<idJson> Ask( const idJson &request, double timeout,
		std::vector<std::string> &warnings );

	// False after an answer that was the last one
	bool IsRunning() const { return process != nullptr; }

	// Let it quit in order, an error if it can't
	editResult_t<void> Stop();

private:
	editHelperSetup_t             setup;
	std::unique_ptr<idSysProcess> process;

	explicit idEditHelper( editHelperSetup_t setup )
		: setup( std::move( setup ) ) {}

	editError_t Lost( bool isHanging, double timeout );
};
