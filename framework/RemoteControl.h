// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <expected>
#include <memory>
#include <string>
#include <vector>

#include "../idlib/Json.h"
#include "../sys/sys_channel.h"

/*
==============================================================================

    A game that another program controls

    With com_remote the engine does what the program asks for that started it,
    sk4 for one: docs/cli.md has the protocol. A request is a JSON object on a
    line, and so is the answer. In between the game stands still, it runs only
    the tics that it is told to. So the same requests give the same game.

    The engine is that of a player. It is only not told by a clock when to run
    a frame.

==============================================================================
*/

class idRemoteControl {
public:
	// Connect to the program if com_remote is set
	void Init();

	bool IsActive() const { return channel != nullptr; }

	// Before every frame: answer requests until one needs a frame
	void WaitForFrame();

	// What the engine says, for the answer to the request that is running
	void NotePrint( const char *text );
	void NoteWarning( const char *text );
	void NoteError( const char *text );

private:
	using result_t = std::expected<idJson, idJson>; // or an error

	std::unique_ptr<idSysChannel> channel;

	bool isStarting = true; // the frame with the commands of the command line
	bool isStepping = false;
	int  framesLeft = 0; // until the step has its answer

	bool        isCapturing = false; // a console command runs
	std::string output;              // of the command

	std::vector<std::string> warnings;
	std::string              error;

	bool ContinueStep();
	void Answer( const result_t &result );

	void HandleLine( const std::string &line );
	result_t Handle( const std::string &operation, const idJson &parms );

	result_t State();
	result_t Command( const idJson &parms );
	result_t Input( const idJson &parms );
	result_t Picture( const idJson &parms );
};

extern idRemoteControl remoteControl;
