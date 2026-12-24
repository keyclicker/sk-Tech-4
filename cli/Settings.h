// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <expected>

#include "../edit/EditSession.h"
#include "CommandLine.h"

/*
================
FindSettings

Where the game data and the project are: what the command line says, then the
environment, then the configuration of the user. The project is the one that
the current folder is in
================
*/
std::expected<editSettings_t, editError_t> FindSettings(
	const commandLine_t &line );
