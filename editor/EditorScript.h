// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <string>

#include "../edit/EditSession.h"

// The modes without a window, see main.cpp. They return an exit code
struct editorStart_t {
	editSettings_t settings;
	std::string    map; // empty for none
	bool           isVerbose = false;
};
int Editor_RunScript( const editorStart_t &start, const char *path );
int Editor_Measure( const editorStart_t &start );
