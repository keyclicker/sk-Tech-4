// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "../edit/EditSession.h"

// What the program was started with
struct editorStart_t {
	editSettings_t settings;
	std::string    map; // empty for none
	bool           isVerbose = false;
};
