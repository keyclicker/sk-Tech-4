// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "EditGameOutput.h"
#include "EditProject.h"
#include "EditResult.h"

/*
==============================================================================

    A running game

    The engine as a process of its own, so a crash of the game is an answer
    and not the end of whoever asked. It plays as many tics as it is told to
    and stands still in between, see framework/RemoteControl.h.

    Each game begins with an empty folder for its saves, and nothing in it
    depends on a clock: the same requests give the same game.

==============================================================================
*/

enum editGameDraw_t {
	GAME_DRAWS_NOTHING,
	GAME_DRAWS_GL,
	GAME_DRAWS_WEBGPU
};

struct editLiveGame_t {
	std::string     map; // may be empty, then there is a menu
	editVariables_t variables;
	editGameDraw_t  draw = GAME_DRAWS_NOTHING;
	int             width = 0;
	int             height = 0;
	double          timeout = 0.0; // seconds for an answer
};

class idEditLiveGame {
public:
	// The program for a setup
	static const char *Program( const editLiveGame_t &setup );

	// `command` is that program with the data and the project. `folder` is
	// for all games of the project
	static editResult_t<std::unique_ptr<idEditLiveGame>> Start(
		const editLiveGame_t &setup, std::vector<std::string> command,
		const std::filesystem::path &folder );

	~idEditLiveGame();

	idEditLiveGame( const idEditLiveGame & ) = delete;
	idEditLiveGame &operator=( const idEditLiveGame & ) = delete;

	const editLiveGame_t &GetSetup() const { return setup; }

	// what it prints
	const std::filesystem::path &GetLog() const { return log; }

	// Do what an operation asks for. What the engine warned about meanwhile is
	// added to `warnings`
	editResult_t<idJson> Ask( std::string_view operation, const idJson &parms,
		std::vector<std::string> &warnings );

	// False after an answer that was the last one
	bool IsRunning() const { return process != nullptr; }

	// Let it quit in order, an error if it can't
	editResult_t<void> Stop();

private:
	editLiveGame_t                setup;
	std::unique_ptr<idSysLock>    lock; // of its folder
	std::filesystem::path         log;
	std::unique_ptr<idSysProcess> process;

	explicit idEditLiveGame( editLiveGame_t setup )
		: setup( std::move( setup ) ) {}

	editResult_t<std::filesystem::path> TakeFolder(
		const std::filesystem::path &games );
	editError_t Lost( bool isHanging );
};
